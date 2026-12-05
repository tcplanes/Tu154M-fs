-- TEST stream: crew procedure phases shared by the scenarios (both sides). Each phase marks itself (SC.mark, phase name
-- in the ref diff report), does the crew actions through datarefs / commands, waits like a crew would and checks the
-- result the tu154-M Lua reference reaches (on the native side the checks show how far the port is).
local P = {}
local SW, BT = SC.SW, SC.BT
local g = SC.g
local fmt = string.format

function P.cold_dark()
	SC.mark("cold_dark")
	SC.no_failures()
	SC.press("tu154b2/custom/startup/apply_cold_dark")
	SC.frame(SC.secs(20))
	SC.fuel({ 3300, 3300, 4800, 4800, 3000, 3000 })
	SC.frame(30)
	SC.check("cold.bus27_off", g("tu154b2/custom/elec/bus27_volt_left") < 1, fmt("27V L %.1f", g("tu154b2/custom/elec/bus27_volt_left")))
end

function P.batteries()
	SC.mark("batteries")
	SC.switches({ ["eng/bat1_on"] = 1, ["eng/bat2_on"] = 1, ["eng/bat3_on"] = 1, ["eng/bat4_on"] = 1 })
	SC.frame(SC.secs(5))
	SC.check("elec.batteries_27v", g("tu154b2/custom/elec/bus27_volt_left") > 20 and g("tu154b2/custom/elec/bus27_volt_right") > 20,
		fmt("27V L %.1f R %.1f", g("tu154b2/custom/elec/bus27_volt_left"), g("tu154b2/custom/elec/bus27_volt_right")))
end

function P.gpu()
	SC.mark("gpu")
	SC.set("tu154b2/custom/anim/gpu_present", 1)   -- ground power cart at the aircraft (ground services)
	SC.switches({ ["eng/gpu_on"] = 1 })
	SC.frame(SC.secs(5))
	SC.check("elec.gpu_115v", g("tu154b2/custom/elec/bus115_1_volt") > 100,
		fmt("115V %.0f/%.0f/%.0f, 27V L %.1f", g("tu154b2/custom/elec/bus115_1_volt"), g("tu154b2/custom/elec/bus115_2_volt"),
			g("tu154b2/custom/elec/bus115_3_volt"), g("tu154b2/custom/elec/bus27_volt_left")))
end

function P.gpu_off()
	SC.mark("gpu_off")
	SC.switches({ ["eng/gpu_on"] = 0 })
	SC.frame(SC.secs(3))
end

function P.fuel_pumps()
	SC.mark("fuel_pumps")
	SC.switches({ ["fuel/pump_tank1_1"] = 1, ["fuel/pump_tank1_2"] = 1, ["fuel/pump_tank1_3"] = 1, ["fuel/pump_tank1_4"] = 1,
		["fuel/fire_valve_1"] = 1, ["fuel/fire_valve_2"] = 1, ["fuel/fire_valve_3"] = 1, ["eng/fire_main_switch"] = 1 })
	SC.frame(SC.secs(3))
end

function P.apu_start()
	SC.mark("apu_start")
	SC.switches({ ["eng/apu_main_switch"] = 1, ["eng/apu_start_mode"] = 1 })   -- mode 1: fuel pressure (start)
	SC.frame(SC.secs(8))   -- APU air intake doors open (~3 s), fuel pressure builds
	SC.button(BT .. "eng/apu_start", 15)
	local ok, f = SC.wait(function() return g("tu154b2/custom/eng/apu_n1") > 95 end, SC.secs(120))
	SC.check("apu.start", ok, fmt("apu_n1 %.1f after %.0f s, egt %.0f", g("tu154b2/custom/eng/apu_n1"), f / 30, g("tu154b2/custom/eng/apu_egt")))
end

function P.apu_gen()
	SC.mark("apu_gen")
	SC.switches({ ["eng/apu_gen_on"] = 1, ["eng/apu_air_bleed"] = 1 })
	SC.frame(SC.secs(10))
	SC.check("elec.apu_gen_115v", g("tu154b2/custom/elec/bus115_1_volt") > 100 or g("tu154b2/custom/elec/bus115_3_volt") > 100,
		fmt("115V %.0f/%.0f/%.0f", g("tu154b2/custom/elec/bus115_1_volt"), g("tu154b2/custom/elec/bus115_2_volt"), g("tu154b2/custom/elec/bus115_3_volt")))
end

function P.engines()
	SC.mark("engine_start")
	SC.set("tu154b2/custom/anim/engine_caps", 0)
	for k = 2, 6 do SC.set("sim/cockpit2/switches/custom_slider_on", 0, k) end   -- doors closed (aft cargo door blocks eng 3 start)
	for i = 0, 2 do SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 1, i) end
	SC.switches({ ["eng/starter_cap"] = 1, ["eng/starter_switch"] = 1, ["eng/starter_mode"] = 1 })
	SC.frame(SC.secs(7))
	for _, e in ipairs({ 3, 2, 1 }) do
		SC.mark("engine_" .. e)
		SC.set(SW .. "eng/starter_eng_select", e)
		SC.frame(30)
		SC.button(BT .. "eng/starter_start", 30)
		local i = e - 1
		local ok, f = SC.wait(function() return g("sim/flightmodel/engine/ENGN_N2_", i) > 58 and g("sim/flightmodel2/engines/engine_is_burning_fuel", i) > 0 end, SC.secs(90))
		SC.frame(SC.secs(10))
		SC.check("eng" .. e .. ".start", ok and g("sim/flightmodel/engine/ENGN_N1_", i) > 10,
			fmt("%.0f s: N1 %.1f N2 %.1f EGT %.0f FF %.3f", f / 30, g("sim/flightmodel/engine/ENGN_N1_", i), g("sim/flightmodel/engine/ENGN_N2_", i),
				g("sim/flightmodel2/engines/EGT_deg_cel", i), g("sim/cockpit2/engine/indicators/fuel_flow_kg_sec", i)))
	end
	SC.mark("engine_gens")
	SC.switches({ ["eng/starter_switch"] = 0, ["eng/gen_1_on"] = 1, ["eng/gen_2_on"] = 1, ["eng/gen_3_on"] = 1, ["eng/apu_gen_on"] = 0 })
	SC.frame(SC.secs(20))
	SC.check("elec.engine_gens", g("tu154b2/custom/elec/gen1_volt") + g("tu154b2/custom/elec/gen2_volt") + g("tu154b2/custom/elec/gen3_volt") > 300,
		fmt("gen volts %.0f/%.0f/%.0f", g("tu154b2/custom/elec/gen1_volt"), g("tu154b2/custom/elec/gen2_volt"), g("tu154b2/custom/elec/gen3_volt")))
	SC.check("hydro.engine_pumps", g("tu154b2/custom/hydro/gs_press_1") > 150 and g("tu154b2/custom/hydro/gs_press_2") > 150 and g("tu154b2/custom/hydro/gs_press_3") > 150,
		fmt("press %.0f/%.0f/%.0f", g("tu154b2/custom/hydro/gs_press_1"), g("tu154b2/custom/hydro/gs_press_2"), g("tu154b2/custom/hydro/gs_press_3")))
end

function P.apu_off()
	SC.mark("apu_off")
	SC.switches({ ["eng/apu_air_bleed"] = 0 })
	SC.button(BT .. "eng/apu_stop", 15)
	SC.switches({ ["eng/apu_main_switch"] = 0 })
	SC.frame(SC.secs(30))
end

local function throttles(r) for i = 0, 2 do SC.set("sim/cockpit2/engine/actuators/throttle_ratio", r, i) end end
P.throttles = throttles

function P.taxi()
	SC.mark("taxi")
	SC.key("PARKING_BRAKE_SET", 0)
	throttles(0.25)
	SC.fly({ ias = 8 }, 20)
	throttles(0.1)
	SC.fly({ hdg = 290 }, 40)
	SC.set("sim/cockpit2/controls/flap_ratio", 0.5)
	SC.key("FLAPS_SET", 8191)
	SC.fly({ ias = 5 }, 30)
	SC.fly({ ias = 0 }, 10)
end

function P.takeoff()
	SC.mark("takeoff")
	throttles(1)
	SC.fly({ ias = 72 }, 35)
	SC.fly({ ias = 80, pitch = 10, alt = 125, vs = 4, gnd = 0 }, 6)
	SC.key("GEAR_UP")
	SC.fly({ ias = 95, alt = 400, vs = 12, pitch = 12 }, 25)
end

function P.climb()
	SC.mark("climb")
	throttles(0.9)
	SC.set("sim/cockpit2/controls/flap_ratio", 0)
	SC.key("FLAPS_SET", 0)
	SC.fly({ ias = 140, alt = 3000, vs = 10, pitch = 6 }, 240)
end

function P.cruise()
	SC.mark("cruise")
	throttles(0.75)
	SC.fly({ alt = 3000, vs = 0, pitch = 2, ias = 150 }, 20)
	SC.fly({ hdg = 330, bank = 0 }, 100)
end

function P.approach()
	SC.mark("approach")
	throttles(0.4)
	SC.fly({ alt = 900, vs = -8, pitch = -1, ias = 110 }, 260)
	SC.set("sim/cockpit2/controls/flap_ratio", 1)
	SC.key("FLAPS_SET", 16383)
	SC.key("GEAR_DOWN")
	SC.fly({ alt = 600, vs = -4, pitch = 3, ias = 80 }, 75)
	SC.mark("landing")
	SC.fly({ alt = 112, vs = -3.5, ias = 72 }, 140)
	throttles(0)
	SC.fly({ alt = 110, vs = 0, pitch = 0, gnd = 1 }, 3)
	SC.fly({ ias = 15 }, 35)
	SC.fly({ ias = 0 }, 15)
end

return P
