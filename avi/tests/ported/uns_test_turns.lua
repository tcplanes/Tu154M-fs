STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
key("enter")
MFD.curves = true

local function wp(id, la, lo) return { id = id, lat = la, lon = lo, kind = "WPT" } end
local function from(w, brg, d, id) local la, lo = gc_dest(w.lat, w.lon, brg, d); return wp(id, la, lo) end
local function seg_dist(px, py, ax, ay, bx, by)
	local vx, vy = bx - ax, by - ay; local l2 = vx * vx + vy * vy
	local t = l2 > 0 and math.max(0, math.min(1, ((px - ax) * vx + (py - ay) * vy) / l2)) or 0
	local dx, dy = ax + t * vx - px, ay + t * vy - py
	return math.sqrt(dx * dx + dy * dy)
end
local function dist_to(path, la, lo)
	local best = 99
	for i = 1, #path - 3, 2 do
		local ax, ay = to_xy(la, lo, path[i], path[i + 1]); local bx, by = to_xy(la, lo, path[i + 2], path[i + 3])
		best = math.min(best, seg_dist(0, 0, ax, ay, bx, by))
	end
	return best
end
-- the path as drawn on the MFD from now on: DTO arc + line to the TO turn, or the active leg, then the following legs
local function drawn_path()
	local legs = route_legs(); local ti = to_index(); local p = {}
	local function add(t) for i = 1, #t do p[#p + 1] = t[i] end end
	if LN.fr_pt and LN.fr_pt.arc then add(LN.fr_pt.arc); if legs.to_entry then add(legs.to_entry) end end
	for _, lg in ipairs(legs) do if lg.k > ti or (lg.k == ti and not LN.fr_pt) then add(lg.pts) end end
	return p
end

local function fly(name, wpts, start, hdg, setup, stop_id)
	fpl_clear()
	for _, w in ipairs(wpts) do fpl_insert(#FPL.items + 1, { t = "WPT", w = w }) end
	fpl_changed("test")
	W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground, W.bank = start.lat, start.lon, hdg, 250, 9000, false, 0; frames(2)
	lnav_autolink("test"); frames(1)
	if setup then setup() end
	frames(1)
	local path = drawn_path()
	local dt, mx, at_id, maxbank = 0.5, 0, "-", 0
	local seen = {}
	for i = 1, 4000 do
		local cmd = (get("tu154b2/custom/SC/GTN750_roll_valid") == 1) and get("tu154b2/custom/SC/GTN750_roll") or 0
		if math.abs(cmd) > 15 then cmd = cmd + (math.abs(cmd) - 15) * 0.45 * (cmd > 0 and 1 or -1) end
		local d = cmd - W.bank; d = math.max(-4 * dt, math.min(4 * dt, d)); W.bank = W.bank + d
		maxbank = math.max(maxbank, math.abs(W.bank))
		W.hdg = (W.hdg + math.deg(9.81 * math.tan(math.rad(W.bank)) / (W.gs * 0.514444)) * dt) % 360
		W.lat, W.lon = gc_dest(W.lat, W.lon, W.hdg, W.gs * dt / 3600)
		frames(1)
		local dv = dist_to(path, W.lat, W.lon)
		if dv > mx then mx = dv; at_id = LN.to_it and LN.to_it.w.id or "-" end
		if LN.to_it then seen[LN.to_it.w.id] = true end
		if LN.to_it and LN.to_it.w.id == stop_id then break end
	end
	print(string.format("%-34s max deviation flown vs drawn %.2f NM (leg to %s), max bank %.0f deg, reached %s: %s, errors %d", name, mx, at_id, maxbank, stop_id, tostring(seen[stop_id] == true), DBG.errors))
end

-- 1: 160 deg reversal at B (KUXEN -> OGRAR case), normal leg
local A = wp("TA", 52.0, 20.0); local B = from(A, 0, 25, "TB"); local C = from(B, 160, 9, "TC"); local D = from(C, 160, 20, "TD")
fly("reversal 160 at B", { A, B, C, D }, from(A, 0, 3, "S"), 0, nil, "TD")
-- 2: direct-to B, then the 160 deg reversal
fly("DTO then reversal 160", { A, B, C, D }, from(A, 80, 6, "S"), 20, function() lnav_dto(FPL.items[2]) end, "TD")
-- 3: short legs: 60 deg turn, 3 NM leg, 100 deg turn (overlapping anticipation)
local B3 = from(A, 0, 25, "SB"); local C3 = from(B3, 60, 3, "SC"); local D3 = from(C3, 160, 20, "SD"); local E3 = from(D3, 160, 10, "SE")
fly("short legs 60/3NM/100", { A, B3, C3, D3, E3 }, from(A, 0, 3, "S"), 0, nil, "SE")
-- 4: direct-to a waypoint close behind (inside the turn circle)
local P4 = from(A, 0, 10, "P4"); local W4 = from(P4, 150, 1.2, "W4"); local X4 = from(W4, 200, 20, "X4"); local Y4 = from(X4, 200, 10, "Y4")
fly("DTO close behind", { A, W4, X4, Y4 }, P4, 0, function() lnav_dto(FPL.items[2]) end, "Y4")
-- 5: plain 90 deg turn (regression)
local B5 = from(A, 0, 25, "NB"); local C5 = from(B5, 90, 25, "NC"); local D5 = from(C5, 90, 10, "ND")
fly("normal 90", { A, B5, C5, D5 }, from(A, 0, 3, "S"), 0, nil, "ND")
