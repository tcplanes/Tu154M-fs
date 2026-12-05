STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
local OUT = [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\work\out\mfdrec\]]
PROPS["tu154b2/custom/mfd/arc"] = 1; PROPS["tu154b2/custom/mfd/range"] = 3; PROPS["tu154b2/custom/mfd/brt"] = 1
key("enter")
key("fpl"); key("lsk_l1"); type_("EPWA"); key("enter"); key("lsk_l2"); type_("EPKK"); key("enter")
key("menu"); key("lsk_l4"); type_("29"); key("enter"); key("key_1"); key("enter"); key("enter")
local di = dest_index()
key("fpl"); UI.sub = math.ceil(di / 5); key("lsk_l" .. ((di - 1) % 5 + 1)); type_("GOVRI"); key("enter"); key("enter")
key("menu"); key("lsk_r4"); type_("25"); key("enter"); type_("GOVR4G"); key("enter"); type_("ILS25"); key("enter")
for pass = 1, 3 do for k, it in ipairs(FPL.items) do if it.t == "DISC" then table.remove(FPL.items, k); fpl_changed("t"); break end end end
local r = get_runway("EPWA", "RW29")
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = r.lat, r.lon, r.hdg, 0, 361, true
lnav_autolink("test")
for i = 1, 260 do
	W.gs = math.min(260, W.gs + 1.5); if W.gs > 150 then W.ground = false; W.alt = math.min(9000, W.alt + 15) end
	local cmd = (get("tu154b2/custom/SC/GTN750_roll_valid") == 1) and get("tu154b2/custom/SC/GTN750_roll") or 0
	if not W.ground then W.bank = W.bank + math.max(-2, math.min(2, cmd - W.bank)); W.hdg = (W.hdg + math.deg(9.81 * math.tan(math.rad(W.bank)) / (W.gs * 0.514)) * 0.5) % 360 end
	W.lat, W.lon = gc_dest(W.lat, W.lon, W.hdg, W.gs * 0.5 / 3600)
	frames(1)
end
PROPS["sim/cockpit2/gauges/indicators/wind_heading_deg_mag"] = 250; PROPS["sim/cockpit2/gauges/indicators/wind_speed_kts"] = 32
PROPS["tu154b2/custom/tcas/mode_set"] = 4; PROPS["tu154b2/custom/switchers/ovhd/tra_67_on"] = 1
VN.tod = 60
frames(1)
local function shot(name)
	REC = {}
	draw_mfd(0, 0, 1, true)
	local f = io.open(OUT .. name .. ".txt", "w"); f:write(table.concat(REC, "\n")); f:close()
	REC = nil
	print("shot " .. name .. " " .. mfd_state())
end
shot("map_arc")
MFD_KEY("traf"); PROPS["sim/flightmodel/position/elevation"] = 600 / 3.28084; MFD_KEY("terr"); frames(20); shot("map_terr_traf")
MFD_KEY("terr"); MFD_KEY("arc_360"); MFD_KEY("left_1"); frames(2); shot("map_360_vsd")
MFD_KEY("left_1"); MFD_KEY("arc_360"); MFD_KEY("wx"); PROPS["sim/cockpit2/EFIS/EFIS_weather_mode"] = 2; PROPS["sim/cockpit/switches/EFIS_map_range_selector"] = 2; frames(2); shot("map_wx")
MFD_KEY("wx"); MFD_KEY("menu"); MFD_KEY("down"); MFD_KEY("down"); frames(1); shot("menu"); MFD_KEY("menu")
MFD_KEY("ext"); frames(1); MFD_KEY("down"); MFD_KEY("down"); MFD_KEY("down"); frames(1); shot("plan")
MFD_KEY("ext"); frames(1); shot("fpl")
MFD_KEY("ext"); MFD_KEY("test"); frames(1); shot("test")
print("errors " .. DBG.errors .. " " .. DBG.last_error)
