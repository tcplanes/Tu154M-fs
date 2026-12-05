-- TEST stream: Lua REFERENCE replay of the native click test (scenario for host/tests/run_boot.lua; test tooling only,
-- never shipped). Replays native/test/out/clicks_seq.tsv (cockpit L:var writes / K: events per core frame, written by
-- `t154n clicks`) into the tu154-M Lua build on the desktop harness and dumps every dataref per frame in the
-- host/tests/diff_state.lua format ("F <frame>" + changed "name=value" lines), the same format `t154n clicks --trace`
-- writes, so native/test/ref/ref_diff.js can compare them frame by frame.
--   env T154_SEQ (seq file), T154_TRACE (output), T154_TAIL (frames after the last write, default 30)
--   build\host\lua51.exe tests\run_boot.lua 0 ..\native\test\ref\replay_clicks.lua      (see native/test/run_ref_diff.cmd)
local S = RUN.S
local seqPath = assert(RUN.getenv("T154_SEQ"), "T154_SEQ not set")
local outPath = assert(RUN.getenv("T154_TRACE"), "T154_TRACE not set")
local tail = tonumber(RUN.getenv("T154_TAIL") or "") or 30
local fmt = string.format

-- seq: frame -> { {kind, name, value}... }
local seq, lastF = {}, 0
local f = assert(RUN.open(seqPath, "rb"))
for line in f:lines() do
	local fr, kind, name, val = line:match("^(%d+)\t(%a)\t([^\t]+)\t([^\t\r]+)")
	if fr then
		fr = tonumber(fr)
		seq[fr] = seq[fr] or {}
		local t = seq[fr]
		t[#t + 1] = { kind, name, tonumber(val) }
		if fr > lastF then lastF = fr end
	end
end
f:close()

local out = assert(RUN.open(outPath, "wb"))
local last, names, nNames = {}, {}, -1
local function val(v)
	local t = type(v)
	if t == "number" then return fmt("%.17g", v) end
	if t == "table" then
		local a = {}
		for i = 1, #v do a[i] = type(v[i]) == "number" and fmt("%.17g", v[i]) or tostring(v[i]) end
		return "{" .. table.concat(a, ",") .. "}"
	end
	if t == "string" then return nil end    -- strings are not compared (native keeps them apart)
	return tostring(v)
end
local function dump(tag)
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

local MOCK = RUN.MOCK
local applied, keys = 0, 0
dump("boot")
local t0 = os.clock()
while RUN.frames < lastF + tail do
	local w = seq[RUN.frames]
	if w then
		for _, e in ipairs(w) do
			if e[1] == "L" then MOCK.setL(e[2], e[3]); applied = applied + 1
			elseif e[1] == "K" then pcall(MOCK.key, e[2], e[3]); keys = keys + 1 end
		end
	end
	RUN.frame(1)
	dump(tostring(RUN.frames))
end
out:close()
RUN.check("replay_clicks", true, fmt("%d frames, %d L:var writes, %d K: events, %.1f s", RUN.frames, applied, keys, os.clock() - t0))
