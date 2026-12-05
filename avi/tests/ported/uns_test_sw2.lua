STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
-- straight to 1002.6, then a flight plan EPWA -> EPKK
SETTINGS.sw_ver = "1002.6"; frames(1)
print("SW_NEW", tostring(SW_NEW))
key("enter")
goto_page("FPL"); screen("FPL empty")
key("lsk_l1"); type_("EPWA"); key("enter"); key("enter")
key("lsk_l2"); type_("WAR"); key("enter"); key("enter")
key("lsk_l3"); type_("LOD"); key("enter"); key("enter")
key("lsk_l4"); type_("EPKK"); key("enter"); key("enter")
screen("FPL entered")
key("lsk_l2"); screen("FPL wpt options")
key("back")
for _, p in ipairs({ { "FPLMENU", 1 }, { "FPLMENU", 2 }, { "FPLMENU", 3 }, { "FPLSUM", 1 }, { "DTO", 1 }, { "LIST", 1 }, { "TUNE", 1 }, { "VNAV", 1 }, { "VNAV", 2 }, { "VNAVMENU", 1 },
	{ "PERF", 1 }, { "PERF", 2 }, { "PERFMENU", 1 }, { "PERFMENU", 2 }, { "SPDLIM", 1 }, { "ETPPNR", 1 }, { "NAVMENU", 1 }, { "SYNC", 1 }, { "MAPDISP", 1 }, { "MNVR", 1 },
	{ "DIVERT", 1 }, { "WPTFUEL", 1 }, { "WPTTEMP", 1 }, { "GPSSTAT", 1 }, { "ADCSTAT", 1 }, { "VORSTAT", 1 }, { "DMESTAT", 1 }, { "LANDING", 1 }, { "FUEL", 1 }, { "FUEL", 2 }, { "NAV", 1 } }) do
	goto_page(p[1], p[2]); screen(p[1] .. " " .. p[2])
end
goto_page("LIST"); key("lsk_r1"); screen("LIST PLN LANG")
goto_page("NAV", 1); key("pwr_dim"); local v = V_new(); PAGES.NAV.build(v, 1); dim_inset_build(v); print("dim overlay:", v.overlay and "yes" or "no")
key("lsk_r4"); print("dimw", UI.ctx.dimw); key("lsk_r3"); print("dimw", UI.ctx.dimw); key("lsk_r5"); print("dimw", UI.ctx.dimw)
key("lsk_r1"); print("power after CONFIRM OFF:", tostring(PWR.on), "user_off", tostring(PWR.user_off)); frames(2); print("off_z", tostring(PWR.off_z), "accepted", tostring(PWR.accepted))
key("pwr_dim"); frames(10); print("after ON: page", UI.page)
print("overlaps:", #OVERLAPS); for i = 1, math.min(20, #OVERLAPS) do print(OVERLAPS[i]) end
print("errors:", DBG and DBG.errors, DBG and DBG.last_error)
