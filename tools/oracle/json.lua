-- Minimal JSON for the oracle. Object keys are sorted so output is byte-deterministic.
local json = {null = setmetatable({}, {__tostring = function() return 'null' end})}

local esc = {['"'] = '\\"', ['\\'] = '\\\\', ['\n'] = '\\n', ['\r'] = '\\r', ['\t'] = '\\t'}
local function str(s)
  return '"'..s:gsub('[%c"\\]', function(c) return esc[c] or string.format('\\u%04x', c:byte()) end)..'"'
end

local function num(x)
  if x ~= x then return '"nan"' elseif x == math.huge then return '"inf"' elseif x == -math.huge then return '"-inf"' end
  if x == math.floor(x) and math.abs(x) < 2^53 then return string.format('%d', x) end
  return string.format('%.17g', x)
end

local MAX_DEPTH = 12
-- describe(t) may return a replacement for engine objects (Card, UIBox, ...)
function json.encode(v, describe, depth)
  depth = depth or 0
  local t = type(v)
  if v == nil or v == json.null then return 'null'
  elseif t == 'boolean' then return tostring(v)
  elseif t == 'number' then return num(v)
  elseif t == 'string' then return str(v)
  elseif t ~= 'table' then return str('$'..t) end
  if describe then
    local d = describe(v)
    if d ~= nil then return json.encode(d, nil, depth) end
  end
  if depth > MAX_DEPTH then return '"$deep"' end
  local out, n = {}, v.n
  if type(n) ~= 'number' or getmetatable(v) ~= json.list then n = #v end
  if getmetatable(v) == json.map and next(v) == nil then return '{}' end
  if n > 0 or next(v) == nil or getmetatable(v) == json.list then
    for i = 1, n do out[i] = json.encode(v[i], describe, depth + 1) end
    return '['..table.concat(out, ',')..']'
  end
  local keys = {}
  for k in pairs(v) do keys[#keys+1] = k end
  table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
  for i, k in ipairs(keys) do out[i] = str(tostring(k))..':'..json.encode(v[k], describe, depth + 1) end
  return '{'..table.concat(out, ',')..'}'
end

-- An array of known length that may contain nils
json.list = {}
json.map = {} -- metatable for an object that stays {} when empty
function json.pack(...) return setmetatable({n = select('#', ...), ...}, json.list) end

function json.decode(s)
  local pos = 1
  local value
  local function fail(what) error('bad JSON at '..pos..': expected '..what, 0) end
  local function ws() pos = s:find('[^ \t\r\n]', pos) or #s + 1 end
  local unesc = {b = '\b', f = '\f', n = '\n', r = '\r', t = '\t', ['"'] = '"', ['\\'] = '\\', ['/'] = '/'}
  local function string_()
    local out = {}
    pos = pos + 1
    while true do
      local a, b, chunk, c = s:find('^([^"\\]*)(["\\])', pos)
      if not a then fail('closing quote') end
      out[#out+1] = chunk
      pos = b + 1
      if c == '"' then return table.concat(out) end
      local e = s:sub(pos, pos)
      if e == 'u' then
        local code = tonumber(s:match('^%x%x%x%x', pos + 1) or fail('4 hex digits'), 16)
        if code > 127 then error('only ASCII \\u escapes are supported', 0) end
        out[#out+1] = string.char(code); pos = pos + 5
      else out[#out+1] = unesc[e] or fail('escape'); pos = pos + 1 end
    end
  end
  function value()
    ws()
    local c = s:sub(pos, pos)
    if c == '"' then return string_() end
    if c == '{' then
      local r = {}
      pos = pos + 1; ws()
      if s:sub(pos, pos) == '}' then pos = pos + 1; return r end
      while true do
        ws(); if s:sub(pos, pos) ~= '"' then fail('key') end
        local k = string_()
        ws(); if s:sub(pos, pos) ~= ':' then fail(':') end
        pos = pos + 1; r[k] = value(); ws()
        local d = s:sub(pos, pos); pos = pos + 1
        if d == '}' then return r elseif d ~= ',' then fail(', or }') end
      end
    end
    if c == '[' then
      local r = setmetatable({n = 0}, json.list)
      pos = pos + 1; ws()
      if s:sub(pos, pos) == ']' then pos = pos + 1; return r end
      while true do
        r.n = r.n + 1; r[r.n] = value(); ws()
        local d = s:sub(pos, pos); pos = pos + 1
        if d == ']' then return r elseif d ~= ',' then fail(', or ]') end
      end
    end
    for lit, v in pairs({['true'] = true, ['false'] = false, null = json.null}) do
      if s:sub(pos, pos + #lit - 1) == lit then pos = pos + #lit; return v end
    end
    local n = s:match('^-?%d+%.?%d*[eE]?[+-]?%d*', pos) or fail('value')
    pos = pos + #n
    return tonumber(n) or fail('number')
  end
  local v = value(); ws()
  if pos <= #s then fail('end of input') end
  return v
end

return json
