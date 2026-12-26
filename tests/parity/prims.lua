-- Reference for the numeric core: uses the REAL Balatro functions (verbatim copy).
-- run: luajit prims.lua > prims_ref.txt
local G = {GAME={pseudorandom={}}}
function pseudohash(str)
    local num = 1
    for i=#str, 1, -1 do
        num = ((1.1239285023/num)*string.byte(str, i)*math.pi + math.pi*i)%1
    end
    return num
end
function pseudoseed(key)
  if key == 'seed' then return math.random() end
  if not G.GAME.pseudorandom[key] then
    G.GAME.pseudorandom[key] = pseudohash(key..(G.GAME.pseudorandom.seed or ''))
  end
  G.GAME.pseudorandom[key] = math.abs(tonumber(string.format("%.13f", (2.134453429141+G.GAME.pseudorandom[key]*1.72431234)%1)))
  return (G.GAME.pseudorandom[key] + (G.GAME.pseudorandom.hashed_seed or 0))/2
end
function pseudorandom(seed, min, max)
  if type(seed) == 'string' then seed = pseudoseed(seed) end
  math.randomseed(seed)
  if min and max then return math.random(min, max) else return math.random() end
end
function pseudoshuffle(list, seed)
  if seed then math.randomseed(seed) end
  for i = #list, 2, -1 do local j = math.random(i); list[i], list[j] = list[j], list[i] end
end
local function f(x) return string.format("%.17g", x) end
local seeds = {"TUTORIAL","ABCD1234","7LB2WVPK","11111111","ZZZZZZZZ","TESTSEED","5N6DLPZW","A"}
local keys = {"Joker1","Joker1sho1","Joker2","shuffle1","boss","cdt1","rarity1sho","edisho1","Voucher1","Tag1","stdset1","front","lucky_mult","misprint","soul_Tarot1","Planet1ar1","Tarotbuf1","lucky_money","erratic","Joker1buf1","seed"}
for _, s in ipairs(seeds) do
  G.GAME.pseudorandom = {seed = s}
  G.GAME.pseudorandom.hashed_seed = pseudohash(s)
  print("SEED", s, f(G.GAME.pseudorandom.hashed_seed))
  for _, k in ipairs(keys) do
    for rep = 1, 3 do
      local sd = pseudoseed(k)
      print("PS", k, f(sd))
      math.randomseed(sd)
      print("RF", f(math.random()), math.random(1,100), math.random(7))
    end
  end
  local l = {} for i=1,52 do l[i]=i end
  pseudoshuffle(l, pseudoseed('shuffle'..1))
  print("SH", table.concat(l, ","))
end
for _, x in ipairs{0, 1, 0.5, 123.456, 1e-9, 0.123456789012345, 3.14159, 1e6, -7.5} do
  math.randomseed(x)
  print("RS", f(x), f(math.random()), math.random(1000000), math.random(-5, 5))
end
