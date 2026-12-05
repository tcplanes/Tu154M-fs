STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
key("enter")
local function wp(id, la, lo) return { id = id, lat = la, lon = lo, kind = "FIX" } end
-- 1: WPT INFO from the FPL INFO prompt: no ACCEPT; an insertion keeps ACCEPT
fpl_clear(); fpl_insert(1, { t = "WPT", w = wp("AAA", 52, 20) }); fpl_insert(2, { t = "WPT", w = wp("BBB", 52.5, 20.5) }); fpl_changed("t")
goto_page("FPL"); frames(1)
confirm_wpt({ FPL.items[2].w }, nil); frames(1); screen("info only")
key("enter"); print("after ENTER on info page:", UI.page)
PAGES.WPTINFO.lsk("L", 5); print("after L5 on info page:", UI.page)
PAGES.WPTINFO.lsk("R", 5); print("after RETURN:", UI.page)
local accepted = nil
confirm_wpt({ wp("CCC", 53, 21) }, function(w) accepted = w.id end); frames(1); screen("insert")
key("enter"); print("accept via ENTER ->", accepted, UI.page)
-- 2: MSG blink colours
print("blink on/off fractions over 3 s:", (function() local on = 0; for i = 0, 299 do if (i / 100) % 3.0 < 2.2 then on = on + 1 end end return on end)())
-- 3: FPL UPLINK shows the callsign
SB.ofp = { orig = "EPWA", dest = "EPGD", fixes = {}, route = "DCT LOLSI DCT", flt = "TCP123", cs = "TCP3PK" }
goto_page("SBFPL"); frames(1); screen("uplink")
-- 4: ATIS/WX: arm, send, reply -> 4L
goto_page("WX"); UI.ctx.wx = "EPGD"; frames(1)
local sent = {}
local orig = dl_info; dl_info = function(k, i) sent[#sent + 1] = k .. " " .. i end
PAGES.WX.lsk("R", 1); screen("armed"); print("sent after 1st press:", #sent)
PAGES.WX.lsk("R", 1); screen("requested"); print("sent after 2nd press:", #sent, sent[1])
table.insert(DL.inbox, 1, { from = "EPGD", type = "info", text = "EPGD 111200Z 27010KT CAVOK 08/02 Q1015", time = (POS.zulu or 0) + 5, dir = "UP", new = true })
frames(1); screen("reply")
PAGES.WX.lsk("L", 4); print("4L ->", UI.page, UI.ctx.dlm and UI.ctx.dlm.text)
dl_info = orig
print("errors", DBG.errors, "overlaps", #OVERLAPS)
for _, o in ipairs(OVERLAPS) do print(o) end
