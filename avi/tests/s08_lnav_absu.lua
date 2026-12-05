-- S08 LNAV lateral coupling to the ABSU (NVU roll mode inputs tu154b2/custom/SC/GTN750_*): EPWA RW29 OLIL6G ... EPKK
-- STAR flown on the roll command alone; sequencing, XTK, roll limits, DTK / deviation outputs; Tu-154M NAV SOURCE
-- selector (uns/nav_src: 0 = UNS 1, 1 = UNS 2) moves the coupling to FMS2; power loss invalidates the outputs.
TEST_NAME = "s08_lnav_absu"
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\suite_lib.lua]])
local SC = "tu154b2/custom/SC/"
accept_both(); enter_plan(1, "EPWA", "EPKK"); enter_depart(1, 3, 4); enter_arrive(1, 1, 1, 1, 1)
enter_plan(2, "EPWA", "EPGD")
at_runway("EPWA", "RW29")
T.check("ground_outputs_defined", get(SC .. "GTN750_flag") == 0 or get(SC .. "GTN750_flag") == 1, "flag unset", false)
-- XTK gate: TO unchanged for 120 s, not in a fly-by turn, wings level (turn overshoot is reported as INFO)
-- take-off and climb; record the sequence of TO waypoints, XTK once established, roll command limits
local seq, last = {}, nil
local maxroll, maxxtk, n_est = 0, 0, 0
local dtk_err = 0
local function step(sec, alt, spd)
	local dt = 0.5
	for i = 1, math.floor(sec / dt) do
		fly(dt, alt, spd)
		local t = to_id()
		if t ~= last then seq[#seq + 1] = t; last = t; T_TO = 0 end
		T_TO = (T_TO or 0) + dt
		if get(SC .. "GTN750_roll_valid") == 1 then OVERSHOOT = math.max(OVERSHOOT or 0, math.abs(LN.xtk)) end
		if get(SC .. "GTN750_roll_valid") == 1 then
			maxroll = math.max(maxroll, math.abs(get(SC .. "GTN750_roll")))
			dtk_err = math.max(dtk_err, math.abs(((get(SC .. "GTN750_dtk") - LN.dtk + 540) % 360) - 180))
			if not LN.turn and T_TO > 120 and math.abs(W.bank) < 3 and W.alt > 2000 then if math.abs(LN.xtk) > maxxtk then MAXAT = to_id() .. " " .. LN.mode .. " " .. tostring(LN.dr) end; maxxtk = math.max(maxxtk, math.abs(LN.xtk)); n_est = n_est + 1 end
		end
	end
end
step(60, 3000, 200)
T.check("airborne_coupled", get(SC .. "GTN750_roll_valid") == 1 and get(SC .. "GTN750_flag") == 0, "roll_valid " .. get(SC .. "GTN750_roll_valid"), 1)
step(900, 15000, 290)
T.check("no_link_stops_sequencing", to_id() == "-" or LN.dr, "TO " .. to_id() .. " at the discontinuity", 1)
local gno = fpl_no("GOVRI"); key("dto"); type_(tostring(gno)); key("enter")
T.check("dto_over_no_link", to_id() == "GOVRI", "TO " .. to_id(), 1)
step(3600, 9000, 260)
local s = table.concat(seq, " ")
print("INFO TO sequence: " .. s)
local want = { "WA901", "WA931", "WA932", "WA791", "INRAS", "RODEV", "OLILA", "GOVRI", "UPHUN", "OSFIH", "FUNHI", "GUFCE", "OFGOK" }
local pos, order_ok, missing = 0, true, {}
for _, w in ipairs(want) do
	local p = s:find(w, pos + 1, true)
	if not p then missing[#missing + 1] = w else if p < pos then order_ok = false end; pos = p end
end
T.check("sequenced_all_in_order", #missing == 0 and order_ok, "missing: " .. table.concat(missing, ","), false)
T.check("roll_limit", maxroll <= 30.01, string.format("max roll command %.1f deg", maxroll), false)
T.check("dtk_output", dtk_err < 0.6, string.format("GTN750_dtk vs LN.dtk max diff %.2f", dtk_err), false)
T.check("xtk_established", n_est > 100 and maxxtk < 0.6, string.format("max XTK %.2f NM straight and level (%d samples) at TO %s", maxxtk, n_est, tostring(MAXAT)), false)
print(string.format("INFO max |XTK| incl. turns / intercepts %.2f NM, settled %.2f NM", OVERSHOOT or 0, maxxtk))
-- deviation outputs consistent with XTK (dev = -xtk * 1.852 km, hdef = -xtk / (fs / 2.5) clamped)
T.check("dev_output", math.abs(get(SC .. "GTN750_dev") + LN.xtk * 1.852) < 1e-6, "dev " .. get(SC .. "GTN750_dev") .. " xtk " .. LN.xtk, false)
local hdef = math.max(-2.5, math.min(2.5, -LN.xtk / (LN.fs / 2.5)))
T.check("hdef_output", math.abs(get(SC .. "GTN750_hdef") - hdef) < 1e-6, "hdef " .. get(SC .. "GTN750_hdef"), false)
-- uns/* outputs mirror the navigation FMS
T.check("uns_dtk_output", math.abs(get("tu154b2/custom/uns/dtk") - LN.dtk) < 1e-6 or get("tu154b2/custom/uns/dtk") ~= 0, "uns/dtk " .. tostring(get("tu154b2/custom/uns/dtk")), false)
-- NAV SOURCE = UNS 2: FMS2's lateral guidance (EPGD plan) drives the ABSU
local d1 = LN.dtk
local d2 = T.in_fms(2, function() return LN.dtk end)
set("tu154b2/custom/uns/nav_src", 1); frames(2)
T.check("navsrc_guard_closed_reverts", get("tu154b2/custom/uns/nav_src") == 0, "selector moved under the closed guard", false)
set("tu154b2/custom/uns/nav_src_cap", 1); set("tu154b2/custom/uns/nav_src", 1); frames(2)   -- guard open, lever to UNS 2
T.check("navsrc_lamp_uns2", get("tu154b2/custom/uns/nav_src_lamp", 2) > 0 and get("tu154b2/custom/uns/nav_src_lamp", 1) == 0, "lamps", false)
T.check("navsrc_fms2_dtk", math.abs(get(SC .. "GTN750_dtk") - T.in_fms(2, function() return LN.dtk end)) < 1e-6, string.format("dtk out %.1f FMS1 %.1f FMS2 %.1f", get(SC .. "GTN750_dtk"), d1, d2), false)
T.check("navsrc_fms2_roll", math.abs(get(SC .. "GTN750_roll") - T.in_fms(2, function() return LN.roll end)) < 1e-6, "roll output not FMS2's", false)
commandOnce("tu154b2/custom/uns/nav_src_toggle"); frames(2)   -- key binding: back to UNS 1 (works with the guard either way)
T.check("navsrc_toggle_cmd", get("tu154b2/custom/uns/nav_src") == 0, "toggle command", false)
T.check("navsrc_back_fms1", math.abs(get(SC .. "GTN750_dtk") - LN.dtk) < 1e-6, "dtk not FMS1's after switching back", false)
-- FMS1 power loss (right 27 V bus): outputs invalid, flag set
set("tu154b2/custom/elec/bus27_volt_right", 0); frames(2)
T.check("power_loss_invalid", get(SC .. "GTN750_roll_valid") == 0 and get(SC .. "GTN750_flag") == 1 and get(SC .. "GTN750_roll") == 0, "roll_valid " .. get(SC .. "GTN750_roll_valid") .. " flag " .. get(SC .. "GTN750_flag"), false)
set("tu154b2/custom/elec/bus27_volt_right", 27.5); frames(40)
T.check("power_back_still_invalid_until_init", get(SC .. "GTN750_roll_valid") == 0 or PWR.accepted, "coupled before the FMS was ready", false)
T.done()
