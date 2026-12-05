-- TEST scenario (ENG, asked 02/12): engines started by the crew (lib/phases.lua), then shut down one by one with the
-- stop lever (mixture_ratio < 0.6). Check: sim/operation/failures/rel_fuepmpN = 6, N2 runs down. Both sides; ~10 min sim.
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
SC.trace_every(10)
P.cold_dark()
P.batteries()
P.fuel_pumps()
P.apu_start()
P.apu_gen()
P.engines()
for _, e in ipairs({ 1, 2, 3 }) do
	local i = e - 1
	SC.mark("shutdown_" .. e)
	local n0 = g("sim/flightmodel/engine/ENGN_N2_", i)
	SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 0, i)
	SC.frame(SC.secs(3))
	local pmp = g("sim/operation/failures/rel_fuepmp" .. i)
	SC.frame(SC.secs(40))
	local n2 = g("sim/flightmodel/engine/ENGN_N2_", i)
	SC.check("eng" .. e .. ".shutdown", pmp == 6 and n2 < n0 - 20, fmt("rel_fuepmp%d %g, N2 %.1f -> %.1f in 40 s", i, pmp, n0, n2))
end
