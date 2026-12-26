-- Balatro oracle: one JSON command per stdin line, one JSON reply per stdout line.
-- Protocol and examples: tests/parity/golden/README.md
local dir = arg[0]:match('^(.*[/\\])') or ''
local M = assert(loadfile(dir..'engine.lua'))(dir)
local json = M.json

local function resolve(path, root)
  local parent, key, v = nil, nil, root or _G
  for seg in path:gmatch('[^.]+') do
    if type(v) ~= 'table' then error('no such path: '..path, 0) end
    parent, key = v, seg
    if rawget(v, seg) == nil and tonumber(seg) then key = tonumber(seg) end
    v = v[key]
  end
  if not parent then error('empty path', 0) end
  return v, parent, key
end

-- JSON value -> Lua value: null is nil, {"$ref":"G.shop_jokers"} is the live object
local function arg_value(v)
  if v == json.null then return nil end
  if type(v) == 'table' then
    if v['$ref'] then
      local r = resolve(v['$ref'])
      if r == nil then error('$ref is nil: '..v['$ref'], 0) end
      return r
    end
    local r = {}
    for k, x in pairs(v) do
      if not (k == 'n' and getmetatable(v) == json.list) then r[k] = arg_value(x) end
    end
    return r
  end
  return v
end

local cmds = {}

function cmds.start_run(c)
  M.start_run(c.seed, c.deck or 'b_red', c.stake or 1, c.profile)
  return {
    state = M.state_name(), info = M.info(), deck = M.fronts(G.playing_cards),
    draw_pile = M.fronts(G.deck.cards), jokers = M.cards(G.jokers), consumables = M.cards(G.consumeables),
  }
end

function cmds.call(c)
  local fn = resolve(c.fn)
  if type(fn) ~= 'function' then error('not a function: '..c.fn, 0) end
  local a, n = {}, c.args and c.args.n or 0
  for i = 1, n do a[i] = arg_value(c.args[i]) end
  local ret = json.pack(fn(unpack(a, 1, n)))
  -- encode before settling: the game reuses tables such as G.ARGS.TEMP_POOL
  local body = json.encode(ret, M.describe)
  if c.settle then M.settle() end
  return {ret = json.decode(body)}
end

function cmds.set(c)
  local _, parent, key = resolve(c.path, G)
  parent[key] = arg_value(c.value)
  return {}
end

function cmds.act(c)
  local fn = M.act[c.action] or error('unknown action '..tostring(c.action), 0)
  local r = fn(c.slot) or {}
  r.state, r.info = M.state_name(), M.info()
  if G.shop then r.shop = M.shop() end
  if M.in_pack() then r.pack = M.cards(G.pack_cards) end
  if G.hand.cards[1] then r.hand = M.cards(G.hand) end
  return r
end

function cmds.state() return {state = M.state_name(), info = M.info(), pseudorandom = G.GAME.pseudorandom} end
function cmds.trace(c) M.set_trace(c.on); return {} end

for line in io.lines() do
  if line:find('%S') then
    local before = {}
    for k, v in pairs(G.GAME.pseudorandom) do before[k] = v end
    local game = G.GAME
    local ok, out = pcall(function()
      local c = json.decode(line)
      local fn = type(c) == 'table' and cmds[c.cmd] or error('unknown cmd', 0)
      return fn(c)
    end)
    if not ok then out = {error = tostring(out):gsub('^.*[/\\]balatro_src', 'balatro_src')} end
    out.ok = ok
    out.rng = M.take_log()
    out.keys = {}
    if G.GAME ~= game then before = {} end
    for k, v in pairs(G.GAME.pseudorandom) do if before[k] ~= v then out.keys[k] = v end end
    if next(out.keys) == nil then out.keys = nil end
    local t = M.take_trace()
    if t then out.rng_trace = t end
    io.write(json.encode(out, M.describe), '\n')
    io.flush()
  end
end
