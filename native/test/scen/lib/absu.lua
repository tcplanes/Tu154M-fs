-- TEST stream: ABSU / instrument helpers shared by the INST scenarios (both sides). Crew procedure from the tu154 gate
-- scenario host/tests/sc_ready.lua: random failures off, gyros spun up and caged (MGV arrest), SAU power cycled (clears
-- the SVK memories), channels on, then STAB. The MSFS world has no flight model: ABSU commands do not move the aircraft;
-- the flight path is scripted (SC.fly), so the scenarios compare mode logic, captures, commands and lamps.
local A = {}
local P = SC.dofile("lib/phases.lua")
A.P = P
local g, fmt = SC.g, string.format
local SW, BT = SC.SW, SC.BT
local AB = "tu154b2/custom/absu/"
A.AB = AB

function A.modes()
	return fmt("roll %d/%d pitch %d/%d, lamps stab %.0f H %.0f V %.0f spd %.0f ZK %.0f app %.0f", g(AB .. "roll_main_mode"), g(AB .. "roll_sub_mode"),
		g(AB .. "pitch_main_mode"), g(AB .. "pitch_sub_mode"), g("tu154b2/custom/lights/button/absu_stab"), g("tu154b2/custom/lights/button/absu_stab_h"),
		g("tu154b2/custom/lights/button/absu_stab_v"), g("tu154b2/custom/lights/button/absu_stab_spd"), g("tu154b2/custom/lights/button/absu_zk"),
		g("tu154b2/custom/lights/button/absu_app"))
end

-- console button: press 8 frames, release, 20 frames (sc_ready press())
function A.press(b) SC.button(BT .. "console/" .. b, 8); SC.frame(20) end

-- ground: GPU power (instruments, gyros) ; flight: engines running (lib/phases.lua), APU off
function A.power(engines)
	if SC.getenv("T154_ABSU_GPU") == "1" then engines = false end   -- ground power only (no engine start needed)
	P.cold_dark()
	P.batteries()
	if engines then
		P.fuel_pumps(); P.apu_start(); P.apu_gen(); P.engines(); P.apu_off()
	else
		P.gpu()
	end
end

-- gyros: spin-up, cage, SAU on with a power cycle, channels on
function A.prepare()
	SC.mark("absu_prepare")
	SC.no_failures()
	-- TKS on (INST 02/12): with the TKS off tks/fail_left+right = 1 and tu154 absu_mode forces roll_submode back to 1 (no ZK / APP)
	SC.set(SW .. "ovhd/tks_on_1", 1); SC.set(SW .. "ovhd/tks_on_2", 1)
	SC.frame(SC.secs(100))   -- gyro spin-up (tu154: erection after ~100 s)
	SC.set(BT .. "console/absu_arrest", 1); SC.frame(SC.secs(40)); SC.set(BT .. "console/absu_arrest", 0); SC.frame(SC.secs(5))
	SC.set(SW .. "ovhd/sau_stu_cap", 1); SC.frame(5); SC.set(SW .. "ovhd/sau_stu_on", 0); SC.frame(SC.secs(2))
	SC.set(SW .. "ovhd/sau_stu_on", 1); SC.set(SW .. "ovhd/sau_stu_cap", 0); SC.frame(SC.secs(3))
	SC.set(SW .. "console/absu_roll_ch_on", 1); SC.set(SW .. "console/absu_pitch_ch_on", 1)
	SC.frame(10)
	A.press("absu_reset")
	SC.check("absu.powered", g(SW .. "ovhd/sau_stu_on") == 1 and g(AB .. "roll_main_mode") >= 1 and g(AB .. "pitch_main_mode") >= 1, A.modes())
end

-- airborne at cruise (scripted path)
function A.cruise(alt, ias)
	SC.mark("to_cruise")
	SC.P.ias = 80; SC.P.gnd = 0
	SC.fly({ alt = alt or 3000, ias = ias or 140, vs = 0, pitch = 2, gnd = 0 }, 60)
end

return A
