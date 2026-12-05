-- VTO page paging with 10 vertical waypoints (SW 1000.3 page: 7 per page; SW 1002: 6 per page)
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
W.lat, W.lon, W.hdg, W.gs, W.alt, W.ground = 54.20, 18.60, 0, 250, 15000, false
for i = 1, 160 do frames(1) end
local fake = {}
for i = 1, 10 do fake[i] = { it = { w = { id = string.format("WP%03d", i) } }, alt = { a1 = 12000 - i * 500 } } end
vnav_list = function() return fake end
alt_txt = alt_txt or function(a) return "@" .. a.a1 end
for _, sw in ipairs({ "1000", "1002" }) do
	SETTINGS = SETTINGS or {}
	if sw_set then pcall(sw_set, sw) end
	goto_page("VTO"); frames(1)
	local n = (UI.page == "VTO") and ((SW_PAGES and SW_PAGES.VTO and SW_PAGES.VTO.n) or PAGES.VTO.n)() or -1
	print("SW", sw, "page count", n)
	screen("VTO p1"); key("next"); screen("VTO p2"); key("next"); screen("VTO p3 (wraps)")
end
