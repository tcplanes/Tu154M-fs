-- TEST scenario (ENG / ELEC / ENV): cold & dark -> batteries -> fuel pumps -> APU start -> APU generator + bleed -> APU off.
-- Both sides; ~3 min sim.
local P = SC.dofile("lib/phases.lua")
SC.trace_every(5)
P.cold_dark()
P.batteries()
P.fuel_pumps()
P.apu_start()
P.apu_gen()
P.apu_off()
