-- Golden files for the state the base scenarios never reach: vouchers, ownership, Showman, bans,
-- pool flags, locks, softlocks, enhancement gates, shop tags, bought and picked cards.
-- Same engine and event schema as the oracle's scenario.lua, plus {"ev":"op","op":"verb","arg":...}.
--   luajit tests/parity/pools/states.lua tools/oracle/ tests/parity/pools/golden SEED:DECK:STAKE[:PLAN]
-- PLAN is states (default), double, vouchers or endless.
-- One run per process: the locks it sets stay in the prototypes.
local M = assert(loadfile(arg[1]..'engine.lua'))(arg[1])
local act = M.act
local REROLLS, LAST_ANTE = 4, 8
local ENDLESS_ANTE = 42     -- 10 antes past the first failure of the old 1024-key table

-- Applied on the blind select screen of the given ante.
local PLANS = {states = {
  [1] = {{'ban', 'j_joker'}, {'ban', 'p_arcana_normal_1'}, {'joker', 'j_stencil'}, {'tag', 'tag_foil'},
         {'tag', 'tag_uncommon'}, {'tag', 'tag_voucher'}, {'enhance', 'm_steel'}, {'enhance', 'm_lucky'}, {'lock', 'j_misprint'}},
  [2] = {{'voucher', 'v_magic_trick'}, {'voucher', 'v_illusion'}, {'joker', 'j_ring_master'}, {'play', 'Flush Five'},
         {'undiscover', 'e_foil'}, {'extinct', ''}},
  [3] = {{'release', 'j_ring_master'}, {'tag', 'tag_rare'}, {'tag', 'tag_negative'}, {'voucher', 'v_telescope'},
         {'voucher', 'v_crystal_ball'}, {'voucher', 'v_omen_globe'}, {'enhance', 'm_stone'}, {'reroll_boss', ''}},
  [4] = {{'voucher', 'v_hone'}, {'voucher', 'v_glow_up'}, {'joker', 'c_soul'}, {'joker', 'c_pluto'}, {'play', 'Flush House'}},
  [5] = {{'voucher', 'v_tarot_merchant'}, {'voucher', 'v_planet_merchant'}, {'release', 'c_soul'}, {'ban', 'c_black_hole'}},
  [6] = {{'voucher', 'v_planet_tycoon'}, {'ban', 'c_soul'}, {'joker', 'j_ring_master'}, {'tag', 'tag_polychrome'}},
  [7] = {{'voucher', 'v_tarot_tycoon'}, {'rate', 'spectral_rate'}, {'release', 'c_pluto'}},
}, double = {
  [1] = {{'tag', 'tag_double'}, {'tag', 'tag_rare'}},
  [2] = {{'tag', 'tag_double'}, {'tag', 'tag_double'}, {'tag', 'tag_voucher'}, {'tag', 'tag_uncommon'}},
  [3] = {{'tag', 'tag_double'}, {'tag', 'tag_negative'}, {'tag', 'tag_double'}, {'tag', 'tag_uncommon'}},
}, vouchers = {[1] = {}}, endless = {}}
for i = 1, 10 do PLANS.vouchers[1][i] = {'tag', 'tag_voucher'} end

local do_op = {}
function do_op.ban(k) G.GAME.banned_keys[k] = true end
function do_op.lock(k) G.P_CENTERS[k].unlocked = false end
function do_op.undiscover(k) G.P_CENTERS[k].discovered = false end
function do_op.extinct() G.GAME.pool_flags.gros_michel_extinct = true end
function do_op.rate(k) G.GAME[k] = 4 end
function do_op.play(hand) G.GAME.hands[hand].played = G.GAME.hands[hand].played + 1; G.GAME.hands[hand].visible = true end
function do_op.joker(k) add_joker(k) end
function do_op.release(k)
  for _, area in ipairs{G.jokers, G.consumeables} do
    for _, c in ipairs(area.cards) do if c.config.center.key == k then c:start_dissolve(); return end end
  end
  error('not owned: '..k)
end
function do_op.voucher(k) G.GAME.used_vouchers[k] = true; Card.apply_to_run(nil, G.P_CENTERS[k]) end
function do_op.tag(k) add_tag(Tag(k)) end
function do_op.enhance(k) for i = 1, 5 do G.playing_cards[i * 7 % #G.playing_cards + 1]:set_ability(G.P_CENTERS[k]) end end
function do_op.reroll_boss() G.FUNCS.reroll_boss() end
function do_op.redeem(k)
  for _, c in ipairs(G.shop_vouchers.cards) do
    if c.config.center.key == k then G.FUNCS.use_card({config = {ref_table = c}}); return end
  end
end
function do_op.buy(slot) G.FUNCS.buy_from_shop({config = {ref_table = G.shop_jokers.cards[slot]}}) end
function do_op.pick(slot) G.FUNCS.use_card({config = {ref_table = G.pack_cards.cards[slot]}}) end

-- Playing cards that change the deck or create cards while a hand is played stay out.
local function safe(c)
  return c.base.id and c.config.center.key ~= 'm_glass' and c.seal ~= 'Blue' and c.seal ~= 'Purple'
end

local function run(out, seed, deck, stake, plan)
  local PLAN, last_ante = assert(PLANS[plan], plan), plan == 'endless' and ENDLESS_ANTE or LAST_ANTE
  local file = assert(io.open(out, 'wb'))
  local function emit(ev, t)
    t = t or {}
    t.ev, t.ante, t.rng = ev, G.GAME.round_resets.ante, M.take_log()
    file:write(M.json.encode(t, M.describe), '\n')
  end
  local function op(verb, a)
    do_op[verb](a)
    M.settle()
    emit('op', {op = verb, arg = a, jokers = G.shop and M.shop().jokers})
  end

  M.start_run(seed, deck, stake)
  emit('run_start', {
    seed = seed, deck = deck, stake = stake, variant = plan, last_ante = last_ante, hashed_seed = G.GAME.pseudorandom.hashed_seed,
    cards = M.fronts(G.playing_cards), jokers = M.cards(G.jokers), consumables = M.cards(G.consumeables), editions = {},
    rates = {joker = G.GAME.joker_rate, tarot = G.GAME.tarot_rate, planet = G.GAME.planet_rate,
      spectral = G.GAME.spectral_rate, playing_card = G.GAME.playing_card_rate, edition = G.GAME.edition_rate},
    info = M.info(),
  })
  if plan == 'endless' then G.GAME.win_notified = true end -- no win screen after ante 8
  local planned = {}
  while true do
    G.GAME.dollars = 10000
    local ante = G.GAME.round_resets.ante
    if PLAN[ante] and not planned[ante] then
      planned[ante] = true
      for _, p in ipairs(PLAN[ante]) do op(p[1], p[2]) end
    end
    local on_deck = G.GAME.blind_on_deck
    act.select_blind()
    emit('round_start', {blind = G.GAME.blind.config.blind.key, on_deck = on_deck, hand = M.fronts(G.hand.cards)})
    if plan == 'endless' then G.GAME.blind.chips = 1 end -- the requirement overflows to nan late in the run
    local r = act.win_blind()
    if plan == 'endless' then M.settle() end
    r.info, r.blind = M.info(), G.GAME.blind.config.blind.key
    emit('round_end', r)
    if G.GAME.round_resets.ante > last_ante then break end
    act.cash_out()
    emit('shop', M.shop())
    for i = 1, REROLLS do
      act.reroll()
      emit('reroll', {index = i, jokers = M.cards(G.shop_jokers)})
      for slot, c in ipairs(G.shop_jokers.cards) do
        if plan ~= 'endless' and safe(c) then op('buy', slot); break end
      end
      -- redeem mid-shop: Overstock deals new slots at once, Hieroglyph lowers the ante once
      if plan ~= 'endless' and i == 2 and on_deck == 'Boss' and G.shop_vouchers.cards[1] then op('redeem', G.shop_vouchers.cards[1].config.center.key) end
    end
    for slot = 1, 2 do
      local key = G.GAME.current_round.used_packs[slot]
      act.open_pack(slot)
      emit('pack', {slot = slot, key = key, contents = M.cards(G.pack_cards), hand = G.hand.cards[1] and M.fronts(G.hand.cards)})
      if plan ~= 'endless' and key:find('standard') then
        for i = #G.pack_cards.cards, 1, -1 do
          if M.in_pack() and safe(G.pack_cards.cards[i]) then op('pick', i) end
        end
      end
      if M.in_pack() then act.skip_pack() end
      emit('op', {op = 'close', arg = ''})
    end
    act.leave_shop()
    emit('blind_select', {info = M.info()})
  end
  file:close()
end

local seed, deck, stake, plan = arg[3]:match('^(%w+):([%w_]+):(%d):?(%w*)$')
if plan == '' then plan = 'states' end
run(('%s/%s_%s_s%s_%s.jsonl'):format(arg[2], seed, deck, stake, plan), seed, deck, tonumber(stake), plan)
