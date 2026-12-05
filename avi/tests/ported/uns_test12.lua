STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
key("enter")
key("fpl"); key("lsk_l1"); type_("EPWA"); key("enter"); key("lsk_l2"); type_("EPKK"); key("enter")
-- departure: runway 33 + SID; the origin line must become EPWA at the RW33 threshold, no separate runway line
key("menu"); key("lsk_l1"); type_("33"); key("enter"); key("key_1"); key("enter"); key("enter")
screen()
print("DEPART cursor after selection: " .. tostring(UI.cur) .. " page " .. UI.page)
print("=== FLIGHT PLAN ===")
for i, it in ipairs(FPL.items) do print(string.format("%3d %-10s %-6s %s", i, it.t == "WPT" and it.w.id or it.label, it.proc or "", it.t == "WPT" and string.format("%.4f %.4f rwy %s", it.w.lat, it.w.lon, tostring(it.w.rwy)) or "")) end
local r33 = get_runway("EPWA", "RW33")
print(string.format("RW33 threshold %.4f %.4f, FPL.orig %s %.4f %.4f", r33.lat, r33.lon, FPL.orig.id, FPL.orig.lat, FPL.orig.lon))
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = r33.lat, r33.lon, r33.hdg, 0, 361, true
lnav_autolink("test")
print("leg after autolink: " .. (LN.fr_it and LN.fr_it.w.id or "-") .. " -> " .. (LN.to_it and LN.to_it.w.id or "-"))
key("fpl"); screen()

local function fly(seconds, spd, wind_dir, wind_kt)
	local dt = 0.5
	for i = 1, math.floor(seconds / dt) do
		W.gs = spd
		local cmd = (get("tu154b2/custom/SC/GTN750_roll_valid") == 1) and get("tu154b2/custom/SC/GTN750_roll") or 0
		if math.abs(cmd) > 15 then cmd = cmd + (math.abs(cmd) - 15) * 0.45 * (cmd > 0 and 1 or -1) end
		cmd = math.max(-26, math.min(26, cmd))
		local d = cmd - W.bank; d = math.max(-4 * dt, math.min(4 * dt, d)); W.bank = W.bank + d
		local v = W.gs * 0.514444
		W.hdg = (W.hdg + math.deg(9.81 * math.tan(math.rad(W.bank)) / v) * dt) % 360
		local la, lo = gc_dest(W.lat, W.lon, W.hdg, W.gs * dt / 3600)
		if wind_kt and wind_kt > 0 then la, lo = gc_dest(la, lo, (wind_dir + 180) % 360, wind_kt * dt / 3600) end
		W.lat, W.lon = la, lo
		frames(1)
	end
end

-- holding entries from many directions and speeds: established within limits, no loops
local fix = find_wpt("GOVRI", 50, 20)
local worst = 0
for _, spd in ipairs({ 230, 290, 340 }) do
	for arr = 0, 330, 30 do
		for _, turn in ipairs({ "R", "L" }) do
			local la, lo = gc_dest(fix.lat, fix.lon, (arr + 180) % 360, 12)
			W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground, W.bank = la, lo, arr, spd, 9000, false, 0; frames(2)
			cancel_hold(true); LN.mode = "FPL"; LN.dr = false
			lnav_dto_new(fix)
			arm_hold({ fix = fix, inbd = 270, turn = turn, leg_min = 1, entry = "AUTO" })
			local hasline = false; for _, it in ipairs(FPL.items) do if it.t == "HOLD" then hasline = true end end
			local phases, mx, far = {}, 0, 0
			local t = 0
			for i = 1, 2400 do
				fly(0.5, spd, 300, 30); t = t + 0.5
				local h = LN.hold
				local ph = h and h.phase or "none"
				if phases[#phases] ~= ph then phases[#phases + 1] = ph end
				if h and h.active then far = math.max(far, gc_dist(W.lat, W.lon, fix.lat, fix.lon)) end
				if h and h.active and (h.circuits or 0) >= 1 then mx = math.max(mx, math.abs(LN.xtk)) end
				if h and (h.circuits or 0) >= 2 then break end
			end
			local h = LN.hold
			local R = h and h.R or 0
			local bad = (not h) or (h.circuits or 0) < 2 or far > 2 * R + (h.L or 0) + 4 or mx > 0.6
			if bad or (arr % 90 == 0 and turn == "R") then
				print(string.format("%s spd %d arr %03d turn %s: entry %-8s circuits %d far %.1f NM (R %.1f L %.1f) xtk %.2f line %s phases %s", bad and "BAD " or "ok  ", spd, arr, turn,
					tostring(h and h.entry_used), h and h.circuits or 0, far, R, h and h.L or 0, mx, tostring(hasline), table.concat(phases, ">")))
			end
			if bad then worst = worst + 1 end
		end
	end
end
print("hold cases bad: " .. worst)
-- FPL page with the hold line
cancel_hold(true)
lnav_dto_new(fix); arm_hold({ fix = fix, inbd = 270, turn = "R", leg_min = 1, entry = "AUTO" })
key("fpl"); local hk = 0; for k, it in ipairs(FPL.items) do if it.t == "HOLD" then hk = k end end; UI.sub = math.ceil(math.max(hk, 1) / 5); screen()
-- DEL on the hold line cancels the hold
local r = (hk - 1) % 5 + 1
key("lsk_l" .. r); screen(); key("lsk_r1"); key("lsk_r1")
print("after DEL hold line: LN.hold " .. tostring(LN.hold ~= nil))
-- hold page defaults
UI.ctx.hold_fix = nil
key("fpl"); UI.sub = 1; key("lsk_l3"); key("lsk_r5"); screen()
print("errors " .. DBG.errors)
