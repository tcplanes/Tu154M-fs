-- S02 INIT + flight plan entry by CDU keys, both FMS independent
TEST_NAME = "s02_init_fpl"
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\suite_lib.lua]])
accept_both()
-- FMS1: origin by keys, WPT INFO page with ACCEPT
key("fpl"); T.row("fpl_empty_line1", 1, 3, "^ 1 +$")
key("lsk_l1"); type_("EPWA")
T.row("scratch_on_line", 1, 3, " 1 EPWA", true)
key("enter")
T.page("wptinfo_page", 1, "WPTINFO")
T.row("wptinfo_name", 1, 2, "EPWA AIRPORT", true)
T.row("wptinfo_lat", 1, 3, "N  52 09.9", true)
T.row("wptinfo_lon", 1, 4, "E 020 58.0", true)
T.row("wptinfo_elev", 1, 8, "ELEV +36%d", false)
T.row("wptinfo_accept", 1, 11, "<ACCEPT          RETURN>", true)
key("enter")
T.page("back_on_fpl", 1, "FPL")
T.row("origin_line", 1, 3, " 1 EPWA    --:--", true)
key("lsk_l2"); type_("EPKK"); key("enter"); key("enter")
T.row("leg_crs_dist", 1, 4, "194'    133NM", true)
T.row("dest_line_to", 1, 5, " 2>EPKK", true)
T.check("fpl_items_fms1", fpl_ids(1) == "EPWA EPKK", fpl_ids(1))
-- insert an en-route waypoint before the destination (line 2): BAMSO
key("lsk_l2"); type_("BAMSO"); key("enter")
local pg = UI.page
if pg ~= "FPL" then key("enter") end   -- WPT INFO / candidate list -> ACCEPT
T.check("insert_bamso", fpl_ids(1) == "EPWA BAMSO EPKK", fpl_ids(1))
T.row("bamso_line", 1, 5, " 2.BAMSO")   -- TO marker stays on EPKK on the ground (not asserted)
-- FMS2: its own plan, FMS1 unchanged
enter_plan(2, "EPWA", "EPGD")
T.check("fpl_items_fms2", fpl_ids(2) == "EPWA EPGD", fpl_ids(2), 2)
T.check("fms1_independent", fpl_ids(1) == "EPWA BAMSO EPKK", fpl_ids(1))
T.row("fms2_screen_dest", 2, 5, " 2>EPGD", true)
T.row("fms1_screen_kept", 1, 5, " 2.BAMSO")
-- FPL page 2+: paging with NEXT / PREV (3 lines fit page 1, no page 2 here)
T.row("fpl_page_count", 1, 1, "FPL   1/ 1", true)
-- airway entry: EPWA ... via lat/lon waypoint entry N5200.0E01900.0 on line 3 (before EPKK)
key("fpl"); key("lsk_l3"); type_("N5200.0E01900.0"); key("enter")
if UI.page ~= "FPL" then key("enter") end
T.check("latlon_wpt_inserted", #FPL.items == 4, fpl_ids(1))
screen("FMS1 plan", 1); screen("FMS2 plan", 2)
-- FPL MENU page layout (1002.6)
key("menu")
T.row("fplmenu_title", 1, 1, "FPL MENU 1/3", true)
T.row("fplmenu_depart_arrive", 1, 9, "<DEPART          ARRIVE>", true)
T.row("fplmenu_delete", 1, 11, "<DELETE FPL      RETURN>", true)
-- DELETE FPL: armed (first press) then confirmed
key("lsk_l5"); screen("delete armed", 1)
key("lsk_l5"); frames(1)
local n_after = #FPL.items
if n_after > 0 then key("enter"); n_after = #FPL.items end
T.check("delete_fpl", n_after == 0, "items left " .. n_after)
T.check("fms2_kept_after_fms1_delete", fpl_ids(2) == "EPWA EPGD", fpl_ids(2), 2)
T.done()
