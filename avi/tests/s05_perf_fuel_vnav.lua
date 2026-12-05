-- S05 PERF / FUEL pages and entries, VNAV advisory (VNAV PATH page, altitude entry, FPA / V/S); VNAV is advisory only:
-- no pitch / vertical coupling output may be written (user 2026-11-09 "do not add any vnav mode there")
TEST_NAME = "s05_perf_fuel_vnav"
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\suite_lib.lua]])
accept_both(); enter_plan(1, "EPWA", "EPKK"); enter_depart(1, 3, 4); enter_arrive(1, 1, 1, 1, 1)
enter_plan(2, "EPWA", "EPGD")
-- PERF 1/2 (stub world: 90000 kg, 30000 kg fuel, 3 x 0.8 kg/s)
key("perf")
T.row("perf_title", 1, 1, "PERF 1/2", true)
T.row("perf_dist", 1, 4, "^DIST 303")
T.row("perf_now_wt", 1, 8, "^90000  WT")
T.row("perf_fuel", 1, 9, "^30000  FUEL ONBRD")
T.row("perf_endurance", 1, 10, "^03%+28  ENDURANCE")     -- 30000 / 8640 kg/h = 3 h 28 min
key("next")
T.row("manperf_title", 1, 1, "MAN PERF 2/2", true)
T.row("manperf_type", 1, 2, "^TU154M")
T.row("manperf_v1", 1, 4, "^V1 ")
-- FUEL 1/5: PAX entry (LSK puts the cursor, then digits + ENTER), ZFW follows
key("fuel")
T.row("fuel_title", 1, 1, "FUEL   1/5", true)
T.row("fuel_basic", 1, 3, "^55300")
key("lsk_l2"); if UI.cur ~= "paxn" then key("lsk_l2") end   -- 2L: PAX weight field first, PAX count on the second press
T.check("fuel_pax_cursor", UI.cur == "paxn", "cursor " .. tostring(UI.cur), 1)
type_("100"); key("enter")
T.row("fuel_pax", 1, 4, "^PAX%(100%)@80")
T.row("fuel_pax_wt", 1, 5, "^8000")
T.row("fuel_zfw", 1, 9, "^63300")
-- entry before the cursor = INVALID ENTRY (scratchpad on another field)
key("lsk_l3"); type_("ABC"); key("enter")
T.check("fuel_invalid_entry", UI.err == "INVALID ENTRY" or UI.err ~= nil, "no error for ABC on CARGO: " .. tostring(UI.err), 1)
UI.buf = ""; UI.err = nil; UI.cur = nil; goto_page("FUEL", 2)
T.row("fuel2_flow", 1, 3, "^8640")
T.row("fuel2_dest", 1, 5, "^TO EPKK")
goto_page("FUEL", 3)
T.row("fuel3_onboard", 1, 7, "ONBOARD +30000")
-- FMS2 fuel independent of the FMS1 PAX entry
key2("fuel")
T.row("fms2_fuel_pax_zero", 2, 4, "^PAX%(  0%)")
-- VNAV PATH: climb out, enter 8000 at the TO waypoint (3R): FPA and V/S advisory shown
at_runway("EPWA", "RW29"); fly(60, 3000, 220); fly(150, 12000, 300)
key("vnav")
T.row("vnav_title", 1, 1, "VNAV PATH 1/2", true)
T.row("vnav_fr_ppos", 1, 5, "^FR PPOS")
T.row("vnav_to", 1, 7, "^TO %u")
T.row("vnav_cncl_vto", 1, 11, "<CNCL VNAV          VTO>", true)
key("lsk_r3"); type_("8000"); key("enter")
T.check("vnav_entry_ok", UI.err == nil, "error " .. tostring(UI.err), 1)
T.row("vnav_alt_shown", 1, 7, "@8000", true)
T.row("vnav_fpa_vs", 1, 6, "%d%.%d%d' +[%+%-]?%d+$")
-- FUEL NOT CONFIRMED message until the fuel is confirmed
T.check("msg_fuel_not_confirmed", (function() for _, m in ipairs(MSGS) do if m.text:find("FUEL NOT CONFIRMED") then return true end end end)(), "message missing", false)
-- advisory only: no pitch / vertical speed / altitude command to the ABSU
local bad = {}
for k in pairs(SET_NAMES) do
	if (k:find("absu") or k:find("pitch") or k:find("vs_cmd") or k:find("vvi") or k:find("/autopilot/")) and not k:find("^sim/flightmodel") then bad[#bad + 1] = k end
end
T.check("vnav_no_vertical_coupling", #bad == 0, table.concat(bad, ", "), false)
-- only the lateral outputs go to the ABSU NVU roll mode
T.check("lateral_outputs_written", SET_NAMES["tu154b2/custom/SC/GTN750_roll"] and SET_NAMES["tu154b2/custom/SC/GTN750_roll_valid"], "no GTN750_roll writes", false)
-- VTO page
goto_page("VNAV", 1); key("lsk_r5")
T.page("vto_page", 1, "VTO")
T.done()
