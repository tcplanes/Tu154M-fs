STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
set("tu154b2/custom/anim/show_gns", 4)
key("enter")
for k = #MSGS, 1, -1 do MSGS[k] = nil end
local function show(tag) local t = {}; for i, m in ipairs(MSGS) do t[#t + 1] = m.text end; print(tag .. ": " .. table.concat(t, " | ")) end
msg_add("FUEL NOT CONFIRMED"); msg_add("TOP OF DESCENT ALERT"); msg_add("WAYPOINT ALERT"); show("3 msgs")
msg_add("TOP OF DESCENT ALERT"); show("TOD again")
msg_add("UNILINK MSG RCVD"); show("4 msgs")
msg_add("CHECK POSITION"); show("5th (oldest dropped)")
key("msg"); frames(2); print(screen_text and screen_text() or "")
print("errors", DBG.errors)
