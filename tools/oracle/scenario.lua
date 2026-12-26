-- Writes golden files: luajit scenario.lua OUT_DIR SEED:DECK:STAKE:VARIANT ...
-- VARIANT: base = beat every blind; skip = skip Small and Big each ante.
-- Both visit every shop: 3 rerolls, open and skip both packs, buy nothing.
local dir = arg[0]:match('^(.*[/\\])') or ''
local M = assert(loadfile(dir..'engine.lua'))(dir)
local act = M.act
local REROLLS, LAST_ANTE = 3, 8

local function run(out, seed, deck, stake, variant)
  local file = assert(io.open(out, 'wb'))
  local function emit(ev, t)
    t = t or {}
    t.ev, t.ante, t.rng = ev, G.GAME.round_resets.ante, M.take_log()
    file:write(M.json.encode(t, M.describe), '\n')
  end
  local function pack(ev, extra)
    extra.contents = M.cards(G.pack_cards)
    assert(#extra.contents == G.GAME.pack_size, 'pack contents incomplete')
    if G.hand.cards[1] then extra.hand = M.fronts(G.hand.cards) end
    emit(ev, extra)
    act.skip_pack()
  end
  -- Charm/Meteor/Ethereal/Standard/Buffoon tags open packs on the blind-select screen
  local function blind_select(ev, extra)
    while M.in_pack() do pack('tag_pack', {state = M.state_name()}) end
    assert(M.state_name() == 'BLIND_SELECT')
    extra.info = M.info()
    emit(ev, extra)
  end

  M.start_run(seed, deck, stake)
  blind_select('run_start', {
    seed = seed, deck = deck, stake = stake, variant = variant, hashed_seed = G.GAME.pseudorandom.hashed_seed,
    cards = M.fronts(G.playing_cards), jokers = M.cards(G.jokers), consumables = M.cards(G.consumeables),
    editions = (function()
      local r = {}
      for i, c in ipairs(G.playing_cards) do if c.edition then r[#r+1] = {i = i, edition = c.edition.type} end end
      return r
    end)(),
    rates = {joker = G.GAME.joker_rate, tarot = G.GAME.tarot_rate, planet = G.GAME.planet_rate,
      spectral = G.GAME.spectral_rate, playing_card = G.GAME.playing_card_rate, edition = G.GAME.edition_rate},
  })
  G.GAME.dollars = 10000 -- the scenario must afford every reroll and pack; money feeds no RNG

  while true do
    if variant == 'skip' then
      while G.GAME.blind_on_deck ~= 'Boss' do
        local skipped = G.GAME.blind_on_deck
        act.skip_blind()
        blind_select('blind_skip', {skipped = skipped})
      end
    end
    local on_deck = G.GAME.blind_on_deck
    act.select_blind()
    emit('round_start', {blind = G.GAME.blind.config.blind.key, on_deck = on_deck, hand = M.fronts(G.hand.cards)})
    local r = act.win_blind()
    r.info, r.blind = M.info(), G.GAME.blind.config.blind.key
    emit('round_end', r)
    if G.GAME.round_resets.ante > LAST_ANTE then break end
    act.cash_out()
    emit('shop', M.shop())
    for i = 1, REROLLS do
      act.reroll()
      local s = M.shop()
      s.n = nil
      emit('reroll', {index = i, jokers = s.jokers, reroll_cost = s.reroll_cost})
    end
    for slot = 1, 2 do
      local key = G.GAME.current_round.used_packs[slot]
      act.open_pack(slot)
      pack('pack', {slot = slot, key = key})
    end
    act.leave_shop()
    blind_select('blind_select', {})
  end
  M.take_log()
  file:close()
end

for i = 2, #arg do
  local seed, deck, stake, variant = arg[i]:match('^(%w+):([%w_]+):(%d):(%w+)$')
  assert(variant == 'base' or variant == 'skip', 'bad job '..arg[i])
  local name = ('%s/%s_%s_s%s%s.jsonl'):format(arg[1], seed, deck, stake, variant == 'skip' and '_skip' or '')
  local ok, err = xpcall(function() run(name, seed, deck, tonumber(stake), variant) end, debug.traceback)
  if not ok then io.stderr:write(arg[i], ': ', err, '\n'); os.exit(1) end
end
