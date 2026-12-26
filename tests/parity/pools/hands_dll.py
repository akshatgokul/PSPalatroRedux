"""Write hands.tsv: the hand of every Orbital Tag and To Do List roll in the golden files.

    python tests/parity/pools/hands_dll.py

Those lists are built with pairs(G.GAME.hands), whose order only the game's own lua51.dll has. This runs
the real init_game_object and pseudorandom_element there, on the seeds in the golden files.
Rerun it after adding a golden file (64-bit python, like tools/gen_pool_data.py).
"""
import glob
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "../../..")).replace("\\", "/")
sys.path.insert(0, ROOT + "/tools")
from gen_pool_data import DLL, run_lua

SRC = os.environ["BALATRO_SRC"]  # the 1.0.1o Lua, as for tools/oracle

LUA = r"""
local function read(p) local f = assert(io.open(p, 'rb')); local t = f:read('*a'):gsub('\r\n', '\n'); f:close(); return t end
local function cut(text, head)
    local s = assert(text:find('\n'..head, 1, true), head)
    return text:sub(s, select(2, assert(text:find('\nend\n', s, true))))
end
Game = {}
G = {GAME = {}, SETTINGS = {profile = 1}, PROFILES = {{}}, P_BLINDS = {}, P_CARDS = {}}
function get_starting_params() return {} end
assert(loadstring(cut(read(SRC..'/game.lua'), 'function Game:init_game_object(')))()
assert(loadstring(cut(read(SRC..'/functions/misc_functions.lua'), 'function pseudorandom_element(')))()
local json = dofile(ROOT..'/tools/oracle/json.lua')
local out = {}
for path in FILES:gmatch('[^\n]+') do
    local hands, names = Game:init_game_object().hands, {}
    for line in io.lines(path) do
        local ev = json.decode(line)
        for _, r in ipairs(ev.rng) do
            if r.hand_list then
                local list = {}
                for k, v in pairs(hands) do if v.visible then list[#list + 1] = k end end
                local hand, i = pseudorandom_element(list, r.s)
                assert(#list == r.n and i == r.i, path..': the DLL and the golden file disagree on the draw')
                names[#names + 1] = hand
            end
        end
        local played = ev.ev == 'round_end' and ev.hand or ev.op == 'play' and ev.arg
        if played then hands[played].visible = true end
    end
    out[#out + 1] = path:match('[^/]+$')..'\t'..table.concat(names, ',')
end
return table.concat(out, '\n')
"""

files = sorted(glob.glob(ROOT + "/tests/parity/golden/*_b_*.jsonl")) + sorted(glob.glob(ROOT + "/tests/parity/pools/golden/*.jsonl"))
files = "\n".join(f.replace("\\", "/") for f in files)
text = run_lua(DLL, "local SRC, ROOT, FILES = [[%s]], [[%s]], [[\n%s]]\n" % (SRC.replace("\\", "/"), ROOT, files) + LUA)
with open(ROOT + "/tests/parity/pools/hands.tsv", "w", newline="\n") as f:
    f.write(text + "\n")
print("%d files, %d hands" % (text.count("\n") + 1, text.count(",") + text.count("\n") + 1))
