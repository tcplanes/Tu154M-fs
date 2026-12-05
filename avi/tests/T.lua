-- tiny test framework for the AVI UNS suite. Usage (in a suite file):
--   TEST_NAME = "s01_power"; dofile(AVI_TESTS .. "T.lua")
--   T.check("id", cond, "detail"); T.row(fms, r, "pattern") ; T.has(fms, "pattern") ; T.done()
-- Results: one line per check on stdout ("PASS id" / "FAIL id: detail") and avi/work/out/results/<TEST_NAME>.txt;
-- T.done() exits 0 when all checks passed, 1 otherwise. Failing checks print the CDU screen of the FMS concerned.
AVI_TESTS = AVI_TESTS or [[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\]]
T = { pass = 0, fail = 0, lines = {} }
local function out(s) print(s); T.lines[#T.lines + 1] = s end
function T.check(id, cond, detail, fms)
	if cond then T.pass = T.pass + 1; out("PASS " .. id)
	else
		T.fail = T.fail + 1; out("FAIL " .. id .. (detail and (": " .. tostring(detail)) or ""))
		if fms ~= false and screen_text then out(screen_text(fms or 1)) end
	end
	return cond
end
-- row r of the CDU grid matches the Lua pattern (plain=true: substring)
function T.row(id, fms, r, pat, plain)
	local s = cdu_row(r, fms)
	return T.check(id, s:find(pat, 1, plain) ~= nil, string.format("FMS%d row %d '%s' !~ '%s'", fms, r, s, pat), fms)
end
function T.has(id, fms, pat, plain)
	local rows = cdu_rows(fms)
	for r = 1, 11 do if rows[r]:find(pat, 1, plain) then T.check(id, true); return r end end
	T.check(id, false, string.format("FMS%d screen has no '%s'", fms, pat), fms)
end
function T.hasnt(id, fms, pat, plain)
	local rows = cdu_rows(fms)
	for r = 1, 11 do if rows[r]:find(pat, 1, plain) then return T.check(id, false, string.format("FMS%d row %d has '%s'", fms, r, pat), fms) end end
	return T.check(id, true)
end
function T.page(id, fms, name)
	local pg
	if fms == 2 then fms_with(2, function() pg = UI.page end) else pg = UI.page end
	return T.check(id, pg == name, "FMS" .. fms .. " page " .. tostring(pg) .. " ~= " .. name, fms)
end
-- run fn in FMS n's state (FMS1 = default)
function T.in_fms(n, fn) if n == 2 then local r; fms_with(2, function() r = fn() end); return r end; return fn() end
function T.press(n, k) if n == 2 then key2(k) else key(k) end end
function T.type(n, s) if n == 2 then type2(s) else type_(s) end end
function T.done()
	local errs = DBG and DBG.errors or 0
	if errs > 0 then T.fail = T.fail + 1; out("FAIL dbg_errors: " .. errs .. " " .. tostring(DBG.last_error)) end
	if #OVERLAPS > 0 then out("INFO overlaps " .. #OVERLAPS .. ": " .. OVERLAPS[1]) end
	out(string.format("RESULT %s pass=%d fail=%d known=%d", TEST_NAME or "?", T.pass, T.fail, T.known_n or 0))
	local dir = AVI_TESTS .. [[..\work\out\results\]]
	os.execute('if not exist "' .. dir .. '" mkdir "' .. dir .. '"')
	local f = io.open(dir .. (TEST_NAME or "test") .. ".txt", "w")
	if f then f:write(table.concat(T.lines, "\n"), "\n"); f:close() end
	os.exit(T.fail == 0 and 0 or 1)
end
-- a check for a known issue in the (read-only) xp154 source: reported as KNOWN (not counted as a failure) while it
-- fails, PASS once fixed. Listed in status/AVI.md.
T.known_n = 0
function T.known(id, cond, detail)
	if cond then return T.check(id, true) end
	T.known_n = T.known_n + 1; local s = "KNOWN " .. id .. (detail and (": " .. tostring(detail)) or ""); print(s); T.lines[#T.lines + 1] = s
end
