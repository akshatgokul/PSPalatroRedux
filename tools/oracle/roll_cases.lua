-- What rolls.lua plays. Each site = one output file; `find` picks seeds so that every branch shows up.
-- A window {key, lo, hi, n} asks for a seed whose n-th random() on a fresh `key` lies in [lo, hi).
local HAND = {'S_A', 'H_K', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}
local FACES = {'S_K', 'H_K', 'D_Q', 'C_Q', 'S_J', 'H_J', 'D_K', 'C_K'}
local ALL5, PAIR = {1, 2, 3, 4, 5}, {1, 2}
local sites = {}

local function with(base, extra)
  local r = {}
  for k, v in pairs(base) do r[k] = v end
  for k, v in pairs(extra) do r[k] = v end
  return r
end
local function plus(list, ...) -- copy with more items
  local r = {}
  for i, v in ipairs(list or {}) do r[i] = v end
  for _, v in ipairs{...} do r[#r+1] = v end
  return r
end
local function site(id, cases, t)
  t = t or {}
  t.id, t.cases = id, cases
  sites[#sites+1] = t
end

local function count(rec, kind, test)
  local n = 0
  for _, e in ipairs(rec.effects) do if e.kind == kind and test(e) then n = n + 1 end end
  return n
end
local function joker_hits(key, field)
  return function(rec) return count(rec, 'joker', function(e) return e.by:find(key..'$') and e[field] end) end
end
local function destroyed(pattern)
  return function(rec)
    local n = 0
    for _, c in ipairs(rec.diff.destroyed) do if c:find(pattern) then n = n + 1 end end
    return n
  end
end
local function created(append)
  return function(rec) return count(rec, 'create_card', function(e) return e.append == append end) end
end

-- A roll `random(key) < probabilities.normal/odds`: hit and miss, with and without Oops! All 6s.
-- The Oops hits are rolls that would miss without it.
local function chance(id, key, odds, hits, setup, act, more, first)
  local oops = with(setup, {jokers = plus(setup.jokers, 'j_oops')})
  local p = 1/odds
  local find2 = {{branch = 'hit', {key, p, 2*p}}}
  if 2*p < 1 then find2[2] = {branch = 'miss', {key, 2*p, 1}} end
  local cases = {
    {name = 'base', setup = setup, act = act, find = {{branch = 'hit', {key, 0, p}}, {branch = 'miss', {key, p, 1}}}},
    {name = 'oops', setup = oops, act = act, find = find2},
  }
  for _, c in ipairs(more or {}) do cases[#cases+1] = c end
  site(id, cases, {chance = {key = key, odds = odds, hits = hits, first = first}})
end

---------------------------------------------------------------- playing cards
local lucky = {hand = {'S_A+m_lucky', 'H_A+m_lucky', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}
local lucky_more = {
  {name = 'red_seal', setup = {hand = {'S_A+m_lucky+Red', 'H_A+m_lucky', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'play', PAIR}},
  {name = 'debuffed', setup = {ante = 2, blind = 'bl_club', hand = {'C_A+m_lucky', 'H_A+m_lucky', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'play', PAIR}},
}
chance('lucky_mult', 'lucky_mult', 5, function(rec) return count(rec, 'lucky_mult', function() return true end) end, lucky, {'play', PAIR}, lucky_more)
chance('lucky_money', 'lucky_money', 15, function(rec)
  return count(rec, 'p_dollars', function(e) return e.card:find('m_lucky') and e.value >= 20 end)
end, lucky, {'play', PAIR}, lucky_more)
chance('glass', 'glass', 4, destroyed('m_glass'), {hand = {'S_A+m_glass', 'H_A+m_glass', 'D_Q+m_glass', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, {'play', PAIR}, {
  {name = 'unscored', setup = {hand = {'S_A+m_glass', 'H_A+m_glass', 'D_Q+m_glass', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'play', {1, 2, 3}}},
  {name = 'red_seal_one_roll', setup = {hand = {'S_A+m_glass+Red', 'H_A+m_glass', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'play', PAIR}},
  {name = 'debuffed', setup = {ante = 2, blind = 'bl_club', hand = {'C_A+m_glass', 'H_A+m_glass', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'play', PAIR}},
})
site('purple_seal', {
  {name = 'one', setup = {hand = {'S_A+Purple', 'H_K', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'discard', {1}}},
  {name = 'three_two_slots', setup = {hand = {'S_A+Purple', 'H_K+Purple', 'D_Q+Purple', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'discard', {1, 2, 3}}},
  {name = 'showman', setup = {jokers = {'j_ring_master'}, consumables = {'c_fool'}, hand = {'S_A+Purple', 'H_K', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'discard', {1}}},
})
site('blue_seal', {
  {name = 'one', setup = {hand = {'S_A', 'H_K', 'D_Q', 'C_J', 'S_9', 'H_7+Blue', 'D_4', 'C_2'}}, act = {'win'}},
  {name = 'three_two_slots', setup = {hand = {'S_A', 'H_K', 'D_Q', 'C_J', 'S_9', 'H_7+Blue', 'D_4+Blue', 'C_2+Blue'}}, act = {'win'}},
  {name = 'pair_played', setup = {hand = {'S_A', 'H_A', 'D_Q', 'C_J', 'S_9', 'H_7+Blue', 'D_4', 'C_2'}}, act = {'win'}},
})

---------------------------------------------------------------- jokers: chances
chance('space', 'space', 4, joker_hits('j_space', 'level_up'), {jokers = {'j_space'}, hand = HAND}, {'play', {1}}, {
  {name = 'two', setup = {jokers = {'j_space', 'j_blueprint', 'j_space'}, hand = HAND}, act = {'play', {1}}},
})
sites[#sites].chance.hits = function(rec) return count(rec, 'joker', function(e) return e.level_up end) end -- Blueprint too
chance('business', 'business', 2, joker_hits('j_business', 'dollars'), {jokers = {'j_business'}, hand = FACES}, {'play', PAIR}, {
  {name = 'five_with_pareidolia', setup = {jokers = {'j_business', 'j_pareidolia'}, hand = {'H_2', 'H_4', 'H_6', 'H_8', 'H_T', 'S_3', 'S_5', 'S_7'}}, act = {'play', ALL5}},
})
chance('parking', 'parking', 2, joker_hits('j_reserved_parking', 'dollars'), {jokers = {'j_reserved_parking'}, hand = FACES}, {'play', PAIR}, {
  {name = 'mime_retrigger', setup = {jokers = {'j_reserved_parking', 'j_mime'}, hand = FACES}, act = {'play', PAIR}},
})
chance('bloodstone', 'bloodstone', 2, joker_hits('j_bloodstone', 'x_mult'), {jokers = {'j_bloodstone'}, hand = {'H_2', 'H_4', 'H_6', 'H_8', 'H_T', 'S_3', 'S_5', 'S_7'}}, {'play', ALL5})
chance('gros_michel', 'gros_michel', 6, destroyed('j_gros_michel'), {jokers = {'j_gros_michel'}}, {'win'})
chance('cavendish', 'cavendish', 1000, destroyed('j_cavendish'), {jokers = {'j_cavendish'}}, {'win'})
chance('hallucination', 'halu1', 2, created('hal'), {phase = 'shop', dollars = 50, jokers = {'j_hallucination'}}, {'open_pack', 1}, {
  {name = 'full_no_roll', setup = {phase = 'shop', dollars = 50, jokers = {'j_hallucination'}, consumables = {'c_fool', 'c_pluto'}}, act = {'open_pack', 1}},
})
site('misprint', {
  {name = 'base', setup = {jokers = {'j_misprint'}, hand = HAND}, act = {'play', {1}},
    find = {{{'misprint', 0, 1/24}, count = 2}, {{'misprint', 23/24, 1}, count = 2}, {count = 6}}},
  {name = 'blueprint', setup = {jokers = {'j_blueprint', 'j_misprint'}, hand = HAND}, act = {'play', {1}}},
})

---------------------------------------------------------------- jokers: created or chosen things
local EIGHTS = {'S_8', 'H_8', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}
chance('eight_ball', '8ball', 4, created('8ba'), {jokers = {'j_8_ball'}, hand = EIGHTS}, {'play', PAIR}, {
  {name = 'blueprint', setup = {jokers = {'j_blueprint', 'j_8_ball'}, hand = EIGHTS}, act = {'play', PAIR}},
  {name = 'red_seal', setup = {jokers = {'j_8_ball'}, hand = plus({'S_8+Red'}, unpack(EIGHTS, 2))}, act = {'play', PAIR}},
  {name = 'one_slot', setup = {jokers = {'j_8_ball'}, consumables = {'c_pluto'}, hand = EIGHTS}, act = {'play', PAIR}, find = {{branch = 'hit', {'8ball', 0, 1/4}}}},
  {name = 'full_no_roll', count = 2, setup = {jokers = {'j_8_ball'}, consumables = {'c_fool', 'c_pluto'}, hand = EIGHTS}, act = {'play', PAIR}},
})
site('vagabond', {{name = 'poor', setup = {dollars = 3, jokers = {'j_vagabond'}, hand = HAND}, act = {'play', {1}}}})
site('superposition', {{name = 'ace_straight', setup = {jokers = {'j_superposition'}, hand = {'S_A', 'H_K', 'D_Q', 'C_J', 'S_T', 'H_7', 'D_4', 'C_2'}}, act = {'play', ALL5}}})
site('seance', {{name = 'straight_flush', setup = {jokers = {'j_seance'}, hand = {'S_9', 'S_8', 'S_7', 'S_6', 'S_5', 'H_K', 'D_4', 'C_2'}}, act = {'play', ALL5}}})
site('sixth_sense', {{name = 'single_six', setup = {jokers = {'j_sixth_sense'}, hand = {'S_6', 'H_K', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}, act = {'play', {1}}}})
local function seal_windows(key, n, more)
  local r = {}
  for _, w in ipairs{{'Purple', 0, .25}, {'Gold', .25, .5}, {'Blue', .5, .75}, {'Red', .75, 1}} do
    r[#r+1] = {branch = w[1], count = 2, {key, w[2], w[3], n}, more}
  end
  return r
end
site('certificate', {
  {name = 'base', setup = {phase = 'select', jokers = {'j_certificate'}}, act = {'select_blind', 'bl_small'}, find = seal_windows('certsl'),
    branch = function(rec) return rec.diff.created[1]:match('%+(%u%l+)') end},
  {name = 'blueprint', setup = {phase = 'select', jokers = {'j_blueprint', 'j_certificate'}}, act = {'select_blind', 'bl_small'}},
})
site('marble', {
  {name = 'base', setup = {phase = 'select', jokers = {'j_marble'}}, act = {'select_blind', 'bl_small'}},
  {name = 'blueprint', setup = {phase = 'select', jokers = {'j_blueprint', 'j_marble'}}, act = {'select_blind', 'bl_small'}},
})
site('madness', {
  {name = 'base', setup = {phase = 'select', jokers = {'j_madness', 'j_joker', 'j_greedy_joker+eternal', 'j_jolly', 'j_zany'}}, act = {'select_blind', 'bl_small'}},
  {name = 'two', setup = {phase = 'select', jokers = {'j_madness', 'j_joker', 'j_madness', 'j_jolly', 'j_zany'}}, act = {'select_blind', 'bl_big'}},
  {name = 'boss_no_roll', count = 2, setup = {phase = 'select', ante = 2, boss = 'bl_club', jokers = {'j_madness', 'j_joker', 'j_jolly'}}, act = {'select_blind', 'bl_club'}},
  {name = 'alone_no_roll', count = 1, setup = {phase = 'select', jokers = {'j_madness'}}, act = {'select_blind', 'bl_small'}},
})
-- edition polls of create_card at edition_rate 1; windows are the `>` thresholds of poll_edition
local function edition_windows(key)
  return {{branch = 'none', count = 2, {key, 0, .96}}, {branch = 'foil', count = 1, {key, .9601, .98}}, {branch = 'holo', count = 1, {key, .9801, .994}},
    {branch = 'polychrome', count = 1, {key, .9941, .997}}, {branch = 'negative', count = 1, {key, .9971, 1}}}
end
local function first_edition(rec)
  for _, e in ipairs(rec.effects) do
    if e.kind == 'create_card' then
      for _, name in ipairs{'foil', 'holo', 'polychrome', 'negative'} do if e.card:find('+'..name, 1, true) then return name end end
      return 'none'
    end
  end
end
site('riff_raff', {
  {name = 'two', setup = {phase = 'select', jokers = {'j_riff_raff'}}, act = {'select_blind', 'bl_small'}, find = edition_windows('edirif1'), branch = first_edition},
  {name = 'one_slot', setup = {phase = 'select', jokers = {'j_riff_raff', 'j_joker', 'j_jolly', 'j_zany'}}, act = {'select_blind', 'bl_small'}},
})
site('cartomancer', {
  {name = 'base', setup = {phase = 'select', jokers = {'j_cartomancer'}}, act = {'select_blind', 'bl_small'}},
  {name = 'blueprint', setup = {phase = 'select', jokers = {'j_blueprint', 'j_cartomancer'}}, act = {'select_blind', 'bl_small'}},
})
local function ripe() for _, c in ipairs(G.jokers.cards) do if c.ability.invis_rounds then c.ability.invis_rounds = 3 end end end
site('invisible', {
  {name = 'base', setup = {jokers = {'j_invisible', 'j_joker', 'j_jolly+foil', 'j_zany+negative', 'j_mad'}, tweak = ripe}, act = {'sell', 1}},
  -- copying a To Do List rolls 'to_do' once more, then the copy takes the original's hand anyway
  {name = 'copies_todo', setup = {jokers = {'j_invisible', 'j_todo_list'}, tweak = ripe}, act = {'sell', 1}},
})
site('perkeo', {
  {name = 'base', setup = {phase = 'shop', jokers = {'j_perkeo'}, consumables = {'c_fool', 'c_pluto'}}, act = {'leave_shop'}},
  {name = 'blueprint', setup = {phase = 'shop', jokers = {'j_blueprint', 'j_perkeo'}, consumables = {'c_fool', 'c_pluto'}}, act = {'leave_shop'}},
})
site('todo_create', {
  {name = 'base', act = {'add_joker', 'j_todo_list'}, count = 10},
  {name = 'flush_five_visible', setup = {tweak = function() G.GAME.hands['Flush Five'].visible = true end}, act = {'add_joker', 'j_todo_list'}},
})
-- Looking at the collection builds a real To Do List card, which rolls the run's 'to_do' key
sites[#sites].cases[3] = {name = 'collection_page_rolls_too', act = {'view_collection_page', 'j_todo_list'}}
local function todo_pair() G.jokers.cards[1].ability.to_do_poker_hand = 'Pair' end
local todo = {jokers = {'j_todo_list'}, tweak = todo_pair, hand = {'S_A', 'H_A', 'D_Q', 'C_J', 'S_9', 'H_7', 'D_4', 'C_2'}}
site('todo_reroll', {
  {name = 'end_of_round', count = 10, setup = todo, act = {'win'}},
  {name = 'pays_no_roll', count = 2, setup = todo, act = {'play', PAIR}},
})

---------------------------------------------------------------- tarot and spectral cards
local J4 = {'j_joker', 'j_greedy_joker+foil', 'j_jolly', 'j_zany'}
local function edited(rec)
  local n = 0
  for _, m in ipairs(rec.diff.modified) do if m:find('> %d+:j_') then n = n + 1 end end
  return n
end
local function wof(p, lo, hi) return {branch = 'hit', count = 2, {'wheel_of_fortune', 0, p, 1}, {'wheel_of_fortune', lo, hi, 3}} end
chance('wheel_of_fortune', 'wheel_of_fortune', 4, edited, {jokers = J4, consumables = {'c_wheel_of_fortune'}}, {'use'}, {
  {name = 'each_edition', setup = {jokers = J4, consumables = {'c_wheel_of_fortune'}}, act = {'use'}, find = {wof(.25, 0, .5), wof(.25, .5001, .85), wof(.25, .8501, 1)}},
}, true)
local function edition_of(rec) return rec.diff.modified[1]:match('> .*%+(%l+)$') end
site('aura', {{name = 'each_edition', setup = {consumables = {'c_aura'}, hand = HAND}, act = {'use', {1}}, branch = edition_of,
  find = {{branch = 'foil', {'aura', 0, .5}}, {branch = 'holo', {'aura', .5001, .85}}, {branch = 'polychrome', {'aura', .8501, 1}}}}})
site('ectoplasm', {{name = 'base', setup = {jokers = J4, consumables = {'c_ectoplasm'}}, act = {'use'}}})
site('hex', {{name = 'base', setup = {jokers = {'j_joker', 'j_greedy_joker+foil', 'j_jolly', 'j_zany+eternal'}, consumables = {'c_hex'}}, act = {'use'}}})
site('ankh', {
  {name = 'base', setup = {jokers = {'j_joker', 'j_greedy_joker+negative', 'j_jolly+eternal', 'j_zany'}, consumables = {'c_ankh'}}, act = {'use'}},
  {name = 'copies_todo', setup = {jokers = {'j_todo_list'}, consumables = {'c_ankh'}}, act = {'use'}},
})
site('sigil', {{name = 'base', count = 8, setup = {consumables = {'c_sigil'}, hand = HAND}, act = {'use'}}})
site('ouija', {{name = 'base', count = 8, setup = {consumables = {'c_ouija'}, hand = HAND}, act = {'use'}}})
site('immolate', {{name = 'base', setup = {consumables = {'c_immolate'}, hand = HAND}, act = {'use'}}})
for _, k in ipairs{'familiar', 'grim', 'incantation'} do
  site(k, {{name = 'base', count = 6, setup = {consumables = {'c_'..k}, hand = HAND}, act = {'use'}}})
end
site('emperor', {
  {name = 'two_slots', setup = {consumables = {'c_emperor'}}, act = {'use'}},
  {name = 'one_slot', setup = {consumables = {'c_emperor', 'c_pluto'}}, act = {'use'}},
})
site('high_priestess', {
  {name = 'two_slots', setup = {consumables = {'c_high_priestess'}}, act = {'use'}},
  {name = 'secret_planets_unlocked', setup = {consumables = {'c_high_priestess'},
    tweak = function() for _, h in ipairs{'Five of a Kind', 'Flush House', 'Flush Five'} do G.GAME.hands[h].played = 1 end end}, act = {'use'}},
})
site('fool', {{name = 'copies_last_no_roll', setup = {consumables = {'c_fool'}, tweak = function() G.GAME.last_tarot_planet = 'c_mars' end}, act = {'use'}}})
local function rarity_of(rec)
  local key = rec.effects[1].card:match(':(j_[%w_]+)')
  return ({'common', 'uncommon', 'rare', 'legendary'})[G.P_CENTERS[key].rarity]
end
site('judgement', {
  {name = 'each_rarity', setup = {consumables = {'c_judgement'}}, act = {'use'}, branch = rarity_of,
    find = {{branch = 'common', {'rarity1jud', 0, .7}}, {branch = 'uncommon', {'rarity1jud', .7001, .95}}, {branch = 'rare', {'rarity1jud', .9501, 1}}}},
  {name = 'each_edition', setup = {consumables = {'c_judgement'}}, act = {'use'}, find = edition_windows('edijud1'), branch = first_edition},
  {name = 'glow_up', setup = {vouchers = {'v_hone', 'v_glow_up'}, consumables = {'c_judgement'}}, act = {'use'}, branch = first_edition,
    find = {{branch = 'foil', count = 2, {'edijud1', .8401, .92}}, {branch = 'holo', count = 2, {'edijud1', .9201, .976}}, {branch = 'polychrome', count = 2, {'edijud1', .9761, .997}}}},
})
site('wraith', {{name = 'base', setup = {dollars = 17, consumables = {'c_wraith'}}, act = {'use'}}})
site('soul', {
  {name = 'base', setup = {consumables = {'c_soul'}}, act = {'use'}, branch = rarity_of},
  {name = 'all_owned_pool_empty', count = 2, setup = {jokers = {'j_caino+negative', 'j_triboulet+negative', 'j_yorick+negative', 'j_chicot+negative', 'j_perkeo+negative'}, consumables = {'c_soul'}}, act = {'use'}},
})

---------------------------------------------------------------- boss blinds
site('hook', {
  {name = 'play_five', setup = {blind = 'bl_hook', hand = HAND}, act = {'play', ALL5}},
  {name = 'play_one', setup = {blind = 'bl_hook', hand = HAND}, act = {'play', {1}}},
  {name = 'one_card_left', setup = {blind = 'bl_hook', hand = HAND, tweak = function()
    for i = 7, 8 do draw_card(G.hand, G.discard, 90, 'down', nil, G.hand.cards[i]) end
    G.hand.config.card_limit = 6
  end}, act = {'play', ALL5}},
  {name = 'purple_seals', setup = {blind = 'bl_hook', hand = {'S_A', 'H_K', 'D_Q', 'C_J', 'S_9', 'H_7+Purple', 'D_4+Purple', 'C_2+Purple'}}, act = {'play', ALL5}},
})
chance('wheel_blind', 'wheel', 7, function(rec) return count(rec, 'stay_flipped', function() return true end) end,
  {phase = 'select', ante = 2, boss = 'bl_wheel'}, {'select_blind', 'bl_wheel'}, {
    {name = 'draw_after_play', setup = {ante = 2, blind = 'bl_wheel', hand = HAND}, act = {'play', ALL5}},
    {name = 'draw_after_discard', setup = {ante = 2, blind = 'bl_wheel', hand = HAND}, act = {'discard', ALL5}},
  })
site('cerulean_bell', {
  {name = 'first_draw', setup = {phase = 'select', ante = 8, boss = 'bl_final_bell'}, act = {'select_blind', 'bl_final_bell'}},
  {name = 'after_play', setup = {ante = 8, blind = 'bl_final_bell'}, act = {'play', ALL5}},
  {name = 'after_discard', setup = {ante = 8, blind = 'bl_final_bell'}, act = {'discard', {1, 2}}},
})
site('crimson_heart', {
  {name = 'first_draw', setup = {phase = 'select', ante = 8, boss = 'bl_final_heart', jokers = J4}, act = {'select_blind', 'bl_final_heart'}},
  {name = 'after_play_other_joker', setup = {ante = 8, blind = 'bl_final_heart', jokers_first = true, jokers = J4}, act = {'play', {1}}},
  {name = 'after_discard_no_roll', count = 2, setup = {ante = 8, blind = 'bl_final_heart', jokers_first = true, jokers = J4}, act = {'discard', {1}}},
  {name = 'single_joker', count = 2, setup = {ante = 8, blind = 'bl_final_heart', jokers_first = true, jokers = {'j_joker'}}, act = {'play', {1}}},
})
site('amber_acorn', {
  {name = 'four', setup = {phase = 'select', ante = 8, boss = 'bl_final_acorn', jokers = J4}, act = {'select_blind', 'bl_final_acorn'}},
  {name = 'two', setup = {phase = 'select', ante = 8, boss = 'bl_final_acorn', jokers = {'j_joker', 'j_jolly'}}, act = {'select_blind', 'bl_final_acorn'}},
  {name = 'one_no_roll', count = 1, setup = {phase = 'select', ante = 8, boss = 'bl_final_acorn', jokers = {'j_joker'}}, act = {'select_blind', 'bl_final_acorn'}},
})
-- X-ray Vision: 1/flipped_cards, not touched by Oops
local function face_down(rec)
  local n = 0
  for _, c in ipairs(rec.after.hand) do if c:find('flipped') then n = n + 1 end end
  return n
end
site('flipped_card', {
  {name = 'base', setup = {phase = 'select', challenge = 'c_xray_1', deck = 'b_challenge'}, act = {'select_blind', 'bl_small'},
    find = {{branch = 'hit', {'flipped_card', 0, .25}}, {branch = 'miss', {'flipped_card', .25, 1}}}},
  {name = 'oops_changes_nothing', setup = {phase = 'select', challenge = 'c_xray_1', deck = 'b_challenge', jokers = {'j_oops'}}, act = {'select_blind', 'bl_small'},
    find = {{branch = 'miss', {'flipped_card', .25, .5}}}},
}, {chance = {key = 'flipped_card', odds = 4, fixed = true, hits = face_down}})

---------------------------------------------------------------- start and end of rounds
site('start_run', {
  {name = 'red', act = {'start_run'}},
  {name = 'erratic', setup = {deck = 'b_erratic'}, act = {'start_run'}},
})
site('round_start', {
  {name = 'small', setup = {phase = 'select'}, act = {'select_blind', 'bl_small'}},
  {name = 'ante3_big', setup = {phase = 'select', ante = 3}, act = {'select_blind', 'bl_big'}},
})
local some_stones, all_stones = {}, {}
for i = 1, 52 do all_stones[i] = '+m_stone'; if i % 3 == 0 then some_stones[i] = '+m_stone' end end
site('round_end', {
  {name = 'small', act = {'win'}},
  {name = 'stones_excluded', setup = {cards = some_stones}, act = {'win'}},
  {name = 'all_stones_only_ancient', count = 2, setup = {cards = all_stones}, act = {'win'}},
  {name = 'boss_rolls_voucher', setup = {blind = 'bl_club'}, act = {'win'}},
  -- not rolls, but nothing else in these files shows the upkeep: rent is $3, a Perishable joker lasts 5 rounds
  {name = 'rental_and_perishable', count = 2, setup = {stake = 8, dollars = 10, jokers = {'j_joker+rental', 'j_jolly+perishable+rental', 'j_zany+perishable'},
    tweak = function() G.jokers.cards[3].ability.perish_tally = 1 end}, act = {'win'}},
})
-- the etperpoll/packetper roll makes a joker Eternal above .7 (stake 4+), Perishable in (.4, .7] (stake 7+); ssjr/packssjr Rental above .7 (stake 8)
local function sticker_of(rec)
  for _, e in ipairs(rec.effects) do
    if e.type == 'Joker' then
      return e.card:match('%+(eternal)') or 'plain'
    end
  end
end
-- no branch names here: whether the sticker sticks also depends on the joker (check_rolls.lua checks both)
local function sticker_windows(poll, rent, more)
  local r = {}
  for _, w in ipairs{{poll, .7001, 1}, {poll, .4001, .7}, {poll, 0, .4}} do
    if rent then
      r[#r+1] = {count = 2, w, {rent, 0, .7}, more}
      r[#r+1] = {count = 2, w, {rent, .7001, 1}, more}
    else r[#r+1] = {count = 2, w, more} end
  end
  return r
end
local function type_of(rec) return rec.effects[1] and rec.effects[1].type end
site('cash_out', {
  {name = 'base', setup = {phase = 'eval'}, act = {'cash_out'}, branch = type_of,
    find = {{branch = 'Joker', {'cdt1', 0, .714}}, {branch = 'Tarot', count = 2, {'cdt1', .715, .857}}, {branch = 'Planet', count = 2, {'cdt1', .858, 1}}}},
  {name = 'ghost_deck', setup = {phase = 'eval', deck = 'b_ghost'}, act = {'cash_out'}, find = {{branch = 'Spectral', {'cdt1', .934, 1}}}, branch = type_of},
  {name = 'eternal_stake4', setup = {phase = 'eval', stake = 4}, act = {'cash_out'}, branch = sticker_of,
    find = {{branch = 'eternal', {'cdt1', 0, .714}, {'etperpoll1', .7001, 1}}, {branch = 'plain', {'cdt1', 0, .714}, {'etperpoll1', 0, .7}}}},
})
table.insert(sites[#sites].cases, {name = 'stickers_stake7', setup = {phase = 'eval', stake = 7}, act = {'cash_out'}, find = sticker_windows('etperpoll1', nil, {'cdt1', 0, .714})})
table.insert(sites[#sites].cases, {name = 'stickers_stake8', setup = {phase = 'eval', stake = 8}, act = {'cash_out'}, find = sticker_windows('etperpoll1', 'ssjr1', {'cdt1', 0, .714})})
table.insert(sites[#sites].cases, {name = 'boss_rolls_tags_and_boss', setup = {phase = 'eval', blind = 'bl_club'}, act = {'cash_out'}})
site('reroll', {
  {name = 'base', setup = {phase = 'shop', dollars = 50}, act = {'reroll'}},
})
site('overstock', {
  {name = 'extra_slot_filled_now', setup = {phase = 'shop', dollars = 50, voucher = 'v_overstock_norm'}, act = {'buy_voucher'}},
})
site('leave_shop', {
  {name = 'small', count = 2, setup = {phase = 'shop'}, act = {'leave_shop'}},
  {name = 'boss_rolls_orbital_only', setup = {phase = 'shop', blind = 'bl_club'}, act = {'leave_shop'}},
})
-- 'illusion' rolls: 1 = Enhanced or Base (always, whatever the slot becomes), 2 = has edition, 3 = which.
-- Playing cards are the slice (28/32, 1] of cdt with Magic Trick.
local trick = {phase = 'eval', vouchers = {'v_magic_trick', 'v_illusion'}}
local function kind_and_edition(rec)
  local c = rec.after.shop_jokers[1]
  return rec.effects[1].type..'_'..(c:match('%+foil') or c:match('%+holo') or c:match('%+polychrome') or '+none'):sub(2)
end
site('illusion', {
  {name = 'playing_card', setup = trick, act = {'cash_out'}, branch = kind_and_edition, find = {
    {branch = 'Base_none', count = 2, {'cdt1', .8751, 1}, {'illusion', 0, .6}, {'illusion', 0, .8, 2}},
    {branch = 'Enhanced_none', count = 2, {'cdt1', .8751, 1}, {'illusion', .6001, 1}, {'illusion', 0, .8, 2}},
    {branch = 'Base_foil', count = 1, {'cdt1', .8751, 1}, {'illusion', 0, .6}, {'illusion', .8001, 1, 2}, {'illusion', 0, .5, 3}},
    {branch = 'Enhanced_holo', count = 1, {'cdt1', .8751, 1}, {'illusion', .6001, 1}, {'illusion', .8001, 1, 2}, {'illusion', .5001, .85, 3}},
    {branch = 'Base_polychrome', count = 1, {'cdt1', .8751, 1}, {'illusion', 0, .6}, {'illusion', .8001, 1, 2}, {'illusion', .8501, 1, 3}},
  }},
  {name = 'joker_still_rolls', count = 2, setup = trick, act = {'cash_out'}, find = {{count = 2, {'cdt1', 0, .6}}}},
  {name = 'magic_trick_only', setup = {phase = 'eval', vouchers = {'v_magic_trick'}}, act = {'cash_out'}, find = {{branch = 'Base_none', count = 2, {'cdt1', .8751, 1}}}, branch = kind_and_edition},
})

---------------------------------------------------------------- tags
local function skip(tag, extra) return with({phase = 'select', tag = tag}, extra or {}) end
site('tag_top_up', {
  {name = 'base', setup = skip('tag_top_up'), act = {'skip_blind'}},
  {name = 'one_slot', setup = skip('tag_top_up', {jokers = {'j_joker', 'j_jolly', 'j_zany', 'j_mad'}}), act = {'skip_blind'}},
})
site('tag_boss', {{name = 'base', setup = skip('tag_boss'), act = {'skip_blind'}}})
site('reroll_boss', {{name = 'directors_cut', setup = {phase = 'select', dollars = 50, vouchers = {'v_directors_cut'}}, act = {'reroll_boss'}},
  {name = 'jokerless_bans_bosses', setup = {phase = 'select', ante = 8, dollars = 50, challenge = 'c_jokerless_1', deck = 'b_challenge', vouchers = {'v_directors_cut'}}, act = {'reroll_boss'}}})
site('tag_uncommon', {{name = 'base', setup = {phase = 'eval', skip = true, tag = 'tag_uncommon'}, act = {'cash_out'}}})
site('tag_rare', {{name = 'base', setup = {phase = 'eval', skip = true, tag = 'tag_rare'}, act = {'cash_out'}}})
site('tag_voucher', {{name = 'base', setup = {phase = 'eval', skip = true, tag = 'tag_voucher'}, act = {'cash_out'}}})
local function has(key) return function(rec)
  for _, c in ipairs(rec.after.pack) do if c:find(key, 1, true) then return key end end
  return 'none'
end end
site('pack_arcana', {
  {name = 'base', setup = skip('tag_charm'), act = {'skip_blind'}, branch = has('c_soul'),
    find = {{branch = 'none', count = 3, {'soul_Tarot1', 0, .99}}, {branch = 'c_soul', count = 2, {'soul_Tarot1', .9971, 1}}}},
  {name = 'omen_globe', setup = skip('tag_charm', {vouchers = {'v_crystal_ball', 'v_omen_globe'}}), act = {'skip_blind'}, branch = type_of,
    find = {{branch = 'Spectral', {'omen_globe', .8001, 1}}, {branch = 'Tarot', {'omen_globe', 0, .8}}}},
})
site('pack_celestial', {
  {name = 'base', setup = skip('tag_meteor'), act = {'skip_blind'}, branch = has('c_black_hole'),
    find = {{branch = 'none', count = 3, {'soul_Planet1', 0, .99}}, {branch = 'c_black_hole', count = 2, {'soul_Planet1', .9971, 1}}}},
  {name = 'telescope', setup = skip('tag_meteor', {vouchers = {'v_telescope'}, tweak = function() G.GAME.hands['Flush'].played = 3 end}), act = {'skip_blind'}},
  {name = 'telescope_nothing_played', count = 2, setup = skip('tag_meteor', {vouchers = {'v_telescope'}}), act = {'skip_blind'}},
})
site('pack_spectral', {{name = 'base', setup = skip('tag_ethereal'), act = {'skip_blind'}, find = {
  {branch = 'none', count = 3, {'soul_Spectral1', 0, .99}, {'soul_Spectral1', 0, .99, 2}},
  {branch = 'c_soul', count = 2, {'soul_Spectral1', .9971, 1}, {'soul_Spectral1', 0, .99, 2}},
  {branch = 'c_black_hole', count = 2, {'soul_Spectral1', 0, .99}, {'soul_Spectral1', .9971, 1, 2}}},
  branch = function(rec) local s = has('c_soul')(rec); return s ~= 'none' and s or has('c_black_hole')(rec) end}})
site('pack_standard', {{name = 'each_seal', setup = skip('tag_standard'), act = {'skip_blind'}, find = seal_windows('stdsealtype1', 1, {'stdseal1', .8001, 1}),
  branch = function(rec) return rec.after.pack[1]:match('%+(%u%l+)') end},
  {name = 'edition', setup = skip('tag_standard'), act = {'skip_blind'}, find = {
    {branch = 'foil', count = 2, {'standard_edition1', .9201, .96}}, {branch = 'holo', count = 2, {'standard_edition1', .9601, .988}}, {branch = 'polychrome', count = 2, {'standard_edition1', .9881, 1}}},
    branch = function(rec) local c = rec.after.pack[1]; return c:match('%+(foil)') or c:match('%+(holo)') or c:match('%+(polychrome)') end}})
site('pack_buffoon', {
  {name = 'base', setup = skip('tag_buffoon'), act = {'skip_blind'}},
  {name = 'stickers_stake7', setup = skip('tag_buffoon', {stake = 7}), act = {'skip_blind'}, find = sticker_windows('packetper1')},
  {name = 'stickers_stake8', setup = skip('tag_buffoon', {stake = 8}), act = {'skip_blind'}, find = sticker_windows('packetper1', 'packssjr1')},
})

---------------------------------------------------------------- the player moved cards: picks still go by sort_id
local function moved() -- first and last change places
  for _, area in ipairs{G.jokers, G.consumeables} do
    local c = area.cards
    local a, b = c[1], c[#c]
    if a ~= b then a.T.x, b.T.x, c[1], c[#c] = b.T.x, a.T.x, b, a end
  end
end
local M5 = {'j_madness', 'j_joker', 'j_jolly', 'j_zany', 'j_mad'}
site('reordered', {
  {name = 'madness', setup = {phase = 'select', jokers = M5, tweak = moved}, act = {'select_blind', 'bl_small'}},
  {name = 'invisible', setup = {jokers = {'j_joker', 'j_jolly', 'j_zany', 'j_invisible'}, tweak = function() ripe() moved() end}, act = {'sell', 1}},
  {name = 'perkeo', setup = {phase = 'shop', jokers = {'j_perkeo'}, consumables = {'c_fool', 'c_pluto'}, tweak = moved}, act = {'leave_shop'}},
  {name = 'wheel_of_fortune', setup = {jokers = J4, consumables = {'c_wheel_of_fortune'}, tweak = moved}, act = {'use'}, find = {{count = 5, {'wheel_of_fortune', 0, .25, 1}}}},
  {name = 'ectoplasm', setup = {jokers = J4, consumables = {'c_ectoplasm'}, tweak = moved}, act = {'use'}},
  {name = 'hex', setup = {jokers = J4, consumables = {'c_hex'}, tweak = moved}, act = {'use'}},
  {name = 'ankh', setup = {jokers = J4, consumables = {'c_ankh'}, tweak = moved}, act = {'use'}},
  {name = 'crimson_heart', setup = {phase = 'select', ante = 8, boss = 'bl_final_heart', jokers = J4, tweak = moved}, act = {'select_blind', 'bl_final_heart'}},
  {name = 'amber_acorn', setup = {phase = 'select', ante = 8, boss = 'bl_final_acorn', jokers = J4, tweak = moved}, act = {'select_blind', 'bl_final_acorn'}},
})

---------------------------------------------------------------- everything at once: order across sites
site('combo', {
  {name = 'scoring', setup = {jokers = {'j_space', 'j_business', 'j_bloodstone', 'j_reserved_parking', 'j_misprint'},
    hand = {'H_K+m_lucky+Red', 'H_K+m_glass', 'H_Q+m_lucky', 'H_Q+m_glass+Red', 'H_J+m_lucky', 'S_K+Red', 'C_J', 'D_2'}}, act = {'play', ALL5}},
  {name = 'scoring_oops', setup = {jokers = {'j_oops', 'j_brainstorm', 'j_business', 'j_mime', 'j_reserved_parking'},
    hand = {'H_K+m_lucky+Red', 'H_K+m_glass', 'H_Q+m_lucky', 'H_Q+m_glass+Red', 'H_J+m_lucky', 'S_K+Red', 'C_J', 'D_2'}}, act = {'play', ALL5}},
  {name = 'round_start', setup = {phase = 'select', jokers = {'j_marble', 'j_certificate', 'j_cartomancer', 'j_riff_raff'}}, act = {'select_blind', 'bl_small'}},
})
return sites
