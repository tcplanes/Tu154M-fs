-- S09 every CDU page (all PAGES entries, every sub page) on both SCNs and both FMS, with a flight plan, in flight:
-- builds without a Lua error, 24x11 grid only, no two different characters written to one cell (user rule: no
-- overlapping text). Pages that need a context (popups reached only through another page) may refuse goto_page.
TEST_NAME = "s09_page_sweep"
dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\suite_lib.lua]])
accept_both(); enter_plan(1, "EPWA", "EPKK"); enter_depart(1, 3, 4); enter_arrive(1, 1, 1, 1, 1)
enter_plan(2, "EPWA", "EPGD")
at_runway("EPWA", "RW29"); fly(60, 3000, 220); fly(120, 9000, 280)
local SKIP = { PAPPRE = true, PRWYE = true }   -- pilot-database edit pages: need the record chosen on PILOT first
local function sweep(tag, n)
	local names = {}
	for nm in pairs(PAGES) do names[#names + 1] = nm end
	table.sort(names)
	local errs0 = DBG.errors
	local bad, built = {}, 0
	for _, nm in ipairs(names) do if not SKIP[nm] then
		local ok = T.in_fms(n, function()
			local saved_page, saved_sub = UI.page, UI.sub
			local okg = pcall(goto_page, nm, 1)
			if not okg or UI.page ~= nm then UI.page, UI.sub = saved_page, saved_sub; return nil end
			local p = PAGES[nm]
			local cnt = 1
			pcall(function() cnt = p.n and p.n() or 1 end)
			for s = 1, math.min(cnt or 1, 12) do
				UI.sub = s
				OVERLAPS = {}
				local e0 = DBG.errors
				local okb, err = pcall(function() CDU_SCREEN(0, 0, 1, 1) end)
				if not okb then bad[#bad + 1] = string.format("%s/%d lua: %s", nm, s, tostring(err)) end
				if DBG.errors > e0 then bad[#bad + 1] = string.format("%s/%d DBG: %s", nm, s, tostring(DBG.last_error):sub(1, 120)); DBG.errors = e0 end
				if #OVERLAPS > 0 then bad[#bad + 1] = string.format("%s/%d overlap: %s", nm, s, OVERLAPS[1]) end
				built = built + 1
			end
			UI.page, UI.sub = saved_page, saved_sub
			return true
		end) end
	end
	T.check(tag .. "_pages_built", built > 60, "sub pages built: " .. built, false)
	T.check(tag .. "_clean", #bad == 0, #bad .. " problems:\n  " .. table.concat(bad, "\n  "), false)
	print(string.format("INFO %s: %d sub pages", tag, built))
end
sweep("scn1002_fms1", 1)
sweep("scn1002_fms2", 2)
-- 1000.3: load it directly (the LOAD S/W flow is tested in s06), wait for the restart, accept, same plan
SETTINGS.sw_ver = "1000.3"; sw_apply("1000.3"); frames(40)
fms_with(2, function() SETTINGS.sw_ver = "1000.3" end)
key("lsk_l5"); key2("lsk_l5"); frames(2)
T.check("scn1000_active", sw_ver() == "1000.3" and not SW_NEW, "ver " .. sw_ver(), false)
enter_plan(1, "EPWA", "EPKK"); frames(2)
sweep("scn1000_fms1", 1)
sweep("scn1000_fms2", 2)
-- MAINT LOG with an FMS error: LAST ERROR (24 chars, row 7) ran into IDENTS (right side of row 7) - uns_pages2.lua:285.
-- Fixed port-side (avi/patches/port_patches.lua D1, IDENTS -> row 8/9 right): now a normal check
DBG.last_error = "uns_pilot.lua:350: attempt to index field opt"
goto_page("MAINTLOG"); OVERLAPS = {}; CDU_SCREEN(0, 0, 1, 1)
T.check("D1_patch_applied", COMPAT51.patched["main_panel/uns1/uns_pages2.lua"] == true and COMPAT51.patched["main_panel/uns1/uns_pages.lua"] == true)
T.check("maintlog_last_error_vs_idents", #OVERLAPS == 0, OVERLAPS[1])
T.row("maintlog_idents_row8", 1, 8, "IDENTS", true)
DBG.last_error = ""
T.done()
