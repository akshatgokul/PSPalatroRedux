"""Generate src/core/pool_data.{h,c}: the item prototypes and draw pools of the real game.

    python tools/gen_pool_data.py [balatro_src] [lua51.dll]

Runs the UNMODIFIED text of Game:init_item_prototypes / Game:init_game_object from game.lua
under the game's own lua51.dll (a 64-bit DLL, so use a 64-bit python). Running it, instead of
parsing and re-sorting the tables, also gives the two things only that DLL knows: how
table.sort leaves equal `order` values (Tarot_Planet, Consumeables) and the pairs() order of
G.GAME.hands (To Do List, Orbital Tag).
"""
import ctypes
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = r"S:\D-drive-backup\Self-Study\DSA-Programming\psp-balatro\balatro_src"
DLL = r"S:\Installed\Balatro\lua51.dll"

LUA = r"""
local f = assert(io.open(SRC..'/game.lua', 'rb')); local text = f:read('*a'):gsub('\r\n', '\n'); f:close()
f = assert(io.open(SRC..'/globals.lua', 'rb')); local globals = f:read('*a'):gsub('\r\n', '\n'); f:close()
local function method(name)
    local s = assert(text:find('\nfunction Game:'..name..'(', 1, true), name)
    local e = assert(text:find('\nend\n', s, true))
    return text:sub(s, e + 4)
end
Game = {}
function localize() return '' end
function HEX() return {} end
function STR_UNPACK() return {} end
function get_compressed() end
function convert_save_to_meta() end
function get_starting_params() return {} end
love = {filesystem = {getInfo = function() return true end}}
G = setmetatable({SETTINGS = {profile = 1}, C = setmetatable({}, {__index = function() return {} end})}, {__index = Game})
function Game:save_progress() end
assert(loadstring(method('init_item_prototypes')..method('init_game_object'), 'game.lua'))()
G:init_item_prototypes()
local game = G:init_game_object()
local handlist = assert(loadstring('return '..assert(globals:match('self%.handlist = (%b{})'))))()

local out = {}
local function w(...)
    local t = {...}
    for i = 1, #t do t[i] = tostring(t[i]) end
    out[#out + 1] = table.concat(t, '\t')
end
local function num(x) return string.format('%.17g', x) end
for k, v in pairs(G.P_CENTERS) do
    if v.set then
        local c = v.config or {}
        assert(not v.requires or #v.requires == 1)
        w('center', k, v.set, v.order or 0, v.name, v.rarity or 0, v.eternal_compat and 1 or 0, v.unlocked == false and 1 or 0,
            c.softlock and 1 or 0, c.hand_type or '-', v.enhancement_gate or '-', v.no_pool_flag or '-', v.yes_pool_flag or '-',
            v.requires and v.requires[1] or '-', v.kind or '-', num(v.weight or 1),
            type(c.extra) == 'number' and num(c.extra) or 0, c.choose or 0)
    end
end
for name, pool in pairs(G.P_CENTER_POOLS) do
    if name ~= 'Tag' and name ~= 'Stake' and name ~= 'Seal' then
        for i, v in ipairs(pool) do w('pool', name, i, v.key) end
    end
end
for r = 1, 4 do for i, v in ipairs(G.P_JOKER_RARITY_POOLS[r]) do w('pool', 'Joker'..r, i, v.key) end end
for i, v in ipairs(G.P_CENTER_POOLS.Tag) do w('tag', v.key, v.min_ante or 0, v.requires or '-') end
for k, v in pairs(G.P_BLINDS) do
    if v.boss then w('blind', k, v.boss.min, v.boss.showdown and 1 or 0) end
end
for k in pairs(G.P_CARDS) do w('card', k) end
for _, k in ipairs(handlist) do w('hand', k, game.hands[k].visible and 1 or 0) end
for k in pairs(game.hands) do w('handorder', k) end
for _, k in ipairs{'joker_rate', 'tarot_rate', 'planet_rate', 'spectral_rate', 'playing_card_rate', 'edition_rate', 'win_ante'} do
    w('game', k, num(game[k]))
end
w('game', 'shop_joker_max', game.shop.joker_max)
for _, v in ipairs(G.P_CENTER_POOLS.Back) do
    local c = v.config
    local vouchers = c.vouchers or {c.voucher}
    w('back', v.key, c.spectral_rate or 0, c.remove_faces and 1 or 0, c.randomize_rank_suit and 1 or 0,
        table.concat(vouchers, ','), table.concat(c.consumables or {}, ','))
end
return table.concat(out, '\n')
"""


def run_lua(dll, code):
    lua = ctypes.CDLL(dll)
    lua.luaL_newstate.restype = ctypes.c_void_p
    lua.lua_tolstring.restype = ctypes.c_char_p
    state = ctypes.c_void_p(lua.luaL_newstate())
    lua.luaL_openlibs(state)
    bad = lua.luaL_loadstring(state, code.encode()) or lua.lua_pcall(state, 0, 1, 0)
    text = lua.lua_tolstring(state, -1, None).decode()
    if bad:
        raise SystemExit("lua: " + text)
    return text


# Order of the center enum; the rest of each set follows its own `order`.
SETS = ["Default", "Joker", "Tarot", "Planet", "Spectral", "Voucher", "Booster", "Enhanced", "Edition", "Back"]
KINDS = ["Arcana", "Celestial", "Spectral", "Standard", "Buffoon"]
POOLS = ["Joker1", "Joker2", "Joker3", "Joker4", "Tarot", "Planet", "Tarot_Planet", "Spectral", "Voucher", "Booster",
         "Enhanced"]
BANNER = "// GENERATED from the real game.lua by tools/gen_pool_data.py: python tools/gen_pool_data.py\n"


def wrap(items, per=8):
    return "".join("    " + ", ".join(items[i:i + per]) + ",\n" for i in range(0, len(items), per))


def main():
    src = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else SRC).replace("\\", "/")
    dll = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else DLL)
    rows = {}
    for line in run_lua(dll, "local SRC = [[%s]]\n" % src + LUA).split("\n"):
        kind, *rest = line.split("\t")
        rows.setdefault(kind, []).append(rest)

    centers = sorted(rows["center"], key=lambda c: (SETS.index(c[1]), int(c[2]), c[0]))
    cid = lambda k: "BC_NONE" if k in ("-", "") else "BC_" + k.upper()
    names = {}
    for c in centers:
        names.setdefault(c[3], []).append(c)
    # used_jokers is keyed by name in the game: one name = one key, except for booster variants.
    assert all(len(v) == 1 or all(c[1] == "Booster" for c in v) for v in names.values())
    # The C code knows one pool flag.
    assert {c[k] for c in centers for k in (10, 11)} == {"-", "gros_michel_extinct"}

    hands = [h[0] for h in rows["hand"]]
    cards = sorted(r[0] for r in rows["card"])
    assert len(cards) == 52 and len(hands) == 12
    tags, blinds = rows["tag"], sorted(rows["blind"])
    game = {k: v for k, v in rows["game"]}
    up = lambda s: s.upper().replace(" ", "_")
    pools = {p: [r[2] for r in sorted((r for r in rows["pool"] if r[0] == p), key=lambda r: int(r[1]))] for p in POOLS}

    enum = lambda items, last: "typedef enum\n{\n" + wrap(items, 4) + "    %s\n}" % last
    with open(os.path.join(ROOT, "src/core/pool_data.h"), "w", newline="\n") as f:
        f.write("#pragma once\n\n" + BANNER + """
#include <stdint.h>

#define BC_NONE (-1)

// P_CENTERS, grouped by set, then by `order`.
""")
        f.write(enum([cid(c[0]) for c in centers], "BC_COUNT") + " BalaCenterId;\n\n")
        f.write(enum(["BSET_" + s.upper() for s in SETS], "BSET_COUNT") + " BalaSet;\n\n")
        f.write(enum(["BPACK_" + k.upper() for k in KINDS], "BPACK_COUNT") + " BalaPackKind;\n\n")
        f.write("// G.handlist order.\n" + enum(["BHAND_" + up(h) for h in hands], "BHAND_COUNT") + " BalaHand;\n\n")
        f.write("// P_CENTER_POOLS['Tag'] order.\n" + enum(["B" + t[0].upper() for t in tags], "BTAG_COUNT") + " BalaTagId;\n\n")
        f.write("// Bosses only, sorted by key (the order pseudorandom_element sees).\n" +
                enum(["B" + b[0].upper() for b in blinds], "BBL_COUNT") + " BalaBossId;\n\n")
        f.write("// Pools the draws use. Joker pools are P_JOKER_RARITY_POOLS[1..4].\n" +
                enum(["BPOOL_" + p.upper() for p in POOLS], "BPOOL_COUNT") + " BalaPoolId;\n")
        f.write("""
typedef struct
{
    const char *key;
    double      weight;         // boosters
    double      extra;          // config.extra when it is a number
    int16_t     gate;           // enhancement_gate center, or BC_NONE
    int16_t     requires_key;   // voucher it needs, or BC_NONE
    uint8_t     set;            // BalaSet
    uint8_t     rarity;         // jokers: 1..4
    uint8_t     eternal_compat;
    uint8_t     starts_locked;  // `unlocked = false` in the prototype
    int8_t      softlock_hand;  // planet only in the pool once this hand was played, or -1
    int8_t      hand;           // planets: the hand they level, or -1
    int8_t      extinct_flag;   // +1 needs gros_michel_extinct, -1 is removed by it
    int8_t      kind;           // boosters: BalaPackKind, or -1
    uint8_t     choose;         // boosters
} BalaCenter;

typedef struct { const char *key; int16_t min_ante; int16_t requires_key; } BalaTagProto;
typedef struct { const char *key; int8_t min_ante; uint8_t showdown; } BalaBossProto;
typedef struct { const int16_t *items; int count; } BalaPool;

typedef struct
{
    int16_t center;
    int16_t vouchers[3];
    int16_t consumables[2];
    double  spectral_rate;
    uint8_t remove_faces;
    uint8_t erratic;
} BalaBack;

#define BALA_BACK_COUNT %d

""" % len(rows["back"]))
        for k in ("joker_rate", "tarot_rate", "planet_rate", "spectral_rate", "playing_card_rate", "edition_rate"):
            f.write("#define BALA_%s %.1f\n" % (k.upper(), float(game[k])))
        f.write("#define BALA_WIN_ANTE %s\n#define BALA_SHOP_JOKER_MAX %s\n" % (game["win_ante"], game["shop_joker_max"]))
        f.write("""
extern const BalaCenter    bala_centers[BC_COUNT];
extern const BalaTagProto  bala_tags[BTAG_COUNT];
extern const BalaBossProto bala_bosses[BBL_COUNT];
extern const BalaPool      bala_pools[BPOOL_COUNT];
extern const BalaBack      bala_backs[BALA_BACK_COUNT];
extern const char *const   bala_cards[52];                  // P_CARDS keys, sorted ("C_2".."S_T")
extern const char *const   bala_hand_names[BHAND_COUNT];
extern const uint8_t       bala_hand_visible[BHAND_COUNT];  // at run start
extern const uint8_t       bala_hand_pairs[BHAND_COUNT];    // pairs(G.GAME.hands) order
""")

    hand_id = lambda h: "-1" if h == "-" else "BHAND_" + up(h)
    with open(os.path.join(ROOT, "src/core/pool_data.c"), "w", newline="\n") as f:
        f.write(BANNER + '\n#include "core/pool_data.h"\n\nconst BalaCenter bala_centers[BC_COUNT] =\n{\n')
        for (k, st, _, _, rar, etern, locked, soft, hand, gate, no_f, yes_f, req, kind, weight, extra, choose) in centers:
            f.write('    { "%s", %r, %r, %s, %s, BSET_%s, %s, %s, %s, %s, %s, %s, %s, %s },\n' % (
                k, float(weight), float(extra), cid(gate), cid(req), st.upper(), rar, etern, locked,
                hand_id(hand) if soft == "1" else "-1", hand_id(hand),
                "1" if yes_f != "-" else "-1" if no_f != "-" else "0",
                "-1" if kind == "-" else "BPACK_" + kind.upper(), choose))
        f.write("};\n\nconst BalaTagProto bala_tags[BTAG_COUNT] =\n{\n")
        f.writelines('    { "%s", %s, %s },\n' % (t[0], t[1], cid(t[2])) for t in tags)
        f.write("};\n\nconst BalaBossProto bala_bosses[BBL_COUNT] =\n{\n")
        f.writelines('    { "%s", %s, %s },\n' % tuple(b) for b in blinds)
        f.write("};\n\n")
        for p in POOLS:
            f.write("static const int16_t pool_%s[] =\n{\n%s};\n\n" % (p.lower(), wrap([cid(k) for k in pools[p]], 4)))
        f.write("const BalaPool bala_pools[BPOOL_COUNT] =\n{\n")
        f.writelines("    { pool_%s, %d },\n" % (p.lower(), len(pools[p])) for p in POOLS)
        f.write("};\n\nconst BalaBack bala_backs[BALA_BACK_COUNT] =\n{\n")
        for (k, spectral, faces, erratic, vouchers, cons) in rows["back"]:
            pad = lambda s, n: ", ".join((([cid(x) for x in s.split(",")] if s else []) + ["BC_NONE"] * n)[:n])
            assert len(vouchers.split(",")) <= 3 and len(cons.split(",")) <= 2
            f.write("    { %s, { %s }, { %s }, %r, %s, %s },\n" % (
                cid(k), pad(vouchers, 3), pad(cons, 2), float(spectral), faces, erratic))
        f.write("};\n\nconst char *const bala_cards[52] =\n{\n" + wrap(['"%s"' % c for c in cards], 13))
        f.write("};\n\nconst char *const bala_hand_names[BHAND_COUNT] =\n{\n" + wrap(['"%s"' % h for h in hands], 4))
        f.write("};\n\nconst uint8_t bala_hand_visible[BHAND_COUNT] =\n{\n" + wrap([h[1] for h in rows["hand"]], 12))
        f.write("};\n\nconst uint8_t bala_hand_pairs[BHAND_COUNT] =\n{\n" +
                wrap(["BHAND_" + up(h[0]) for h in rows["handorder"]], 4) + "};\n")
    print("%d centers, %d tags, %d bosses; pools: %s" % (
        len(centers), len(tags), len(blinds), " ".join("%s=%d" % (p, len(pools[p])) for p in POOLS)))


if __name__ == "__main__":
    main()
