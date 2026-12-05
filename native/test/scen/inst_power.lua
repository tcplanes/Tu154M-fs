-- TEST scenario (INST, asked 02/12): instruments powered. Cold & dark -> batteries -> GPU, then 4 min of gyro spin-up and
-- settling of PKP / PNP / KUS / VD / RV-5 / USVP / radios / lamps (main_panel groups 91 / 93). Both sides; ~5 min sim.
-- Diff: run_scenario.cmd inst_power --stream inst
local A = SC.dofile("lib/absu.lua")
local g, fmt = SC.g, string.format
SC.trace_every(5)
A.power(false)
for k = 1, 8 do
	SC.mark("settle_" .. (k * 30) .. "s")
	SC.frame(SC.secs(30))
end
SC.check("inst.powered", g("tu154b2/custom/elec/bus115_1_volt") > 100,
	fmt("115V %.0f, 36V %.1f", g("tu154b2/custom/elec/bus115_1_volt"), g("tu154b2/custom/elec/bus36_volt_left")))
