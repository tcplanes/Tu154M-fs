-- TEST scenario (INST, asked 02/12; procedure from INST 02/12): SVK / PPN-13 test panel, GPU power, gyros up, SAU on.
-- a) automatic run: cover open, TO power, SEARCH on, no PUSK -> s_reg runs -2 .. 25 at 3 stages/s, lamps 1..24 light in
--    turn (~9 s), then it restarts; sampled every 2 s.
-- b) manual steps: SBK test on, SEARCH off, PUSK pressed 25 times (stage 1 at the 3rd press, then one stage per press).
-- Both sides; ~5 min sim. Diff: run_scenario.cmd ppn13 --stream inst   (or --only ppn13)
local A = SC.dofile("lib/absu.lua")
local g, fmt = SC.g, string.format
local PP = "sim/custom/t154/ppn13_"
SC.trace_every(2)
A.power(false)
A.prepare()
local function lamps()
	local on = {}
	for i = 1, 28 do if g(PP .. "lamp" .. i) > 0.5 then on[#on + 1] = i end end
	return "lamps on: " .. table.concat(on, ",")
end
SC.mark("ppn13_auto")
SC.set(PP .. "cap", 1); SC.frame(10)
SC.set(PP .. "to_pwr", 1); SC.frame(10)
SC.set(PP .. "search", 1)
for k = 1, 6 do
	SC.frame(SC.secs(2))
	SC.check("ppn13.auto_" .. (2 * k) .. "s", true, lamps())
end
SC.set(PP .. "search", 0); SC.frame(SC.secs(2))
SC.mark("ppn13_manual")
SC.set(PP .. "sbk_test", 1); SC.frame(10)
for k = 1, 25 do
	SC.mark("pusk_" .. k)
	SC.button(PP .. "pusk", 8)
	SC.frame(SC.secs(1))
	if k % 5 == 0 or k <= 4 then SC.check("ppn13.pusk_" .. k, true, lamps() .. fmt(", t1 %g t2 %g t3 %g", g(PP .. "t1"), g(PP .. "t2"), g(PP .. "t3"))) end
end
SC.mark("ppn13_close")
SC.set(PP .. "sbk_test", 0); SC.set(PP .. "to_pwr", 0); SC.frame(10); SC.set(PP .. "cap", 0)
SC.frame(SC.secs(3))
