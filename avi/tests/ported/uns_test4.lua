STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
-- route EPWA RW29 -> EPKK
key("enter")
key("fpl"); key("lsk_l1"); type_("EPWA"); key("enter"); key("lsk_l2"); type_("EPKK"); key("enter")
key("menu"); key("lsk_l4"); type_("29"); key("enter"); key("key_1"); key("enter"); key("enter")
local r = get_runway("EPWA", "RW29")
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = r.lat, r.lon, r.hdg, 0, 361, true
lnav_autolink("test")
for i = 1, 200 do
	W.gs = math.min(260, W.gs + 1.5); if W.gs > 150 then W.ground = false; W.alt = math.min(12000, W.alt + 15) end
	local cmd = (get("tu154b2/custom/SC/GTN750_roll_valid") == 1) and get("tu154b2/custom/SC/GTN750_roll") or 0
	if not W.ground then W.bank = W.bank + math.max(-2, math.min(2, cmd - W.bank)); W.hdg = (W.hdg + math.deg(9.81 * math.tan(math.rad(W.bank)) / (W.gs * 0.514)) * 0.5) % 360 end
	W.lat, W.lon = gc_dest(W.lat, W.lon, W.hdg, W.gs * 0.5 / 3600)
	frames(1)
end
print("MFD:", mfd_state())

local function textcheck(tag)
	TXT = {}
	draw_mfd(0, 0, 1, true)
	local t = TXT; TXT = nil
	local boxes = {}
	for _, e in ipairs(t) do
		local w = #tostring(e[3]) * e[4] * 0.56
		local x0 = e[5] == TEXT_ALIGN_CENTER and e[1] - w / 2 or (e[5] == TEXT_ALIGN_RIGHT and e[1] - w or e[1])
		boxes[#boxes + 1] = { x0, e[2], x0 + w, e[2] + e[4] * 0.72, e[3] }
	end
	local ov = {}
	for i = 1, #boxes do for j = i + 1, #boxes do
		local a, b = boxes[i], boxes[j]
		if a[1] < b[3] and b[1] < a[3] and a[2] < b[4] and b[2] < a[4] then ov[#ov + 1] = string.format("'%s'(%.0f,%.0f) x '%s'(%.0f,%.0f)", a[5], a[1], a[2], b[5], b[1], b[2]) end
	end end
	local oob = {}
	for _, b in ipairs(boxes) do if b[1] < 0 or b[3] > 768 or b[2] < 0 or b[4] > 576 then oob[#oob + 1] = string.format("'%s'(%.0f..%.0f,%.0f)", b[5], b[1], b[3], b[2]) end end
	print(string.format("[%s] texts %d overlaps %d outside %d", tag, #boxes, #ov, #oob))
	for i = 1, math.min(12, #ov) do print("   ov " .. ov[i]) end
	for i = 1, math.min(6, #oob) do print("   out " .. oob[i]) end
end
textcheck("MAP ARC")
MFD_KEY("traf"); MFD_KEY("terr"); frames(30); textcheck("MAP ARC TERR TRAF")
print("terrain cells with data:", (function() local n = 0; for i = 1, 48 * 36 do end return mfd_state() end)())
MFD_KEY("wx"); frames(2); print("wx_inst", get("tu154b2/custom/mfd/wx_inst"), "terr", get("tu154b2/custom/mfd/terr"))
P["sim/cockpit2/EFIS/EFIS_weather_mode"] = 2; P["sim/cockpit/switches/EFIS_map_range_selector"] = 3; frames(2)
print("wx_inst", get("tu154b2/custom/mfd/wx_inst"), "range idx", get("tu154b2/custom/mfd/range"))
MFD_KEY("up"); print("range up while WX -> radar commands", table.concat(CMD_ONCE, ","))
textcheck("MAP ARC WX")
MFD_KEY("arc_360"); frames(2); print("wx_inst 360", get("tu154b2/custom/mfd/wx_inst")); textcheck("MAP 360 WX")
MFD_KEY("wx"); MFD_KEY("left_1"); frames(2); textcheck("MAP 360 VSD")
MFD_KEY("arc_360"); MFD_KEY("down"); MFD_KEY("down"); print("range idx", get("tu154b2/custom/mfd/range"))
MFD_KEY("menu"); MFD_KEY("down"); MFD_KEY("sel"); frames(1); textcheck("MENU"); print("rings/wind", MFD.rings, MFD.wind); MFD_KEY("menu")
MFD_KEY("ext"); frames(1); print("page", MFD.page, MFD.plan_k); textcheck("PLAN")
MFD_KEY("up"); MFD_KEY("up"); print("plan_k", MFD.plan_k, FPL.items[MFD.plan_k] and FPL.items[MFD.plan_k].w.id)
MFD_KEY("ext"); frames(1); textcheck("FPL")
MFD_KEY("ext"); MFD_KEY("test"); frames(1); textcheck("TEST")
MFD_KEY("dim"); print("brt", get("tu154b2/custom/mfd/brt"))
draw_mfd(86, 81, 646 / 768, false)
print("errors " .. DBG.errors .. " " .. DBG.last_error)
dump_state("test4")
