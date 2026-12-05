-- TEST scenario (ENG / ELEC / AIRFRAME hydro): cold & dark -> batteries -> APU -> crew start of engines 3, 2, 1 on the
-- start panel -> engine generators, hydraulics -> APU off. Both sides; ~8 min sim.
local P = SC.dofile("lib/phases.lua")
SC.trace_every(10)
P.cold_dark()
P.batteries()
P.fuel_pumps()
P.apu_start()
P.apu_gen()
P.engines()
P.apu_off()
