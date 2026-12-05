-- MFD MAP range clip: the WAR VOR straight ahead at 38 / 41 / 45 NM on the 40 NM ARC map: drawn only when inside the arc
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
local OUT = [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\work\out\mfdclip\]]
PROPS["tu154b2/custom/mfd/brt"] = 1
MFD.boot = 99; MFD.boot_ack = true
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = 52.1657, 20.9671, 0, 0, 360, true
MFD.apt, MFD.vor, MFD.ndb = false, true, false
for i = 1, 200 do frames(1) end
local war
for _, e in ipairs(lookup_ident("WAR") or {}) do if (e.kind == "VOR" or e.type == "VOR" or e.freq) and math.abs(e.lat - 52.2) < 1 then war = e end end
war = war or (lookup_ident("WAR") or {})[1]
assert(war, "WAR not in the nav data base")
print(string.format("WAR at %.4f %.4f", war.lat, war.lon))
local function dest(lat, lon, brg, nm)
	local R = 3440.065; local d = nm / R; local b = math.rad(brg); local p1 = math.rad(lat)
	local p2 = math.asin(math.sin(p1) * math.cos(d) + math.cos(p1) * math.sin(d) * math.cos(b))
	local l2 = math.rad(lon) + math.atan2(math.sin(b) * math.sin(d) * math.cos(p1), math.cos(d) - math.sin(p1) * math.sin(p2))
	return math.deg(p2), math.deg(l2)
end
PROPS["tu154b2/custom/mfd/range"] = 3; PROPS["tu154b2/custom/mfd/arc"] = 1
for _, nm in ipairs({ 30, 38, 41, 45 }) do
	W.lat, W.lon = dest(war.lat, war.lon, 180, nm)          -- south of WAR, heading north (true): WAR dead ahead
	W.hdg = 0
	for i = 1, 40 do frames(1) end
	REC = {}; draw_mfd(0, 0, 1, true)
	local s = table.concat(REC, "\n"); REC = nil
	local f = io.open(OUT .. "war_" .. nm .. ".txt", "w"); f:write(s); f:close()
	print(string.format("WAR %d NM ahead on the 40 NM arc: drawn %s", nm, tostring(s:find("WAR", 1, true) ~= nil)))
end
