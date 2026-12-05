STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
-- screen() must render the inset too (same order as draw_cdu)
local orig_screen = screen
function screen(tag)
	local b = PAGES[UI.page].build
	if UI.dim_inset then PAGES[UI.page].build = function(v, s) b(v, s); dim_inset_build(v) end end
	orig_screen(tag)
	PAGES[UI.page].build = b
end
key("enter")
-- ARRIVE without destination: cursor on 1R, enter EPKK, confirm, then runway list
key("fpl"); key("lsk_l1"); type_("EPWA"); key("enter"); key("enter")
key("menu"); key("lsk_r4"); screen("ARRIVE no dest (cursor 1R)"); type_("EPKK"); key("enter"); screen("confirm EPKK"); key("enter"); screen("ARRIVE runway list")
type_("25"); key("enter"); screen("ARRIVE star list")
-- DEL confirmation
key("fpl"); key("lsk_l1"); key("lsk_r1"); screen("DEL armed (inverse)")
key("back"); key("back")
-- DIM inset over the FPL page
key("pwr_dim"); screen("DIM inset"); key("lsk_r1"); key("lsk_r5"); screen("DIM inset OFF armed"); key("nav"); screen("inset closed by NAV")
-- MSG toggle
msg_add("TEST MSG", 1); local before = UI.page; key("msg"); screen("MSG"); key("msg"); print("after 2nd MSG: page " .. UI.page .. " (was " .. before .. ")")
print("OVERLAPS: " .. #OVERLAPS); for i = 1, math.min(10, #OVERLAPS) do print("  " .. OVERLAPS[i]) end
print("errors " .. DBG.errors .. " " .. DBG.last_error)
