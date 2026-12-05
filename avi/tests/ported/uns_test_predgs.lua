STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
key("enter")
MFD.curves = true
local function wp(id, la, lo) return { id = id, lat = la, lon = lo, kind = "WPT" } end
local function from(w, brg, d, id) local la, lo = gc_dest(w.lat, w.lon, brg, d); return wp(id, la, lo) end
-- cruise at 480 kt, 60 NM before a STAR with a 120 deg turn at ST2 (3000 ft constraint): the drawn turn must be the
-- 250 kt one (radius ~2.6 NM), not the cruise one (~8 NM)
local A = wp("CR1", 52.0, 20.0); local S1 = from(A, 180, 60, "ST1"); local S2 = from(S1, 180, 12, "ST2"); local S3 = from(S2, 60, 12, "ST3"); local S4 = from(S3, 60, 10, "ST4")
local function run(proc, alt)
	fpl_clear()
	fpl_insert(#FPL.items + 1, { t = "WPT", w = A })
	for _, w in ipairs({ S1, S2, S3, S4 }) do fpl_insert(#FPL.items + 1, { t = "WPT", w = w, proc = proc, alt = alt }) end
	fpl_changed("test")
	W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground, W.bank = A.lat, A.lon, 180, 480, 33000, false, 0; frames(2)
	lnav_autolink("test"); frames(2)
	local legs = route_legs()
	-- the farthest the drawn path gets from ST2 (bigger radius -> the arc passes farther inside the corner)
	local best = 99
	for _, lg in ipairs(legs) do for i = 1, #lg.pts, 2 do best = math.min(best, gc_dist(S2.lat, S2.lon, lg.pts[i], lg.pts[i + 1])) end end
	print(string.format("%-28s closest drawn point to ST2 %.2f NM  (R480 %.2f, R250 %.2f), errors %d", tostring(proc) .. "/" .. tostring(alt and alt.a1),
		best, turn_radius(480, 22), turn_radius(250, 22), DBG.errors))
end
run(nil, nil)
run("STAR", nil)
run(nil, { d = "@", a1 = 3000 })
run("APP", nil)
