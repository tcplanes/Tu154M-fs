-- longest single incremental GC step with the real navdb loaded: NAVDB.idx flat (216k keys) vs sharded (256 tables)
STUB_WAIT_NAVDB = true; dofile([[%USERPROFILE%\Documents\Tu154M_MSFS\avi\tests\uns_stub.lua]])
for i = 1, 400 do frames(1); if NAVDB.awy_ready then break end end
local n = 0; for _ in pairs(NAVDB.idx) do n = n + 1 end
local na = 0; for _ in pairs(NAVDB.awy_at) do na = na + 1 end
print("idx entries", n, "awy_at entries", na, "heap KB", collectgarbage("count"))
local clock = os.clock
local function run(tag)
	collectgarbage("collect")
	-- garbage feed as in the sim (~50 KB per frame of small tables / strings), one GC step after each frame's worth
	local worst, sum, steps, over = 0, 0, 0, 0
	local cycles = 0
	for f = 1, 3000 do
		for i = 1, 600 do local t = { i, i + 1, tostring(i) } end
		local t0 = clock()
		local done = collectgarbage("step", 0)
		local dt = (clock() - t0) * 1000
		if done then cycles = cycles + 1 end
		steps = steps + 1; sum = sum + dt; if dt > worst then worst = dt end; if dt >= 2 then over = over + 1 end
	end
	print(string.format("%-34s worst step %5.1f ms, steps >= 2 ms: %d of %d, GC cycles %d", tag, worst, over, steps, cycles))
end
collectgarbage("setpause", 200); collectgarbage("setstepmul", 200)   -- Lua defaults
run("flat NAVDB.idx + awy_at")
-- the same data sharded into 256 tables each
local function shard(t)
	local s = {}
	for i = 1, 256 do s[i] = {} end
	for k, v in pairs(t) do local a, b = k:byte(1, 2); local z = k:byte(-1); s[((a or 0) * 31 + (b or 0) * 7 + (z or 0) * 3 + #k) % 256 + 1][k] = v end
	return s
end
NAVDB.idx = shard(NAVDB.idx); NAVDB.awy_at = shard(NAVDB.awy_at)
run("sharded idx + awy_at (256 each)")
