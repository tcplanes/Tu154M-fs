-- SCN 1002.6: VTO to a waypoint without altitude -> VNAV altitude field -> VTO flown; CPDLC over a fake Hoppie server
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
SETTINGS.sw_ver = "1002.6"; frames(1); for i = 1, 30 do frames(1) end; key("lsk_l5"); frames(3)
print("SW", sw_ver(), "SW_NEW", SW_NEW)
local function wp(id, la, lo) return { id = id, lat = la, lon = lo, kind = "WPT" } end
fpl_clear()
local A = wp("AAAAA", 54.0, 18.0)
local pts = { A }
for i = 1, 5 do local la, lo = gc_dest(A.lat, A.lon, 180, 40 * i); pts[#pts + 1] = wp(string.format("PESU%d", i), la, lo) end
for _, w in ipairs(pts) do fpl_insert(#FPL.items + 1, { t = "WPT", w = w }) end
fpl_changed("test")
local la, lo = gc_dest(A.lat, A.lon, 180, 10)
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = la, lo, 180, 420, 30000, false
frames(3); lnav_autolink("test"); frames(3)
print("TO", LN.to_it and LN.to_it.w.id)
---------------------------------------------------------------- VTO
goto_page("VTO"); screen("VTO")
type_("3"); key("enter")
print("after VTO 3 (no altitude):", UI.page, UI.sub, "cursor", tostring(UI.cur), "err", tostring(UI.err), "pend", UI.ctx.vto_pend and UI.ctx.vto_pend.f)
screen("VNAV with the cursor")
type_("150"); key("enter")
print("after 150 ENTER:", UI.page, UI.sub, "cursor", tostring(UI.cur), "VN.mode", VN.mode, "vto", type(VN.vto), "err", tostring(UI.err))
screen("VNAV after VTO")
-- pend dropped when the pilot goes elsewhere
vnav_cancel("test"); goto_page("VTO"); type_("4"); key("enter"); print("VTO 4 ->", UI.page, UI.cur)
key("lsk_l5"); print("after CNCL key: pend", tostring(UI.ctx.vto_pend))
-- VTO with an altitude still works directly
goto_page("VTO"); type_("2"); key("enter"); print("VTO 2 (alt from the previous entry? fill):", UI.page, VN.mode, tostring(UI.err))
---------------------------------------------------------------- CPDLC
local SENT, REPLIES = {}, {}
local function urldec(s) return (s:gsub("+", " "):gsub("%%(%x%x)", function(h) return string.char(tonumber(h, 16)) end)) end
downloadFileContentsAsync = function(url, cb)
	local to, typ, pk = url:match("&to=([^&]*)&type=([^&]*)&packet=(.*)$")
	SENT[#SENT + 1] = { to = urldec(to or ""), type = typ, packet = urldec(pk or "") }
	if typ ~= "poll" then print("  >> " .. typ .. " to " .. urldec(to) .. ": " .. urldec(pk or "")) end
	local r = table.remove(REPLIES, 1) or "ok"
	cb(url, r, true)
end
local function uplink(from, pk) REPLIES[#REPLIES + 1] = string.format("ok {%s cpdlc {%s}}", from, pk) end
local function poll() DL.poll_t = 0; frames(2) end
DL.enabled = true; DL.logon = "SECRET"; DL.callsign = "TCP3PE"; DL.inbox = {}; DL.unread = 0
goto_page("DATA"); key("lsk_r3"); screen("UNILINK menu"); key("lsk_l4"); screen("CPDLC")
key("lsk_l5"); print("LOGON without unit ->", tostring(UI.err))
key("lsk_l1"); type_("EDGG"); key("enter")
key("lsk_l5"); frames(2); screen("CPDLC logon sent")
uplink("EDGG", "/data2/1/1/NE/LOGON ACCEPTED"); poll()
uplink("EDGG", "/data2/2//NE/CURRENT ATC UNIT@_@EDGG@_@LANGEN RADAR"); poll()
screen("CPDLC connected")
uplink("EDGG", "/data2/3//WU/CLIMB TO @FL350@"); poll()
print("MSGS:", MSGS[#MSGS] and MSGS[#MSGS].text)
key("lsk_r4"); screen("ATC LOG")
key("lsk_l1"); screen("message"); key("lsk_r1"); screen("WILCO armed"); key("lsk_r1"); frames(2); screen("WILCO sent")
key("lsk_r5"); print("RETURN from the message ->", UI.page)
-- request page
goto_page("CPDLC"); key("lsk_l4")
key("lsk_l1"); type_("370"); key("enter"); key("lsk_r1"); type_("M80"); key("enter"); key("lsk_l4")
screen("ATC REQUEST composed")
key("lsk_r4"); frames(2)
local req = nil; for _, m in ipairs(DL.inbox) do if m.dir == "DN" and m.text:find("CLIMB TO FL370") then req = m end end
print("request min", req and req.cp.min)
uplink("EDGG", string.format("/data2/4/%d/NE/UNABLE DUE TO TRAFFIC", req and req.cp.min or 0)); poll()
goto_page("CPDLCLOG"); screen("ATC LOG with the answer")
-- DTO page ATC REQUEST with a typed waypoint
goto_page("DTO"); type_("REPKU"); key("lsk_r2"); screen("DTO -> ATC REQUEST")
key("lsk_r4"); frames(2)
-- handover EDGG -> EDUU
uplink("EDGG", "/data2/5//NE/HANDOVER @EDUU"); poll()
print("handover: cpdlc", DL.cpdlc, "next", DL.cpdlc_next, "pending", DL.cpdlc_pending, "state", DL.cpdlc_state)
uplink("EDGG", "/data2/6//NE/LOGOFF"); poll()
print("old unit logoff: cpdlc", tostring(DL.cpdlc), "state", DL.cpdlc_state, "pending", DL.cpdlc_pending)
uplink("EDUU", "/data2/1/9/NE/LOGON ACCEPTED"); poll()
print("new unit: cpdlc", DL.cpdlc, "next", tostring(DL.cpdlc_next), "state", DL.cpdlc_state)
goto_page("CPDLC"); screen("CPDLC after handover")
key("lsk_l5"); screen("LOGOFF armed"); key("lsk_l5"); frames(2); screen("after LOGOFF")
-- sync snapshot carries the CPDLC state
local s = sync_snapshot_string and sync_snapshot_string() or ""
print("snapshot has cpdlc_state:", s:find("cpdlc_state") ~= nil)
-- SCN 1000.3 unchanged: DATA 1/4 CPDLC page, ACARS menu without the L4 entry
SETTINGS.sw_ver = "1000.3"; frames(2); goto_page("DL"); screen("1000.3 ACARS"); goto_page("CPDLC"); screen("1000.3 CPDLC")
print("errors", DBG.errors, "overlaps", #OVERLAPS); for i = 1, math.min(10, #OVERLAPS) do print(OVERLAPS[i]) end
