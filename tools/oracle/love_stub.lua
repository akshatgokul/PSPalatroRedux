-- Headless love.*: just enough for the unmodified game to boot and run its event loop.
-- Nothing here touches math.random, so no stub can move RNG state.
local src = ...

local function noop() end
-- Any LÖVE userdata (image, font, quad, canvas, text...): every method returns a plausible size.
local object = setmetatable({}, {__index = function() return function() return 10, 10 end end})
local function new() return object end

local function module(t)
  return setmetatable(t, {__index = function(_, k)
    if type(k) == 'string' and k:find('^new') then return new end
    return noop
  end})
end

local function path(f) return src..'/'..f end
local channel = {push = noop, pop = noop, demand = noop, clear = noop}

love = {
  graphics = module{getWidth = function() return 1280 end, getHeight = function() return 720 end},
  window = module{
    getDesktopDimensions = function() return 1280, 720 end,
    getDisplayCount = function() return 1 end,
    getDisplayName = function() return 'headless' end,
    getFullscreenModes = function() return {{width = 1280, height = 720}} end,
    getMode = function() return 1280, 720, {} end,
    toPixels = function(x) return x end,
  },
  -- fixed clock: wall time must never influence output
  timer = module{getTime = function() return 0 end, step = function() return 0 end, getFPS = function() return 60 end},
  system = module{getOS = function() return 'Linux' end},
  thread = {newThread = function() return {start = noop} end, getChannel = function() return channel end},
  mouse = module{getPosition = function() return 0, 0 end, isVisible = function() return false end},
  joystick = module{getJoysticks = function() return {} end},
  touch = module{getTouches = function() return {} end},
  audio = module{}, event = module{}, data = module{}, keyboard = module{},
  -- read-only view of the game folder; no profile exists, writes are dropped
  filesystem = module{
    getInfo = function(f)
      if f:find('^resources/fonts/') then return {type = 'file'} end
      local h = f:find('%.lua$') and io.open(path(f), 'rb')
      if h then h:close(); return {type = 'file'} end
    end,
    read = function(f)
      local h = f:find('%.lua$') and io.open(path(f), 'rb')
      if h then local s = h:read('*a'); h:close(); return s end
    end,
    getDirectoryItems = function() return {} end,
  },
}
