-- TEST stream: Lua REFERENCE side of the scenario ref diff (a host/tests/run_boot.lua scenario; test tooling only, never
-- shipped). Gives a TEST scenario (native/test/scen/*.lua) the same SC API the native desk twin gives it (world.cpp), on
-- top of the tu154-M Lua build + host/tests/mock_msfs.lua, and dumps the datarefs in the host/tests/diff_state.lua format
-- ("F <core frame>" + changed "name=value" lines) every SC.trace_every() frames, like `t154n scen --trace`.
--   env T154_SCEN (scenario file), T154_TRACE (trace out), T154_MARKS, T154_RESULTS (optional)
--   build\host\lua51.exe tests\run_boot.lua 0 ..\native\test\ref\scen_lua.lua           (see native/test/run_scenario.cmd)
local S = RUN.S
local fmt = string.format
local scen = assert(RUN.getenv("T154_SCEN"), "T154_SCEN not set")
local dir = scen:match("^(.*[/\\])") or ""
local out = RUN.getenv("T154_TRACE") and assert(RUN.open(RUN.getenv("T154_TRACE"), "wb"))
local marks = RUN.getenv("T154_MARKS") and assert(RUN.open(RUN.getenv("T154_MARKS"), "wb"))
local results = RUN.getenv("T154_RESULTS") and assert(RUN.open(RUN.getenv("T154_RESULTS"), "wb"))

local last, names, nNames = {}, {}, -1
local function val(v)
	local t = type(v)
	if t == "number" then return fmt("%.17g", v) end
	if t == "table" then
		local a = {}
		for i = 1, #v do a[i] = type(v[i]) == "number" and fmt("%.17g", v[i]) or tostring(v[i]) end
		return "{" .. table.concat(a, ",") .. "}"
	end
	if t == "string" then return nil end
	return tostring(v)
end
local function dump(tag)
	if not out then return end
	local n = 0
	for _ in pairs(S.drefs) do n = n + 1 end
	if n ~= nNames then
		names = {}
		for name in pairs(S.drefs) do names[#names + 1] = name end
		table.sort(names)
		nNames = n
	end
	out:write("F ", tag, "\n")
	for _, name in ipairs(names) do
		local s = val(S.drefs[name].v)
		if s and last[name] ~= s then last[name] = s; out:write(name, "=", s, "\n") end
	end
end

local every, checks, fails, f0 = 1, 0, 0, RUN.frames
SC = {}
function SC.frame(n)
	for _ = 1, n or 1 do
		RUN.frame(1)
		local f = RUN.frames - f0
		if f % every == 0 then dump(tostring(f)) end
	end
end
function SC.set(n, v, idx) return RUN.set(n, v, idx) end
function SC.get(n, idx) return tonumber(RUN.get(n, idx)) or 0 end
function SC.cmd(n, ph) return RUN.cmd(n, ph or 0) end
function SC.key(n, v, v2) return MSFS.key(n, v, v2) end
function SC.putA(n, u, v) return MSFS.put(n, u, v) end
function SC.getA(n, u, idx) return MSFS.getA(n, u, idx) end
SC.W = MSFS.W
SC.side = "lua"
function SC.check(id, ok, info)
	checks = checks + 1
	if not ok then fails = fails + 1 end
	RUN.check(id, ok, info)
	if results then results:write((ok and "PASS" or "FAIL"), "\t", id, "\t", info or "", "\n") end
end
function SC.mark(s)
	RUN.out:write(fmt("MARK %d %s\n", RUN.frames - f0, s))
	if marks then marks:write(RUN.frames - f0, "\t", s, "\n") end
end
function SC.trace_every(n) every = math.max(1, math.floor(n)) end
function SC.frames() return RUN.frames - f0 end
function SC.getenv(n) return RUN.getenv(n) end
function SC.log(s) RUN.out:write(tostring(s), "\n") end
function SC.avx() return nil end   -- AVX screen / FMS state: native side only (desk avx_probe.cpp)
function SC.shot() return true end   -- screen PNGs: native side only (t154n render / SC.shot)
function SC.dofile(p) return assert(T154H.raw_loadfile(dir .. p))() end

dump("boot")
local t0 = os.clock()
SC.dofile("lib/common.lua")
local f = assert(T154H.raw_loadfile(scen))
local ok, err = pcall(f)
if not ok then SC.check("scenario", false, "scenario error: " .. tostring(err)) end
if out then out:close() end
if marks then marks:close() end
if results then results:close() end
RUN.out:write(fmt("SCEN %s lua: %d checks, %d failed, %d frames, %.1f s\n", scen:match("([^/\\]+)$"), checks, fails, RUN.frames - f0, os.clock() - t0))
