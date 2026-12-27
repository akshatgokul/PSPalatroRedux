-- What the game does with money, prices, rerolls and tags: BALATRO_SRC=... luajit shop_cases.lua
-- Prints "case: values". tests/test_shop.c holds the same numbers for the port.
local dir = arg[0]:match('^(.*[/\\])') or ''
local M = assert(loadfile(dir..'engine.lua'))(dir)
local act = M.act
local only = arg[1]

local function shop(deck, challenge, before)
  M.start_run('SHOPCASE', deck or 'b_red', 1, nil, challenge)
  if before then before() end
  act.select_blind()
  act.win_blind()
  act.cash_out()
end
local function give(kind, key, edition)
  local area = kind == 'Joker' and G.jokers or G.consumeables
  local c = create_card(kind, area, nil, nil, true, nil, key)
  if edition then c:set_edition(edition, true, true) else c:set_edition(nil) end
  c:set_cost()
  c:add_to_deck()
  area:emplace(c)
  M.settle()
  return c
end
local function offer(kind, key, edition) -- a chosen card on sale
  local c = create_card(kind, G.shop_jokers, nil, nil, true, nil, key)
  c:set_edition(edition, true, true)
  c:set_cost()
  G.shop_jokers:emplace(c)
  M.settle()
  return c
end
local function buy(c, id)
  G.FUNCS.buy_from_shop{config = {ref_table = c, id = id}}
  M.settle()
end
local function redeem(key)
  local c = Card(G.shop_vouchers.T.x, G.shop_vouchers.T.y, G.CARD_W, G.CARD_H, G.P_CARDS.empty, G.P_CENTERS[key])
  c.shop_voucher = false
  G.shop_vouchers:emplace(c)
  c:redeem()
  M.settle()
  c:remove()
end
local function button(f, c) -- what the button callback leaves: nil when refused
  local e = {config = {ref_table = c}, UIBox = {alignment = {offset = {}}, states = {}}}
  G.FUNCS[f](e)
  return e.config.button and 'yes' or 'no'
end
local function inflation() for _, c in ipairs(G.CHALLENGES) do if c.id == 'c_inflation_1' then return c end end end
local function cost() return G.GAME.current_round.reroll_cost end
local function rerolls(n) local r = {cost()}; for i = 1, n do act.reroll(); r[#r+1] = cost() end; return unpack(r) end
local function case(name, f)
  if only and only ~= name then return end
  local ok, err = xpcall(function() io.write(name, ':'); for _, v in ipairs{f()} do io.write(' ', tostring(v)) end; io.write('\n') end, debug.traceback)
  if not ok then io.write(' ERROR ', err, '\n') end
end

case('debt_free_goods', function()
  shop()
  local j = offer('Joker', 'j_joker'); local p = G.shop_booster.cards[1]
  G.GAME.dollars = -1
  local paid, pack = button('can_buy', j), button('can_open', p)
  j.cost, p.cost = 0, 0
  G.GAME.current_round.reroll_cost = 0
  return paid, pack, button('can_buy', j), button('can_open', p), button('can_reroll')
end)
case('credit_card_limit', function()
  shop()
  local r = {}
  for i = 1, 2 do give('Joker', 'j_credit_card'); r[i] = G.GAME.bankrupt_at end
  G.jokers.cards[1]:set_debuff(true); r[3] = G.GAME.bankrupt_at
  return unpack(r)
end)
case('chaos_owned', function() shop(nil, nil, function() give('Joker', 'j_chaos') end); return rerolls(3) end)
case('chaos_bought_after_paid', function()
  shop(); G.GAME.dollars = 100
  act.reroll(); local before = cost()
  give('Joker', 'j_chaos')
  return before, rerolls(2)
end)
case('chaos_sold_unused', function()
  shop(nil, nil, function() give('Joker', 'j_chaos') end)
  local before = cost(); G.jokers.cards[1]:sell_card(); M.settle()
  return before, cost()
end)
case('d6_then_surplus', function()
  shop(nil, nil, function() add_tag(Tag('tag_d_six')) end); G.GAME.dollars = 100
  act.reroll(); act.reroll()
  local before = cost(); redeem('v_reroll_surplus')
  return before, rerolls(1)
end)
case('surplus_then_reroll', function() shop(); redeem('v_reroll_surplus'); return rerolls(1) end)
case('buy_and_use_inflation', function()
  shop(nil, inflation())
  G.GAME.dollars = 100
  buy(offer('Planet', 'c_pluto'), 'buy_and_use')
  return G.GAME.inflation, G.GAME.dollars
end)
case('tag_pack_inflation', function()
  M.start_run('SHOPCASE', 'b_red', 1, nil, inflation())
  add_tag(Tag('tag_charm'))
  act.skip_blind()
  return M.state_name(), G.GAME.inflation
end)
case('inflation_129', function()
  shop(); G.GAME.modifiers.inflation = true; G.GAME.dollars = 1e6
  for i = 1, 129 do buy(offer('Planet', 'c_pluto'), 'buy_and_use') end
  return G.GAME.inflation, offer('Joker', 'j_joker').cost
end)
case('consumable_sell', function() -- normal, Negative; Clearance; one inflation step; Astronomer
  shop(); G.consumeables.config.card_limit = 20
  local t, s, p = give('Tarot', 'c_fool'), give('Spectral', 'c_grim'), give('Planet', 'c_pluto')
  local nt, np = give('Tarot', 'c_fool', {negative = true}), give('Planet', 'c_pluto', {negative = true})
  local r = {}
  local function all() for _, c in ipairs{t, s, p, nt, np} do c:set_cost(); r[#r+1] = c.sell_cost end r[#r+1] = '|' end
  all()
  redeem('v_clearance_sale'); all()
  G.GAME.discount_percent = 50; all()
  G.GAME.discount_percent = 0; G.GAME.inflation = 1; all()
  G.GAME.inflation = 0; give('Joker', 'j_astronomer'); all()
  return unpack(r)
end)
case('negative_space', function() -- jokers held, limit, Negative on sale fits?
  shop(); local n = offer('Joker', 'j_joker', {negative = true}); local r = {}
  for _, limit in ipairs{0, 1, 2} do
    while #G.jokers.cards < 2 do give('Joker', 'j_joker') end
    G.jokers.config.card_limit = limit
    r[#r+1] = tostring(G.FUNCS.check_for_buy_space(n)) -- 2 held
  end
  return unpack(r)
end)
case('overstock_after_buy', function()
  shop(); G.GAME.dollars = 100
  local kept = G.shop_jokers.cards[2]
  G.shop_jokers.cards[1]:remove()
  redeem('v_overstock_norm')
  return #G.shop_jokers.cards, G.shop_jokers.cards[1] == kept
end)
case('tag_voucher_clears_main', function()
  shop(nil, nil, function() add_tag(Tag('tag_voucher')) end); G.GAME.dollars = 100
  local n, main = #G.shop_vouchers.cards, G.GAME.current_round.voucher
  for _, c in ipairs(G.shop_vouchers.cards) do if c.config.center.key ~= main then c:redeem(); break end end
  M.settle()
  return n, tostring(G.GAME.current_round.voucher)
end)
case('glyph_floor', function() -- stored hands and discards, then what the next round gets
  shop()
  G.GAME.round_resets.hands, G.GAME.round_resets.discards = 1, 0
  redeem('v_hieroglyph'); redeem('v_petroglyph')
  local h, d = G.GAME.round_resets.hands, G.GAME.round_resets.discards
  act.leave_shop(); act.select_blind()
  return h, d, G.GAME.current_round.hands_left, G.GAME.current_round.discards_left
end)
case('boss_tag', function()
  M.start_run('SHOPCASE', 'b_red', 1)
  add_tag(Tag('tag_boss')); G.GAME.used_vouchers.v_directors_cut = true; G.GAME.dollars = 100
  act.skip_blind()
  return tostring(G.GAME.round_resets.boss_rerolled), G.GAME.dollars
end)
case('rare_tag_exhausted', function() -- all Rares held, then one missing: free offers, tags left
  local r = {}
  for keep = 0, 1 do
    shop(); G.jokers.config.card_limit = 99
    for i = 1, #G.P_JOKER_RARITY_POOLS[3] - keep do
      local c = create_card('Joker', G.jokers, nil, nil, true, nil, G.P_JOKER_RARITY_POOLS[3][i].key)
      c:add_to_deck(); G.jokers:emplace(c)
    end
    add_tag(Tag('tag_rare'))
    local c = create_card_for_shop(G.shop_jokers); G.shop_jokers:emplace(c)
    for _ = 1, 200 do G:update(0.05) end
    r[#r+1], r[#r+2] = c.cost == 0, #G.GAME.tags
  end
  return unpack(r)
end)
case('double_tags', function()
  M.start_run('SHOPCASE', 'b_red', 1)
  for i = 1, 39 do add_tag(Tag('tag_double')) end
  M.settle(); local held = #G.GAME.tags
  add_tag(Tag('tag_investment')); for i = 1, #G.GAME.tags do G.GAME.tags[i]:apply_to_run({type = 'tag_add', tag = G.GAME.tags[#G.GAME.tags]}) end
  M.settle()
  return held, #G.GAME.tags
end)
