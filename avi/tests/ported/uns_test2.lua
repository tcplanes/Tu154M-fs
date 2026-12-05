STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
key("enter")
key("fpl"); key("lsk_l1"); type_("EPWA"); key("enter"); key("lsk_l2"); type_("EPKK"); key("enter")
key("menu"); key("lsk_l1"); type_("29"); key("enter"); key("key_1"); key("enter"); key("enter")
screen()
-- direct to the STAR entry before the destination line
local di = dest_index()
key("fpl"); UI.sub = math.ceil(di / 5); key("lsk_l" .. ((di - 1) % 5 + 1)); type_("GOVRI"); key("enter"); screen(); key("enter")
key("menu"); key("lsk_r4"); type_("GOVR4G"); key("enter"); key("enter"); screen(); type_("I25"); key("enter"); screen(); key("enter")
-- delete the discontinuities
for pass = 1, 3 do
	for k, it in ipairs(FPL.items) do
		if it.t == "DISC" then
			key("fpl"); UI.sub = math.ceil(k / 5); local r = (k - 1) % 5 + 1
			key("lsk_l" .. r); key("lsk_r1"); key("lsk_r1"); break
		end
	end
end
-- PBD waypoint entry with the +/- separator: GOVRI/090/10 inserted before the destination line, then removed again
di = dest_index()
key("fpl"); UI.sub = math.ceil(di / 5); key("lsk_l" .. ((di - 1) % 5 + 1)); type_("GOVRI"); key("plus_minus"); type_("090"); key("plus_minus"); type_("10"); screen(); key("enter"); screen(); key("enter")
print("PBD inserted: " .. tostring(FPL.items[di].w.id) .. " " .. fmt_lat(FPL.items[di].w.lat) .. " " .. fmt_lon(FPL.items[di].w.lon))
fpl_delete(di); fpl_changed("test remove pbd")
print("=== FLIGHT PLAN ===")
for i, it in ipairs(FPL.items) do print(string.format("%3d %-10s %-6s %-6s %-8s %s%s", i, it.t == "WPT" and it.w.id or it.label, it.proc or "", it.leg or "", it.via or "", fmt_cons(it.alt), it.hold and " HOLD" or "")) end

-- runway 29 threshold
local r = get_runway("EPWA", "RW29")
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = r.lat, r.lon, r.hdg, 0, 361, true
lnav_autolink("test")
print("leg after autolink: " .. (LN.fr_it and LN.fr_it.w.id or "-") .. " -> " .. (LN.to_it and LN.to_it.w.id or "-"))
local maxx, last_to = 0, nil
local function fly(seconds, tgt_alt, spd)
	local dt = 0.5
	for i = 1, math.floor(seconds / dt) do
		W.gs = math.min(spd, W.gs + 3 * dt)
		if W.gs > 150 then W.ground = false end
		if not W.ground then
			local cmd = (get("tu154b2/custom/SC/GTN750_roll_valid") == 1) and get("tu154b2/custom/SC/GTN750_roll") or 0
			if math.abs(cmd) > 15 then cmd = cmd + (math.abs(cmd) - 15) * 0.45 * (cmd > 0 and 1 or -1) end
			local d = cmd - W.bank; d = math.max(-4 * dt, math.min(4 * dt, d)); W.bank = W.bank + d
			local v = W.gs * 0.514444
			W.hdg = (W.hdg + math.deg(9.81 * math.tan(math.rad(W.bank)) / v) * dt) % 360
			local ta = tgt_alt
			if VN.active and VN.tgt_alt then ta = math.max(VN.tgt_alt, W.alt + (VN.vs_req or 0) / 60 * dt * 1.0) end
			if ta then local dv = ta - W.alt; W.alt = W.alt + math.max(-45, math.min(35, dv)) * dt end
		end
		local la, lo = gc_dest(W.lat, W.lon, W.hdg, W.gs * dt / 3600)
		W.lat, W.lon = la, lo
		frames(1)
		if not LN.turn and LN.mode == "FPL" and LN.to_it and (LN.leg_len or 0) > 3 and (LN.atk or 0) > 2 then maxx = math.max(maxx, math.abs(LN.xtk or 0)) end
		local to = LN.to_it and LN.to_it.w.id or "-"
		if to ~= last_to then print(string.format("  seq -> %-7s alt %5.0f hdg %3.0f bank %5.1f xtk %.2f vnav %s tgt %s vdev %.0f vsreq %.0f tod %.1f", to, W.alt, W.hdg, W.bank, LN.xtk or 0, tostring(VN.active), VN.tgt and VN.tgt.id or "-", VN.vdev or 0, VN.vs_req or 0, VN.tod or -1)); last_to = to end
	end
end
fly(90, 4000, 220)
for i = 1, 60 do
	fly(60, FPL.crz or 15000, 280)
	if LN.dr or not LN.to_it or LN.appr == 2 and LN.dist_to < 0.5 then break end
end
print(string.format("route done: dr %s appr %d mode %s maxxtk(established) %.2f NM, alt %.0f, errors %d", tostring(LN.dr), LN.appr, LN.mode, maxx, W.alt, DBG.errors))
key("nav"); screen()

-- holding entries: place the aircraft 15 NM from GOVRI on different headings
local fix = find_wpt("GOVRI", 50, 20)
for _, case in ipairs({ { "DIRECT", 200 }, { "PARALLEL", 300 }, { "TEARDROP", 50 } }) do
	local arr = case[2]
	local la, lo = gc_dest(fix.lat, fix.lon, (arr + 180) % 360, 15)
	W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground, W.bank = la, lo, arr, 260, 9000, false, 0
	LN.hold = nil; LN.mode = "FPL"; LN.dr = false
	lnav_dto_new(fix)
	arm_hold({ fix = fix, inbd = 200, turn = "R", leg_min = 1, entry = "AUTO" })
	local phases, mx = {}, 0
	for i = 1, 1800 do
		fly(0.5, 9000, 260)
		local ph = LN.hold and LN.hold.phase or "none"
		if phases[#phases] ~= ph then phases[#phases + 1] = ph end
		if LN.hold and LN.hold.active and (ph == "INBD" or ph == "OUTBD") and (LN.hold.circuits or 0) >= 1 then mx = math.max(mx, math.abs(LN.xtk)) end
		if LN.hold and (LN.hold.circuits or 0) >= 3 then break end
	end
	print(string.format("hold case arr %03d: entry %s, phases %s, circuits %d, max xtk on legs after 1st circuit %.2f NM",
		arr, tostring(LN.hold and LN.hold.entry_used), table.concat(phases, ">"), LN.hold and LN.hold.circuits or 0, mx))
	exit_hold()
	fly(240, 9000, 260)
	print("   after exit: mode " .. LN.mode .. " hold " .. tostring(LN.hold ~= nil) .. " to " .. (LN.to_it and LN.to_it.w.id or "-"))
end
print("errors " .. DBG.errors .. " " .. DBG.last_error)
debug_close()
