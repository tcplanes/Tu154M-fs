-- NAV LEG page (SCN 1002.6 manual p.181): NAV 1L/2L/3L open FR / TO / NX entry with the waypoint list, NEXT / PREV page
-- through the list while the field is open, reference numbers select the waypoint.
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = 52.30, 20.00, 0, 250, 15000, false
for i = 1, 160 do frames(1) end
print("sw_ver", sw_ver())
key("lsk_l5"); frames(5)                                -- accept INIT
local fails = 0
local function check(cond, what) print((cond and "PASS " or "FAIL ") .. what); if not cond then fails = fails + 1 end end

-- flight plan of 20 waypoints northbound
FPL.items = {}
for i = 1, 20 do FPL.items[i] = item_wpt({ id = string.format("WP%02d", i), lat = 52.0 + i * 0.1, lon = 20.0, kind = "FIX" }, {}) end
FPL.items[7].ovfly = true
fpl_changed("test plan")
lnav_set_leg(FPL.items[3], FPL.items[4], "test")
frames(3)
goto_page("NAV", 1); frames(1)
screen("NAV 1")

-- FR: list, paging with an entry in progress, select by number
key("lsk_l1")
check(UI.page == "NAVLEG" and UI.cur == "fr", "1L opens NAV LEG with the FR field (page " .. tostring(UI.page) .. ", cur " .. tostring(UI.cur) .. ")")
check(UI.sub == 1, "list opens on the page holding the FR (sub " .. tostring(UI.sub) .. ")")
screen("NAV LEG FR p1")
key("key_1"); key("key_2")
key("next")
check(UI.sub == 2 and UI.cur == "fr" and UI.buf == "12", "NEXT pages the list, entry kept (sub " .. UI.sub .. ", buf '" .. UI.buf .. "')")
screen("NAV LEG FR p2 with '12' typed")
key("next"); check(UI.sub == 3, "NEXT to page 3"); key("next"); check(UI.sub == 1, "NEXT wraps to page 1")
key("prev"); check(UI.sub == 3, "PREV wraps to the last page")
key("enter")
check(LN.fr_it and LN.fr_it.w.id == "WP12" and LN.to_it and LN.to_it.w.id == "WP13", "FR 12 -> leg WP12 -> WP13")
check(UI.page == "NAVLEG" and UI.cur == "to", "cursor advanced to TO (manual)")
screen("NAV LEG cursor on TO")
key("enter")
check(UI.page == "NAV" and UI.cur == nil, "ENTER on the shown TO accepts it, back to NAV")

-- TO by number
key("lsk_l2"); check(UI.page == "NAVLEG" and UI.cur == "to", "2L opens NAV LEG with the TO field")
key("next"); key("prev")
key("key_1"); key("key_5"); key("enter")
check(LN.to_it and LN.to_it.w.id == "WP15" and LN.fr_it and LN.fr_it.w.id == "WP14", "TO 15 -> leg WP14 -> WP15")
check(UI.page == "NAV", "back to NAV after TO")

-- NX link by number
key("lsk_l3"); check(UI.page == "NAVLEG" and UI.cur == "nx", "3L opens NAV LEG with the NX field")
screen("NAV LEG NX")
key("next"); check(UI.cur == "nx", "NEXT keeps the NX field open")
key("key_1"); key("key_8"); key("enter")
local ti = to_index(); local j = ti and next_wpt(ti)
check(j and FPL.items[j].w.id == "WP18", "NX 18 linked: next after TO = " .. tostring(j and FPL.items[j].w.id))
check(UI.page == "NAV", "back to NAV after NX")

-- invalid entries keep the field
key("lsk_l1"); key("key_9"); key("key_9"); key("enter")
check(UI.page == "NAVLEG" and UI.cur == "fr", "invalid FR keeps the field (" .. tostring(UI.err) .. ")")
key("lsk_r5"); check(UI.page == "NAV", "RETURN 5R back to NAV")

-- off-plan TO: WPT INFO, accept, then NAV LEG with the NX field (manual p.182)
key("lsk_l2"); for c in ("EPGD"):gmatch(".") do key("key_" .. c) end
key("enter"); frames(2)
print("after off-plan TO entry: page", UI.page, "cur", UI.cur)
screen("WPT INFO")
local acc = nil
key("lsk_l5"); frames(2); acc = "lsk_l5 (<ACCEPT)"
frames(2)
print("after accept (" .. tostring(acc) .. "): page", UI.page, "cur", UI.cur, "TO", LN.to_it and LN.to_it.w.id)
check(LN.to_it and LN.to_it.w.id == "EPGD", "off-plan TO EPGD is the TO")
check(UI.page == "NAVLEG" and UI.cur == "nx", "then NAV LEG with the NX field open to link it")
screen("NAV LEG NX after off-plan TO")
key("back"); key("back")
print(string.format("RESULT: %d failure(s)", fails))
