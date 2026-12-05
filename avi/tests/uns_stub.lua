-- UNS-1 offline harness (AVI, 01/12): SASL stubs + scripted CDU input + world state for the xp154 uns1 module.
-- Runs under PUC Lua 5.1 (avi/bin/lua51.exe, same VM as the MSFS wasm host). Rebuilt from the 11/2026 scratchpad harness
-- (uns_test.lua) - API kept for the recovered tests: PROPS, W, CMDS, frames(n), key(k), key2(k), type_(s), screen(tag),
-- screen_text(), cdu_rows(), OVERLAPS, set/get by dataref name.
-- Source is READ-ONLY: moduleDirectory = xp154, aircraft path (output files) = avi/tests/acf.
AVI = AVI or [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\]]
local MOD = [[C:\Program Files (x86)\Steam\steamapps\common\X-Plane 12\Aircraft$1Tu154M\plugins\sasl\data\modules]]
local XP = [[C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/]]
local ACF = AVI .. [[tests\acf]]
COMPAT51 = dofile(AVI .. [[tests\compat51.lua]]); COMPAT51.install()
os.execute('if not exist "' .. ACF .. '\\plugins\\sasl\\data\\output" mkdir "' .. ACF .. '\\plugins\\sasl\\data\\output"')
if STUB_FRESH ~= false then   -- start without saved state unless the test wants it
	os.remove(ACF .. "/plugins/sasl/data/output/uns1_save.txt"); os.remove(ACF .. "/plugins/sasl/data/output/uns1_save2.txt")
	os.remove(ACF .. "/plugins/sasl/data/output/avionics_type.txt")
end

moduleDirectory = MOD
local REAL_GL = STUB_REAL_GL and sasl and sasl.gl   -- gfx_test.exe (avi/gfx): the HOST NanoVG backend
PROPS = {}
local P = PROPS
local function gp(name) return name end
globalProperty, globalPropertyi, globalPropertyf, globalPropertyd, globalPropertys = gp, gp, gp, gp, gp
globalPropertyfa, globalPropertyia = gp, gp
local function cgp(name, def) if P[name] == nil then P[name] = def end; return name end
createGlobalPropertyi, createGlobalPropertyf, createGlobalPropertyd, createGlobalPropertys = cgp, cgp, cgp, cgp
function createGlobalPropertyfa(name, def) if P[name] == nil then local t = {}; if type(def) == "number" then for i = 1, def do t[i] = 0 end else for i, v in ipairs(def or {}) do t[i] = v end end; P[name] = t end; return name end
createGlobalPropertyia = createGlobalPropertyfa
function get(k, i)
	local v = P[k]
	if type(v) == "table" then if i then return v[i] or 0 end; return v end
	if v == nil then return 0 end
	return v
end
SET_NAMES = {}
function set(k, v, i)
	SET_NAMES[k] = true
	if i then local t = P[k]; if type(t) ~= "table" then t = {}; P[k] = t end; t[i] = v else P[k] = v end
end
function bool2int(b) return b and 1 or 0 end
function defineProperty(name, v) _G[name] = v end
function interpolate(tbl, value)
	local la, lr = 0, 0
	for _, v in pairs(tbl) do
		if value == v[1] then return v[2] end
		if value < v[1] then local d = v[1] - la; if d == 0 then return v[2] end; return lr + (value - la) / d * (v[2] - lr) end
		la, lr = v[1], v[2]
	end
	return value - la + lr
end

-- commands
CMDS = {}
function createCommand(n) return n end
function sasl_findCommand(n) return n end
findCommand = function(n) return n end
function registerCommandHandler(c, _, f) CMDS[c] = f end
function commandOnce(c) local f = CMDS[c]; if f then f(0); f(2) end end
function commandBegin(c) local f = CMDS[c]; if f then f(0) end end
function commandEnd(c) local f = CMDS[c]; if f then f(2) end end
function loadSample() return 0 end
playSample, stopSample, setSampleGain, setSamplePitch = function() end, function() end, function() end, function() end
function isSamplePlaying() return false end

-- Lua 5.1 copies of the files that use goto (avi/tools/goto51.js -> avi/work/patched/<same relative path>)
local PATCHED = (AVI .. "work/patched/"):gsub("\\", "/")
local MODF = MOD:gsub("\\", "/")
function src_path(p)
	local pf = p:gsub("\\", "/"):gsub("//+", "/")
	if pf:sub(1, #MODF) == MODF then
		local q = PATCHED .. pf:sub(#MODF + 2)
		local f = io.open(q, "r"); if f then f:close(); return q end
	end
	return p
end
local SP = {}
function addSearchPath(p) SP[#SP + 1] = p end
function include(name)
	if not name:match("%.lua$") then name = name .. ".lua" end
	for i = #SP, 1, -1 do
		local p = SP[i]
		local f = io.open(p .. name, "r")
		if f then f:close(); return dofile(src_path(p .. name)) end
	end
	error("include not found " .. name)
end

TEXT_ALIGN_LEFT, TEXT_ALIGN_CENTER, TEXT_ALIGN_RIGHT, TEXT_RENDER_FORCED_MONO, TEXT_RENDER_DEFAULT = 1, 2, 3, 3, 0
NAV_UNKNOWN, NAV_AIRPORT, NAV_NDB, NAV_VOR, NAV_ILS, NAV_LOCALIZER, NAV_GLIDESLOPE, NAV_OUTERMARKER, NAV_MIDDLEMARKER, NAV_INNERMARKER, NAV_FIX, NAV_DME =
	0, 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024
NAV_NOT_FOUND = -1

-- navaids: airports from Custom Data earth_aptmeta.dat, VOR/NDB/DME from earth_nav.dat (X-Plane navaid API emulation) (XPLMGetNavAidInfo height is in METRES; the .dat files give feet)
NAVAIDS = { list = {}, by_id = {} }
local function nav_add(ty, id, la, lo, el, fr, name)
	local r = #NAVAIDS.list + 1
	NAVAIDS.list[r] = { ty, la, lo, el, fr, id, name }
	local k = ty .. ":" .. id
	local t = NAVAIDS.by_id[k]; if not t then t = {}; NAVAIDS.by_id[k] = t end
	t[#t + 1] = r
end
do
	local f = io.open(XP .. "Custom Data/earth_aptmeta.dat", "r")
	if f then
		for line in f:lines() do
			local id, la, lo, el = line:match("^(%w+)%s+%w+%s+(%-?[%d%.]+)%s+(%-?[%d%.]+)%s+(%-?%d+)")
			if id then nav_add(NAV_AIRPORT, id, tonumber(la), tonumber(lo), tonumber(el) / 3.28084, 0, id .. " AIRPORT") end
		end
		f:close()
	end
	f = io.open(XP .. "Custom Data/earth_nav.dat", "r")
	if f then
		local TY = { ["2"] = NAV_NDB, ["3"] = NAV_VOR, ["12"] = NAV_DME, ["13"] = NAV_DME }
		for line in f:lines() do
			local ty, la, lo, el, fr, id, name = line:match("^%s*(%d+)%s+(%-?[%d%.]+)%s+(%-?[%d%.]+)%s+(%-?%d+)%s+(%d+)%s+%S+%s+%S+%s+(%S+)%s+%S+%s+%S+%s*(.*)$")
			if ty and TY[ty] then nav_add(TY[ty], id, tonumber(la), tonumber(lo), tonumber(el) / 3.28084, tonumber(fr), name) end
		end
		f:close()
	end
end
local function nav_dist2(r, lat, lon) local e = NAVAIDS.list[r]; local dl = (e[3] - lon) * math.cos(math.rad(lat)); return (e[2] - lat) ^ 2 + dl * dl end
function findNavAid(namefrag, id, lat, lon, freq, ty)
	ty = ty or NAV_AIRPORT
	if id then
		local best, bd = NAV_NOT_FOUND, 1e18
		for _, t in ipairs({ NAV_AIRPORT, NAV_NDB, NAV_VOR, NAV_DME }) do
			if ty % (t * 2) >= t then
				for _, r in ipairs(NAVAIDS.by_id[t .. ":" .. id] or {}) do
					local d = (lat and lon) and nav_dist2(r, lat, lon) or 0
					if d < bd then best, bd = r, d end
				end
			end
		end
		return best
	end
	if lat and lon then   -- nearest of the type
		local best, bd = NAV_NOT_FOUND, 1e18
		for r, e in ipairs(NAVAIDS.list) do
			if ty % (e[1] * 2) >= e[1] then local d = nav_dist2(r, lat, lon); if d < bd then best, bd = r, d end end
		end
		return best
	end
	return NAV_NOT_FOUND
end
function getNavAidInfo(ref) local e = NAVAIDS.list[ref]; if not e then return NAV_UNKNOWN end; return e[1], e[2], e[3], e[4], e[5], 0, e[6], e[7] end
function getFirstNavAid() return 1 end
function getNextNavAid(ref) if ref and ref < #NAVAIDS.list then return ref + 1 end; return NAV_NOT_FOUND end
function getFirstNavAidOfType(ty) for r, e in ipairs(NAVAIDS.list) do if e[1] == ty then return r end end; return NAV_NOT_FOUND end
function getNextNavAidOfType(ty, ref) for r = ref + 1, #NAVAIDS.list do if NAVAIDS.list[r][1] == ty then return r end end; return NAV_NOT_FOUND end
function countNavAids() return #NAVAIDS.list end

-- sasl.gl recorder: counts + optional capture (GL_LOG = {} to record calls)
GL_CALLS = 0
local function rec(name) return function(...) GL_CALLS = GL_CALLS + 1; if GL_LOG then GL_LOG[#GL_LOG + 1] = { name, ... } end
	if REC then local a = { ... }; local s = {}; for i = 1, select("#", ...) do s[i] = type(a[i]) == "table" and "{}" or tostring(a[i]) end; REC[#REC + 1] = name .. " " .. table.concat(s, " ") end end end
local rt_n = 0
local function noop() end
sasl = {
	getAircraftPath = function() return ACF end, getXPlanePath = function() return XP end,
	getElapsedSeconds = function() return os.clock() end, getElapsedMicroseconds = function() return os.clock() * 1e6 end,
	createPerformanceTimer = function() return 1 end, startTimer = noop, stopTimer = noop, resetTimer = noop,
	getMagneticVariation = function() return -(MAGVAR or 6) end, listFiles = function() return {} end,
	appendMenuItem = function() return 1 end, createMenu = function() return 1 end, appendMenuItemWithCommand = function() return 1 end,
	setMenuItemState = noop, getClipboardText = function() return CLIPBOARD or "" end, createCommand = createCommand,
	probeTerrain = function(lat, lon, alt) return 0, lat, lon, 0 end,
	worldToLocal = function(lat, lon, alt) return lon * 111000, alt, -lat * 111000 end,
	localToWorld = function(x, y, z) return -z / 111000, x / 111000, y end,
	logInfo = function(...) if STUB_VERBOSE then print("[info]", ...) end end, logWarning = function(...) print("[warn]", ...) end,
	logError = function(...) print("[error]", ...) end, logDebug = noop,
	net = { downloadFileContentsAsync = function(url, cb) NET_REQ = NET_REQ or {}; NET_REQ[#NET_REQ + 1] = { url = url, cb = cb } end, setDownloadTimeout = noop },
	options = setmetatable({}, { __index = function() return noop end }),
	windows = setmetatable({}, { __index = function() return noop end }),
	gl = {
		loadFont = function() return 1 end, loadFontNative = function() return 1 end, setFontRenderMode = noop, setFontOutlineThickness = noop,
		measureText = function(f, s, size) return #tostring(s) * size * 0.6, size end,
		drawText = rec("drawText"), drawRectangle = rec("drawRectangle"), drawLine = rec("drawLine"), drawWideLine = rec("drawWideLine"),
		drawWidePolyLine = rec("drawWidePolyLine"), drawPolyLine = rec("drawPolyLine"), drawCircle = rec("drawCircle"), drawArc = rec("drawArc"),
		drawArcLine = rec("drawArcLine"), drawTriangle = rec("drawTriangle"), drawFrame = rec("drawFrame"), drawConvexPolygon = rec("drawConvexPolygon"),
		setClipArea = noop, resetClipArea = noop, loadImage = function() return 1 end, getTextureSize = function() return 64, 64 end,
		drawTexture = rec("drawTexture"), drawTexturePart = rec("drawTexturePart"), drawRotatedTexture = rec("drawRotatedTexture"),
		saveGraphicsContext = noop, restoreGraphicsContext = noop, setTranslateTransform = noop, setRotateTransform = noop, setScaleTransform = noop,
		createRenderTarget = function() rt_n = rt_n + 1; return rt_n end, setRenderTarget = noop, restoreRenderTarget = noop, clearRenderTarget = noop,
		destroyRenderTarget = noop, setBlendFunction = noop, setRenderTextPixelAligned = noop, setInternalLineWidth = noop,
	},
}
sasl.net.downloadFileContentsAsync = sasl.net.downloadFileContentsAsync
if REAL_GL then   -- real drawing (pixel gates): backend functions win, mocks fill the gaps; draw calls still logged (GL_LOG)
	local g = {}
	for k, f in pairs(sasl.gl) do g[k] = f end
	for k, f in pairs(REAL_GL) do g[k] = f end
	if not REAL_GL.loadFont then g.loadFont = function(p) return REAL_GL.loadFontNative(p) end end
	for _, nm in ipairs({ "drawText", "drawRectangle", "drawLine", "drawWideLine", "drawWidePolyLine", "drawPolyLine", "drawCircle", "drawArc",
		"drawArcLine", "drawTriangle", "drawFrame", "drawConvexPolygon", "drawTexture", "drawTexturePart", "drawRotatedTexture" }) do
		local f = REAL_GL[nm]
		-- copy table args: callers reuse scratch point buffers (MFD waypoint stars), a reference would log the last shape
		if f then g[nm] = function(...) GL_CALLS = GL_CALLS + 1
			if GL_LOG then local e = { nm, ... }; for i = 2, #e do if type(e[i]) == "table" then local t = {}; for j = 1, #e[i] do t[j] = e[i][j] end; e[i] = t end end; GL_LOG[#GL_LOG + 1] = e end
			return f(...) end end
	end
	sasl.gl = g
end
downloadFileContentsAsync = sasl.net.downloadFileContentsAsync
local winmt = { __index = function() return function() return false end end }
function contextWindow(t) local w = setmetatable({ t = t }, winmt); return w end
function subpanel(t) return contextWindow(t) end
function uns1_canvas(t) return t end
function avionicsDevice(t) return t end

-- world state (EPWA stand, as the old harness)
MAGVAR = 6
W = { lat = 52.1530, lon = 20.9770, alt = 361, hdg = 325, gs = 0, vs = 0, bank = 0, ground = true }
function push()
	local magvar = MAGVAR
	P["sim/flightmodel/position/latitude"] = W.lat; P["sim/flightmodel/position/longitude"] = W.lon
	P["sim/cockpit2/gauges/indicators/altitude_ft_pilot"] = W.alt; P["sim/cockpit2/gauges/indicators/altitude_ft_copilot"] = W.alt
	P["sim/cockpit2/gauges/actuators/barometer_setting_in_hg_pilot"] = 29.92; P["sim/flightmodel2/position/pressure_altitude"] = W.alt
	P["sim/flightmodel/position/groundspeed"] = W.gs / 1.943844
	P["sim/flightmodel/position/hpath"] = W.hdg; P["sim/flightmodel/position/true_psi"] = W.hdg; P["sim/flightmodel/position/mag_psi"] = (W.hdg - magvar) % 360
	P["sim/flightmodel/position/magnetic_variation"] = -magvar
	P["sim/flightmodel/position/true_airspeed"] = W.gs / 1.943844; P["sim/flightmodel/misc/machno"] = W.gs / 600
	P["sim/flightmodel/failures/onground_any"] = W.ground and 1 or 0
	P["sim/flightmodel/weight/m_fuel_total"] = W.fob or 30000; P["sim/cockpit2/engine/indicators/fuel_flow_kg_sec"] = { 0.8, 0.8, 0.8 }
	P["sim/flightmodel/weight/m_total"] = 90000
	P["sim/time/zulu_time_sec"] = (P["sim/time/zulu_time_sec"] or 36000) + (P["tu154b2/custom/time/frame_time"] or 0)
	P["sim/time/total_running_time_sec"] = (P["sim/time/total_running_time_sec"] or 0) + (P["tu154b2/custom/time/frame_time"] or 0)
end
P["tu154b2/custom/anim/show_gns"] = 4; P["tu154b2/custom/switchers/ovhd/kln_on"] = 1; P["tu154b2/custom/elec/bus27_volt_right"] = 27.5
P["tu154b2/custom/elec/bus27_volt_left"] = 27.5
P["tu154b2/custom/uns/debug"] = 1; P["tu154b2/custom/uns/brt"] = 0.85; P["tu154b2/custom/time/frame_time"] = 0.5
P["sim/aircraft/view/acf_ui_name"] = "Tupolev Tu-154M"; P["tu154b2/crew/ismaster"] = 0
P["sim/cockpit2/temperature/outside_air_temp_degc"] = 15
push()

-- os.clock is used for blink phases / caches: deterministic simulated clock (advanced by frames())
local real_clock = os.clock
SIM_T = 0
os.clock = function() return SIM_T end

OVERLAPS = {}
dofile(MOD .. [[\Custom Module\main_panel\uns1\uns1.lua]])
-- overlap detector on the CDU character grid (two different visible characters written to one cell in one build)
do
	local orig = V_put
	-- flagged only when a later string partly covers an earlier visible string with different characters (a remnant
	-- of the first stays visible); a full relabel (later text covering the whole earlier text) is not an overlap
	V_put = function(v, r, c, s, col, small, inv)
		if s then
			s = tostring(s)
			local a0, a1 = s:find('^ *'), nil
			local fa = (s:find('[^ ]')); local la = #s - ((s:reverse()):find('[^ ]') or 1) + 1
			if fa then
				local na, nb = c + fa - 1, c + la - 1
				v._spans = v._spans or {}
				local rs = v._spans[r]; if not rs then rs = {}; v._spans[r] = rs end
				for _, sp in ipairs(rs) do
					if sp[1] <= nb and sp[2] >= na and not (na <= sp[1] and nb >= sp[2]) then
						for cc = math.max(na, sp[1]), math.min(nb, sp[2]) do
							local e = v.cells[r * 32 + cc]; local ch = s:sub(cc - c + 1, cc - c + 1)
							if e and e[1] ~= ' ' and ch ~= ' ' and e[1] ~= ch then
								OVERLAPS[#OVERLAPS + 1] = string.format("%s/%d r%d c%d '%s' over '%s'", tostring(UI and UI.page), UI and UI.sub or 0, r, cc, ch, e[1])
								break
							end
						end
					end
				end
				rs[#rs + 1] = { na, nb }
			end
		end
		return orig(v, r, c, s, col, small, inv)
	end
end

function frames(n)
	for i = 1, n or 1 do
		SIM_T = SIM_T + (P["tu154b2/custom/time/frame_time"] or 0.5)
		push(); update(); draw()
	end
end
function key(k) local f = CMDS["tu154b2/custom/uns/" .. k]; if not f then error("no UNS key command " .. k) end; f(0); f(2); frames(1) end
function key2(k) local f = CMDS["tu154b2/custom/uns2/" .. k]; if not f then error("no UNS2 key command " .. k) end; f(0); f(2); frames(1) end
local SPECIAL = { ["/"] = "slash", ["."] = "dot", ["-"] = "minus", ["+"] = "plus_minus" }
function type_(s) for c in s:gmatch(".") do key(SPECIAL[c] or ("key_" .. c)) end end
function type2(s) for c in s:gmatch(".") do key2(SPECIAL[c] or ("key_" .. c)) end end
-- text drawn by vector extras (V_fn) of the current CDU view, e.g. CDU DATA BUS FAIL (per-glyph drawText)
function cdu_drawn_text(fms)
	local saved = GL_LOG; GL_LOG = {}
	cdu_view(fms)
	local t = {}
	for _, c in ipairs(GL_LOG) do if c[1] == "drawText" then t[#t + 1] = tostring(c[5]) end end
	GL_LOG = saved
	return table.concat(t)
end

-- CDU grid of the given FMS (1 or 2): rows[1..11] (24 chars), plus colour codes
local GLY = { [ARR_R or "\26"] = ">", [ARR_L or "\27"] = "<", [ARR_U or "\24"] = "^", [ARR_D or "\25"] = "v", [DEG or "\31"] = "'" }
local function upval(fn, name) for i = 1, 200 do local n, v = debug.getupvalue(fn, i); if not n then return end; if n == name then return v end end end
CDU_SCREEN = upval(draw_cdu, "draw_cdu_screen")   -- local in uns_draw.lua, reached through draw_cdu's upvalue
function cdu_view(fms)
	local v
	local draw_cdu_screen = CDU_SCREEN
	if fms == 2 and fms_with then fms_with(2, function() v = draw_cdu_screen(0, 0, 1, 1) end)
	else v = draw_cdu_screen(0, 0, 1, 1) end
	return v
end
function cdu_rows(fms)
	local v = cdu_view(fms)
	local rows = {}
	for r = 1, 11 do
		local line = {}
		for c = 1, 24 do local e = v and v.cells[r * 32 + c]; local ch = e and e[1] or " "; line[c] = GLY[ch] or ch end
		rows[r] = table.concat(line)
	end
	return rows, v
end
function screen_text(fms)
	local rows = cdu_rows(fms)
	local out = { "+------------------------+" }
	for r = 1, 11 do out[#out + 1] = "|" .. rows[r] .. "|" end
	out[#out + 1] = "+------------------------+" .. (UI and UI.err and ("  err: " .. UI.err) or "")
	return table.concat(out, "\n")
end
function screen(tag, fms)
	print("---- " .. tostring(tag or "") .. "  [" .. tostring(UI and UI.page) .. " " .. tostring(UI and UI.sub) .. "]")
	print(screen_text(fms))
end
-- text search helpers for tests
function cdu_has(pat, fms) local rows = cdu_rows(fms); for r = 1, 11 do if rows[r]:find(pat) then return r, rows[r] end end; return nil end
function cdu_row(r, fms) return cdu_rows(fms)[r] end
STUB_LOADED = true
-- recovered tests expect a booted FMS with the nav database loaded (old harness): STUB_WAIT_NAVDB = true before dofile
if STUB_WAIT_NAVDB then local k = 0; while not NAVDB.awy_ready and k < 4000 do frames(1); k = k + 1 end end
-- globals of the old (11/2026) harness used by the recovered tests
if STUB_WAIT_NAVDB then
	_G.P = PROPS
	CMD_ONCE = {}
	local co = commandOnce
	commandOnce = function(c) CMD_ONCE[#CMD_ONCE + 1] = tostring(c); return co(c) end
	function MFD_KEY(k) mfd_key(k); frames(1) end
end
