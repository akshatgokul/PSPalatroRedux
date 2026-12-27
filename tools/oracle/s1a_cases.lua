-- Plays the S1 Joker, hand and boss cases of docs/plan/S1.md in the unmodified game and prints what it does:
-- luajit s1a_cases.lua [CASE ...]. tests/test_s1a.c expects these values.
local dir = arg[0]:match('^(.*[/\\])') or ''
local M = assert(loadfile(dir..'engine.lua'))(dir)
M.roll_mode() -- pairs(G.GAME.hands) in the shipped order
function M.card_id(c) return c.sort_id end
function juice_card_until() end -- cosmetic, and never settles
local only = {}
for i = 1, #arg do only[arg[i]] = true end

local function modify(card, spec) -- "S_A+m_glass+foil+Red"
  local front, rest = spec:match('^([^+]*)(.*)$')
  if front ~= '' then card:set_base((assert(G.P_CARDS[front], spec))) end
  for word in rest:gmatch('[^+]+') do
    if word:find('^m_') then card:set_ability((assert(G.P_CENTERS[word], spec)))
    elseif word:find('^%u') then card:set_seal(word, true)
    elseif word == 'eternal' then card:set_eternal(true)
    elseif word == 'perishable' then card:set_perishable(true)
    elseif word == 'rental' then card:set_rental(true)
    elseif word == 'pinned' then card.pinned = true
    else card:set_edition({[word] = true}, true, true) end
  end
end
local function own(spec)
  local key, rest = spec:match('^([^+]+)(.*)$')
  local card = add_joker(key)
  modify(card, rest)
  M.settle()
  return card
end
local function select_blind(blind)
  G.GAME.blind_on_deck = blind == 'bl_small' and 'Small' or blind == 'bl_big' and 'Big' or 'Boss'
  G.FUNCS.select_blind({config = {ref_table = assert(G.P_BLINDS[blind])}})
  M.settle()
end
local hand
-- jokers: owned before the blind; late: added in the round; hand: the 8 cards dealt become these
local function start(o)
  local challenge
  for _, ch in ipairs(G.CHALLENGES) do if ch.id == o.challenge then challenge = ch end end
  M.start_run(o.seed or 'ABCD1234', o.deck or 'b_red', o.stake or 1, nil, challenge)
  G.GAME.dollars = o.dollars or 4
  if o.ante then G.GAME.round_resets.ante, G.GAME.round_resets.blind_ante = o.ante, o.ante end
  for _, j in ipairs(o.jokers or {}) do own(j) end
  for _, j in ipairs(o.consumables or {}) do own(j) end
  if o.before then o.before(); M.settle() end
  if o.select then return end
  select_blind(o.blind or 'bl_small')
  if not o.keep_chips then G.GAME.blind.chips = 1e9 end
  for _, j in ipairs(o.late or {}) do own(j) end
  hand = {}
  for i, spec in ipairs(o.hand or {}) do 
    if G.hand.cards[i] then hand[i] = G.hand.cards[i]; modify(hand[i], spec); G.GAME.blind:debuff_card(hand[i]) end
  end
  if o.hand then G.hand:sort() end
  M.settle()
end
local function pick(...) for _, i in ipairs{...} do G.hand:add_to_highlighted(hand[i], true) end end
local function play(...) -- the hand's score
  local before = G.GAME.chips
  pick(...)
  G.FUNCS.play_cards_from_highlighted()
  M.settle()
  return G.GAME.chips - before
end
local function discard(...) pick(...); G.FUNCS.discard_cards_from_highlighted(); M.settle() end
local function use(card, ...)
  pick(...)
  card = type(card) == 'string' and own(card) or card
  assert(card:can_use_consumeable(), 'cannot use')
  G.FUNCS.use_card({config = {ref_table = card}})
  M.settle()
end
local function sell(i) G.jokers.cards[i]:sell_card(); M.settle() end
local function fronts() return M.fronts(G.hand.cards) end
local function joker_keys()
  local out = {}
  for i, c in ipairs(G.jokers.cards) do out[i] = c.config.center.key:sub(3)..(c.ability.eternal and '+eternal' or '') end
  return table.concat(out, ' ')
end
local J = setmetatable({}, {__index = function(_, i) return G.jokers.cards[i].ability end})
local function say(name, ...)
  local t = {...}
  for i = 1, select('#', ...) do t[i] = type(t[i]) == 'number' and ('%.17g'):format(t[i]) or tostring(t[i]) end
  io.write('  ', name, ': ', table.concat(t, '  '), '\n')
end

local cases = {}
local function case(name, f) cases[#cases+1] = {name, f} end
local REST = {'S_2', 'H_3', 'C_4', 'D_5', 'C_7', 'D_8', 'S_9', 'C_T'}
local function with(...) local r = {...}; for i = #r + 1, 8 do r[i] = REST[i] end; return r end

---------------------------------------------------------------- group 3
case('015', function()
  start{blind = 'bl_plant', jokers = {'j_ride_the_bus'}, hand = with('S_J')}
  say('bus', play(1), J[1].mult)
  start{blind = 'bl_club', jokers = {'j_photograph'}, hand = with('C_K', 'H_K')}
  say('photograph', play(1, 2))
  start{blind = 'bl_plant', jokers = {'j_midas_mask'}, hand = with('S_J')}
  play(1); say('midas', hand[1].config.center.key)
  start{blind = 'bl_club', jokers = {'j_faceless'}, hand = with('C_K', 'H_Q', 'S_J'), dollars = 0}
  discard(1, 2, 3); say('faceless', G.GAME.dollars)
  start{blind = 'bl_plant', jokers = {'j_caino'}, hand = with('S_J')}
  use('c_hanged_man', 1); say('canio', J[1].caino_xmult)
end)
case('016', function()
  start{blind = 'bl_window', jokers = {'j_blackboard'}, hand = {'S_7', 'S_2', 'S_3', 'S_4', 'S_5', 'C_9', 'C_J', 'D_8+m_wild'}}
  say('debuffed red wild held', play(1))
  start{blind = 'bl_club', jokers = {'j_blackboard'}, hand = {'S_7', 'S_2', 'S_3', 'S_4', 'S_5', 'S_9', 'C_J', 'C_8+m_wild'}}
  say('debuffed black wild held', play(1))
end)
case('017', function()
  start{blind = 'bl_window', hand = with('S_K')}
  use('c_star', 1); say('star', hand[1].debuff)
  start{blind = 'bl_plant', hand = with('S_T')}
  use('c_strength', 1); say('strength does not recheck', hand[1].debuff)
  start{blind = 'bl_plant', hand = with('S_K')}
  use('c_tower', 1); say('tower', hand[1].debuff)
  start{blind = 'bl_plant', hand = with('S_2')}
  use('c_familiar')
  local n = 0; for _, c in ipairs(G.hand.cards) do if c:is_face(true) then n = n + (c.debuff and 1 or 100) end end
  say('familiar', n)
  start{blind = 'bl_window', hand = with('S_2')}
  use('c_sigil'); local s = {}; for i, c in ipairs(G.hand.cards) do s[i] = c.base.suit:sub(1, 1)..tostring(c.debuff) end
  say('sigil', table.concat(s, ' '))
  start{blind = 'bl_plant', jokers = {'j_vampire'}, hand = with('S_K+m_stone')}
  say('vampire on a Stone King', play(1), hand[1].debuff, J[1].x_mult)
  start{blind = 'bl_plant', jokers = {'j_marble'}, hand = with('S_K')}
  use('c_death', 1, 2); say('death', hand[1].debuff, hand[2].debuff)
end)
case('018', function()
  start{blind = 'bl_pillar', hand = with('S_K')}
  hand[1].ability.played_this_ante = true; G.GAME.blind:debuff_card(hand[1])
  local was = hand[1].debuff
  use('c_chariot', 1); say('chariot on a Pillar card', was, hand[1].debuff, hand[1].ability.played_this_ante)
  start{hand = with('S_K')}
  hand[1].ability.perma_debuff = true; M.settle(); G:update(0.05)
  was = hand[1].debuff
  use('c_chariot', 1); G:update(0.05); say('chariot on a Double or Nothing card', was, hand[1].debuff, hand[1].ability.perma_debuff)
end)
case('019', function()
  start{jokers = {'j_vampire', 'j_midas_mask', 'j_vampire'}, hand = with('S_K+m_mult')}
  say('vampire midas vampire', play(1), J[1].x_mult, J[3].x_mult, hand[1].config.center.key)
end)
case('020', function()
  start{jokers = {'j_vampire', 'j_droll', 'j_tribe'}, hand = {'H_2', 'H_4', 'H_6', 'H_8', 'S_T+m_wild', 'C_3', 'C_5', 'D_7'}}
  say('wild flush', play(1, 2, 3, 4, 5))
end)
case('021', function()
  local function license(n) for i = 9, 8 + n do modify(G.playing_cards[i], '+m_bonus') end end
  start{jokers = {'j_vampire', 'j_drivers_license'}, hand = with('S_K+m_mult')}
  for i = 1, 15 do modify(G.deck.cards[i], '+m_bonus') end; M.settle()
  say('license 16', play(1))
  start{jokers = {'j_vampire', 'j_steel_joker'}, hand = with('S_K+m_steel')}
  say('steel', play(1))
  start{jokers = {'j_vampire', 'j_stone'}, hand = with('S_K+m_stone')}
  say('stone', play(1))
end)
case('022', function()
  start{jokers = {'j_stencil'}, hand = with('S_7')}; say('1 stencil', play(1))
  start{jokers = {'j_stencil', 'j_stencil'}, hand = with('S_7')}; say('2', play(1))
  start{jokers = {'j_stencil', 'j_stencil', 'j_stencil'}, hand = with('S_7')}; say('3', play(1))
  start{jokers = {'j_stencil', 'j_stencil', 'j_egg', 'j_egg', 'j_egg'}, hand = with('S_7')}; say('full', play(1))
end)
case('023', function()
  start{jokers = {'j_blueprint', 'j_swashbuckler', 'j_egg'}, hand = with('S_7')}
  say('blueprint', G.jokers.cards[1].sell_cost, G.jokers.cards[2].sell_cost, G.jokers.cards[3].sell_cost, play(1))
  start{jokers = {'j_swashbuckler', 'j_brainstorm', 'j_egg'}, hand = with('S_7')}
  say('brainstorm', play(1))
end)
case('024', function()
  start{jokers = {'j_blueprint', 'j_red_card'}, hand = with('S_7')}
  J[2].mult = 6
  say('red card 6, copied', play(1))
end)
case('025', function()
  start{challenge = 'c_mad_world_1', hand = with('S_7'), late = {'j_erosion'}}
  say('mad world', G.GAME.starting_deck_size, #G.playing_cards, play(1))
end)
case('026', function()
  start{jokers = {'j_certificate', 'j_hologram'}}
  say('hologram', J[2].x_mult, #G.hand.cards)
  start{jokers = {'j_blueprint', 'j_certificate', 'j_hologram'}}
  say('copied', J[3].x_mult, #G.hand.cards)
end)
case('027', function()
  for _, k in ipairs{'c_familiar', 'c_grim', 'c_incantation', 'c_immolate'} do
    start{jokers = {'j_glass'}, hand = {}}
    for i, c in ipairs(G.hand.cards) do hand[i] = c; modify(c, '+m_glass') end
    use(k); say(k, J[1].x_mult)
  end
  start{jokers = {'j_glass'}, hand = with('S_K+m_glass', 'S_Q+m_glass')}
  use('c_hanged_man', 1, 2); say('hanged man', J[1].x_mult)
  start{jokers = {'j_glass', 'j_trading'}, hand = with('S_K+m_glass')}
  discard(1); say('trading card', J[1].x_mult)
end)

local function counts() local r = G.GAME.current_round; return r.hands_left, r.discards_left, #G.hand.cards end
case('028', function()
  start{jokers = {'j_burglar'}}; say('burglar', counts())
  start{jokers = {'j_blueprint', 'j_burglar'}}; say('copied', counts())
  start{jokers = {'j_burglar'}, blind = 'bl_needle'}; say('needle', counts())
  start{jokers = {'j_blueprint', 'j_burglar'}, blind = 'bl_needle'}; say('needle copied', counts())
  start{jokers = {'j_burglar'}, blind = 'bl_water'}; say('water', counts())
  start{jokers = {'j_burglar', 'j_luchador'}, blind = 'bl_water'}; sell(2); say('water disabled later', counts())
  start{jokers = {'j_burglar', 'j_luchador'}, blind = 'bl_needle'}; sell(2); say('needle disabled later', counts())
  start{jokers = {'j_burglar', 'j_chicot'}, blind = 'bl_water'}; say('water chicot', counts())
  start{jokers = {'j_chicot', 'j_burglar'}, blind = 'bl_water'}; say('water chicot first', counts())
  start{jokers = {'j_chicot', 'j_burglar'}, blind = 'bl_needle'}; say('needle chicot', counts())
  start{jokers = {'j_troubadour'}, blind = 'bl_needle'}; say('needle troubadour', counts())
end)
case('029', function()
  start{jokers = {'j_ceremonial', 'j_troubadour'}}
  say('dagger eats troubadour', joker_keys(), counts())
  start{jokers = {'j_ceremonial', 'j_drunkard'}}; say('dagger eats drunkard', counts())
  start{jokers = {'j_ceremonial', 'j_burglar'}}; say('dagger eats burglar', joker_keys(), counts())
  start{jokers = {'j_madness', 'j_ceremonial+eternal', 'j_joker', 'j_egg'}}; say('madness joker/egg', joker_keys(), J[2].mult)
end)
case('030', function()
  start{jokers = {'j_egg', 'j_egg', 'j_riff_raff', 'j_ceremonial', 'j_joker+negative'}, before = function() G.GAME.max_jokers = 0 end}
  say('full row, sliced Negative', #G.jokers.cards, G.jokers.config.card_limit, joker_keys())
  start{jokers = {'j_ceremonial', 'j_joker+negative', 'j_egg', 'j_egg', 'j_egg', 'j_riff_raff'}}
  say('full row, sliced Negative, Riff-raff later', #G.jokers.cards, G.jokers.config.card_limit, joker_keys())
  start{jokers = {'j_ceremonial', 'j_joker', 'j_egg', 'j_egg', 'j_riff_raff'}}
  say('full row, sliced', #G.jokers.cards, G.jokers.config.card_limit, joker_keys())
  start{jokers = {'j_madness', 'j_joker', 'j_egg+eternal', 'j_egg+eternal', 'j_riff_raff+eternal'}}
  say('full row, madness', #G.jokers.cards, G.jokers.config.card_limit, joker_keys())
  start{jokers = {'j_ceremonial', 'j_joker+negative', 'j_ceremonial', 'j_joker+negative', 'j_egg', 'j_egg', 'j_riff_raff'}}
  say('two sliced Negatives', #G.jokers.cards, G.jokers.config.card_limit, joker_keys())
end)
case('031', function()
  local n = 0
  for i = 1, 200 do
    start{seed = 'SHOW'..i, jokers = {'j_ceremonial', 'j_joker', 'j_riff_raff', 'j_ring_master'}}
    for k = 4, 5 do if G.jokers.cards[k].config.center.key == 'j_joker' then n = n + 1; say('seed', i, k); end end
    if n >= 3 then break end
  end
end)
case('032', function()
  start{blind = 'bl_wall', jokers = {'j_blueprint', 'j_luchador'}}; sell(1); say('luchador', G.GAME.blind.disabled)
  start{blind = 'bl_wall', jokers = {'j_luchador', 'j_brainstorm'}}; sell(2); say('brainstorm', G.GAME.blind.disabled)
  start{jokers = {'j_blueprint', 'j_diet_cola'}}; sell(1); say('diet cola', #G.GAME.tags, joker_keys())
end)
case('033', function()
  start{jokers = {'j_drunkard'}}; sell(1); say('sell drunkard', counts())
  start{jokers = {'j_merry_andy'}}; local a = G.GAME.current_round.discards_left; sell(1); say('sell merry andy', a, counts())
  start{}; own('j_drunkard'); say('buy drunkard', counts())
  start{jokers = {'j_merry_andy'}}; G.GAME.current_round.discards_left = 1; sell(1); say('sell with one left', counts())
  start{blind = 'bl_water', jokers = {'j_drunkard'}}; sell(1); say('water, sell', counts())
  start{blind = 'bl_water', jokers = {'j_drunkard', 'j_luchador'}}; sell(1); sell(1); say('water, sell, disable', counts())
  for _, spec in ipairs{'j_drunkard', 'j_drunkard+perishable'} do
    start{jokers = {spec, 'j_delayed_grat'}, dollars = 0, hand = with('S_7'), keep_chips = true}
    if J[1].perishable then J[1].perish_tally = 1 end
    G.GAME.chips = 1e6; play(1); say(spec..' at round end', G.GAME.current_round.discards_left, G.GAME.current_round.dollars)
  end
end)
case('034', function()
  start{jokers = {'j_stuntman'}}; sell(1); say('sell stuntman', counts())
  start{}; own('j_juggler'); say('buy juggler', counts())
  start{blind = 'bl_manacle', jokers = {'j_luchador'}}; sell(1); say('manacle luchador', G.hand.config.card_limit, #G.hand.cards)
  start{blind = 'bl_manacle', jokers = {'j_chicot'}}; say('manacle chicot at start', G.hand.config.card_limit, #G.hand.cards)
  start{jokers = {'j_troubadour'}}; sell(1); say('sell troubadour', counts())
  start{jokers = {'j_stuntman'}, hand = REST}; discard(1, 2, 3); say('stuntman discard', counts())
  start{jokers = {'j_turtle_bean'}}; sell(1); say('sell turtle bean', counts())
end)
case('035', function()
  for _, d in ipairs{-6, -5, -1, 0, 4, 5, 9, 10} do
    start{challenge = 'c_luxury_1', dollars = d}; say('$'..d, G.hand.config.card_limit, #G.hand.cards)
  end
  start{challenge = 'c_luxury_1', dollars = 10}; ease_dollars(-6); M.settle(); say('10 -> 4', G.hand.config.card_limit, #G.hand.cards)
  start{challenge = 'c_luxury_1', dollars = 4}; ease_dollars(6); M.settle(); say('4 -> 10', G.hand.config.card_limit, #G.hand.cards)
end)
case('033b', function()
  start{blind = 'bl_water', jokers = {'j_ceremonial', 'j_drunkard', 'j_chicot'}}; say('water, sliced drunkard, chicot', counts())
  start{blind = 'bl_final_heart', jokers = {'j_drunkard', 'j_merry_andy'}, hand = with('S_7')}
  say('crimson heart', J[1] and G.jokers.cards[1].debuff, G.jokers.cards[2].debuff, counts())
  for i = 1, 3 do hand = {G.hand.cards[1]}; play(1); say('  hand '..i, G.jokers.cards[1].debuff, G.jokers.cards[2].debuff, counts()) end
end)
case('034b', function()
  start{blind = 'bl_final_heart', jokers = {'j_juggler', 'j_stuntman'}, hand = with('S_7')}
  say('crimson heart', G.jokers.cards[1].debuff, G.jokers.cards[2].debuff, G.hand.config.card_limit, #G.hand.cards)
  for i = 1, 3 do hand = {G.hand.cards[1]}; play(1); say('  hand '..i, G.jokers.cards[1].debuff, G.jokers.cards[2].debuff, G.hand.config.card_limit, #G.hand.cards) end
  start{jokers = {'j_stuntman'}}; use('c_hex'); say('hex on stuntman', joker_keys(), G.hand.config.card_limit, #G.hand.cards)
  start{jokers = {'j_stuntman', 'j_egg'}, seed = 'B'}; use('c_hex'); say('hex', joker_keys(), G.hand.config.card_limit, #G.hand.cards)
  start{blind = 'bl_manacle'}; own('j_chicot'); say('manacle, chicot', G.hand.config.card_limit, #G.hand.cards)
end)
case('035b', function()
  start{challenge = 'c_luxury_1', dollars = 10}; use('c_wraith'); say('wraith at $10', G.GAME.dollars, G.hand.config.card_limit, #G.hand.cards)
  start{challenge = 'c_luxury_1', dollars = 10}; use('c_hermit'); say('hermit at $10', G.GAME.dollars, G.hand.config.card_limit, #G.hand.cards)
end)
case('036', function()
  start{jokers = {'j_mr_bones'}, hand = with('S_7'), keep_chips = true, dollars = 0}
  G.GAME.chips = 100; G.GAME.current_round.hands_left = 1
  play(1); say('saved', G.STATE == G.STATES.ROUND_EVAL, G.GAME.current_round.dollars, G.GAME.dollars)
end)
case('037', function()
  start{jokers = {'j_mr_bones+rental'}, hand = with('S_7'), keep_chips = true, dollars = 10}
  G.GAME.chips = 100; G.GAME.current_round.hands_left = 1
  play(1); say('rental saved', #G.jokers.cards, G.GAME.dollars, G.GAME.current_round.dollars)
end)
case('038', function()
  start{jokers = {'j_perkeo'}, consumables = {'c_fool'}}
  G.consumeables.cards[1].ability.extra_value = 7; G.consumeables.cards[1]:set_cost()
  G.jokers.cards[1]:calculate_joker({ending_shop = true}); M.settle()
  say('perkeo', #G.consumeables.cards, G.consumeables.cards[1].sell_cost, G.consumeables.cards[2].sell_cost)
end)
case('039', function()
  start{challenge = 'c_typecast_1', ante = 4, blind = 'bl_wall', jokers = {'j_ice_cream', 'j_joker+perishable', 'j_egg+negative', 'j_joker'}, hand = with('S_7')}
  G.GAME.chips = 1e9; play(1)
  say('typecast', joker_keys(), G.jokers.config.card_limit)
end)
case('040', function()
  start{challenge = 'c_typecast_1', ante = 4, blind = 'bl_wall', jokers = {'j_stencil+negative', 'j_invisible'}, hand = with('S_7')}
  G.GAME.chips = 1e9; play(1)
  say('limit', G.jokers.config.card_limit, J[1].x_mult)
end)
case('041', function()
  start{challenge = 'c_non_perishable_1'}
  use('c_judgement'); say('judgement', joker_keys())
  start{challenge = 'c_non_perishable_1'}; use('c_soul'); say('soul', joker_keys())
  start{challenge = 'c_non_perishable_1'}; use('c_wraith'); say('wraith', joker_keys())
  start{challenge = 'c_non_perishable_1', jokers = {'j_riff_raff'}}; say('riff-raff', joker_keys())
end)
case('042', function()
  start{blind = 'bl_final_acorn', jokers = {'j_joker', 'j_egg', 'j_ceremonial+eternal+pinned', 'j_jolly', 'j_zany'}}
  say('pinned third', joker_keys())
  start{blind = 'bl_final_acorn', jokers = {'j_joker', 'j_egg', 'j_ceremonial+eternal', 'j_jolly', 'j_zany'}}
  say('not pinned', joker_keys())
  start{blind = 'bl_final_acorn', jokers = {'j_ceremonial', 'j_joker', 'j_riff_raff', 'j_egg'}, before = M.take_log}
  local n = {}; for _, r in ipairs(M.take_log()) do if r.k == 'aajk' then n[#n+1] = r.n end end
  say('shuffled with a sliced Joker and Riff-raff', joker_keys(), table.concat(n, ' '))
end)
case('043', function()
  for _, k in ipairs{'c_hex', 'c_ankh'} do for _, s in ipairs{'A', 'B', 'C', 'D', 'E', 'F'} do
    start{seed = s, blind = 'bl_plant', jokers = {'j_pareidolia', 'j_joker'}, hand = with('S_2')}
    use(k); say(k..' '..s, joker_keys(), hand[1].debuff)
  end end
end)
case('044', function()
  start{hand = with('S_7')}
  local r = G.GAME.current_round
  say('before', r.idol_card.rank, r.idol_card.id, r.idol_card.suit, r.mail_card.rank, r.mail_card.id)
  for _, c in ipairs(G.playing_cards) do modify(c, '+m_stone') end
  reset_idol_card(); reset_mail_rank()
  say('all stone', r.idol_card.rank, r.idol_card.id, r.idol_card.suit, r.mail_card.rank, r.mail_card.id)
end)

---------------------------------------------------------------- group 4
case('047', function()
  for _, j in ipairs{false, 'j_smeared'} do
    start{blind = 'bl_goad', jokers = {j or nil}, hand = {'H_2', 'H_4', 'H_6', 'H_8', 'S_T+m_wild', 'C_3', 'C_5', 'D_7'}}
    play(1, 2, 3, 4, 5); say('wild spade '..tostring(j), hand[5].debuff, G.GAME.last_hand_played)
    start{blind = 'bl_window', jokers = {j or nil}, hand = {'H_2', 'H_4', 'H_6', 'H_8', 'D_T+m_wild', 'C_3', 'C_5', 'D_7'}}
    play(1, 2, 3, 4, 5); say('wild diamond '..tostring(j), hand[5].debuff, G.GAME.last_hand_played)
  end
end)
case('048', function()
  start{jokers = {'j_baron'}, hand = with('S_2', 'H_K')}
  local a = play(1); say('baron king', a)
  start{jokers = {'j_baron'}, hand = with('S_2', 'H_K')}
  a = play(1); G.GAME.current_round.hands_left = 3; say('second hand', a, play(4))
end)
case('049', function()
  start{jokers = {'j_vampire'}, hand = with('S_T')}
  for _ = 1, 8 do J[1].x_mult = J[1].x_mult + J[1].extra end
  say('x', J[1].x_mult)
  start{jokers = {'j_vampire'}, hand = with('S_T+m_mult', 'H_T+m_mult')}
  J[1].x_mult = 1; for _ = 1, 3 do J[1].x_mult = J[1].x_mult + 0.1*2 end
  say('vampire 3x2 + pair', play(1, 2), J[1].x_mult)
  start{jokers = {'j_steel_joker'}, hand = with('S_7')}
  for i = 1, 7 do modify(G.deck.cards[i], '+m_steel') end; M.settle()
  say('seven steel', play(1))
  local x = 1; for _ = 1, 8 do x = x + 0.1 end; say('eight times 0.1', x, 1 + 0.1*8)
  x = 2; for _ = 1, 60 do x = x - 0.01 end; say('ramen 60', x)
end)
case('050', function()
  start{hand = {'H_9+m_mult', 'D_9+m_glass', 'S_K', 'S_9', 'C_9', 'H_2+m_stone', 'D_2+m_stone', 'S_K+m_stone'}}
  say('rank order', fronts()); say('score', play(1, 2))
  for _, s in ipairs{'suit desc', 'desc'} do
    start{hand = {'S_K+m_stone', 'H_K+m_stone', 'C_2+m_stone', 'D_A+m_stone', 'S_2+m_stone', 'H_2', 'D_2', 'S_K'}}
    G.hand:sort(s)
    local out = {}
    for i, c in ipairs(G.hand.cards) do out[i] = M.fronts({c})..(c.config.center.key == 'm_stone' and '*' or '') end
    say(s, table.concat(out, ' '))
  end
end)
case('051', function()
  start{jokers = {'j_dna', 'j_raised_fist'}, hand = {'S_Q', 'H_K+m_steel', 'C_2', 'D_2', 'S_2', 'H_2', 'S_3', 'H_3'}}
  play(1); say('dna copy goes last', fronts())
end)
case('052', function()
  start{challenge = 'c_double_nothing_1', blind = 'bl_psychic', hand = with('S_7', 'H_7')}
  say('id ok', play(1, 2), hand[1].ability.perma_debuff, hand[2].ability.perma_debuff)
end)
case('053', function()
  local names = {}
  for k, b in pairs(G.P_BLINDS) do if b.boss then names[#names+1] = k end end
  table.sort(names)
  for _, b in ipairs(names) do
    start{blind = b, jokers = {'j_matador'}, dollars = 100, hand = {'S_7', 'H_7', 'C_K', 'D_K', 'S_9', 'H_2', 'C_3', 'D_4'}}
    local a = {}
    for i = 1, 5 do if hand[i] and not hand[i].highlighted and #G.hand.highlighted < 5 then a[#a+1] = i end end
    G.GAME.current_round.hands_left = 4
    play(unpack(a)); say(b, G.GAME.dollars)
  end
end)
case('054', function()
  start{blind = 'bl_hook', jokers = {'j_green_joker'}, hand = with('S_7')}
  J[1].mult = 5; play(1); say('green', J[1].mult)
  start{blind = 'bl_hook', jokers = {'j_ramen'}, hand = with('S_7')}
  play(1); say('ramen', J[1].x_mult)
  start{blind = 'bl_hook', jokers = {'j_faceless'}, hand = with('S_7'), dollars = 0}
  play(1); say('left', #G.hand.cards)
  for n = 2, 3 do
    start{blind = 'bl_hook', jokers = {'j_trading', 'j_burnt'}, hand = with('S_7+Purple', 'S_9+Purple', 'S_T+Purple'), dollars = 0, before = function() G.hand:change_size(n - 8) end}
    local p = #G.playing_cards
    play(1); say('trading, '..(n - 1)..' held', G.GAME.dollars, p - #G.playing_cards, #G.consumeables.cards, G.GAME.hands['High Card'].level)
  end
end)
case('055', function()
  local function played(t) for k, v in pairs(t) do G.GAME.hands[k].played = v end end
  start{select = true}
  say('at start', G.GAME.current_round.most_played_poker_hand)
  local NAMES = {'Flush Five', 'Flush House', 'Five of a Kind', 'Straight Flush', 'Four of a Kind', 'Full House', 'Flush', 'Straight', 'Three of a Kind', 'Two Pair', 'Pair', 'High Card'}
  local order = {}
  for _, k in ipairs(NAMES) do order[#order+1] = k..'='..tostring(G.GAME.hands[k].order) end
  say('order field', table.concat(order, ' '))
  for i = 1, #NAMES do for j = i + 1, #NAMES do
    start{seed = 'OX', blind = 'bl_wall', hand = with('S_7')}
    for _, k in ipairs(NAMES) do G.GAME.hands[k].played = 0 end
    G.GAME.hands[NAMES[i]].played, G.GAME.hands[NAMES[j]].played = 9, 9
    G.GAME.chips = 1e9; play(1)
    if i == 11 or j == 12 and i > 8 or i == 1 and j == 2 then say(NAMES[i]..' / '..NAMES[j], G.GAME.current_round.most_played_poker_hand) end
    if G.GAME.current_round.most_played_poker_hand ~= NAMES[j] and not (NAMES[j] == 'High Card') then say('NOT THE LOWER', NAMES[i], NAMES[j]) end
  end if i == 1 then break end end
end)
case('056', function()
  start{challenge = 'c_xray_1', blind = 'bl_wall', jokers = {'j_luchador'}}
  local function down() local n = 0; for _, c in ipairs(G.hand.cards) do if c.facing == 'back' then n = n + 1 end end; return n end
  local a = down(); sell(1); say('xray, wall', a, down())
  start{challenge = 'c_xray_1', blind = 'bl_house', jokers = {'j_luchador'}}
  a = down(); sell(1); say('xray, house', a, down())
end)
case('057', function()
  for _, b in ipairs{'bl_wall', 'bl_final_vessel', 'bl_water', 'bl_needle', 'bl_manacle'} do
    for n = 1, 3 do
      local js = {}; for i = 1, n do js[i] = 'j_chicot' end
      start{blind = b, jokers = js, keep_chips = true}
      say(b..' x'..n, G.GAME.blind.chips, G.hand.config.card_limit, counts())
    end
  end
  start{blind = 'bl_wall', keep_chips = true, late = {'j_chicot', 'j_chicot'}}; say('wall, two late', G.GAME.blind.chips)
end)
case('058', function()
  start{blind = 'bl_wall', keep_chips = true, hand = with('S_7')}
  G.GAME.chips = 700; own('j_chicot'); say('chicot at 700 of 1200', M.state_name())
  start{blind = 'bl_hook', keep_chips = true, hand = with('S_7')}
  G.GAME.chips = 700; own('j_chicot'); say('hook, 700 of 600', M.state_name())
end)
case('059', function()
  start{blind = 'bl_final_bell', hand = {}}
  local forced; for i, c in ipairs(G.hand.cards) do hand[i] = c; if c.ability.forced_selection then forced = i end end
  local other = forced == 1 and 2 or 1
  use('c_magician', other); say('magician', #G.hand.highlighted, G.hand.highlighted[1] == hand[forced], hand[forced].config.center.key, hand[other].config.center.key)
end)
case('060', function()
  start{}
  use('c_hermit'); say('last', G.GAME.last_tarot_planet)
  use('c_fool'); say('after fool', G.GAME.last_tarot_planet, G.consumeables.cards[1].config.center.key)
  local f = own('c_fool'); say('fool after fool usable', tostring(f:can_use_consumeable()))
end)
case('061', function()
  start{consumables = {'c_hermit', 'c_hermit'}}
  G.GAME.last_tarot_planet = 'c_hermit'
  for _, k in ipairs{'c_emperor', 'c_high_priestess', 'c_fool'} do
    local c = create_card('Tarot', G.play, nil, nil, nil, nil, k); say(k..' outside, full', tostring(c:can_use_consumeable(true, true))); c:remove()
  end
  start{consumables = {'c_hermit', 'c_emperor'}}; say('emperor in inventory, full', tostring(G.consumeables.cards[2]:can_use_consumeable()))
end)
case('062', function()
  start{}; local c = own('c_wheel_of_fortune'); say('no jokers', tostring(c:can_use_consumeable()))
  start{jokers = {'j_joker+foil'}}; c = own('c_wheel_of_fortune'); say('all editions', tostring(c:can_use_consumeable()))
  start{jokers = {'j_joker+foil', 'j_egg'}}; c = own('c_wheel_of_fortune'); say('one without', tostring(c:can_use_consumeable()))
end)
case('063', function()
  start{hand = with('S_7')}; hand[1]:flip(); use('c_cryptid', 1)
  local n = 0; for _, c in ipairs(G.hand.cards) do if c.facing == 'back' then n = n + 1 end end
  say('cryptid', n, #G.hand.cards)
  start{hand = with('S_7')}
  local l, r = 1, 1; for i = 1, 8 do if hand[i].T.x < hand[l].T.x then l = i end; if hand[i].T.x > hand[r].T.x then r = i end end
  hand[r]:flip(); use('c_death', l, r); say('death', hand[l].facing, hand[r].facing)
end)
case('066', function()
  start{select = true}
  for s = 1, 3 do
    G.GAME.modifiers.scaling = s
    local o = {}; for a = 34, 41 do o[#o+1] = a..'='..('%.17g'):format(get_blind_amount(a)) end
    say('scaling '..s, table.concat(o, ' '))
  end
  local nan = 0/0; say('nan', 1e308 - nan >= 0, tostring(1e308/nan >= 0.25))
end)

for _, c in ipairs(cases) do
  if not next(only) or only[c[1]] then
    io.write(c[1], '\n')
    local ok, err = xpcall(c[2], debug.traceback)
    if not ok then io.write('  ERROR ', err:sub(1, 330), '\n') end
    io.flush()
  end
end
