-- S04 DTO (by FPL number, by identifier -> NAV LEG), HOLD (MNVR -> HOLDING DEFN -> ARM, entry + racetrack phases,
-- EXIT), procedural SID legs (CA / VI / CF from the runway) flown with the LNAV roll command
TEST_NAME = "s04_dto_hold_legs"
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\suite_lib.lua]])
accept_both(); enter_plan(1, "EPWA", "EPKK"); enter_depart(1, 3, 4)   -- RW29 OLIL6G
at_runway("EPWA", "RW29")
-- procedural legs: the SID from the runway (WA901 CA-type first leg, then CF legs), flown by the roll command
fly(60, 3000, 220)
T.check("airborne_lnav_valid", LN.valid and get("tu154b2/custom/SC/GTN750_roll_valid") == 1, "LN.valid / roll_valid", 1)
local mx = fly(200, 10000, 280, 60)
T.check("sid_tracking_xtk", mx < 1.0, string.format("max XTK %.2f NM on the SID", mx), 1)
T.check("sid_sequenced", to_id() ~= "WA901" and to_id() ~= "-", "TO " .. to_id(), 1)
-- DTO page
key("dto")
T.page("dto_page", 1, "DTO")
T.row("dto_title", 1, 1, "DTO   1/ 1", true)
T.row("dto_direct_label", 1, 2, "DIRECT", true)
T.has("dto_lists_fpl", 1, "%d+ OLILA")
T.row("dto_holding_prompt", 1, 9, "HOLDING>", true)
T.row("dto_pvor_divert", 1, 11, "<PVOR            DIVERT>", true)
-- DTO by FPL line number
local olila_no = nil
for i, it in ipairs(FPL.items) do if it.t == "WPT" and it.w.id == "OLILA" then olila_no = i end end
type_(tostring(olila_no)); key("enter")
T.check("dto_number", to_id() == "OLILA", "TO " .. to_id(), 1)
T.page("dto_number_to_nav", 1, "NAV")
T.row("nav_fr_ppos", 1, 3, "^FR %*PPOS%*")
T.row("nav_to_olila", 1, 5, "^TO OLILA")
fly(30, 10000, 280)
T.check("dto_track_xtk", math.abs(LN.xtk) < 0.3, string.format("XTK %.2f after DTO", LN.xtk), 1)
-- DTO by identifier (not in the plan): WPT INFO -> ACCEPT -> NAV LEG (FR PPOS, TO GOVRI, NX link list)
key("dto"); type_("GOVRI")
T.row("dto_scratch", 1, 2, "DIRECT GOVRI", true)
key("enter")
T.page("dto_ident_wptinfo", 1, "WPTINFO")
T.row("dto_ident_wptinfo_title", 1, 1, "GOVRI", true)
key("enter")
T.page("dto_ident_navleg", 1, "NAVLEG")
T.row("navleg_fr", 1, 3, "^FR %*PPOS%*")
T.row("navleg_to", 1, 5, "^TO GOVRI")
T.check("dto_ident_to", to_id() == "GOVRI", "TO " .. to_id(), 1)
-- back to the plan: DTO OLILA again
olila_no = fpl_no("OLILA"); key("dto"); type_(tostring(olila_no)); key("enter")
T.check("dto_back_to_plan", to_id() == "OLILA", "TO " .. to_id(), 1)
-- HOLD at OLILA: NAV -> MNVR (2R) -> HOLDING DEFN (1L) -> HOLD FIX list -> number -> HOLDING page -> ARM HOLD (5L)
key("nav"); key("lsk_r2")
T.page("mnvr_page", 1, "MNVR")
T.row("mnvr_holding", 1, 3, "<HOLDING DEFN", true)
key("lsk_l1")
T.page("holdfix_page", 1, "HOLDFIX")
T.has("holdfix_lists_olila", 1, "OLILA", true)
type_(tostring(olila_no)); key("enter")
T.page("hold_page", 1, "HOLD")
T.row("hold_fix", 1, 3, "^OLILA")
T.row("hold_inbd_label", 1, 4, "^INBD")
T.row("hold_turn", 1, 9, "^RIGHT")
T.row("hold_arm_prompt", 1, 11, "<ARM HOLD", true)
key("lsk_l5")
T.check("hold_armed", LN.hold and LN.hold.phase == "ARMED", "phase " .. tostring(LN.hold and LN.hold.phase), 1)
T.row("hold_dto_prompt", 1, 11, "<DTO HOLD", true)
local seen, entry = {}, nil
local hmx = 0
for i = 1, 60 do
	fly(15, 10000, 250)
	if LN.hold then
		seen[LN.hold.phase] = true; entry = entry or LN.hold.entry_used
		if LN.hold.phase == "INBD" then hmx = math.max(hmx, math.abs(LN.xtk)) end
	end
end
T.check("hold_entry", entry ~= nil, "no entry used", 1)
for _, ph in ipairs({ "TURN1", "OUTBD", "TURN2", "INBD" }) do T.check("hold_phase_" .. ph, seen[ph], "phase not reached", false) end
T.check("hold_inbound_xtk", hmx < 1.5, string.format("max XTK %.2f on the inbound leg", hmx), false)
key("nav")
T.row("nav_holding_annunc", 1, 2, "^HOLDING")
-- exit: MNVR page while holding offers <PROCEED (2L) and <DISARM HOLD (3L)
key("lsk_r2")
T.row("mnvr_proceed", 1, 5, "<PROCEED", true)
T.row("mnvr_disarm", 1, 7, "<DISARM HOLD", true)
key("lsk_l2")
T.row("mnvr_proceed_active", 1, 5, "PROCEED", true)
T.row("mnvr_continue", 1, 9, "<CONTINUE HOLD", true)
fly(240, 10000, 280)
T.check("hold_exited", LN.hold == nil or LN.hold.phase == "EXIT" or LN.hold.exit, "hold " .. tostring(LN.hold and LN.hold.phase), 1)
T.check("after_hold_to", to_id() == "EPKK" or to_id() == "OLILA", "TO " .. to_id(), 1)
T.done()
