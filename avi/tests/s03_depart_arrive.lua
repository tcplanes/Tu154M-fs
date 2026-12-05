-- S03 DEPART / ARRIVE by keys on both FMS, departure runway line rule (user 2026-11-13/14):
--   with a runway selected, the runway waypoint RWxx (proc RWYDEP) REPLACES the origin airport line; the airport stays
--   FPL.orig (header / DEPART / ARRIVE / PERF / FUEL); runway cleared or its line deleted -> airport is line 1 again
TEST_NAME = "s03_depart_arrive"
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\suite_lib.lua]])
accept_both()
for _, n in ipairs({ 1, 2 }) do
	local p = "fms" .. n .. "_"
	enter_plan(n, "EPWA", "EPKK")
	T.press(n, "menu"); T.press(n, "lsk_l4")
	T.page(p .. "depart_page", n, "DEPART")
	T.row(p .. "depart_title", n, 1, "DEPARTURE 1/1", true)
	T.row(p .. "depart_airport", n, 3, "EPWA$")
	T.row(p .. "depart_rwy_list1", n, 3, "^1  11", false)
	T.row(p .. "depart_rwy_list3", n, 5, "^3  29", false)
	T.type(n, "3"); T.press(n, "enter")
	T.row(p .. "sel_sid_label", n, 2, "^SEL SID")
	T.row(p .. "rwy29_selected", n, 5, "29$")
	T.row(p .. "sid4_olil6g", n, 5 + 0, "^3  LOLS7G", false)
	T.type(n, "4"); T.press(n, "enter")       -- OLIL6G
	T.row(p .. "sid_shown", n, 7, "OLIL6G", true)
	T.press(n, "lsk_r5")
	T.page(p .. "fpl_after_depart", n, "FPL")
	-- runway line rule
	T.row(p .. "line1_is_runway", n, 3, "^ 1 RW29 ")
	T.hasnt(p .. "no_airport_line", n, " %d EPWA ")
	T.row(p .. "runway_course", n, 4, "CRS288'", true)
	T.check(p .. "orig_kept", T.in_fms(n, function() return FPL.orig and FPL.orig.id end) == "EPWA", "FPL.orig", n)
	T.check(p .. "rwy_proc", T.in_fms(n, function() return FPL.items[1].proc end) == "RWYDEP", "item 1 proc", n)
	local ids = fpl_ids(n)
	T.check(p .. "sid_fixes", ids:find("^RW29 ") and ids:find("EPKK$") and not ids:find("RW29.*RW29"), ids, n)
	-- ARRIVE: RW07, STAR 1 (GOVR4H), APPR 1 (VORD07), transition 1
	enter_arrive(n, 1, 1, 1, 1)
	T.page(p .. "fpl_after_arrive", n, "FPL")
	ids = fpl_ids(n)
	T.check(p .. "star_fixes", ids:find("GOVRI") ~= nil and ids:find("KK601") ~= nil, ids, n)
	T.check(p .. "still_runway_first", ids:find("^RW29 ") ~= nil, ids, n)
	T.press(n, "menu"); T.press(n, "lsk_r4")
	T.row(p .. "arrive_star", n, 7, "GOVR4H", true)
	T.row(p .. "arrive_appr", n, 9, "VORD07", true)
	T.row(p .. "arrive_rwy", n, 5, "#?07 ?$")
	T.press(n, "fpl")
end
-- FMS1 / FMS2 plans equal (same keys) but independent objects
T.check("plans_equal", fpl_ids(1) == fpl_ids(2), fpl_ids(1) .. " / " .. fpl_ids(2))
-- deleting the runway line: the airport becomes line 1 again (fpl_delete + relink on the ground)
fpl_delete(1); fpl_changed("test delete rwy"); frames(2)
goto_page("FPL", 1)
T.row("airport_back_line1", 1, 3, "^ 1 EPWA ")
T.check("fms2_runway_kept", fpl_ids(2):find("^RW29 ") ~= nil, fpl_ids(2), 2)
-- departure with the SID's first coded fix = the runway: no duplicate RWxx (EPWA RW29 SID list: check all SIDs)
local dup = {}
for i = 1, 6 do
	fpl_clear(); set_origin({ id = "EPWA", lat = 52.16575, lon = 20.96711, kind = "APT", elev = 361 })
	set_dest({ id = "EPKK", lat = 50.07772, lon = 19.78484, kind = "APT", elev = 791 })
	local P = load_cifp("EPWA"); local sids = {}
	for nm in pairs(P.SID or {}) do sids[#sids + 1] = nm end
	table.sort(sids)
	local nm = sids[i]
	if nm then
		load_departure("RW29", nm, nil); frames(1)
		local ids = fpl_ids(1)
		local _, c = ids:gsub("RW29", "")
		if c ~= 1 then dup[#dup + 1] = nm .. ":" .. ids end
	end
end
T.check("no_duplicate_runway", #dup == 0, table.concat(dup, " | "), false)
T.done()
