-- Writes SITES.md: every RNG call site in the Lua source, classified, with proof from the golden files.
-- Usage: luajit sites.lua SRC_DIR GOLDEN_ROLLS_FILES... > SITES.md   (exit 1 if a site is missing or unproven)
-- Finding is by grep; `site_notes.lua` holds what a grep cannot know. A site counts as golden only when
-- some logged roll has its file:line in `at`.
local dir = arg[0]:match('^(.*[/\\])') or ''
local json = dofile(dir..'json.lua')
local src = arg[1]
local notes = dofile(dir..'site_notes.lua')
local FILES = {'back', 'blind', 'card', 'card_character', 'cardarea', 'challenges', 'conf', 'game', 'globals', 'main', 'tag',
  'engine/animatedsprite', 'engine/controller', 'engine/event', 'engine/http_manager', 'engine/moveable', 'engine/node',
  'engine/object', 'engine/particles', 'engine/profile', 'engine/save_manager', 'engine/sound_manager', 'engine/sprite',
  'engine/string_packer', 'engine/text', 'engine/ui', 'functions/UI_definitions', 'functions/button_callbacks',
  'functions/common_events', 'functions/misc_functions', 'functions/state_events', 'functions/test_functions'}
local DIRECT = {'pseudorandom%s*%(', 'pseudorandom_element%s*%(', 'pseudoseed%s*%(', 'pseudoshuffle%s*%(', ':shuffle%s*%(',
  'math%.random', 'random_string%s*%('}
local HELPERS = {'create_card', 'create_playing_card', 'create_card_for_shop', 'poll_edition', 'get_current_pool', 'get_pack',
  'get_next_voucher_key', 'get_next_tag_key', 'get_new_boss', 'reset_idol_card', 'reset_mail_rank', 'reset_ancient_card',
  'reset_castle_card', 'copy_card', 'stay_flipped'}

-- proof: "card.lua:944" -> golden file -> number of rolls
local proof = {}
for i = 2, #arg do
  local id = assert(arg[i]:match('([%w_]+)%.jsonl$'), arg[i])
  local h = assert(io.open(arg[i], 'rb'))
  for line in h:lines() do
    for _, r in ipairs(json.decode(line).rng) do
      for place in r.at:gmatch('[^>]+') do
        proof[place] = proof[place] or {}
        proof[place][id] = (proof[place][id] or 0) + 1
      end
    end
  end
  h:close()
end
local function proof_text(place)
  local list = {}
  for id, n in pairs(proof[place] or {}) do list[#list+1] = {id, n} end
  if #list == 0 then return nil end
  table.sort(list, function(a, b) return a[2] > b[2] or a[2] == b[2] and a[1] < b[1] end)
  -- the file named after what the site does is the interesting one; big flows share many sites
  local out = {}
  for i = 1, math.min(3, #list) do out[i] = list[i][1]..' ('..list[i][2]..')' end
  if #list > 3 then out[4] = '+'..(#list - 3)..' files' end
  return table.concat(out, ', ')
end

local function key_of(text) -- the argument of the outermost seeded call
  if text:find(':shuffle%s*%(') then return (text:match(':shuffle(%b())')) end
  local arg_ = text:match('pseudoseed%s*(%b())')
  if not arg_ and text:find('pseudorandom%s*%(') then arg_ = text:match('pseudorandom%s*(%b())') end
  return arg_ and arg_:sub(2, -2)
end
local function type_of(text)
  if text:find('shuffle') then return 'shuffle' end
  if text:find('pseudorandom_element') then return 'element' end
  if text:find('pseudorandom%([^,)]+,') then return 'int range' end
  return 'float'
end
local function cell(s) return (tostring(s):gsub('|', '\\|'):gsub('%s+', ' ')) end

local rows, missing, seen = {direct = {}, helper = {}}, {}, {}
for _, f in ipairs(FILES) do
  local name = f:match('[^/]+$')..'.lua'
  local h = io.open(src..'/'..f..'.lua', 'rb')
  if h then
    local fn, n = '(main chunk)', 0
    for text in h:lines() do
      n = n + 1
      local def = text:match('^%s*function%s+([%w_.:]+)') or text:match('^%s*(G%.FUNCS%.[%w_]+)%s*=%s*function')
      fn = def or fn
      local place = name..':'..n
      local code = text:gsub('%-%-.*$', '')
      local kind
      for _, p in ipairs(DIRECT) do if code:find(p) then kind = 'direct' end end
      if not kind then
        for _, p in ipairs(HELPERS) do if code:find('%f[%w_]'..p..'%s*%(') then kind = 'helper' end end
      end
      if kind then
        local note = notes[place]
        seen[place] = true
        local row = {place = place, fn = fn, text = text:match('^%s*(.-)%s*$'), proof = proof_text(place)}
        if text:match('^%s*function') then row.class = 'definition'
        elseif note then row.class, row.why, row.key = note.class or 'golden', note[1], note.key
        elseif text:find('play_sound') and not text:find('pseudo') then row.class, row.why = 'cosmetic', 'sound pitch or variant' end
        if row.class == 'golden' and not row.proof then row.bad = 'no roll logged at this line' end
        if row.class and row.class ~= 'golden' and row.class ~= 'definition' and row.proof then row.bad = 'classified '..row.class..' but it rolls' end
        if not row.class then row.bad = 'not classified' end
        if row.bad then missing[#missing+1] = place..'  '..row.bad..'  '..row.text end
        rows[kind][#rows[kind]+1] = row
      end
    end
    h:close()
  else missing[#missing+1] = 'cannot read '..f end
end
for place in pairs(notes) do
  if type(place) == 'string' and place:find('%.lua:') and not seen[place] then missing[#missing+1] = place..'  stale note: no call on this line' end
end
table.sort(missing)

local function w(...) io.write(table.concat({...}), "\n") end
local function summary(list, label)
  local c, done = {}, 0
  for _, r in ipairs(list) do if r.class and not r.bad then c[r.class] = (c[r.class] or 0) + 1; done = done + 1 end end
  local parts = {}
  for k, v in pairs(c) do parts[#parts+1] = v..' '..k end
  table.sort(parts)
  return ('%s: %d found / %d classified / %d missing (%s)'):format(label, #list, done, #list - done, table.concat(parts, ', '))
end
local direct, helper = summary(rows.direct, 'direct call lines'), summary(rows.helper, 'helper call lines')
w('# Every RNG call site in Balatro 1.0.1o')
w('')
w('Generated by `tools/oracle/sites.lua` (grep over the Lua source + `site_notes.lua`). Do not edit by hand.')
w('')
w('```'); w(direct); w(helper); w('```')
w('')
w('- **golden**: seeded roll, reproduced through the real function. "Proof" lists the golden files (in this folder) with the')
w('  number of rolls whose `at` field names this exact line; a golden row without proof fails the script.')
w('- **BLOCKED**: seeded, but the shipped game cannot reach it; the reason is given.')
w('- **no roll**: calls a helper in a way that never draws.')
w('- **cosmetic**: unseeded `math.random`, no effect on play. Every seeded roll reseeds first, so these never shift a roll.')
w('- **definition**: the function itself. **text**: only mentions the seed.')
w('')
local function table_(title, list, want)
  w('## '..title); w('')
  w('| Site | Function | Key | Type | Decides | Class | Proof |'); w('|---|---|---|---|---|---|---|')
  for _, r in ipairs(list) do
    if want(r) then
      w('| ', r.place, ' | ', cell(r.fn), ' | ', '`', cell(r.key or key_of(r.text) or '-'), '` | ', type_of(r.text), ' | ', cell(r.why or ''), ' | ',
        r.class or '?', ' | ', r.proof or '-', ' |')
    end
  end
  w('')
end
local function seeded(r) return r.class == 'golden' or r.class == 'BLOCKED' or not r.class end
table_('Seeded rolls', rows.direct, seeded)
w('## Calls to helpers that roll inside'); w('')
w('The keys these produce are in the Seeded rolls rows of `common_events.lua` and `cardarea.lua`; `append` is the key suffix.'); w('')
w('| Site | Function | Call | Decides | Class | Proof |'); w('|---|---|---|---|---|---|')
for _, r in ipairs(rows.helper) do
  if r.class ~= 'definition' then
    w('| ', r.place, ' | ', cell(r.fn), ' | `', cell(#r.text > 170 and r.text:sub(1, 167)..'...' or r.text), '` | ', cell(r.why or ''), ' | ', r.class or '?', ' | ', r.proof or '-', ' |')
  end
end
w('')
w('## Unseeded, definitions and text'); w('')
w('| Site | Function | Class | What |'); w('|---|---|---|---|')
for _, list in ipairs{rows.direct, rows.helper} do for _, r in ipairs(list) do
  if r.class == 'cosmetic' or r.class == 'definition' or r.class == 'text' then
    w('| ', r.place, ' | ', cell(r.fn), ' | ', r.class, ' | ', cell(r.why or r.text), ' |')
  end
end end
io.stderr:write(direct, '\n', helper, '\n')
for _, m in ipairs(missing) do io.stderr:write('MISSING ', m, '\n') end
os.exit(#missing == 0 and 0 or 1)
