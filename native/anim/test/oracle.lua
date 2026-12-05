-- Tu-154M native, stream ANIM: TEST ORACLE ONLY (never shipped). Runs the original tu154-M Lua modules with a minimal
-- SASL stub (get / set / globalProperty* / createGlobalProperty* / findDataRef / samples) on a scenario and writes the
-- same per-frame change log as the C++ runner (test_main.cpp).
--   lua51.exe oracle.lua <tu154 modules dir> <defaults.lua> <scenario> <out> <module file> [<module file> ...]
local MODS, DEFS, SCEN, OUT = arg[1], arg[2], arg[3], arg[4]
local files = {}
for i = 5, #arg do files[#files + 1] = arg[i] end

local V, TY = dofile(DEFS)          -- name -> default (drefs.json custom), other names default 0; name -> 'i'/'f'
local written, isw = {}, {}
local function H(name) return { name = name } end
local function val(h) local v = V[h.name]; if v == nil then return 0 end return v end
local function put(h, v, code)
  if type(v) == "boolean" then v = v and 1 or 0 end
  if (TY[h.name] == "i" or TY[(h.name:gsub("%[%d+%]$", ""))] == "i") and v == v then if v >= 0 then v = math.floor(v) else v = math.ceil(v) end end   -- X-Plane int dataref
  V[h.name] = v
  if code and not isw[h.name] then isw[h.name] = true; written[#written + 1] = h.name end
end

local G = _G
TYPE_INT, TYPE_FLOAT, TYPE_DOUBLE = 1, 2, 4
function get(h, i) if i then return val(H(h.name .. "[" .. (i - 1) .. "]")) end return val(h) end
function set(h, v, i) if i then put(H(h.name .. "[" .. (i - 1) .. "]"), v, true) else put(h, v, true) end end
function globalProperty(n) return H(n) end
globalPropertyi, globalPropertyf, globalPropertyd = globalProperty, globalProperty, globalProperty
globalPropertyfa, globalPropertyia, globalPropertys = globalProperty, globalProperty, globalProperty
local CMDS = {}
function findCommand(n) return { name = n } end
function registerCommandHandler(c, _, fn) CMDS[c.name] = CMDS[c.name] or {}; table.insert(CMDS[c.name], fn) end
function createCommand(n) return { name = n } end
function commandOnce() end
function commandBegin() end
function commandEnd() end
-- deterministic math.random per module (same numbers as t154::env::Rng seeded with the module's file name)
local function make_random(name)
  local s = 7
  for k = 1, #name do s = (s * 31 + name:byte(k)) % 2147483647 end
  if s == 0 then s = 1 end
  return function(m, n)
    s = (s * 48271) % 2147483647
    local r = s / 2147483647
    if m == nil then return r end
    if n == nil then return math.floor(r * m) + 1 end
    return math.floor(r * (n - m + 1)) + m
  end
end
function createGlobalPropertyf(n, d) if V[n] == nil then V[n] = d or 0 end return H(n) end
createGlobalPropertyi = createGlobalPropertyf
moduleDirectory = MODS
-- aircraft path = the real tu154-M folder (switch_anim reads its list through it); every file access under
-- <acf>/black_box/ (msrp recorder) goes to <out dir>/oracle_acf/black_box/ instead, so nothing is ever written into tu154
ACF = MODS .. "/../../../.."
do
  local open, pre = io.open, ACF .. "/black_box/"
  local dst = (OUT:match("^(.*)[/\\]") or ".") .. "/oracle_acf/black_box/"
  io.open = function(p, m)
    if type(p) == "string" and p:sub(1, #pre) == pre then p = dst .. p:sub(#pre + 1) end
    return open(p, m)
  end
end
function loadSample() return {} end
function playSample() end
function isSamplePlaying() return true end
function setSampleGain() end
function setSamplePitch() end
sasl = {
  getAircraftPath = function() return ACF end,   -- real tu154-M folder: read only (black_box/ I/O redirected below)
  findDataRef = function(n) return H(n) end,
  getDataRef = function(r) return val(r) end,
}
-- tu154 main.lua globals (interpolate, sign, bool2int, line): taken from main.lua itself
do
  local f = assert(io.open(MODS .. "/main.lua", "rb")); local src = f:read("*a"); f:close()
  local a = src:find("function interpolate%(tbl, value%)"); local b = src:find("\nfunction line%(")
  assert(loadstring(src:sub(a, b)))()
end

local updates = {}
for _, file in ipairs(files) do
  local env = setmetatable({}, { __index = G })
  env.math = setmetatable({ random = make_random(file:match("([^/]+)%.lua$")), randomseed = function() end }, { __index = math })
  function env.defineProperty(n, h) env[n] = h end
  local chunk = assert(loadfile(MODS .. "/" .. file))
  setfenv(chunk, env)
  chunk()
  updates[#updates + 1] = env.update
end

local out = assert(io.open(OUT, "wb"))
local last, seen, frame = {}, {}, 0
local function step(dt)
  V["tu154b2/custom/time/frame_time"] = dt
  V["sim/operation/misc/frame_rate_period"] = dt
  for _, u in ipairs(updates) do u() end
  frame = frame + 1
  out:write("F ", frame, "\n")
  for _, n in ipairs(written) do
    local v = V[n]
    if not seen[n] or last[n] ~= v then out:write(n, " ", string.format("%.17g", v), "\n"); last[n] = v; seen[n] = true end
  end
end
for line in io.lines(SCEN) do
  local op, a, b = line:match("^(%S+)%s*(%S*)%s*(%S*)")
  if op == "set" then V[a] = tonumber(b)
  elseif op == "frame" then step(tonumber(a))
  elseif op == "cmd" then for _, fn in ipairs(CMDS[a] or {}) do fn(tonumber(b)) end
  elseif op == "run" then for _ = 1, tonumber(a) do step(tonumber(b)) end end
end
out:close()
