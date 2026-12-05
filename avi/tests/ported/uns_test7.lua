STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
key("enter")
key("fpl"); key("lsk_l1"); type_("EPWA"); key("enter"); screen("WPT CONFIRM EPWA")
key("lsk_l5"); screen("FPL after accept")
key("lsk_l2"); type_("EPKK"); key("enter"); screen("WPT CONFIRM EPKK"); key("enter"); screen("FPL dest")
key("lsk_l2"); type_("WAR"); key("enter"); screen("WPT CONFIRM VOR")
key("lsk_r5"); screen("RETURN")
key("lsk_l2"); key("list"); screen("LIST default")
key("lsk_r2"); screen("LIST AIRWAYS")
key("lsk_l1"); screen("LIST APT")
print("OVERLAPS: " .. #OVERLAPS); for i = 1, math.min(20, #OVERLAPS) do print("  " .. OVERLAPS[i]) end
-- map: departure from the runway threshold must not draw a loop back to the airport
local r = get_runway("EPWA", "RW29")
print("errors " .. DBG.errors .. " " .. DBG.last_error)
