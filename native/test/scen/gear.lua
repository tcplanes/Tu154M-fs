-- TEST scenario (AIRFRAME, asked 02/12): gear cycle airborne. engines running (engine-driven hydraulic pumps), scripted flight at 600 m,
-- gear lever up (sim/flight_controls/landing_gear_up: lever -1), retraction, lever neutral, then down (landing_gear_down:
-- +1), extension and lock. Check: controll/gear_lever, gear deploy (sim), lock lamps. Both sides; ~9 min sim.
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local function gear() return fmt("lever %d, deploy %.2f/%.2f/%.2f, press 1/2/3 %.0f/%.0f/%.0f", g("tu154b2/custom/controll/gear_lever"),
	g("sim/flightmodel2/gear/deploy_ratio", 0), g("sim/flightmodel2/gear/deploy_ratio", 1), g("sim/flightmodel2/gear/deploy_ratio", 2),
	g("tu154b2/custom/hydro/gs_press_1"), g("tu154b2/custom/hydro/gs_press_2"), g("tu154b2/custom/hydro/gs_press_3")) end
SC.trace_every(3)
P.cold_dark()
P.batteries()
P.fuel_pumps()
P.apu_start()
P.apu_gen()
P.engines()   -- engine-driven pumps: systems 1 / 2 / 3 pressurised in flight
SC.mark("airborne")
SC.P.ias = 100
SC.fly({ alt = 600, gnd = 0, vs = 0, pitch = 3 }, 10)
SC.mark("gear_up")
SC.press("sim/flight_controls/landing_gear_up")
SC.fly({ alt = 600 }, 20)
SC.check("gear.lever_up", g("tu154b2/custom/controll/gear_lever") == -1, gear())
SC.check("gear.retracted", g("sim/flightmodel2/gear/deploy_ratio", 0) < 0.05, gear())
SC.mark("gear_neutral")
SC.press("sim/flight_controls/landing_gear_down")
SC.fly({ alt = 600 }, 5)
SC.mark("gear_down")
SC.press("sim/flight_controls/landing_gear_down")
SC.fly({ alt = 600 }, 20)
SC.check("gear.lever_down", g("tu154b2/custom/controll/gear_lever") == 1, gear())
SC.check("gear.extended", g("sim/flightmodel2/gear/deploy_ratio", 0) > 0.95, gear())
