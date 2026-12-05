-- shared setup for the AVI UNS suite (s02..s08): booted FMS1+FMS2 with the nav database, plan entry by keys, a simple
-- flight model that follows the FMS roll command (GTN750_roll -> ABSU NVU roll mode), key helpers
STUB_WAIT_NAVDB = true
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\T.lua]])

function accept_both() key("lsk_l5"); key2("lsk_l5"); frames(1) end
-- FPL ORIGIN / DEST by keys on FMS n (WPT INFO -> ACCEPT by ENTER)
function enter_plan(n, orig, dest)
	T.press(n, "fpl"); T.press(n, "lsk_l1"); T.type(n, orig); T.press(n, "enter"); T.press(n, "enter")
	T.press(n, "lsk_l2"); T.type(n, dest); T.press(n, "enter"); T.press(n, "enter")
end
-- DEPART: runway by list number, SID by list number (nil = none)
function enter_depart(n, rw_no, sid_no)
	T.press(n, "menu"); T.press(n, "lsk_l4")
	T.type(n, tostring(rw_no)); T.press(n, "enter")
	if sid_no then T.type(n, tostring(sid_no)); T.press(n, "enter") end
	T.press(n, "lsk_r5")
end
function enter_arrive(n, rw_no, star_no, app_no, trans_no)
	T.press(n, "menu"); T.press(n, "lsk_r4")
	for _, k in ipairs({ rw_no, star_no, app_no, trans_no }) do if k then T.type(n, tostring(k)); T.press(n, "enter") end end
	T.press(n, "lsk_r5")
end
function fpl_ids(n)
	return T.in_fms(n or 1, function()
		local t = {}
		for i, it in ipairs(FPL.items) do t[i] = it.t == "WPT" and it.w.id or ("<" .. tostring(it.label or it.t) .. ">") end
		return table.concat(t, " ")
	end)
end
function to_id(n) return T.in_fms(n or 1, function() return LN.to_it and LN.to_it.w.id or "-" end) end
-- fly: speed / altitude targets, bank follows the roll command of the navigation FMS (as the ABSU NVU roll mode does),
-- limited to 4 deg/s. Returns max |XTK| after `settle` seconds.
FLY = { maxxtk = 0 }
function fly(seconds, tgt_alt, spd, settle)
	local dt = P_FRAME or 0.5
	local mx = 0
	for i = 1, math.floor(seconds / dt) do
		W.gs = math.min(spd, W.gs + 5 * dt)
		if W.gs > 150 then W.ground = false end
		if not W.ground then
			local cmd = (get("tu154b2/custom/SC/GTN750_roll_valid") == 1) and get("tu154b2/custom/SC/GTN750_roll") or 0
			local d = cmd - W.bank; d = math.max(-4 * dt, math.min(4 * dt, d)); W.bank = W.bank + d
			local v = W.gs * 0.514444
			W.hdg = (W.hdg + math.deg(9.81 * math.tan(math.rad(W.bank)) / v) * dt) % 360
			if tgt_alt then local dv = tgt_alt - W.alt; W.alt = W.alt + math.max(-35, math.min(35, dv)) * dt end
		end
		W.lat, W.lon = gc_dest(W.lat, W.lon, W.hdg, W.gs * dt / 3600)
		frames(1)
		if i * dt > (settle or 0) and LN.valid then mx = math.max(mx, math.abs(LN.xtk or 0)) end
	end
	FLY.maxxtk = mx
	return mx
end
-- EPWA RW29 stand (threshold, runway heading)
function at_runway(icao, rw)
	local r = get_runway(icao, rw)
	W.lat, W.lon, W.hdg, W.gs, W.ground, W.bank = r.lat, r.lon, r.hdg, 0, true, 0
	frames(2)
	return r
end
-- FPL line number of a waypoint ident on FMS n (first match)
function fpl_no(id, n) return T.in_fms(n or 1, function() for i, it in ipairs(FPL.items) do if it.t == "WPT" and it.w.id == id then return i end end end) end
