-- BR-TEST perf / bandwidth scenario (bridge exe on the SimLink mock, also runs on the desk and the Lua side): marked
-- phases, each held long enough for steady per-second numbers. perf.js splits the exe's --stats and the view client's
-- per-second counts by these marks:
--   perf_idle     cold & dark, nothing changes (screens dark)
--   perf_powered  batteries + GPU: instruments powered, aircraft parked (mostly static screens)
--   perf_taxi     APU, engines running, taxiing (needles, compass, gauges moving)
--   perf_busy     taxi + EFB shown and moving through its pages, UNS-1 / MFD / radar on (the most changed tiles)
local P = SC.dofile("lib/phases.lua")
local V = SC.dofile("lib/avx.lua")
-- T154_PERF_QUICK=1 (fast gate): no APU / engine start / taxi (about 16000 frames); busy screens on GPU power instead
local HOLD = SC.secs(tonumber(SC.getenv("T154_PERF_HOLD_S") or "30"))
local QUICK = SC.getenv("T154_PERF_QUICK") == "1"
P.cold_dark()
SC.mark("perf_idle"); SC.frame(HOLD)
P.batteries(); P.gpu()
SC.mark("perf_powered"); SC.frame(HOLD)
if not QUICK then
	P.fuel_pumps(); P.apu_start(); P.apu_gen(); P.engines(); P.gpu_off()
	P.taxi()
	SC.mark("perf_taxi"); SC.frame(HOLD)
end
-- busy screens: EFB tablet on + shown, UNS / MFD / radar powered (avx lib), EFB pages cycled while taxiing
SC.set("sim/custom/t154_efb/enabled", 1); SC.set("sim/custom/t154_efb/cable_connect", 1); SC.set("tu154b2/custom/efb_win/shown", 1)
SC.set("tu154b2/custom/anim/show_gns", 4)
for _, k in ipairs({ "kln_on", "svs_on", "rv5_2_on", "vbe_2_on", "tcas_on", "nvu_power_on", "nvu_calc_on" }) do SC.set(SC.SW .. "ovhd/" .. k, 1) end
SC.frame(SC.secs(QUICK and 2 or 5))
SC.mark("perf_busy")
local t_end = SC.frames() + HOLD
local page = 0
while SC.frames() < t_end do
	page = (page + 1) % 8
	SC.lset("T154M_ARG", page); SC.lset("T154M_CMD", 42)   -- menu: EFB shown (keeps the window up while pages change)
	for _, k in ipairs({ "nav", "fpl", "perf" }) do V.key(k, 1); SC.frame(SC.secs(1)) end
end
SC.mark("perf_end")
SC.check("perf.done", true, string.format("%d core frames", SC.frames()))
