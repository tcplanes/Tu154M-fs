STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
local OUT = [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\work\out\cdurec\]]
os.execute('mkdir "' .. OUT .. '" 2>nul')
local function rec(name)
	REC = {}
	draw_cdu(0, 0, 1, 1)
	local f = io.open(OUT .. name .. ".txt", "w"); f:write(table.concat(REC, "\n")); f:close()
	REC = nil
end
SETTINGS.sw_ver = "1000.3"; frames(1)
SETTINGS.sw_ver = "1000.3"; frames(1)
key("enter")
goto_page("SWVERS"); rec("a_swvers1000")
goto_page("SWLOAD"); rec("a_swload")
key("lsk_l2"); rec("a_warn")
key("lsk_r5"); frames(26); rec("a_loading")
frames(50); rec("a_complete")
frames(4); frames(2); rec("a_selftest")
frames(10); rec("b_init")
key("lsk_l5")
msg_add("LOSS OF GNSS", 1); msg_add("VPATH CAPTURE", 1)
local list = { { "NAV", 1 }, { "NAV", 2 }, { "NAV", 3 }, { "DATA", 1 }, { "DATA", 2 }, { "DATA", 4 }, { "MAINT", 1 }, { "SWVERS", 1 }, { "FPLMENU", 1 }, { "DTO", 1 }, { "LIST", 1 }, { "TUNE", 1 }, { "VNAV", 1 }, { "FUEL", 1 }, { "PERFMENU", 1 }, { "MSG", 1 } }
for i, p in ipairs(list) do goto_page(p[1], p[2]); rec(string.format("c%02d_%s%d", i, p[1], p[2])) end
goto_page("NAV", 1); key("pwr_dim"); rec("d_dim")
print("done")
