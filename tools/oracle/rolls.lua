-- Golden data for every seeded roll outside the plain shop loop: luajit rolls.lua OUT_DIR [SITE_ID ...]
-- `rolls.lua --list` prints the site ids; make_rolls.sh runs every site, several at a time.
-- roll_cases.lua says what to set up and which button to press; everything logged comes from the real game.
-- Output schema: tests/parity/golden_rolls/README.md
local dir = arg[0]:match('^(.*[/\\])') or ''
local M = assert(loadfile(dir..'engine.lua'))(dir)
M.roll_mode()
local act, json = M.act, M.json
local set = function(list) return setmetatable(list, json.list) end -- an array, even when empty
local function map() return setmetatable({}, json.map) end

---------------------------------------------------------------- card ids
-- 1.. in sort_id order for everything alive in `before`; later cards get the next number when first seen
local ids, next_id
function M.card_id(c)
  if not ids then return nil end
  if not ids[c.sort_id] then next_id = next_id + 1; ids[c.sort_id] = next_id end
  return ids[c.sort_id]
end

local function front_of(c) local f = M.fronts({c}); return f end

-- "12:S_A+m_glass+foil+Red+debuff": id, front (playing cards) or center key, then what is not default
local function card_str(c, no_id)
  local center = c.config.center.key
  local out = {(no_id and '' or M.card_id(c)..':')..front_of(c)}
  if c.base.suit and center ~= 'c_base' then out[#out+1] = center end
  if c.edition then out[#out+1] = c.edition.type end
  if c.seal then out[#out+1] = c.seal end
  for _, k in ipairs{'eternal', 'perishable', 'rental'} do if c.ability[k] then out[#out+1] = k end end
  if c.debuff then out[#out+1] = 'debuff' end
  if c.facing == 'back' and (c.area == G.hand or c.area == G.jokers) then out[#out+1] = 'flipped' end
  if c.ability.forced_selection then out[#out+1] = 'forced' end
  return table.concat(out, '+')
end

local function area(a)
  local out = set{}
  for i, c in ipairs(a and a.cards or {}) do out[i] = card_str(c) end
  return out
end

local function areas() return {G.deck, G.hand, G.discard, G.play, G.jokers, G.consumeables} end

local function keys_of(t, keep)
  local out = set{}
  for k, v in pairs(t) do if v and (not keep or keep(k)) then out[#out+1] = k end end
  table.sort(out)
  return out
end

---------------------------------------------------------------- state
local function snapshot()
  local all = {}
  for _, a in ipairs(areas()) do for _, c in ipairs(a.cards) do all[#all+1] = c end end
  for _, a in ipairs{G.shop_jokers or false, G.shop_vouchers or false, G.shop_booster or false, G.pack_cards or false} do
    if a and a.cards then for _, c in ipairs(a.cards) do all[#all+1] = c end end
  end
  table.sort(all, function(a, b) return a.sort_id < b.sort_id end)
  for _, c in ipairs(all) do M.card_id(c) end

  local g = G.GAME
  local cr, rr = g.current_round, g.round_resets
  local s = {
    state = M.state_name(), ante = rr.ante, round = g.round, dollars = g.dollars, chips = g.chips,
    blind = g.blind.config.blind.key or 'none', blind_chips = g.blind.chips, blind_disabled = g.blind.disabled or false,
    on_deck = g.blind_on_deck, hands_left = cr.hands_left, discards_left = cr.discards_left,
    hands_played = cr.hands_played, discards_used = cr.discards_used,
    probability = g.probabilities.normal, hand_size = G.hand.config.card_limit,
    joker_slots = G.jokers.config.card_limit, consumable_slots = G.consumeables.config.card_limit,
    hand = area(G.hand), deck = area(G.deck), discard = area(G.discard), play = area(G.play),
    jokers = area(G.jokers), consumables = area(G.consumeables),
    levels = map(), played = map(), joker_state = map(),
    used = keys_of(g.used_jokers, function(k) return k:find('^[jc]_') and k ~= 'c_base' end),
    visible_hands = set{}, vouchers = keys_of(g.used_vouchers), pool_flags = keys_of(g.pool_flags), tags = set{},
    rates = {joker = g.joker_rate, tarot = g.tarot_rate, planet = g.planet_rate, spectral = g.spectral_rate,
      playing_card = g.playing_card_rate, edition = g.edition_rate},
    eternals_in_shop = g.modifiers.enable_eternals_in_shop or false,
    perishables_in_shop = g.modifiers.enable_perishables_in_shop or false, rentals_in_shop = g.modifiers.enable_rentals_in_shop or false,
    flipped_cards = g.modifiers.flipped_cards or 0,
    boss = rr.blind_choices.Boss, voucher = cr.voucher, tag_small = rr.blind_tags.Small, tag_big = rr.blind_tags.Big,
    idol = cr.idol_card.suit..'_'..cr.idol_card.rank, mail = cr.mail_card.rank, ancient = cr.ancient_card.suit,
    castle = cr.castle_card.suit, last_tarot_planet = g.last_tarot_planet or 'none', ecto_minus = g.ecto_minus or 1,
  }
  for k, v in pairs(g.hands) do
    if v.visible then s.visible_hands[#s.visible_hands+1] = k end
    if v.level ~= 1 then s.levels[k] = v.level end
    if v.played ~= 0 then s.played[k] = v.played end
  end
  for i, t in ipairs(g.tags) do s.tags[i] = t.key end
  local orbital = g.orbital_choices and g.orbital_choices[rr.ante]
  if orbital then s.orbital = {Small = orbital.Small, Big = orbital.Big, Boss = orbital.Boss} end
  for _, c in ipairs(G.jokers.cards) do
    local a, t = c.ability, {}
    if a.to_do_poker_hand then t.to_do = a.to_do_poker_hand end
    if a.invis_rounds then t.invis_rounds = a.invis_rounds end
    if a.mult ~= 0 then t.mult = a.mult end
    if a.x_mult ~= 1 then t.x_mult = a.x_mult end
    if a.perishable then t.perish_tally = a.perish_tally end
    if a.yorick_discards then t.yorick_discards = a.yorick_discards end
    if next(t) then s.joker_state[tostring(M.card_id(c))] = t end
  end
  if G.STATE == G.STATES.SHOP then
    s.shop_jokers, s.shop_vouchers, s.shop_boosters = area(G.shop_jokers), area(G.shop_vouchers), area(G.shop_booster)
  end
  if M.in_pack() then s.pack = area(G.pack_cards) end
  return s
end

-- fields of `after` that differ from `before`
local function changes(before, after)
  local out = map()
  for k, v in pairs(after) do if json.encode(v) ~= json.encode(before[k]) then out[k] = v end end
  for k in pairs(before) do if after[k] == nil then out[k] = json.null end end
  return out
end

local function card_diff(before, after)
  local function index(s)
    local t, order = {}, {}
    for _, name in ipairs{'deck', 'hand', 'discard', 'play', 'jokers', 'consumables'} do
      for _, c in ipairs(s[name]) do local id = tonumber(c:match('^%d+')); t[id] = c; order[#order+1] = id end
    end
    table.sort(order)
    return t, order
  end
  local b, bo = index(before)
  local a, ao = index(after)
  local d = {destroyed = set{}, created = set{}, modified = set{}}
  for _, id in ipairs(bo) do
    if not a[id] then d.destroyed[#d.destroyed+1] = b[id]
    elseif a[id] ~= b[id] then d.modified[#d.modified+1] = b[id]..' > '..a[id] end
  end
  for _, id in ipairs(ao) do if not b[id] then d.created[#d.created+1] = a[id] end end
  return d
end

---------------------------------------------------------------- effects: what the real functions returned
local effects, depth = nil, 0
local function effect(t) if effects then effects[#effects+1] = t end end

local calculate_joker = Card.calculate_joker
function Card:calculate_joker(context)
  depth = depth + 1 -- Blueprint/Brainstorm call the copied joker; keep the outer one only
  local r = calculate_joker(self, context)
  depth = depth - 1
  if effects and r and depth == 0 then
    local e = {kind = 'joker', by = M.card_id(self)..':'..self.config.center.key}
    if context.other_card and context.other_card.sort_id then e.card = card_str(context.other_card) end
    if type(r) == 'table' then
      for k, v in pairs(r) do
        if type(v) == 'number' or type(v) == 'boolean' or k == 'message' and type(v) == 'string' then e[k] = v end
      end
    end
    effect(e)
  end
  return r
end
local function observe(class, name, kind, useful)
  local f = class[name]
  class[name] = function(self, ...)
    local r = f(self, ...)
    if effects then
      local card = useful(self, r, ...)
      if card then effect{kind = kind, card = card_str(card), value = r} end
    end
    return r
  end
end
local function lucky(self, r) return self.ability.effect == 'Lucky Card' and r > 0 and self end
observe(Card, 'get_chip_mult', 'lucky_mult', lucky)
observe(Card, 'get_p_dollars', 'p_dollars', function(self, r) return r > 0 and self end)
observe(Blind, 'stay_flipped', 'stay_flipped', function(_, r, _, card) return r and card end)
local create = create_card
function create_card(type_, a, legendary, rarity, skip, soulable, forced, append)
  local c = create(type_, a, legendary, rarity, skip, soulable, forced, append)
  if effects then effect{kind = 'create_card', type = type_, append = append, legendary = legendary or nil, rarity = rarity,
    forced = forced, card = card_str(c)} end
  return c
end

---------------------------------------------------------------- setup and actions
local function modify(card, spec) -- "S_A+m_glass+foil+Red"; an empty front keeps the card's own
  local front, rest = spec:match('^([^+]*)(.*)$')
  if front ~= '' then card:set_base((assert(G.P_CARDS[front], spec))) end
  for word in rest:gmatch('[^+]+') do
    if word:find('^m_') then card:set_ability((assert(G.P_CENTERS[word], spec)))
    elseif word:find('^%u') then card:set_seal(word, true)
    elseif word == 'eternal' then card:set_eternal(true)
    elseif word == 'perishable' then card:set_perishable(true)
    elseif word == 'rental' then card:set_rental(true)
    else card:set_edition({[word] = true}, true, true) end
  end
end

local function own(spec)
  local key, rest = spec:match('^([^+]+)(.*)$')
  local card = add_joker(key)
  modify(card, rest)
  return card
end

local function slot_of(blind) return blind == 'bl_small' and 'Small' or blind == 'bl_big' and 'Big' or 'Boss' end
local function select_blind(blind)
  G.GAME.blind_on_deck = slot_of(blind)
  G.FUNCS.select_blind({config = {ref_table = assert(G.P_BLINDS[blind])}})
  M.settle()
end
local function use(card)
  assert(card:can_use_consumeable(), 'cannot use '..card.config.center.key)
  G.FUNCS.use_card({config = {ref_table = card}})
  M.settle()
end

local do_ = {}
local function highlight(c, list)
  local out = set{}
  for i, n in ipairs(list or {}) do
    local card = assert(c.hand[n] or G.hand.cards[n])
    if not card.highlighted then G.hand:add_to_highlighted(card, true) end
    out[i] = M.card_id(card)
  end
  return out
end
function do_.play(c, a) a.cards = highlight(c, a[2]); return function() G.FUNCS.play_cards_from_highlighted(); M.settle() end end
function do_.discard(c, a) a.cards = highlight(c, a[2]); return function() G.FUNCS.discard_cards_from_highlighted(); M.settle() end end
function do_.use(c, a)
  a.cards = highlight(c, a[2])
  local card = G.consumeables.cards[a.slot or 1]
  a.consumable = card_str(card)
  return function() use(card) end
end
function do_.sell(_, a)
  local card = G.jokers.cards[a[2]]
  a.joker = card_str(card)
  assert(card:can_sell_card())
  return function() card:sell_card(); M.settle() end
end
function do_.select_blind(_, a) a.blind = a[2]; return function() select_blind(a.blind) end end
function do_.win(_, a) return function() a.played = act.win_blind().played end end
function do_.cash_out() return act.cash_out end
function do_.reroll() return act.reroll end
function do_.leave_shop() return act.leave_shop end
function do_.skip_blind() return act.skip_blind end
function do_.open_pack(_, a) a.slot = a[2]; return function() act.open_pack(a.slot) end end
function do_.reroll_boss() return function() G.FUNCS.reroll_boss(); M.settle() end end
function do_.buy_voucher(_, a)
  a.voucher = G.shop_vouchers.cards[1].config.center.key
  return function() G.FUNCS.use_card({config = {ref_table = G.shop_vouchers.cards[1]}}); M.settle() end
end
function do_.view_collection_page(_, a) -- Options > Collection > Jokers, then flip to the page showing `joker`
  a.joker = a[2]
  local index
  for i, c in ipairs(G.P_CENTER_POOLS.Joker) do if c.key == a.joker then index = i end end
  a.page = math.ceil(index/15)
  return function()
    G.FUNCS.your_collection_jokers()
    G.FUNCS.your_collection_joker_page({cycle_config = {current_option = a.page}})
    G.FUNCS.exit_overlay_menu()
    M.settle()
  end
end
function do_.add_joker(_, a) a.joker = a[2]; return function() own(a.joker); M.settle() end end

-- Setup fields: deck stake challenge tag ante dollars vouchers cards jokers consumables hand blind level
-- phase: select (blind select screen) | hand (default) | eval (round won, before cash out) | shop
-- voucher: the voucher the next shop sells
-- skip: skip the Small Blind first, to earn `tag`
local function prepare(seed, o)
  local boss = o.boss or (o.blind and slot_of(o.blind) == 'Boss' and o.blind)
  local challenge
  for _, ch in ipairs(G.CHALLENGES) do if ch.id == o.challenge then challenge = ch end end
  assert(challenge or not o.challenge)
  G.FORCE_BOSS, G.FORCE_TAG = boss, o.tag -- the game's own debug switches
  M.start_run(seed, o.deck or 'b_red', o.stake or 1, nil, challenge)
  G.FORCE_BOSS, G.FORCE_TAG = nil, nil
  local g, c = G.GAME, {hand = {}}
  g.dollars = o.dollars or 4
  if o.ante then g.round_resets.ante, g.round_resets.blind_ante = o.ante, o.ante end
  for _, v in ipairs(o.vouchers or {}) do g.used_vouchers[v] = true; Card.apply_to_run(nil, G.P_CENTERS[v]) end
  for i, spec in pairs(o.cards or {}) do modify(G.playing_cards[i], spec) end
  local function belongings()
    for _, j in ipairs(o.jokers or {}) do own(j) end
    for _, j in ipairs(o.consumables or {}) do own(j) end
    M.settle()
  end
  if o.phase == 'select' or o.jokers_first then belongings() end
  if o.skip then act.skip_blind() end
  if o.phase ~= 'select' then
    select_blind(o.blind or o.skip and 'bl_big' or 'bl_small')
    if o.phase == 'shop' or o.phase == 'eval' then
      act.win_blind()
      if o.voucher then g.current_round.voucher = o.voucher end
      if o.phase == 'shop' then act.cash_out() end
      g.dollars = o.dollars or 4
    else g.blind.chips = o.blind_chips or 1e9 end -- the played hand must not end the round
    if not o.jokers_first then belongings() end
    for i, spec in ipairs(o.hand or {}) do c.hand[i] = G.hand.cards[i]; modify(c.hand[i], spec) end
    if o.hand then G.hand:sort() end
    M.settle()
  end
  if o.tweak then o.tweak(); M.settle() end
  return c
end

---------------------------------------------------------------- seeds
local ALPHABET = '123456789ABCDEFGHIJKLMNPQRSTUVWXYZ' -- what the game's own seed box accepts
local function seed_stream(name)
  local x = 7
  for i = 1, #name do x = (x*31 + name:byte(i)) % 2147483647 end
  return function()
    local s = ''
    for _ = 1, 8 do x = x*16807 % 2147483647; local i = x % #ALPHABET + 1; s = s..ALPHABET:sub(i, i) end
    return s
  end
end
local hash = M.real.pseudohash
-- the n-th math.random() the game will get from a fresh key; only used to pick seeds worth running
local function predict(seed, key, n)
  local st = hash(key..seed)
  for _ = 1, n or 1 do st = math.abs(tonumber(string.format('%.13f', (2.134453429141 + st*1.72431234) % 1))) end
  M.real.randomseed((st + hash(seed))/2)
  return M.real.random()
end

---------------------------------------------------------------- run
local out_dir, only = assert(arg[1], 'usage: rolls.lua OUT_DIR [SITE_ID ...]'), {}
for i = 2, #arg do only[arg[i]] = true end
local sites = assert(loadfile(dir..'roll_cases.lua'))()

local function run_case(site, case, seed, branch)
  local o = case.setup or {}
  local action = {type = case.act[1], slot = case.act.slot}
  local rec = {site = site.id, case = case.name, seed = seed, deck = o.deck or 'b_red', stake = o.stake or 1,
    challenge = o.challenge, branch = branch, action = action}
  ids, next_id = {}, 0
  if action.type == 'start_run' then
    effects = set{}
    M.start_run(seed, rec.deck, rec.stake)
    rec.key_state = map()
    rec.rng, rec.after = set(M.take_log()), snapshot()
  else
    ids = nil
    local c = prepare(seed, o)
    ids = {}
    rec.before = snapshot()
    for k, v in pairs(case.act) do if type(k) == 'number' then action[k] = v end end
    local go = assert(do_[action.type], action.type)(c, action)
    M.settle()
    M.take_log()
    local keys = {}
    for k, v in pairs(G.GAME.pseudorandom) do keys[k] = v end
    effects = set{}
    go()
    action[1], action[2] = nil, nil
    rec.rng = set(M.take_log())
    local after = snapshot()
    rec.diff, rec.after = card_diff(rec.before, after), changes(rec.before, after)
    rec.key_state = map()
    for _, r in ipairs(rec.rng) do rec.key_state[r.k] = keys[r.k] end -- absent = the key is still fresh
  end
  rec.effects, effects = effects, nil
  if site.chance then
    local ch = site.chance
    rec.chance = {key = ch.key, odds = ch.odds, first = ch.first, fixed = ch.fixed, hits = ch.hits(rec)}
  end
  local got = case.branch and case.branch(rec) or site.branch and site.branch(rec)
  if branch and got then assert(got == branch, ('%s/%s %s: wanted %s, got %s'):format(site.id, case.name, seed, branch, got)) end
  rec.branch = branch or got
  return rec
end

if arg[1] == '--list' then for _, s in ipairs(sites) do io.write(s.id, '\n') end; os.exit(0) end
local total = 0
for _, site in ipairs(sites) do
  if not next(only) or only[site.id] then
    local file = assert(io.open(out_dir..'/'..site.id..'.jsonl', 'wb'))
    for _, case in ipairs(site.cases) do
      local next_seed = seed_stream(site.id..'/'..case.name)
      for _, find in ipairs(case.find or {{}}) do
        for _ = 1, find.count or case.count or (case.find and 3 or 5) do
          local seed, tries = nil, 0
          repeat
            seed, tries = next_seed(), tries + 1
            assert(tries < 2e6, 'no seed for '..site.id..'/'..case.name)
            local good = true
            for _, w in ipairs(find) do -- {key, lo, hi, n}: draw n of a fresh key is in [lo, hi)
              if good then local r = predict(seed, w[1], w[4]); good = r >= w[2] and r < w[3] end
            end
          until good
          local ok, rec = xpcall(function() return run_case(site, case, seed, find.branch) end, debug.traceback)
          if not ok then io.stderr:write(site.id, '/', case.name, ' ', seed, ': ', rec, '\n'); os.exit(1) end
          file:write(json.encode(rec), '\n')
          total = total + 1
        end
      end
    end
    file:close()
  end
end
io.stderr:write(total, ' cases\n')
