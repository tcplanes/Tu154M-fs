-- AVI port-side source patches (DEVIATIONS FROM SOURCE: xp154 is read-only). Same format and semantics as HOST vfs.lua
-- V.PATCHES: path suffix -> { {line, exact old text (trimmed), new text (trimmed)} }; any mismatch leaves the file unpatched.
-- HOST merges this table into V.PATCHES (contract/requests_HOST.md H12); the AVI offline harness applies it in compat51.loadfile.
return {
	-- D1 MAINT LOG: LAST ERROR (24 chars, row 7 left) ran into IDENTS (row 6/7 right) whenever an FMS error exists.
	-- IDENTS moves to row 8/9 right (free: DATALINK result is cut to 12 chars on the left). Both copies of the page.
	["main_panel/uns1/uns_pages2.lua"] = {
		{ 285, [[LB(v, 8, 1, "DATALINK"); T(v, 9, 1, tostring(DL.last_result):sub(1, 12), COL.G); LBR(v, 6, "IDENTS"); TR(v, 7, tostring(NAVDB.n_idents), COL.G)]], [[LB(v, 8, 1, "DATALINK"); T(v, 9, 1, tostring(DL.last_result):sub(1, 12), COL.G); LBR(v, 8, "IDENTS"); TR(v, 9, tostring(NAVDB.n_idents), COL.G)]] },
	},
	["main_panel/uns1/uns_pages.lua"] = {
		{ 1693, [[LB(v, 8, 1, "DATALINK"); T(v, 9, 1, tostring(DL.last_result):sub(1, 12), COL.G); LBR(v, 6, "IDENTS"); TR(v, 7, tostring(NAVDB.n_idents), COL.G)]], [[LB(v, 8, 1, "DATALINK"); T(v, 9, 1, tostring(DL.last_result):sub(1, 12), COL.G); LBR(v, 8, "IDENTS"); TR(v, 9, tostring(NAVDB.n_idents), COL.G)]] },
	},
}
