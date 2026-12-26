-- Structural check + independent RNG replay of golden files (does not load the game).
-- Usage: luajit check_golden.lua FILE...
local dir = arg[0]:match('^(.*[/\\])') or ''
local json = dofile(dir..'json.lua')

local function hash(s)
  local n = 1
  for i = #s, 1, -1 do n = ((1.1239285023/n)*s:byte(i)*math.pi + math.pi*i) % 1 end
  return n
end

local want = {
  base = {run_start = 1, round_start = 24, round_end = 24, shop = 23, reroll = 69, pack = 46, blind_select = 23, blind_skip = 0},
  skip = {run_start = 1, round_start = 8, round_end = 8, shop = 7, reroll = 21, pack = 14, blind_select = 7, blind_skip = 16},
}
local calls, lines = 0, 0
for _, path in ipairs(arg) do
  local count, antes, st, hashed, seed, variant = {tag_pack = 0}, {}, {}, nil, nil, nil
  for line in io.lines(path) do
    lines = lines + 1
    local where = path..':'..lines
    assert(not line:find('null', 1, true) and not line:find('"?"', 1, true) and not line:find('$object', 1, true), 'hole in '..where)
    local e = json.decode(line)
    if e.ev == 'run_start' then
      seed, variant, hashed = e.seed, e.variant, hash(e.seed)
      assert(hashed == e.hashed_seed, 'hashed_seed '..where)
      assert(path:find(('%s_%s_s%d%s.jsonl'):format(seed, e.deck, e.stake, variant == 'skip' and '_skip' or ''), 1, true), 'file name '..where)
    end
    count[e.ev] = (count[e.ev] or 0) + 1
    if e.ev == 'round_start' then antes[e.ante] = (antes[e.ante] or 0) + 1 end
    if e.ev == 'shop' then
      if count.shop == 1 then assert(e.boosters[1].key:find('^p_buffoon_normal_[12]$'), 'first pack '..where) end
      assert(#e.jokers >= 2 and #e.boosters == 2, 'shop '..where)
    end
    for i, r in ipairs(e.rng) do
      calls = calls + 1
      local at = where..' rng '..i..' '..r.k
      st[r.k] = math.abs(tonumber(string.format('%.13f', (2.134453429141 + (st[r.k] or hash(r.k..seed))*1.72431234) % 1)))
      local s = (st[r.k] + hashed)/2
      -- a key whose hash hits 0 is NaN from then on (erratic7LB2WVPK: 52 equal cards), logged as "nan"
      assert(s == r.s or (s ~= s and r.s == 'nan'), 'seed value '..at)
      math.randomseed(s)
      if r.op == 'random' then assert((r.min and math.random(r.min, r.max) or not r.min and math.random()) == r.r, 'random '..at)
      elseif r.op == 'element' then
        assert(math.random(r.n) == r.p, 'element '..at)
      else assert(r.op == 'shuffle', 'unconsumed seed '..at) end
    end
  end
  for ev, n in pairs(want[variant]) do assert((count[ev] or 0) == n, path..': '..ev..' '..(count[ev] or 0)..' != '..n) end
  for a = 1, 8 do assert(antes[a] == (variant == 'base' and 3 or 1), path..': ante '..a) end
end
assert(#arg > 0, 'no files')
io.write('ok ', #arg, ' files, ', lines, ' events, ', calls, ' rng calls replayed\n')
