-- TEST scenario (AIRFRAME, asked 02/12): brakes with hydraulic pressure (GPU + electric pumps). Parking brake toggle
-- (brakes_toggle_regular) off / on, then held brakes_regular, left_brake, right_brake (X-Plane commands with a continue
-- phase every frame). Check: brakes/int_brakes_L/R, controlls/brake_L/R, controll/parking_brake. Both sides; ~2 min sim.
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local function brk() return fmt("park %d, int L %.2f R %.2f, brake L %.2f R %.2f, press L %.1f R %.1f", g("tu154b2/custom/controll/parking_brake"),
	g("tu154b2/custom/brakes/int_brakes_L"), g("tu154b2/custom/brakes/int_brakes_R"), g("tu154b2/custom/controlls/brake_L"),
	g("tu154b2/custom/controlls/brake_R"), g("tu154b2/custom/gauges/console/gear_brake_press_L"), g("tu154b2/custom/gauges/console/gear_brake_press_R")) end
SC.trace_every(2)
P.cold_dark()
P.batteries()
P.gpu()
SC.switches({ ["hydro/pump_2"] = 1, ["hydro/pump_3"] = 1, ["hydro/connect2to1_cap"] = 1 })
SC.frame(5)
SC.switches({ ["hydro/connect2to1"] = 1 })
SC.frame(SC.secs(15))
SC.mark("park_toggle")
local p0 = g("tu154b2/custom/controll/parking_brake")
SC.press("sim/flight_controls/brakes_toggle_regular")
SC.frame(SC.secs(3))
SC.check("brakes.park_toggled", g("tu154b2/custom/controll/parking_brake") ~= p0, brk())
SC.press("sim/flight_controls/brakes_toggle_regular")
SC.frame(SC.secs(3))
SC.check("brakes.park_back", g("tu154b2/custom/controll/parking_brake") == p0, brk())
SC.press("sim/flight_controls/brakes_toggle_regular")   -- park off for the toe brakes
SC.frame(SC.secs(3))
SC.mark("brakes_regular")
SC.hold("sim/flight_controls/brakes_regular", SC.secs(3))
SC.check("brakes.regular", true, brk())
SC.frame(SC.secs(3))
SC.mark("left_brake")
SC.hold("sim/flight_controls/left_brake", SC.secs(3))
SC.check("brakes.left", true, brk())
SC.frame(SC.secs(3))
SC.mark("right_brake")
SC.hold("sim/flight_controls/right_brake", SC.secs(3))
SC.check("brakes.right", true, brk())
SC.frame(SC.secs(5))
SC.mark("park_on")
SC.press("sim/flight_controls/brakes_toggle_regular")
SC.frame(SC.secs(5))
SC.check("brakes.park_on", true, brk())
