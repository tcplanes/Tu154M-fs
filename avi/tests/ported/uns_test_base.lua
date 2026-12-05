STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
key("enter")
for _, p in ipairs({ { "NAV", 1 }, { "NAV", 2 }, { "DATA", 1 }, { "DATA", 2 }, { "DATA", 3 }, { "FPL", 1 }, { "FPLMENU", 1 }, { "FUEL", 1 }, { "FUEL", 2 }, { "PERF", 1 }, { "TUNE", 1 }, { "MAINT", 1 }, { "SWVERS", 1 }, { "DTO", 1 }, { "LIST", 1 }, { "VNAV", 1 }, { "MSG", 1 } }) do
	goto_page(p[1], p[2]); screen(p[1] .. " " .. p[2])
end
