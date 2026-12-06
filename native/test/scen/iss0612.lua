-- TEST scenario (06/12, GitHub TO_FIX issues): native desk twin only.
--   #9 start: engine 3 start with the stop lever closed, lever opened mid-start -> the start continues and lights
--   #9 ADF: ARK-1 disks 3 / 4 / 5 -> adf1_frequency_hz 345 and K:ADF_COMPLETE_SET with BCD32 Hz (0x00345000)
--   #8 settings: an aircraft option toggled twice really toggles twice (the second command was dropped before)
--   #5 fuel: a planned 25 t is loaded as 25 t (+ ballast) even when the calculator says 15 t; 8 t is not raised to 12.75 t
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local SW, BT = SC.SW, SC.BT
SC.trace_every(30)
P.cold_dark()
P.batteries()
P.fuel_pumps()
P.apu_start()
P.apu_gen()

-- ---- #9 engine start with the stop lever opened during the start --------------------------------------------------
SC.mark("late_lever")
SC.set("tu154b2/custom/anim/engine_caps", 0)
for k = 2, 6 do SC.set("sim/cockpit2/switches/custom_slider_on", 0, k) end
for i = 0, 2 do SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 0, i) end
SC.switches({ ["eng/starter_cap"] = 1, ["eng/starter_switch"] = 1, ["eng/starter_mode"] = 1 })
SC.frame(SC.secs(7))
SC.set(SW .. "eng/starter_eng_select", 3)
SC.frame(30)
SC.button(BT .. "eng/starter_start", 30)
SC.wait_early = true
local okc, fc = SC.wait(function() return (SC.getA("TURB ENG N2:3", "percent") or 0) > 21 end, SC.secs(50), 5)
SC.wait_early = false
local n2_closed, burn_closed = (SC.getA("TURB ENG N2:3", "percent") or 0), g("sim/flightmodel2/engines/engine_is_burning_fuel", 2)
SC.check("start.cranks_lever_closed", okc and burn_closed == 0 and g("tu154b2/custom/start/apd_working_3") == 1,
	fmt("%.0f s, lever closed: N2", fc / 30) .. fmt(" %.1f burning %g apd %g", n2_closed, burn_closed, g("tu154b2/custom/start/apd_working_3")))
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 1, 2)
local ok, f = SC.wait(function() return (SC.getA("TURB ENG N2:3", "percent") or 0) > 58 and g("sim/flightmodel2/engines/engine_is_burning_fuel", 2) > 0 end, SC.secs(90))
SC.check("start.late_lever_lights", ok, fmt("%.0f s after lever open: N2 %.1f burning %g", f / 30, (SC.getA("TURB ENG N2:3", "percent") or 0),
	g("sim/flightmodel2/engines/engine_is_burning_fuel", 2)))

-- ---- #9 ADF tuning -------------------------------------------------------------------------------------------------
SC.mark("adf")
local O = SW .. "ovhd/"
SC.set(O .. "ark_1_mode", 1); SC.set(O .. "ark_1_channel", 0)
SC.set(O .. "ark_1_hundr_left", 3); SC.set(O .. "ark_1_tens_left", 4); SC.set(O .. "ark_1_ones_left", 5)
SC.set(O .. "ark_1_hundr_right", 12); SC.set(O .. "ark_1_tens_right", 5); SC.set(O .. "ark_1_ones_right", 0)
local n0 = #MSFS.events
SC.frame(SC.secs(3))
local function last_adf()
	local v
	for k = n0 + 1, #MSFS.events do local e = MSFS.events[k]; if e[1] == "K" and e[2] == "ADF_COMPLETE_SET" then v = e[3] end end
	return v
end
local v = last_adf()
SC.check("adf.left_tuned", v == 0x00345000, fmt("ADF_COMPLETE_SET %s (want 0x00345000), adf1 %.0f", v and fmt("0x%08X", v) or "none",
	g("sim/cockpit2/radios/actuators/adf1_frequency_hz")))
n0 = #MSFS.events
SC.set(O .. "ark_1_channel", 1)
SC.frame(SC.secs(3))
v = last_adf()
SC.check("adf.right_tuned", v == 0x01250000, fmt("channel 2: ADF_COMPLETE_SET %s (want 0x01250000)", v and fmt("0x%08X", v) or "none"))
SC.set(O .. "ark_1_hundr_left", 17); SC.set(O .. "ark_1_channel", 0)
n0 = #MSFS.events
SC.frame(SC.secs(3))
v = last_adf()
SC.check("adf.hundreds_17", v == 0x01745000, fmt("hundreds 17: ADF_COMPLETE_SET %s (want 0x01745000)", v and fmt("0x%08X", v) or "none"))

-- ---- #8 aircraft options toggle more than once ---------------------------------------------------------------------
SC.mark("options")
local E = "sim/custom/t154cfg/ear_effect"
local e0 = g(E)
SC.press("t154cfg/ear_effect"); SC.frame(SC.secs(1))
local e1 = g(E)
SC.press("t154cfg/ear_effect"); SC.frame(SC.secs(1))
local e2 = g(E)
SC.press("t154cfg/ear_effect"); SC.frame(SC.secs(1))
local e3 = g(E)
SC.check("options.ear_toggles", e1 ~= e0 and e2 == e0 and e3 == e1, fmt("ear_effect %g -> %g -> %g -> %g", e0, e1, e2, e3))
local A = "sim/custom/t154cfg/hide_antenna"
local a0 = g(A)
SC.press("t154cfg/changeantenna"); SC.frame(SC.secs(1))
local a1 = g(A)
SC.press("t154cfg/changeantenna"); SC.frame(SC.secs(1))
SC.check("options.antenna_toggles", a1 ~= a0 and g(A) == a0, fmt("hide_antenna %g -> %g -> %g", a0, a1, g(A)))

-- ---- #5 fuel plan -> load ------------------------------------------------------------------------------------------
SC.mark("fuel_plan")
local function menu(code, a, a2)
	SC.lset("T154M_ARG", a); SC.lset("T154M_ARG2", a2 or 0); SC.lset("T154M_CMD", code); SC.frame(SC.secs(1))
end
local TK = { "tank_1", "tank_4", "tank_2L", "tank_2R", "tank_3L", "tank_3R" }
local function plan() local s = 0; for _, t in ipairs(TK) do s = s + g("tu154b2/custom/payload/" .. t) end; return s end
local function onboard() local s = 0; for i = 0, 5 do s = s + g("sim/flightmodel/weight/m_fuel", i) end; return s end
SC.set("sim/custom/t154_efb/fc_full", 15000)
menu(6, 25000)
local p25 = plan()
menu(8, 0); SC.frame(SC.secs(2))
SC.check("fuel.load_25t", math.abs(onboard() - p25) < 30 and p25 >= 25000, fmt("plan %.0f (tank 4 %.0f) onboard %.0f, calculator 15000",
	p25, g("tu154b2/custom/payload/tank_4"), onboard()))
menu(6, 8000)
local p8 = plan() - g("tu154b2/custom/payload/tank_4")
menu(8, 0); SC.frame(SC.secs(2))
SC.check("fuel.load_8t", math.abs(p8 - 8000) <= 50 and math.abs(onboard() - plan()) < 30,
	fmt("8 t: tanks 1-3 %.0f (T1 %.0f T2 %.0f/%.0f T3 %.0f/%.0f) + ballast %.0f, onboard %.0f", p8, g("tu154b2/custom/payload/tank_1"),
		g("tu154b2/custom/payload/tank_2L"), g("tu154b2/custom/payload/tank_2R"), g("tu154b2/custom/payload/tank_3L"),
		g("tu154b2/custom/payload/tank_3R"), g("tu154b2/custom/payload/tank_4"), onboard()))
SC.mark("end")
SC.frame(SC.secs(2))

-- ---- 06/12 user (native): stop lever DRAGGED open while cranking (passes 0.05..0.95): MSFS lights at once; the light-off
-- must not be put out (combustion back to 0 dropped N2 to 0 and the crank started over)
SC.mark("drag_lever")
P.throttles(0)
SC.set(SW .. "eng/starter_eng_select", 1)
SC.frame(30)
SC.button(BT .. "eng/starter_start", 30)
SC.wait_early = true
local okd = SC.wait(function() return (SC.getA("TURB ENG N2:1", "percent") or 0) > 18 end, SC.secs(50), 5)
SC.wait_early = false
local outs0 = 0
for k = 1, #MSFS.events do local e = MSFS.events[k]; if e[1] == "A" and e[2] == "GENERAL ENG COMBUSTION:1" and e[3] == 0 then outs0 = outs0 + 1 end end
for _, m in ipairs({ 0.1, 0.3, 0.5, 0.7, 0.9, 1 }) do SC.set("sim/cockpit2/engine/actuators/mixture_ratio", m, 0); SC.frame(4) end
local okl, fl = SC.wait(function() return (SC.getA("TURB ENG N2:1", "percent") or 0) > 58 and g("sim/flightmodel2/engines/engine_is_burning_fuel", 0) > 0 end, SC.secs(90))
local outs = -outs0
for k = 1, #MSFS.events do local e = MSFS.events[k]; if e[1] == "A" and e[2] == "GENERAL ENG COMBUSTION:1" and e[3] == 0 then outs = outs + 1 end end
SC.check("start.drag_lever_lights", okd and okl and outs == 0, fmt("cranked %s, lit %s after %.0f s, flame-outs sent %d", tostring(okd), tostring(okl), fl / 30, outs))

-- ---- 06/12 user (all versions): lever opened late in the crank and MSFS does not light by itself -> the module lights
-- the engine (start panel fuel-in) and holds the starter until it runs
SC.mark("late_no_selflight")
MSFS.W.noSelfLight = true
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 0, 1)
SC.frame(SC.secs(40))
SC.set(SW .. "eng/starter_eng_select", 2)
SC.frame(30)
SC.button(BT .. "eng/starter_start", 30)
SC.wait_early = true
local okn = SC.wait(function() return (SC.getA("TURB ENG N2:2", "percent") or 0) > 22 end, SC.secs(50), 5)
SC.wait_early = false
SC.frame(SC.secs(5))
SC.check("start.late_lever_before", g("sim/flightmodel2/engines/engine_is_burning_fuel", 1) == 0, fmt("before lever: N2 %.1f burning %g apd %g", (SC.getA("TURB ENG N2:2", "percent") or 0), g("sim/flightmodel2/engines/engine_is_burning_fuel", 1), g("tu154b2/custom/start/apd_working_2")))
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 1, 1)
local okm, fm = SC.wait(function() return (SC.getA("TURB ENG N2:2", "percent") or 0) > 58 and g("sim/flightmodel2/engines/engine_is_burning_fuel", 1) > 0 end, SC.secs(90))
SC.check("start.late_lever_module_lights", okn and okm, fmt("cranked %s, %.0f s after lever open: N2 %.1f burning %g", tostring(okn), fm / 30,
	(SC.getA("TURB ENG N2:2", "percent") or 0), g("sim/flightmodel2/engines/engine_is_burning_fuel", 1)))
MSFS.W.noSelfLight = false

-- ---- 06/12 user ("only if after some time of motoring you introduce fuel": N1 jumped to 0, then later straight to
-- operational power): the start panel cuts the igniters 35 s into the start, so MSFS could not light by itself and the
-- module forced combustion, which restarts the MSFS rotation from 0. The light-off must come from MSFS with the igniters
-- back on: N2 never drops at fuel-in and climbs to idle at a turbine's pace.
SC.mark("late_motoring")
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 0, 0)
SC.frame(SC.secs(70))
SC.set(SW .. "eng/starter_eng_select", 1)
SC.frame(30)
SC.button(BT .. "eng/starter_start", 30)
SC.frame(SC.secs(42))
local n2o = SC.getA("TURB ENG N2:1", "percent") or 0
local c1 = 0
for k = 1, #MSFS.events do local e = MSFS.events[k]; if e[1] == "A" and e[2] == "GENERAL ENG COMBUSTION:1" and e[3] == 1 then c1 = c1 + 1 end end
for _, m in ipairs({ 0.1, 0.3, 0.5, 0.7, 0.9, 1 }) do SC.set("sim/cockpit2/engine/actuators/mixture_ratio", m, 0); SC.frame(4) end
local lo, prev, jump, lit = 999, SC.getA("TURB ENG N2:1", "percent") or 0, 0, false
for f = 1, SC.secs(60) do
	SC.frame(1)
	local n = SC.getA("TURB ENG N2:1", "percent") or 0
	if not lit then lo = math.min(lo, n) end
	if n > 58 then lit = true end
	jump = math.max(jump, (n - prev) * 30); prev = n
end
for k = 1, #MSFS.events do local e = MSFS.events[k]; if e[1] == "A" and e[2] == "GENERAL ENG COMBUSTION:1" and e[3] == 1 then c1 = c1 - 1 end end
SC.check("start.late_motoring_lights", n2o > 20 and lit and lo > n2o - 3 and c1 == 0,
	fmt("N2 at fuel-in %.1f, lowest after %.1f, reached idle %s, max climb %.1f %%/s, forced light-offs %d", n2o, lo, tostring(lit), jump, -c1))

-- ---- 06/12 user (MSFS 2020: motoring, then fuel -> ran down instead of lighting): a sim whose starter spins N2 past
-- 34 % must not end the start sequence before the fuel goes in
SC.mark("starter_high")
MSFS.W.starterN2 = 40
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 0, 0)
SC.frame(SC.secs(70))
SC.set(SW .. "eng/starter_eng_select", 1)
SC.frame(30)
SC.button(BT .. "eng/starter_start", 30)
SC.frame(SC.secs(40))
local apd = g("tu154b2/custom/start/apd_working_1")
for _, m in ipairs({ 0.1, 0.3, 0.5, 0.7, 0.9, 1 }) do SC.set("sim/cockpit2/engine/actuators/mixture_ratio", m, 0); SC.frame(4) end
local okh, fh = SC.wait(function() return (SC.getA("TURB ENG N2:1", "percent") or 0) > 58 and g("sim/flightmodel2/engines/engine_is_burning_fuel", 0) > 0 end, SC.secs(60))
SC.check("start.starter_high_lights", apd == 1 and okh, fmt("APD at fuel-in %g (N2 %.1f), lit %s after %.0f s", apd, SC.getA("TURB ENG N2:1", "percent") or 0, tostring(okh), fh / 30))
MSFS.W.starterN2 = nil

-- ---- 06/12 user (MSFS 2024 native: "N1 getting back to 0 ... the engine in the end starts, so it is a matter of the
-- N1/N2 reading on the engineer panel"): MSFS restarts the rotation from 0 at its own light-off; the module reading
-- (every gauge and system) must stay continuous
SC.mark("light_reset")
MSFS.W.lightReset = true
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 0, 0)
SC.frame(SC.secs(70))
SC.set(SW .. "eng/starter_eng_select", 1)
SC.frame(30)
SC.button(BT .. "eng/starter_start", 30)
SC.frame(SC.secs(30))
local r0 = g("sim/flightmodel/engine/ENGN_N2_", 0)
for _, m in ipairs({ 0.1, 0.3, 0.5, 0.7, 0.9, 1 }) do SC.set("sim/cockpit2/engine/actuators/mixture_ratio", m, 0); SC.frame(4) end
local lo2, lit2, rawlo = 999, false, 999
for f = 1, SC.secs(60) do
	SC.frame(1)
	local n = g("sim/flightmodel/engine/ENGN_N2_", 0)
	rawlo = math.min(rawlo, SC.getA("TURB ENG N2:1", "percent") or 0)
	if not lit2 then lo2 = math.min(lo2, n) end
	if n > 58 then lit2 = true end
end
SC.check("start.light_reset_reading", r0 > 20 and lit2 and lo2 > r0 - 2 and rawlo < 5,
	fmt("reading at fuel-in %.1f, lowest reading after %.1f (MSFS raw low %.1f), reached idle %s", r0, lo2, rawlo, tostring(lit2)))
MSFS.W.lightReset = nil

-- ---- 06/12 user (MSFS 2020 native RC-27: "motoring, and then introducing the fuel, the N1 jumps to zero still"; log:
-- starter N2 20.4 %, fuel in -> MSFS N2 0.5 % with COMBUSTION 0, +1 %/s, combustion at ~30 %): the module readings and
-- both tachometer needles stay continuous although the combustion flag comes long after the drop
SC.mark("fuel_reset_2020")
MSFS.W.fuelReset2020 = true
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 0, 0)
SC.frame(SC.secs(70))
SC.set(SW .. "eng/starter_eng_select", 1)
SC.frame(30)
SC.button(BT .. "eng/starter_start", 30)
SC.frame(SC.secs(30))
local q = { n2 = "sim/flightmodel/engine/ENGN_N2_", n1 = "sim/flightmodel/engine/ENGN_N1_", hi = "tu154b2/custom/gauges/engine/rpm_high_1", lo = "tu154b2/custom/gauges/engine/rpm_low_1" }
local at, low, fall = {}, {}, {}
for k, d in pairs(q) do at[k] = g(d, 0); low[k] = 999; fall[k] = 0 end
local prev = {}
for k, d in pairs(q) do prev[k] = g(d, 0) end
for _, m in ipairs({ 0.1, 0.3, 0.5, 0.7, 0.9, 1 }) do SC.set("sim/cockpit2/engine/actuators/mixture_ratio", m, 0); SC.frame(4) end
local rawlo3, idle3, comb_t = 999, false, nil
for f = 1, SC.secs(80) do
	SC.frame(1)
	rawlo3 = math.min(rawlo3, SC.getA("TURB ENG N2:1", "percent") or 0)
	if not comb_t and (SC.getA("GENERAL ENG COMBUSTION:1", "bool") or 0) > 0.5 then comb_t = f / 30 end
	for k, d in pairs(q) do
		local v = g(d, 0)
		if not idle3 then low[k] = math.min(low[k], v); fall[k] = math.max(fall[k], (prev[k] - v) * 30) end
		prev[k] = v
	end
	if g(q.n2, 0) > 58 then idle3 = true end
end
local ok3 = rawlo3 < 5 and idle3 and comb_t and comb_t > 10
for k in pairs(q) do if not (low[k] > at[k] - 2 and fall[k] < 8) then ok3 = false end end
SC.check("start.fuel_reset_2020_reading", ok3,
	fmt("MSFS raw low %.1f, combustion after %.0f s, idle %s; at fuel-in / lowest / max fall %%/s: N2 %.1f/%.1f/%.1f N1 %.1f/%.1f/%.1f needle HP %.1f/%.1f/%.1f LP %.1f/%.1f/%.1f",
		rawlo3, comb_t or -1, tostring(idle3), at.n2, low.n2, fall.n2, at.n1, low.n1, fall.n1, at.hi, low.hi, fall.hi, at.lo, low.lo, fall.lo))
MSFS.W.fuelReset2020 = nil
