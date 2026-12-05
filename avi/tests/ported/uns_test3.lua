STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
screen("INIT")
key("enter")
key("fpl"); key("lsk_l1"); type_("EPWA"); key("enter"); key("lsk_l2"); type_("EPKK"); key("enter")
key("menu"); screen("FPL MENU 1"); key("next"); screen("FPL MENU 2"); key("prev")
key("lsk_l4"); screen("DEPART rwy"); type_("29"); key("enter"); screen("DEPART sid"); key("key_1"); key("enter"); key("enter")
local di = dest_index()
key("fpl"); UI.sub = math.ceil(di / 5); key("lsk_l" .. ((di - 1) % 5 + 1)); type_("GOVRI"); key("enter"); screen("WPT IDENT"); key("enter")
key("menu"); key("lsk_r4"); screen("ARRIVAL rwy"); type_("25"); key("enter"); screen("ARRIVAL star"); type_("GOVR4G"); key("enter"); screen("ARRIVAL app"); type_("ILS25"); key("enter"); screen("after app")
for pass = 1, 3 do for k, it in ipairs(FPL.items) do if it.t == "DISC" then FPL.items[k] = nil; table.remove(FPL.items, k); fpl_changed("t"); break end end end
key("fpl"); screen("FPL 1"); key("next"); screen("FPL 2"); key("next"); screen("FPL 3"); key("next"); screen("FPL 4/SUM")
key("fpl"); key("lsk_l3"); screen("FPL line selected"); key("back")
local r = get_runway("EPWA", "RW29")
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = r.lat, r.lon, r.hdg, 0, 361, true
lnav_autolink("test")
for i = 1, 400 do
	W.gs = math.min(260, W.gs + 1.5); if W.gs > 150 then W.ground = false; W.alt = math.min(12000, W.alt + 15) end
	local cmd = (get("tu154b2/custom/SC/GTN750_roll_valid") == 1) and get("tu154b2/custom/SC/GTN750_roll") or 0
	if not W.ground then W.bank = W.bank + math.max(-2, math.min(2, cmd - W.bank)); W.hdg = (W.hdg + math.deg(9.81 * math.tan(math.rad(W.bank)) / (W.gs * 0.514)) * 0.5) % 360 end
	W.lat, W.lon = gc_dest(W.lat, W.lon, W.hdg, W.gs * 0.5 / 3600)
	frames(1)
end
FPL.items[#FPL.items - 2].alt = { d = "@", a1 = 5000 }; FPL.crz = 12000
frames(2)
for _, k in ipairs({ "nav", "next", "dto", "vnav", "perf", "fuel" }) do key(k); screen(k:upper()) end
for i = 1, 4 do key("next"); screen("FUEL+" .. i) end
key("nav"); key("lsk_r2"); screen("MANEUVER"); key("lsk_l1"); screen("HOLD FIX"); key("enter"); screen("HOLDING")
key("lsk_l5"); screen("HOLD armed"); key("nav"); key("lsk_r2"); screen("MNVR armed"); key("lsk_r2"); screen("PVOR"); key("nav"); key("lsk_r2"); key("lsk_r3"); screen("SXTK")
key("nav"); key("lsk_r1"); screen("HEADING")
key("list"); screen("LIST"); key("lsk_r2"); screen("LIST AWY")
key("tune"); screen("TUNE"); key("data"); screen("DATA"); key("next"); screen("SENSORS"); key("prev"); key("lsk_l5"); screen("MAINT")
key("data"); key("lsk_l4"); screen("DATALINK"); key("lsk_r1"); screen("DL SETUP"); key("data"); key("lsk_l2"); screen("PILOT")
key("perf"); key("menu"); screen("PERF MENU"); key("vnav"); key("menu"); screen("VNAV MENU"); key("fuel"); key("menu"); screen("FUEL OPT")
key("pwr_dim"); screen("PWR/DIM")
msg_add("TEST MESSAGE", 1); key("msg"); screen("MSG")
-- standby + resume
key("pwr_dim"); key("lsk_r5"); key("lsk_r5"); frames(3); key("pwr_dim"); frames(2); screen("STBY RESUME")
print("OVERLAPS: " .. #OVERLAPS); for i = 1, math.min(40, #OVERLAPS) do print("  " .. OVERLAPS[i]) end
print("errors " .. DBG.errors .. " " .. DBG.last_error)
