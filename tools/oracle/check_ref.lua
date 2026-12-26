-- Replays every line of tests/parity/ref.txt through the functions loaded from the real
-- misc_functions.lua. Usage: luajit check_ref.lua path/to/ref.txt
local dir = arg[0]:match('^(.*[/\\])') or ''
local M = assert(loadfile(dir..'engine.lua'))(dir)
for name, fn in pairs(M.real) do
  local where = debug.getinfo(fn, 'S').source
  assert(where == (name:find('^random') and '=[C]' or '@'..M.src..'/functions/misc_functions.lua'), name..' comes from '..where)
end
local function f(x) return string.format('%.17g', x) end
local n, seen, seeded = 0, {}, nil
for line in io.lines((assert(arg[1], 'usage: check_ref.lua ref.txt'))) do
  line = line:gsub('\r$', '')
  local w = {}
  for x in line:gmatch('[^\t]+') do w[#w+1] = x end
  local got
  if w[1] == 'SEED' then
    G.GAME.pseudorandom = {seed = w[2], hashed_seed = pseudohash(w[2])}
    got = {'SEED', w[2], f(G.GAME.pseudorandom.hashed_seed)}
  elseif w[1] == 'PS' then
    seeded = pseudoseed(w[2])
    got = {'PS', w[2], f(seeded)}
  elseif w[1] == 'RF' then
    got = {'RF', f(pseudorandom(seeded)), math.random(1, 100), math.random(7)}
  elseif w[1] == 'SH' then
    local l = {}
    for i = 1, 52 do l[i] = {i} end -- the real function indexes its elements
    pseudoshuffle(l, pseudoseed('shuffle1'))
    for i = 1, 52 do l[i] = l[i][1] end
    got = {'SH', table.concat(l, ',')}
  elseif w[1] == 'RS' then
    math.randomseed(tonumber(w[2]))
    got = {'RS', w[2], f(math.random()), math.random(1000000), math.random(-5, 5)}
  else error('unknown line: '..line) end
  got = table.concat(got, '\t')
  assert(got == line, 'MISMATCH\nref '..line..'\ngot '..got)
  n = n + 1; seen[w[1]] = (seen[w[1]] or 0) + 1
end
assert(n > 0, 'empty reference')
io.write('ok ', n, ' lines:')
for _, k in ipairs{'SEED', 'PS', 'RF', 'SH', 'RS'} do io.write(' ', k, '=', seen[k] or 0) end
io.write('\n')
