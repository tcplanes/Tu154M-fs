-- user's first test flight fixes (2026-11-11): MFD leg through the aircraft at XTK 0 (LARMA -> REPKU, 320 NM), TOD on the
-- drawn route, MFD FPL columns, VTO without altitude -> VNAV altitude field, CPDLC over a fake Hoppie server
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
key("enter")
local function wp(id, la, lo) return { id = id, lat = la, lon = lo, kind = "WPT" } end
local LARMA, REPKU = wp("LARMA", 55.274444444, 16.501666667), wp("REPKU", 58.805947222, 10.608141667)
local NX = wp("NXWPT", 60.2, 5.5)          -- a turn at REPKU
local function mkplan()
	fpl_clear()
	for _, w in ipairs({ wp("PRV01", 54.4, 18.6), LARMA, REPKU, NX, wp("FAR01", 60.8, 2.0) }) do fpl_insert(#FPL.items + 1, { t = "WPT", w = w }) end
	fpl_changed("test")
end
mkplan()
-- aircraft on the LARMA -> REPKU great circle, 40 % along, on track
local L = gc_dist(LARMA.lat, LARMA.lon, REPKU.lat, REPKU.lon)
local c0 = gc_brg(LARMA.lat, LARMA.lon, REPKU.lat, REPKU.lon)
local la, lo = gc_dest(LARMA.lat, LARMA.lon, c0, 0.4 * L)
local trk = gc_brg(la, lo, REPKU.lat, REPKU.lon)
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = la, lo, trk, 422, 33000, false
frames(3); lnav_autolink("test"); frames(3)
print(string.format("leg %.1f NM, TO %s, XTK %.3f NM, DTK %.0f", L, LN.to_it and LN.to_it.w.id or "-", LN.xtk or 99, LN.dtk or -1))

MFD.on = true; MFD.boot = 99; MFD.boot_ack = true; MFD.page = "MAP"; MFD.inset = false; MFD.curves = true
set("tu154b2/custom/mfd/brt", 1); set("tu154b2/custom/mfd/brt", 1); set("tu154b2/custom/mfd/arc", 1); set("tu154b2/custom/mfd/range", 6); set("tu154b2/custom/mfd/wx", 0); set("tu154b2/custom/mfd/terr", 0)
local function segs(colpred)
	local out = {}
	for _, s in ipairs(REC) do
		local t = {}; for x in s:gmatch("%S+") do t[#t + 1] = x end
		if t[1] == "L" then
			local r, g, b = tonumber(t[7]), tonumber(t[8]), tonumber(t[9])
			if colpred(r, g, b) then out[#out + 1] = { tonumber(t[2]), tonumber(t[3]), tonumber(t[4]), tonumber(t[5]) } end
		elseif t[1] == "P" then
			local r, g, b = tonumber(t[3]), tonumber(t[4]), tonumber(t[5])
			if colpred(r, g, b) then for i = 7, #t - 3, 2 do out[#out + 1] = { tonumber(t[i]), tonumber(t[i + 1]), tonumber(t[i + 2]), tonumber(t[i + 3]) } end end
		end
	end
	return out
end
local function dseg(px, py, s)
	local dx, dy = s[3] - s[1], s[4] - s[2]
	local l2 = dx * dx + dy * dy
	local t = l2 > 0 and math.max(0, math.min(1, ((px - s[1]) * dx + (py - s[2]) * dy) / l2)) or 0
	local x, y = s[1] + dx * t, s[2] + dy * t
	return math.sqrt((px - x) ^ 2 + (py - y) ^ 2)
end
local function mind(px, py, list) local b = 1e9; for _, s in ipairs(list) do b = math.min(b, dseg(px, py, s)) end; return b end
local magenta = function(r, g, b) return r > 0.5 and b > 0.5 and g < 0.6 * r end
local routecol = function(r, g, b) return (r > 0.5 and b > 0.5 and g < 0.6 * r) or (r > 0.7 and g > 0.7 and b > 0.7) end
local function draw_map() REC = {}; draw_mfd(0, 0, 1, true); local r = REC; return r end
draw_map()
local cx, cy, ppn = 384, 162.3, 369.6 / 320
local m = segs(magenta)
print(string.format("NEW: magenta segments %d, aircraft -> active leg %.2f px (%.2f NM)", #m, mind(cx, cy, m), mind(cx, cy, m) / ppn))
-- the former projection (flat lat/lon around the aircraft, straight chord between the projected leg ends)
do
	local h = (POS.hdg_mag + POS.magvar) * D2R
	local function oproj(a, b) local x, y = to_xy(POS.lat, POS.lon, a, b); return cx + (x * math.cos(h) - y * math.sin(h)) * ppn, cy + (x * math.sin(h) + y * math.cos(h)) * ppn end
	local legs = route_legs()
	for _, lg in ipairs(legs) do if lg.k == to_index() then
		local x1, y1 = oproj(lg.pts[1], lg.pts[2]); local x2, y2 = oproj(lg.pts[#lg.pts - 1], lg.pts[#lg.pts])
		local d = dseg(cx, cy, { x1, y1, x2, y2 })
		print(string.format("OLD: aircraft -> active leg chord %.2f px (%.2f NM)", d, d / ppn))
	end end
end
-- TOD on the drawn route: several distances incl. inside the REPKU turn
local real_vu = vnav_update
vnav_update = function() end
local dto = LN.dist_to
for _, d in ipairs({ 60, dto - 2, dto - 0.5, dto + 1.5, dto + 40 }) do
	VN.tod = d
	draw_map()
	local tod = nil
	for _, s in ipairs(REC) do local x, y, r0 = s:match("^A (%S+) (%S+) 6%.0 8%.0"); if x then tod = { tonumber(x), tonumber(y) } end end
	local rs = segs(routecol)
	if tod then print(string.format("TOD %.1f NM: symbol %.1f/%.1f, distance to the drawn route %.2f px", d, tod[1], tod[2], mind(tod[1], tod[2], rs)))
	else print(string.format("TOD %.1f NM: not drawn", d)) end
end
VN.tod = -1; vnav_update = real_vu
-- FLIGHT PLAN page
MFD.page = "FPL"; MFD.fpl_auto = true
TXT = {}; draw_mfd(0, 0, 1, true)
local rows = {}
for _, t in ipairs(TXT) do local y = math.floor(t[2] + 0.5); rows[y] = rows[y] or {}; table.insert(rows[y], { t[1], t[3] }) end
local ys = {}; for y in pairs(rows) do ys[#ys + 1] = y end; table.sort(ys, function(a, b) return a > b end)
for _, y in ipairs(ys) do
	local r = rows[y]; table.sort(r, function(a, b) return a[1] < b[1] end)
	local s = {}; for _, e in ipairs(r) do s[#s + 1] = string.format("%s@%d", e[2], e[1]) end
	print("FPL  " .. table.concat(s, "  "))
end
TXT = nil
-- on the ground before departure: every leg has DTK / DIST, ETE at the planned speed
W.ground = true; W.gs = 0; W.alt = 300; W.lat, W.lon = 54.4, 18.6; frames(3); lnav_autolink("test"); frames(2)
TXT = {}; draw_mfd(0, 0, 1, true)
local n2, nete = 0, 0
for _, t in ipairs(TXT) do if math.floor(t[1]) == 270 then n2 = n2 + 1 end; if math.floor(t[1]) == 480 and t[3] ~= "ETE" then nete = nete + 1 end end
print(string.format("ground: DTK cells %d (incl. header), ETE cells %d", n2, nete))
TXT = nil
-- airborne again: PLAN page, 360 rose with inset, direct-to + TOD on the DTO path
W.ground = false; W.gs = 422; W.alt = 33000; W.lat, W.lon, W.hdg = la, lo, trk; frames(3); lnav_autolink("test"); frames(3)
MFD.page = "PLAN"; REC = {}; draw_mfd(0, 0, 1, true); print("PLAN records", #REC)
MFD.page = "MAP"; MFD.inset = true; set("tu154b2/custom/mfd/arc", 0); REC = {}; draw_mfd(0, 0, 1, true); print("ROSE+INSET records", #REC)
MFD.inset = false; set("tu154b2/custom/mfd/arc", 1)
lnav_dto(FPL.items[4]); frames(4)
print("after DTO NXWPT: TO", LN.to_it and LN.to_it.w.id, "fr_pt", LN.fr_pt ~= nil)
vnav_update = function() end
for _, d in ipairs({ 20, 100 }) do
	VN.tod = d; draw_map()
	local tod = nil
	for _, s in ipairs(REC) do local x, y = s:match("^A (%S+) (%S+) 6%.0 8%.0"); if x then tod = { tonumber(x), tonumber(y) } end end
	if tod then print(string.format("DTO TOD %d NM: distance to the drawn route %.2f px", d, mind(tod[1], tod[2], segs(routecol)))) end
end
vnav_update = real_vu; VN.tod = -1
-- map click -> radar waypoint at the clicked spot: inverse projection round trip
local P0 = { POS.lat, POS.lon }
local got = nil
local rw = radar_wpt_add; radar_wpt_add = function(a, b) got = { a, b } end
mfd_map_click(384 + 100, 162.3 + 150); radar_wpt_add = rw
if got then
	local h = (POS.hdg_mag + POS.magvar)
	local x, y = 100 / ppn, 150 / ppn
	local xe, yn = x * math.cos(h * D2R) + y * math.sin(h * D2R), -x * math.sin(h * D2R) + y * math.cos(h * D2R)
	print(string.format("map click: %.2f NM / brg %.1f from the aircraft (expected %.2f / %.1f)", gc_dist(POS.lat, POS.lon, got[1], got[2]), gc_brg(POS.lat, POS.lon, got[1], got[2]),
		math.sqrt(xe * xe + yn * yn), norm360(math.atan2(xe, yn) * R2D)))
end
-- airborne again: PLAN page, 360 rose with inset, direct-to + TOD on the DTO path
W.ground = false; W.gs = 422; W.alt = 33000; W.lat, W.lon, W.hdg = la, lo, trk; frames(3); lnav_autolink("test"); frames(3)
MFD.page = "PLAN"; REC = {}; draw_mfd(0, 0, 1, true); print("PLAN records", #REC)
MFD.page = "MAP"; MFD.inset = true; set("tu154b2/custom/mfd/arc", 0); REC = {}; draw_mfd(0, 0, 1, true); print("ROSE+INSET records", #REC)
MFD.inset = false; set("tu154b2/custom/mfd/arc", 1)
lnav_dto(FPL.items[4]); frames(4)
print("after DTO NXWPT: TO", LN.to_it and LN.to_it.w.id, "fr_pt", LN.fr_pt ~= nil)
vnav_update = function() end
for _, d in ipairs({ 20, 100 }) do
	VN.tod = d; draw_map()
	local tod = nil
	for _, s in ipairs(REC) do local x, y = s:match("^A (%S+) (%S+) 6%.0 8%.0"); if x then tod = { tonumber(x), tonumber(y) } end end
	if tod then print(string.format("DTO TOD %d NM: distance to the drawn route %.2f px", d, mind(tod[1], tod[2], segs(routecol)))) end
end
vnav_update = real_vu; VN.tod = -1
-- map click -> radar waypoint at the clicked spot: inverse projection round trip
local P0 = { POS.lat, POS.lon }
local got = nil
local rw = radar_wpt_add; radar_wpt_add = function(a, b) got = { a, b } end
mfd_map_click(384 + 100, 162.3 + 150); radar_wpt_add = rw
if got then
	local h = (POS.hdg_mag + POS.magvar)
	local x, y = 100 / ppn, 150 / ppn
	local xe, yn = x * math.cos(h * D2R) + y * math.sin(h * D2R), -x * math.sin(h * D2R) + y * math.cos(h * D2R)
	print(string.format("map click: %.2f NM / brg %.1f from the aircraft (expected %.2f / %.1f)", gc_dist(POS.lat, POS.lon, got[1], got[2]), gc_brg(POS.lat, POS.lon, got[1], got[2]),
		math.sqrt(xe * xe + yn * yn), norm360(math.atan2(xe, yn) * R2D)))
end
print("MFD errors", DBG.errors)
