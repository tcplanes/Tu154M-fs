STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
local function dscreen(tag)
	local v = V_new()
	if not sw_draw_screen(v) then print("(no override screen) " .. tag); return end
	print("+------------------------+ " .. tag)
	for r = 1, 11 do
		local line = {}
		for c = 1, 24 do local e = v.cells[r * 32 + c]; local ch = e and e[1] or " "; local m = { [ARR_R] = ">", [ARR_L] = "<", [DEG] = "'" }; line[c] = m[ch] or ch end
		print("|" .. table.concat(line) .. "|")
	end
	print("+------------------------+")
end
print("version", sw_ver(), "SW_NEW", tostring(SW_NEW))
key("enter")
goto_page("MAINT"); key("lsk_l4"); screen("1000.3 SWVERS")
key("lsk_l5"); screen("SWLOAD")
W.ground = false; frames(1); key("lsk_l2"); print("airborne press ->", UI.page, UI.err)
W.ground = true; W.gs = 5; frames(1); key("lsk_l2"); print("moving press ->", UI.page, UI.err)
W.gs = 0; frames(1); key("lsk_l2"); screen("WARNING")
key("lsk_r5"); print("load started:", PWR.swl and PWR.swl.to)
frames(10); dscreen("load 5s")
frames(30); dscreen("load 20s")
key("nav"); print("key during load -> page", UI.page)
frames(22); dscreen("load complete")
frames(8); print("after: ver", sw_ver(), "SW_NEW", tostring(SW_NEW), "page", UI.page, "boot", PWR.boot_t)
frames(2); dscreen("self test")
frames(10); screen("INIT 1002")
key("lsk_l5")
for _, p in ipairs({ { "NAV", 1 }, { "NAV", 2 }, { "NAV", 3 }, { "DATA", 1 }, { "DATA", 2 }, { "DATA", 3 }, { "DATA", 4 }, { "MAINT", 1 }, { "SWVERS", 1 }, { "MSG", 1 }, { "CABIN", 1 }, { "NAVREF", 1 } }) do
	goto_page(p[1], p[2]); screen(p[1] .. " " .. p[2])
end
print("overlaps:", #OVERLAPS); for i = 1, math.min(10, #OVERLAPS) do print(OVERLAPS[i]) end
