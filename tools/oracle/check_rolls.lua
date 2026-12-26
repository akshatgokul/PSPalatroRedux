-- Independent check of golden_rolls files (does not load the game): replays every roll from key_state,
-- then compares rolls with outcomes. Usage: luajit check_rolls.lua FILE...
local dir = arg[0]:match('^(.*[/\\])') or ''
local json = dofile(dir..'json.lua')

local function hash(s)
  local n = 1
  for i = #s, 1, -1 do n = ((1.1239285023/n)*s:byte(i)*math.pi + math.pi*i) % 1 end
  return n
end
local function count_keys(t) local n = 0; for _ in pairs(t) do n = n + 1 end; return n end
local function seal(r) return r > .75 and 'Red' or r > .5 and 'Blue' or r > .25 and 'Gold' or 'Purple' end
local function edition(r, rate, no_negative)
  return r > 1 - .003 and not no_negative and 'negative' or r > 1 - .006*rate and 'polychrome'
    or r > 1 - .02*rate and 'holo' or r > 1 - .04*rate and 'foil' or nil
end
local function has(card, word) return (card..'+'):find('+'..word..'+', 1, true) end
local function id(card) return tonumber(card:match('^%d+')) end
local function ids_sorted(cards) local t = {}; for i, c in ipairs(cards) do t[i] = id(c) end; table.sort(t); return t end

local lines, rolls, facts = 0, 0, 0
for _, path in ipairs(arg) do
  local seeds, branches, oops_hit, chance = {}, {}, false, nil
  local site = path:match('([%w_]+)%.jsonl$')
  for line in io.lines(path) do
    lines = lines + 1
    local e = json.decode(line)
    local where = ('%s case %s seed %s'):format(path, e.case, e.seed)
    local function fact(ok, what) facts = facts + 1; if not ok then error(what..': '..where, 0) end end
    fact(e.site == site, 'site name')
    assert(not line:find('$object', 1, true) and not line:find('"?"', 1, true), 'hole: '..where)
    seeds[e.seed] = true
    if e.branch then branches[e.branch] = true end

    -- 1. replay
    local st, hashed, first, hits = {}, hash(e.seed), nil, 0
    for k, v in pairs(e.key_state) do st[k] = v end
    for i, r in ipairs(e.rng) do
      rolls = rolls + 1
      local at = ' at rng '..i..' '..r.k
      st[r.k] = math.abs(tonumber(string.format('%.13f', (2.134453429141 + (st[r.k] or hash(r.k..e.seed))*1.72431234) % 1)))
      local s = (st[r.k] + hashed)/2
      fact(s == r.s or s ~= s and r.s == 'nan', 'seed'..at)
      math.randomseed(s)
      if r.op == 'random' then
        fact((r.min and math.random(r.min, r.max) or not r.min and math.random()) == r.r, 'random'..at)
      elseif r.op == 'element' then fact(math.random(r.n) == r.p, 'element'..at)
      else
        fact(r.op == 'shuffle', 'unconsumed seed'..at)
        local t = {}
        for j = 1, r.n do t[j] = j end
        for j = r.n, 2, -1 do local x = math.random(j); t[j], t[x] = t[x], t[j] end
        for j = 1, r.n do fact(t[j] == r.pos[j], 'shuffle'..at) end
      end
      local ch = e.chance
      if ch and ch.key == r.k and r.op == 'random' and not (ch.first and first) then
        local hit = r.r < (ch.fixed and 1 or e.before.probability)/ch.odds
        if first == nil then first = hit end
        if hit then hits = hits + 1 end
      end
    end

    -- 2. chance rolls against what the game was seen to do
    if e.chance then
      chance = e.chance
      fact(hits == e.chance.hits, 'hits: '..hits..' rolled, '..e.chance.hits..' observed')
      if e.branch then fact(first == (e.branch == 'hit'), 'branch label') end
      if e.branch == 'hit' and e.before.probability == 2 then oops_hit = true end
      if e.case:find('no_roll$') then fact(first == nil, 'should not roll') end
    end

    -- diff must be exactly the difference between before and after
    if e.before then
      local function cards(state)
        local t = {}
        for _, a in ipairs{'deck', 'hand', 'discard', 'play', 'jokers', 'consumables'} do
          for _, c in ipairs(state[a] or e.before[a]) do t[id(c)] = c end
        end
        return t
      end
      local b, a, want = cards(e.before), cards(e.after), {}
      for k, c in pairs(b) do if a[k] ~= c then want[a[k] and c..' > '..a[k] or '-'..c] = true end end
      for k, c in pairs(a) do if not b[k] then want['+'..c] = true end end
      local n = 0
      for list, sign in pairs{destroyed = '-', created = '+', modified = ''} do
        for _, c in ipairs(e.diff[list]) do n = n + 1; fact(want[sign..c], 'diff '..list..' '..c) end
      end
      fact(n == count_keys(want), 'diff is incomplete')
    end
    if site == 'glass' or site == 'gros_michel' or site == 'cavendish' then
      local n = 0
      for _, c in ipairs(e.diff.destroyed) do if c:find(site == 'glass' and '+m_glass' or ':j_'..site, 1, true) then n = n + 1 end end
      fact(n == hits, site..' destroyed')
    elseif site == 'wheel_of_fortune' and #e.rng == 3 then
      local r = e.rng[3].r
      fact(id(e.diff.modified[1]) == e.rng[2].id, 'wheel joker')
      fact(has(e.diff.modified[1]:match('> (.*)'), r > .85 and 'polychrome' or r > .5 and 'holo' or 'foil'), 'wheel edition')
    end

    -- 3. chosen things against the resulting cards
    local jokers, n_joker, made = {}, 0, 0
    for _, f in ipairs(e.effects) do if f.kind == 'create_card' and f.type == 'Joker' then jokers[#jokers+1] = f.card end end
    local rate = e.before and e.before.rates.edition or 1
    for _, r in ipairs(e.rng) do
      if r.k:find('^etperpoll') or r.k:find('^packetper') then -- the joker itself may not allow the sticker, so only the stickers seen are checked
        local card = assert(jokers[n_joker + 1], where)
        fact(not has(card, 'eternal') or e.stake >= 4 and r.r > .7, 'eternal')
        fact(not has(card, 'perishable') or e.stake >= 7 and r.r > .4 and r.r <= .7, 'perishable')
        fact(e.stake >= 8 or not has(card, 'rental'), 'rental stake')
      elseif r.k:find('^ssjr') or r.k:find('^packssjr') then
        fact((has(jokers[n_joker + 1], 'rental') ~= nil) == (r.r > .7), 'rental')
      elseif r.k:find('^edi') then
        n_joker = n_joker + 1
        local want, card = edition(r.r, rate), assert(jokers[n_joker], where)
        for _, w in ipairs{'negative', 'polychrome', 'holo', 'foil'} do fact((has(card, w) ~= nil) == (w == want), 'joker edition') end
      elseif r.k == 'certsl' then
        fact(e.diff.created, 'certificate')
        local found = false
        for _, c in ipairs(e.diff.created) do found = found or has(c, seal(r.r)) ~= nil end
        fact(found, 'certificate seal')
      elseif r.k == 'aura' then
        fact(has(e.diff.modified[1], r.r > .85 and 'polychrome' or r.r > .5 and 'holo' or 'foil'), 'aura edition')
      elseif r.k == 'sigil' or r.k == 'ouija' then
        for _, c in ipairs(e.after.hand) do fact(c:match(r.k == 'sigil' and ':(.)_' or '_(.)') == r.v, r.k) end
      elseif r.k == 'random_destroy' then
        fact(ids_sorted(e.before.hand)[r.p] == r.id, 'random_destroy pick')
        fact(id(e.diff.destroyed[1]) == r.id or id(e.diff.destroyed[2]) == r.id, 'random_destroy result')
      elseif r.k == 'spe_card' then
        made = made + 1
        fact(has(e.diff.created[made], r.v), 'spectral enhancement')
      elseif r.k == 'immolate' then
        local sorted, gone = ids_sorted(e.before.hand), {}
        for _, c in ipairs(e.diff.destroyed) do gone[id(c)] = true end
        for j = 1, 5 do fact(gone[sorted[r.pos[j]]], 'immolate') end
      elseif r.k:find('^nr%d') and site == 'round_start' then
        fact(r.n == #e.before.deck, 'deck size')
      end
    end
    if site == 'misprint' then
      local n = 0
      for _, f in ipairs(e.effects) do if f.mult_mod then n = n + 1; fact(f.mult_mod == e.rng[n].r, 'misprint') end end
      fact(n == #e.rng, 'misprint count')
    end
  end
  assert(count_keys(seeds) >= 5, path..': fewer than 5 seeds')
  if chance then
    assert(branches.hit and branches.miss, path..': a branch is missing')
    assert(oops_hit or chance.fixed, path..': no Oops! hit')
  end
end
assert(#arg > 0, 'no files')
io.write('ok ', #arg, ' files, ', lines, ' cases, ', rolls, ' rolls replayed, ', facts, ' facts checked\n')
