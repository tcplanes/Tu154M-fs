-- MFD inset data fields: default layout before TOD / after TOD, DATA FIELDS menu (browse, edit, set, reset)
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
local OUT = [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\work\out\mfddf\]]
os.execute('mkdir "' .. OUT .. '" 2>nul')
PROPS["tu154b2/custom/mfd/brt"] = 1; PROPS["tu154b2/custom/mfd/range"] = 3; PROPS["tu154b2/custom/mfd/arc"] = 1
key("enter"); key("fpl"); key("lsk_l1"); type_("EPWA"); key("enter"); key("lsk_l2"); type_("LOD"); key("enter"); key("enter")
MFD.boot = 99; MFD.boot_ack = true; MFD.inset = true
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = 52.05, 20.50, 0, 280, 28000, false
for i = 1, 40 do frames(1) end
SETTINGS.mfd_df = nil
local function shot(name)
	REC = {}; draw_mfd(0, 0, 1, true)
	local f = io.open(OUT .. name .. ".txt", "w"); f:write(table.concat(REC, "\n")); f:close(); REC = nil
	print("shot " .. name)
end
local function vn(mode, tod, vdev, vsr, tgt)
	VN.mode, VN.tod, VN.vdev, VN.vs_req, VN.tgt_alt = mode, tod, vdev, vsr, tgt
end
-- freeze VNAV values for the pictures (vnav_update would recompute them)
local real_vnav = vnav_update; vnav_update = function() end
vn("CRUISE", 42.3, 0, 0, 12000); frames(1); shot("1_cruise_before_tod")
vn("DESCENT", -1, 180, -1650, 12000); frames(1); shot("2_descent_vdev")
-- menu: MENU, down to DATA FIELDS, SEL; slot 3 (CENTER 3) edit: DOWN x3 (SAT -> OAT -> TAT -> ISA?) then SEL
MFD_KEY("menu")
for i = 1, 20 do if MENU_ITEMS_NAME and false then end end
local idx; for i = 1, 40 do frames(0) end
-- find DATA FIELDS row
local n = 0
repeat MFD_KEY("down"); n = n + 1 until MFD.cur and (n > 30 or (MFD.cur == 13))
MFD_KEY("sel"); print("dfmenu", tostring(MFD.dfmenu))
MFD_KEY("down"); MFD_KEY("down"); MFD_KEY("sel"); print("editing slot", MFD.dfcur, tostring(MFD.dfedit))
MFD_KEY("up"); MFD_KEY("up"); shot("3_menu_editing")
MFD_KEY("sel"); print("slot 3 now", df_slots()[3], "SETTINGS.mfd_df[3]", SETTINGS.mfd_df and SETTINGS.mfd_df[3])
MFD_KEY("menu"); frames(1); shot("4_inset_after_edit")
MFD_KEY("menu"); repeat MFD_KEY("down") until MFD.cur == 13
MFD_KEY("sel"); for i = 1, 8 do MFD_KEY("down") end; MFD_KEY("sel")
print("after RESET DEFAULTS:", table.concat(df_slots(), ","))
vnav_update = real_vnav
