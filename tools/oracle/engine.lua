-- Boots the unmodified game headless, records RNG calls, and drives the real run flow.
-- Every value comes from the game's Lua in $BALATRO_SRC; this file only presses the buttons and reads the result.
local dir = ...
local json = dofile(dir..'json.lua')
-- the default trace cache overflows on the UI code and recompiles forever (3x slower, same results)
jit.opt.start('maxtrace=8000', 'maxmcode=16384')

-- no default folder: an old extraction next to the repo must not be picked up by accident
local src = assert(os.getenv('BALATRO_SRC'), 'set BALATRO_SRC to the folder holding the 1.0.1o game.lua'):gsub('\\', '/'):gsub('/+$', '')
package.path = src..'/?.lua'
assert(loadfile(dir..'love_stub.lua'))(src)
print = function() end -- the game logs to stdout, which carries our JSON

dofile(src..'/conf.lua')
dofile(src..'/main.lua')
assert(VERSION == '1.0.1o-FULL', 'golden files are for 1.0.1o-FULL, '..src..' is '..tostring(VERSION))
nuGC = function() end -- spends a time budget on garbage collection; with the stub's fixed clock that is 1000 steps a frame
math.randomseed(1) -- main.lua seeds from os.time(); only cosmetic unseeded rolls read it
G:start_up()
G.F_NO_SAVING = true -- the game's own flag: no run snapshots
G.SETTINGS.tutorial_complete = true
G.SETTINGS.GAMESPEED = tonumber(os.getenv('ORACLE_GAMESPEED') or 4) -- 4 is the in-game maximum

local M = {json = json, src = src}

---------------------------------------------------------------- RNG recorder
-- Wrappers call the originals and only observe. `log` holds one entry per pseudoseed();
-- the consumer of that seed (random / element / shuffle) is attached to it.
local log, raw, last, depth, drawn = {}, nil, nil, 0, nil
local front_key -- P_CARDS table -> 'S_A'

local function fronts(cards)
  local out = {}
  for i, c in ipairs(cards) do out[i] = front_key[c.config.card] or c.config.center.key end
  return table.concat(out, ' ')
end

-- Off by default (the files in golden/ do not have it): adds `at` = "outer.lua:N>inner.lua:N" to each log
-- entry. The inner site made the roll; the outer one called the shared helper it sits in.
local HELPER = {create_card = 1, create = 1, f = 1, copy_card = 1, set_ability = 1, -- create, f: wrappers in rolls.lua
   poll_edition = 1, get_current_pool = 1, get_next_voucher_key = 1,
  get_next_tag_key = 1, get_new_boss = 1, get_pack = 1, shuffle = 1, stay_flipped = 1, draw_card_from = 1,
  create_card_for_shop = 1, reset_idol_card = 1, reset_mail_rank = 1, reset_ancient_card = 1, reset_castle_card = 1}
local function call_site()
  local at
  for level = 3, 12 do
    local d = debug.getinfo(level, 'Sln')
    if not d then break end
    local file = d.source:match('([%w_]+%.lua)$')
    if file ~= 'misc_functions.lua' and file ~= 'engine.lua' and file ~= 'rolls.lua' and d.what ~= 'C' then
      at = file..':'..d.currentline..(at and '>'..at or '')
      if not HELPER[d.name or ''] then break end
    end
  end
  return at
end

-- pairs(G.GAME.hands) in the order of the shipped lua51.dll (hand_order.ps1); this LuaJIT randomises it.
local HAND_ORDER = {'Flush House', 'Full House', 'Flush', 'Pair', 'High Card', 'Straight Flush', 'Straight',
  'Two Pair', 'Flush Five', 'Five of a Kind', 'Three of a Kind', 'Four of a Kind'}
local function next_hand(t, k)
  local i = 1
  if k then while HAND_ORDER[i] ~= k do i = i + 1 end; i = i + 1 end
  if HAND_ORDER[i] then return HAND_ORDER[i], t[HAND_ORDER[i]] end
end

function M.roll_mode()
  M.sites = true
  local real_pairs = pairs
  function pairs(t)
    if t == G.GAME.hands then return next_hand, t, nil end
    return real_pairs(t)
  end
end

-- the originals from misc_functions.lua (check_ref.lua asserts their origin)
local real = {
  seed = pseudoseed, random = pseudorandom, element = pseudorandom_element, shuffle = pseudoshuffle,
  mseed = math.randomseed, mrandom = math.random,
}

M.real = {pseudoseed = real.seed, pseudorandom = real.random, pseudorandom_element = real.element,
  pseudoshuffle = real.shuffle, pseudohash = pseudohash, randomseed = real.mseed, random = real.mrandom}

local function trace(op, t) if raw then t.op = op; raw[#raw+1] = t end end

function pseudoseed(key, predict_seed)
  if predict_seed then last = nil; return real.seed(key, predict_seed) end -- looks into another seed, moves no key
  local s = real.seed(key)
  last = {k = key, s = s, at = M.sites and call_site() or nil}
  log[#log+1] = last
  trace('pseudoseed', {key = key, ret = s})
  return s
end

function math.randomseed(x)
  if depth > 0 then trace('randomseed', {arg = x}) end
  return real.mseed(x)
end

function math.random(...)
  local r = real.mrandom(...)
  if depth > 0 then drawn = r; trace('random', {args = {...}, ret = r}) end
  return r
end

function pseudorandom(seed, min, max)
  depth = depth + 1
  local r = real.random(seed, min, max)
  depth = depth - 1
  if last then last.op, last.r, last.min, last.max = 'random', r, min, max end
  return r
end

function pseudorandom_element(t, seed)
  if not seed then return real.element(t) end -- cosmetic, unseeded
  depth = depth + 1
  local v, k = real.element(t, seed)
  depth = depth - 1
  local n = 0
  for _ in pairs(t) do n = n + 1 end
  if last then last.op, last.n, last.i, last.p = 'element', n, k, drawn end
  if type(v) == 'string' and last then
    -- hand lists are built with pairs(), whose order LuaJIT randomises per process: without
    -- roll_mode() only the index is real data
    if G.GAME.hands[v] and not M.sites then last.hand_list = true else last.v = v end
  elseif type(v) == 'table' and v.base and last then last.v = front_key[v.config.card] or v.config.center.key
  elseif type(v) == 'table' and v.set and v.key and last then last.v = v.key end
  if M.sites and last and type(v) == 'table' and v.sort_id then last.id = M.card_id(v) end
  trace('pseudorandom_element', {n = n, index = k, value = last and last.v})
  return v, k
end

function pseudoshuffle(list, seed)
  depth = depth + 1
  real.shuffle(list, seed)
  depth = depth - 1
  if last then
    last.op, last.n = 'shuffle', #list
    if list[1] and list[1].base then last.order = fronts(list) end
    if M.sites and list[1] and list[1].sort_id then
      -- pos[i] = rank by sort_id (the order the game sorts into before shuffling) of the card now at i
      local sorted, rank = {}, {}
      for i, c in ipairs(list) do sorted[i] = c end
      table.sort(sorted, function(a, b) return a.sort_id < b.sort_id end)
      for i, c in ipairs(sorted) do rank[c] = i end
      last.pos = {}
      for i, c in ipairs(list) do last.pos[i] = rank[c] end
    end
  end
  trace('pseudoshuffle', {n = #list})
end

function M.take_log() local l = log; log, last = {}, nil; return l end
function M.set_trace(on) raw = on and {} or nil end
function M.take_trace() local r = raw; if raw then raw = {} end; return r end

---------------------------------------------------------------- views
function M.card(c)
  local r = {key = c.config.center.key, set = c.ability.set, cost = c.cost}
  if front_key[c.config.card] then r.front = front_key[c.config.card] end
  if c.edition then r.edition = c.edition.type end
  if c.seal then r.seal = c.seal end
  for _, k in ipairs{'eternal', 'perishable', 'rental'} do if c.ability[k] then r[k] = true end end
  return r
end

function M.cards(area)
  local out = {}
  for i, c in ipairs(area and area.cards or {}) do out[i] = M.card(c) end
  return out
end

-- for json.encode: engine objects never leave as raw tables
function M.describe(t)
  if type(t.is) ~= 'function' then return nil end
  if t:is(Card) then return M.card(t) end
  if t:is(CardArea) then return {cards = M.cards(t)} end
  if t:is(Tag) then return {tag = t.key} end
  return '$object'
end

function M.info()
  local g = G.GAME
  local cr, rr = g.current_round, g.round_resets
  local tags, vouchers = {}, {}
  for i, t in ipairs(g.tags) do tags[i] = t.key end
  for k in pairs(g.used_vouchers) do vouchers[#vouchers+1] = k end
  table.sort(vouchers)
  return {
    ante = rr.ante, round = g.round, on_deck = g.blind_on_deck, dollars = g.dollars,
    boss = rr.blind_choices.Boss, voucher = cr.voucher,
    tag_small = rr.blind_tags.Small, tag_big = rr.blind_tags.Big,
    blind_states = {Small = rr.blind_states.Small, Big = rr.blind_states.Big, Boss = rr.blind_states.Boss},
    idol = cr.idol_card.suit..'_'..cr.idol_card.rank, mail = cr.mail_card.rank,
    ancient = cr.ancient_card.suit, castle = cr.castle_card.suit,
    tags = tags, used_vouchers = vouchers,
  }
end

function M.state_name()
  for k, v in pairs(G.STATES) do if v == G.STATE then return k end end
  return tostring(G.STATE)
end

---------------------------------------------------------------- event loop
local DT = tonumber(os.getenv('ORACLE_DT') or 0.05)
local function idle()
  if not G.STATE_COMPLETE and G.STATE ~= G.STATES.SELECTING_HAND then return false end
  for k, v in pairs(G.CONTROLLER.locks) do if v then return false end end
  for _, q in pairs(G.E_MANAGER.queues) do
    for _, e in ipairs(q) do
      -- start_run's background-spin event never completes; everything else must
      if e ~= M.spin then return false end
    end
  end
  return true
end

-- Run real frames until nothing is pending (what a player who waits for animations sees).
function M.settle(stop)
  local calm = 0
  for _ = 1, 20000 do
    if stop and stop() then return end
    calm = idle() and calm + 1 or 0
    if calm >= 3 then return end
    G:update(DT)
  end
  local pending = {}
  for name, q in pairs(G.E_MANAGER.queues) do
    for _, e in ipairs(q) do
      local d = debug.getinfo(e.func, 'S')
      if e ~= M.spin then pending[#pending+1] = name..':'..d.short_src:match('[^/]*$')..':'..d.linedefined end
    end
  end
  for k, v in pairs(G.CONTROLLER.locks) do if v then pending[#pending+1] = 'lock:'..tostring(k) end end
  error('game did not settle in '..M.state_name()..': '..table.concat(pending, ' '))
end

---------------------------------------------------------------- actions
local profile = 'fresh'
local function set_profile(want)
  if want == profile then return end
  if want == 'fresh' then G:init_item_prototypes()
  elseif want == 'unlocked' then
    -- the real "Unlock All" button; it only needs its menu to exist
    local menu, tab = G.OVERLAY_MENU, G.FUNCS.change_tab
    G.OVERLAY_MENU = {get_UIE_by_ID = function() return {config = {set = true}} end}
    G.FUNCS.change_tab = function() end
    G.focused_profile = G.SETTINGS.profile -- set by the profile tab
    G.FUNCS.unlock_all()
    G.OVERLAY_MENU, G.FUNCS.change_tab = menu, tab
  else error('profile must be "unlocked" or "fresh"', 0) end
  profile = want
end

function M.start_run(seed, deck, stake, want_profile, challenge)
  local center = G.P_CENTERS[deck]
  if type(seed) ~= 'string' or seed == '' then error('seed must be a non-empty string', 0) end
  if not center or center.set ~= 'Back' then error('unknown deck '..tostring(deck), 0) end
  if type(stake) ~= 'number' or stake % 1 ~= 0 or stake < 1 or stake > 8 then error('stake must be 1-8', 0) end
  set_profile(want_profile or 'unlocked')
  center = G.P_CENTERS[deck]
  front_key = {}
  for k, v in pairs(G.P_CARDS) do front_key[v] = k end

  G.SETTINGS.paused = false
  G:delete_run()
  -- drop no_delete leftovers of the previous run/splash so runs are independent
  for _, q in pairs(G.E_MANAGER.queues) do for i = #q, 1, -1 do q[i] = nil end end
  M.take_log()
  G.GAME.viewed_back = Back(center) -- what the deck-select screen sets
  G:start_run{seed = seed, stake = stake, challenge = challenge}
  for _, e in ipairs(G.E_MANAGER.queues.base) do
    if not e.blocking and not e.blockable and e.trigger == 'immediate' then M.spin = e; break end
  end
  M.settle()
end

local function opt() return G.blind_select_opts[string.lower(G.GAME.blind_on_deck)] end
local function expect(state)
  if G.STATE ~= G.STATES[state] then error('needs state '..state..', game is in '..M.state_name(), 0) end
end
local function in_pack() return G.STATE ~= G.STATES.SHOP and M.state_name():find('_PACK$') end

local act = {}
M.act = act

function act.select_blind()
  expect('BLIND_SELECT')
  G.FUNCS.select_blind(opt():get_UIE_by_ID('select_blind_button'))
  M.settle()
end

function act.skip_blind()
  expect('BLIND_SELECT')
  if G.GAME.blind_on_deck == 'Boss' then error('the boss cannot be skipped', 0) end
  G.FUNCS.skip_blind({UIBox = opt()})
  M.settle()
end

-- Play the five leftmost cards (plus any boss-forced card) with the score requirement already met.
function act.win_blind()
  expect('SELECTING_HAND')
  for _, c in ipairs(G.hand.cards) do
    if #G.hand.highlighted >= 5 then break end
    if not c.highlighted then G.hand:add_to_highlighted(c, true) end
  end
  local played = fronts(G.hand.highlighted)
  G.GAME.chips = G.GAME.blind.chips
  G.FUNCS.play_cards_from_highlighted()
  -- beating the ante-8 boss opens the win screen; stop as soon as the round is resolved
  local final = G.GAME.round_resets.ante >= G.GAME.win_ante and G.GAME.blind_on_deck == 'Boss'
  M.settle(final and function() return G.STATE == G.STATES.ROUND_EVAL end)
  expect('ROUND_EVAL')
  return {played = played, hand = G.GAME.last_hand_played}
end

function act.cash_out()
  expect('ROUND_EVAL')
  G.FUNCS.cash_out({config = {}})
  M.settle()
end

function act.reroll()
  expect('SHOP')
  G.FUNCS.reroll_shop()
  M.settle()
end

function act.open_pack(slot)
  expect('SHOP')
  for _, c in ipairs(G.shop_booster.cards) do
    if c.ability.booster_pos == slot then
      G.FUNCS.use_card({config = {ref_table = c}})
      M.settle()
      return
    end
  end
  error('no pack in slot '..tostring(slot), 0)
end

function act.skip_pack()
  if not in_pack() then error('no pack is open', 0) end
  G.FUNCS.skip_booster()
  M.settle()
end

function act.leave_shop()
  expect('SHOP')
  G.FUNCS.toggle_shop()
  M.settle()
end

function M.shop()
  return {
    jokers = M.cards(G.shop_jokers), vouchers = M.cards(G.shop_vouchers), boosters = M.cards(G.shop_booster),
    reroll_cost = G.GAME.current_round.reroll_cost,
  }
end

M.in_pack, M.fronts = in_pack, fronts
return M
