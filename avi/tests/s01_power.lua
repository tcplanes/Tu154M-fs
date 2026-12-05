-- S01 power-up, both FMS: CDU DATA BUS FAIL (FMC_BUS_DELAY 5.5 s), self test, INIT page, ACCEPT; power off / on again
TEST_NAME = "s01_power"
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]]); dofile(AVI_TESTS or [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\T.lua]])
local KLN = "tu154b2/custom/switchers/ovhd/kln_on"
T.check("fms2_present", FMS2_ON == true, "FMS2_ON false (acf name must contain 154M)", false)
-- start from power off
set(KLN, 0); frames(4)
T.check("fms1_off", not PWR.on, "PWR.on with kln_on 0", false)
for _, n in ipairs({ 1, 2 }) do T.check("fms" .. n .. "_dark", T.in_fms(n, function() return not PWR.on end) and cdu_drawn_text(n) == "", "screen not dark", n) end
set(KLN, 1); frames(1)   -- 0.5 s after power on
for _, n in ipairs({ 1, 2 }) do
	T.check("fms" .. n .. "_bus_fail", cdu_drawn_text(n):find("CDUDATABUSFAIL", 1, true) ~= nil, "no CDU DATA BUS FAIL: " .. cdu_drawn_text(n):sub(1, 60), n)
	T.check("fms" .. n .. "_bus_fail_grid_empty", table.concat((cdu_rows(n))):match("^%s*$") ~= nil, "grid not empty during bus fail", n)
end
frames(9)                -- 5.0 s: still DATA BUS FAIL
T.check("bus_fail_5s", cdu_drawn_text(1):find("CDUDATABUSFAIL", 1, true) ~= nil, "bus fail ended before 5.5 s", 1)
frames(2)                -- 6.0 s: self test
for _, n in ipairs({ 1, 2 }) do
	T.row("fms" .. n .. "_selftest_title", n, 1, "UNS - 1", true)
	T.row("fms" .. n .. "_selftest_acft", n, 3, "TUPOLEV TU-154M", true)
	T.row("fms" .. n .. "_selftest_cpu", n, 5, "CPU", true)
end
frames(12)               -- 12 s: INIT page
for _, n in ipairs({ 1, 2 }) do
	T.page("fms" .. n .. "_init_page", n, "INIT")
	T.row("fms" .. n .. "_init_title", n, 1, "INIT", true)
	T.row("fms" .. n .. "_init_pos_lat", n, 5, "N  52 09.18", true)
	T.row("fms" .. n .. "_init_pos_lon", n, 6, "E 020 58.62", true)
	T.has("fms" .. n .. "_init_navdb", n, "NAV DATABASE", true)
	T.row("fms" .. n .. "_init_accept", n, 11, "<ACCEPT", true)
	T.row("fms" .. n .. "_init_fmc_ver", n, 11, "1002.6", true)
end
-- ACCEPT (5L) on both -> NAV page
key("lsk_l5"); key2("lsk_l5"); frames(2)
for _, n in ipairs({ 1, 2 }) do
	T.check("fms" .. n .. "_accepted", T.in_fms(n, function() return PWR.accepted end) == true, "not accepted", n)
	T.hasnt("fms" .. n .. "_accept_gone", n, "ACCEPT", true); T.row("fms" .. n .. "_pos_annunc_gone", n, 1, "^        INIT"); T.row("fms" .. n .. "_xfill_prompt", n, 7, "XFILL>$")
end
screen("FMS1 after ACCEPT", 1); screen("FMS2 after ACCEPT", 2)
-- navdb loads in the background
local k = 0; while not NAVDB.awy_ready and k < 4000 do frames(1); k = k + 1 end
T.check("navdb_ready", NAVDB.awy_ready and NAVDB.n_idents > 100000, "navdb idents " .. tostring(NAVDB.n_idents), false)
-- FMS2 alone loses power (left 27 V bus): FMS1 stays on
set("tu154b2/custom/elec/bus27_volt_left", 0); frames(2)
T.check("fms2_off_left_bus", not T.in_fms(2, function() return PWR.on end), "FMS2 still on without the left bus", false)
T.check("fms1_on_right_bus", PWR.on, "FMS1 lost power with the left bus", false)
set("tu154b2/custom/elec/bus27_volt_left", 27.5); frames(1)
T.check("fms2_repower_bus_fail", cdu_drawn_text(2):find("CDUDATABUSFAIL", 1, true) ~= nil, "no DATA BUS FAIL after repower", 2)
frames(30)
screen("FMS2 after short power loss", 2)
-- short interruption with a plan: POWER FAIL resume page (STBY) - only when a flight plan exists; none here -> INIT
T.check("fms2_repower_page", T.in_fms(2, function() return UI.page end) == "INIT", "page after repower without plan", 2)
T.done()
