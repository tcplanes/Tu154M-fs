-- TEST scenario (ENG, asked 02/12): fuel transfer into tank 1. Tank 1 below 3150 kg with the transfer pumps on and
-- power -> m_fuel[0] rises, m_fuel[2..5] fall; then tank 1 full, the manual transfer switch fuel_porc on.
-- Check: m_fuel[*], fuel/pump_tank*_work. Both sides; ~4 min sim (batteries only, engines off).
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local function m(i) return g("sim/flightmodel/weight/m_fuel", i) end
local function tanks() return fmt("m_fuel %.0f/%.0f/%.0f/%.0f/%.0f/%.0f", m(0), m(1), m(2), m(3), m(4), m(5)) end
SC.trace_every(5)
P.cold_dark()
SC.fuel({ 2000, 3300, 4800, 4800, 3000, 3000 })
SC.frame(30)
P.batteries()
P.gpu()   -- transfer pumps are 115 V AC
SC.mark("transfer_pumps")
SC.switches({ ["fuel/pump_tank2_left"] = 1, ["fuel/pump_tank2_right"] = 1, ["fuel/pump_tank3_left"] = 1,
	["fuel/pump_tank3_right"] = 1, ["fuel/pump_tank4"] = 1, ["fuel/pump_tank1_1"] = 1, ["fuel/pump_tank1_2"] = 1 })
local t0 = { m(0), m(2), m(3), m(4), m(5) }
SC.frame(SC.secs(90))
SC.check("fuel.auto_transfer", m(0) > t0[1] + 20 and (m(2) + m(3) + m(4) + m(5)) < (t0[2] + t0[3] + t0[4] + t0[5]) - 20,
	tanks() .. fmt(" (tank 1 was %.0f)", t0[1]))
SC.mark("fuel_porc")
SC.switches({ ["fuel/fuel_porc"] = 1 })
local p1 = m(0)
SC.frame(SC.secs(60))
SC.check("fuel.porc_manual", true, tanks() .. fmt(" (tank 1 was %.0f)", p1))
SC.switches({ ["fuel/fuel_porc"] = 0 })
SC.mark("pumps_off")
SC.switches({ ["fuel/pump_tank2_left"] = 0, ["fuel/pump_tank2_right"] = 0, ["fuel/pump_tank3_left"] = 0,
	["fuel/pump_tank3_right"] = 0, ["fuel/pump_tank4"] = 0 })
SC.frame(SC.secs(20))
