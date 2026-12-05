-- PERF_OPT A/B equivalence: the MFD (MAP arc / rose + inset / PLAN / FPL, TERR on) and CDU draw calls must be identical
-- with the optimisations off and on (first render after a change and from the caches)
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
key("enter")
local function wp(id, la, lo) return { id = id, lat = la, lon = lo, kind = "WPT" } end
fpl_clear()
for _, w in ipairs({ wp("PRV01", 54.4, 18.6), wp("LARMA", 55.274444444, 16.501666667), wp("REPKU", 58.805947222, 10.608141667), wp("NXWPT", 60.2, 5.5), wp("BACK1", 59.0, 6.5), wp("FAR01", 60.8, 2.0) }) do fpl_insert(#FPL.items + 1, { t = "WPT", w = w }) end
fpl_changed("test")
local la, lo = gc_dest(55.274444444, 16.501666667, gc_brg(55.274444444, 16.501666667, 58.805947222, 10.608141667), 100)
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = la, lo, 312, 422, 33000, false
frames(3); lnav_autolink("test"); frames(3)
MFD.on = true; MFD.boot = 99; MFD.boot_ack = true; MFD.curves = true
set("tu154b2/custom/mfd/brt", 0.9); set("tu154b2/custom/mfd/range", 6); set("tu154b2/custom/mfd/wx", 0); set("tu154b2/custom/mfd/terr", 1)
for i = 1, 40 do frames(1) end   -- terrain probes
local real_vu = vnav_update; vnav_update = function() end; VN.tod = 150
-- normalised picture: polylines expanded into segments, everything sorted (a polyline run == its segments)
local function norm(r)
	local out = {}
	for _, s in ipairs(r) do
		local t = {}; for x in s:gmatch("%S+") do t[#t + 1] = x end
		if t[1] == "P" then
			local w, col = t[2], table.concat({ t[3], t[4], t[5], t[6] }, " ")
			for i = 7, #t - 3, 2 do out[#out + 1] = string.format("L %s %s %s %s %s %s", t[i], t[i + 1], t[i + 2], t[i + 3], w, col) end
		elseif t[1] == "L" then
			out[#out + 1] = string.format("L %s %s %s %s %.2f %s", t[2], t[3], t[4], t[5], tonumber(t[6]), table.concat({ t[7], t[8], t[9], t[10] }, " "))
		else out[#out + 1] = s end
	end
	table.sort(out)
	return out
end
local function rec(fn) REC = {}; fn(); local r = REC; REC = nil; return table.concat(norm(r), "\n"), #r end
local cases = {
	{ "MAP arc", function() MFD.page = "MAP"; MFD.inset = false; set("tu154b2/custom/mfd/arc", 1) end },
	{ "MAP rose+inset", function() MFD.page = "MAP"; MFD.inset = true; set("tu154b2/custom/mfd/arc", 0) end },
	{ "PLAN", function() MFD.page = "PLAN" end },
	{ "FPL", function() MFD.page = "FPL"; MFD.fpl_auto = true end },
}
local bad = 0
for _, cs in ipairs(cases) do
	cs[2]()
	PERF_OPT = false
	local a, na = rec(function() draw_mfd(0, 0, 1, true) end)
	PERF_OPT = true
	local b1 = rec(function() draw_mfd(0, 0, 1, true) end)
	local b2 = rec(function() draw_mfd(0, 0, 1, true) end)     -- from the route cache / colour cache
	local same = a == b1 and a == b2
	if not same then bad = bad + 1 end
	print(string.format("%-16s %5d draw calls  opt-off == opt-on: %s", cs[1], na, tostring(same)))
	if not same then
		local la, lb = {}, {}
		for l in a:gmatch("[^\n]+") do la[#la + 1] = l end
		for l in b2:gmatch("[^\n]+") do lb[#lb + 1] = l end
		for i = 1, math.max(#la, #lb) do if la[i] ~= lb[i] then print("  first diff at " .. i .. ":\n   off " .. tostring(la[i]) .. "\n   on  " .. tostring(lb[i])); break end end
	end
end
-- CDU pages
for _, pg in ipairs({ "NAV", "FPL", "DATA", "VNAV" }) do
	goto_page(pg)
	PERF_OPT = false
	local a, na = rec(function() draw_cdu(0, 0, 1, 0.85) end)
	PERF_OPT = true
	local b = rec(function() draw_cdu(0, 0, 1, 0.85) end)
	local b2 = rec(function() draw_cdu(0, 0, 1, 0.85) end)
	if not (a == b and a == b2) then bad = bad + 1 end
	print(string.format("CDU %-12s %5d draw calls  opt-off == opt-on: %s", pg, na, tostring(a == b and a == b2)))
end
vnav_update = real_vu
-- the route cache follows a flight plan change at once
PERF_OPT = true; MFD.page = "MAP"; set("tu154b2/custom/mfd/arc", 1); MFD.inset = false
local before = rec(function() draw_mfd(0, 0, 1, true) end)
fpl_delete_wpt = fpl_delete_wpt
table.remove(FPL.items, 5); fpl_changed("test delete")
local after = rec(function() draw_mfd(0, 0, 1, true) end)
PERF_OPT = false
local ref = rec(function() draw_mfd(0, 0, 1, true) end)
PERF_OPT = true
print("after an FPL change: picture changed", before ~= after, " equals opt-off", after == ref)
if after ~= ref then bad = bad + 1 end
print("RESULT", bad == 0 and "PASS" or "FAIL", "errors", DBG.errors)
