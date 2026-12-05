-- TEST scenario (AIRFRAME, asked 02/12): flap detents 0 -> 15 -> 28 -> 36 -> 45 -> 0 with flaps_power on (guarded),
-- hydraulics from the electric pumps on GPU. Flap lever = sim/cockpit2/controls/flap_ratio (flaps.cpp lever table:
-- 0.25 = 15, 0.5 = 28, 0.75 = 36, 1 = 45). Check: flap positions L/R, slats, stabiliser. Both sides; ~4 min sim.
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local function flaps() return fmt("flap L %.1f R %.1f (sim), slats lamp %.2f, stab %.2f", g("sim/flightmodel2/wing/flap1_deg", 0),
	g("sim/flightmodel2/wing/flap1_deg", 1), g("tu154b2/custom/lights/slats_extended"), g("sim/flightmodel2/controls/stabilizer_deflection_degrees")) end
SC.trace_every(3)
P.cold_dark()
P.batteries()
P.gpu()
SC.switches({ ["hydro/pump_2"] = 1, ["hydro/pump_3"] = 1, ["hydro/connect2to1_cap"] = 1 })
SC.frame(5)
SC.switches({ ["hydro/connect2to1"] = 1 })
SC.set("sim/custom/b2/flaps_power_cap", 1)
SC.frame(5)
SC.set("sim/custom/b2/flaps_power", 1)
SC.frame(SC.secs(15))
for _, d in ipairs({ { 0.25, 15 }, { 0.5, 28 }, { 0.75, 36 }, { 1, 45 }, { 0, 0 } }) do
	SC.mark("flaps_" .. d[2])
	SC.set("sim/cockpit2/controls/flap_ratio", d[1])
	SC.frame(SC.secs(40))
	SC.check("flaps." .. d[2], true, flaps())
end
