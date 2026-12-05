-- allocation profile of the UNS module (Tu-154M harness, cruise, both FMSs, MFD MAP 80 NM + inset): KB allocated per call
-- of every UNS global function (inclusive), the GC stopped while measuring
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
for i = 1, 20 do frames(1) end
key("enter"); key("lsk_l5"); frames(3)
local function wp(id, la, lo) return { id = id, lat = la, lon = lo, kind = "WPT" } end
fpl_clear()
for _, w in ipairs({ wp("PRV01", 54.4, 18.6), wp("LARMA", 55.274444444, 16.501666667), wp("REPKU", 58.805947222, 10.608141667), wp("NXWPT", 60.2, 5.5), wp("BACK1", 59.0, 6.5), wp("FAR01", 60.8, 2.0) }) do fpl_insert(#FPL.items + 1, { t = "WPT", w = w }) end
fpl_changed("test")
local la, lo = gc_dest(55.274444444, 16.501666667, gc_brg(55.274444444, 16.501666667, 58.805947222, 10.608141667), 100)
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = la, lo, 312, 422, 33000, false
frames(3); lnav_autolink("test")
MFD.boot = 99; MFD.boot_ack = true; MFD.inset = true; MFD.page = "MAP"
set("tu154b2/custom/mfd/brt", 0.9); set("tu154b2/custom/mfd/range", 4); set("tu154b2/custom/mfd/arc", 1)
for i = 1, 200 do frames(1) end
goto_page("NAV")
print("MFD.on", MFD.on, "PWR.on", PWR.on, "FMS2_ON", FMS2_ON, "TO", LN.to_it and LN.to_it.w.id, "navaids visible", NM.vis and (#NM.vis.VOR + #NM.vis.NDB + #NM.vis.APT))
-- wrap the UNS global functions
local G = _G
local stats, wrapped = {}, {}
local names = {}
for k, f in pairs(G) do
	if type(f) == "function" then
		local info = debug.getinfo(f, "S")
		if info and info.source and info.source:find("uns1") then names[#names + 1] = k end
	end
end
for _, k in ipairs(names) do
	local f = G[k]
	local s = { name = k, kb = 0, n = 0 }
	stats[k] = s
	G[k] = function(...)
		local m0 = collectgarbage("count")
		local r = { f(...) }
		s.kb = s.kb + (collectgarbage("count") - m0); s.n = s.n + 1
		return unpack(r)
	end
end
-- measure update and draw separately (GC stopped); the r = {...} wrapper table is counted too (~56 bytes per call)
collectgarbage("collect"); collectgarbage("stop")
local N = 60
local up, dr = 0, 0
for i = 1, N do
	local m0 = collectgarbage("count"); update(); local m1 = collectgarbage("count"); draw(); local m2 = collectgarbage("count")
	up = up + (m1 - m0); dr = dr + (m2 - m1)
end
collectgarbage("restart")
print(string.format("per frame: update %.1f KB, draw (1 pass, every screen drawn directly) %.1f KB", up / N, dr / N))
local list = {}
for _, s in pairs(stats) do if s.n > 0 then list[#list + 1] = s end end
table.sort(list, function(a, b) return a.kb > b.kb end)
print(string.format("%-28s %10s %8s %10s", "function (inclusive)", "KB/frame", "calls/f", "KB/call"))
for i = 1, math.min(45, #list) do local s = list[i]; print(string.format("%-28s %10.2f %8.2f %10.3f", s.name, s.kb / N, s.n / N, s.kb / s.n)) end
