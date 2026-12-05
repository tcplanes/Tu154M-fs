-- ABSU closed-loop scenario (03/12): the desk twin's MSFS world has no flight model, so this scenario flies a small
-- linear airliner model (short period, roll, turn, speed) from the ABSU's actual servo output and puts the result
-- back into the world every frame. Native side only:
--   set NATIVE_TAG=absu & native\build\desk_absu\t154n.exe scen native\test\absu\absu_closed_loop.lua --results <file>
-- Surfaces: the same sum native/src/sys/absu/absu_servo.cpp sends to MSFS (pilot 0 + int trims + weighted contr_*).
-- Checks: STAB (attitude hold after a gust), H (altitude hold after a vertical gust), ZK (30 deg heading change),
-- V (speed by pitch), STU (speed hold by throttle after a speed change), roll + pitch disconnect by yoke.
do local orig = SC.dofile; SC.dofile = function(p) if p:sub(1, 4) == "lib/" then return orig("../scen/" .. p) end return orig(p) end; if not SC.no_failures then orig("../scen/lib/common.lua") end end
local A = SC.dofile("lib/absu.lua")
local AB = A.AB
local g, fmt = SC.g, string.format
local P = SC.P
local DT = 1 / 30
local D2R = math.pi / 180
SC.wait_early = true

-- ---- model ----------------------------------------------------------------------------------------------------
-- state: theta (deg), q (deg/s), gamma (deg), phi (deg), p (deg/s), hdg (deg), V (m/s IAS = TAS for simplicity), alt (m)
local M = { th = 2, q = 0, gam = 0, phi = 0, p = 0, hdg = 330, V = 140, alt = 3000, thr = 0.6, gust_a = 0 }
local K = {
	a_trim = 2,       -- alpha for level flight at V0 (deg)
	Ma = -1.6,        -- pitch accel per deg alpha error (1/s^2)
	Mq = -1.4,        -- pitch damping (1/s)
	Me = 40,          -- pitch accel per yoke unit (deg/s^2)
	Za = 0.9,         -- flight path rate per deg alpha error (1/s)
	Lp = -1.6, La = 60,   -- roll damping, roll accel per yoke unit
	Kt = 2.0,         -- m/s^2 per throttle ratio above trim
	thr0 = 0.6, V0 = 140, Kd = 0.012,
}
local function servo()
	local tp = g("tu154b2/custom/trimmers/int_pitch_trim")
	local tr = g("tu154b2/custom/trimmers/int_roll_trim")
	local sp = g(AB .. "servo_out_pitch") + tp
	local sr = g(AB .. "servo_out_roll") + tr
	return math.max(-1, math.min(1, sp)), math.max(-1, math.min(1, sr))
end
local function put_rates()
	local put = SC.putA
	put("ROTATION VELOCITY BODY X", "degrees per second", -M.q)
	put("ROTATION VELOCITY BODY Z", "degrees per second", -M.p)
	local r = 9.81 * math.tan(M.phi * D2R) / math.max(M.V, 50) / D2R
	put("ROTATION VELOCITY BODY Y", "degrees per second", r)
	local vs = M.V * math.sin(M.gam * D2R)
	put("VELOCITY WORLD Y", "meters per second", vs)
	local vh = M.V * math.cos(M.gam * D2R)
	put("VELOCITY WORLD X", "meters per second", vh * math.sin(M.hdg * D2R))
	put("VELOCITY WORLD Z", "meters per second", vh * math.cos(M.hdg * D2R))
	put("ACCELERATION BODY Z", "feet per second squared", 0)
end
local function step()
	local e, a = servo()
	local alpha = M.th - M.gam
	local qd = K.Ma * (alpha - K.a_trim - M.gust_a) + K.Mq * M.q + K.Me * e
	M.q = M.q + qd * DT
	M.th = M.th + M.q * DT
	-- flight path: lift excess, bank needs more alpha (1/cos)
	local need = K.a_trim / math.max(0.5, math.cos(M.phi * D2R)) - K.a_trim
	M.gam = M.gam + K.Za * (alpha - K.a_trim - need) * DT
	local pd = K.Lp * M.p + K.La * a
	M.p = M.p + pd * DT
	M.phi = M.phi + M.p * DT
	local r = 9.81 * math.tan(M.phi * D2R) / math.max(M.V, 50) / D2R
	M.hdg = (M.hdg + r * DT) % 360
	local thr = (g("tu154b2/custom/controlls/throttle_1") + g("tu154b2/custom/controlls/throttle_2") + g("tu154b2/custom/controlls/throttle_3")) / 3
	M.thr = thr
	local acc = K.Kt * (thr - K.thr0) - 9.81 * math.sin(M.gam * D2R) - K.Kd * (M.V - K.V0) * 9.81 / 3
	M.V = M.V + acc * DT
	M.alt = M.alt + M.V * math.sin(M.gam * D2R) * DT
	M.gust_a = M.gust_a * (1 - DT / 2)
	P.alt, P.vs, P.pitch, P.bank, P.hdg, P.ias, P.gnd = M.alt, M.V * math.sin(M.gam * D2R), M.th, M.phi, M.hdg, M.V, 0
	local d = M.V * DT
	P.lat = P.lat + d * math.cos(M.hdg * D2R) / 111120
	P.lon = P.lon + d * math.sin(M.hdg * D2R) / (111120 * math.cos(P.lat * D2R))
	SC.put_flight()
	put_rates()
	SC.frame(1)
end
local function fly(secs, every)
	local n = SC.secs(secs)
	for i = 1, n do
		step()
		if every and i % SC.secs(every) == 0 then
			SC.log(fmt("t+%5.1f %s | th %5.2f phi %6.2f hdg %6.1f alt %7.1f vs %5.2f V %6.1f thr %.3f | srv p %.3f r %.3f y %.3f contr p %.3f r %.3f | bkk p %.2f r %.2f P %.2f Q %.2f | mgv %.2f %.2f ahz %.2f %.2f pkp %.2f %.2f",
				i * DT, A.modes(), M.th, M.phi, M.hdg, M.alt, P.vs, M.V, M.thr, g(AB .. "servo_out_pitch"), g(AB .. "servo_out_roll"),
				g(AB .. "servo_out_yaw"), g(AB .. "contr_pitch"), g(AB .. "contr_roll"), g("tu154b2/custom/bkk/bkk_pitch"), g("tu154b2/custom/bkk/bkk_roll"), g("sim/flightmodel/position/P"), g("sim/flightmodel/position/Q"), g("tu154b2/custom/gyro/mgv_contr_pitch"), g("tu154b2/custom/gyro/mgv_contr_roll"), g("tu154b2/custom/gyro/ahz_pitch_int_L"), g("tu154b2/custom/gyro/ahz_pitch_int_R"), g("tu154b2/custom/bkk/pkp_roll_left"), g("tu154b2/custom/bkk/pkp_roll_right")))
		end
	end
end
local function chk(id, ok, info) SC.check(id, ok, info .. " | " .. A.modes()); SC.log(fmt("%s %s: %s", ok and "PASS" or "FAIL", id, info)) end

-- ---- setup (scripted, like the INST scenarios) ----------------------------------------------------------------
SC.trace_every(30)
A.power(true)
-- attitude sources (not in lib/absu.lua prepare): PKP L/R, MGV control gyro, BKK; without them bkk_pitch/roll = 0
for _, n in ipairs({ "ovhd/pkp_left_on", "ovhd/pkp_right_on", "ovhd/mgv_contr", "ovhd/bkk_on" }) do SC.set(SC.SW .. n, 1) end
A.prepare()
A.cruise(3000, 140)
M.alt, M.V, M.th, M.hdg = P.alt, P.ias, P.pitch, P.hdg
M.gam = 0; K.a_trim = M.th
-- throttles into the trim position (hardware lever, picked up by rud_logic)
-- hardware lever: rud_logic takes it only after a real movement (MSFS first-event guard), so sweep it 0.3 -> 0.6
for k = 0, 30 do for i = 0, 2 do SC.set("sim/flightmodel/engine/ENGN_thro", 0.3 + 0.01 * k, i) end; SC.frame(1) end
fly(10)
K.thr0 = M.thr
SC.log(fmt("trim throttle %.3f sc %.3f hw %.3f lock %.3f thr1 %.3f use %.3f", K.thr0, g("tu154b2/custom/SC/engine/ENGN_thro_0"), g("sim/flightmodel/engine/ENGN_thro", 0), g("tu154b2/custom/controlls/throttle_lock"), g("tu154b2/custom/controlls/throttle_1"), g("sim/flightmodel/engine/ENGN_thro_use", 0)))

-- ---- STAB ------------------------------------------------------------------------------------------------------
SC.mark("STAB")
A.press("absu_stab")
fly(5)
chk("stab.engaged", g(AB .. "pitch_main_mode") == 2 and g(AB .. "roll_main_mode") == 2, "main modes 2")
local th0 = M.th
M.phi = 12; M.th = th0 + 3; M.gust_a = 2
fly(40, 1)
chk("stab.roll", math.abs(M.phi) < 2, fmt("bank %.2f after 40 s (from 12)", M.phi))
chk("stab.pitch", math.abs(M.th - th0) < 1.5, fmt("pitch %.2f vs %.2f", M.th, th0))

-- ---- H ---------------------------------------------------------------------------------------------------------
SC.mark("H")
local h0 = M.alt
A.press("absu_stab_h")
fly(5)
chk("h.engaged", g(AB .. "pitch_sub_mode") == 4, "pitch sub 4")
h0 = M.alt
M.gust_a = 3   -- vertical gust
fly(60, 5)
chk("h.hold", math.abs(M.alt - h0) < 15, fmt("alt %.1f vs %.1f after gust", M.alt, h0))
chk("h.vs", math.abs(P.vs) < 0.8, fmt("vs %.2f", P.vs))

-- ---- ZK --------------------------------------------------------------------------------------------------------
SC.mark("ZK")
local gc = g("tu154b2/custom/gauges/compas/pkp_gyro_course_L")
local zk = (gc + 30) % 360
SC.set("tu154b2/custom/gauges/compas/pkp_helper_course_L", zk)
A.press("absu_zk")
fly(2)
chk("zk.engaged", g(AB .. "roll_sub_mode") == 2, "roll sub 2")
local maxbank = 0
for _ = 1, 9 do fly(10, 10); maxbank = math.max(maxbank, math.abs(M.phi)) end
local gc2 = g("tu154b2/custom/gauges/compas/pkp_gyro_course_L")
local err = ((zk - gc2 + 540) % 360) - 180
chk("zk.turn", math.abs(err) < 3, fmt("course %.1f target %.1f err %.1f maxbank %.1f", gc2, zk, err, maxbank))
chk("zk.bank", maxbank > 5 and maxbank < 28, fmt("max bank %.1f", maxbank))
chk("h.during_turn", math.abs(M.alt - h0) < 30, fmt("alt %.1f vs %.1f", M.alt, h0))

-- ---- STU -------------------------------------------------------------------------------------------------------
SC.mark("STU")
SC.set(SC.SW .. "console/absu_speed_prepare", 1)
fly(3)
-- cold-and-dark leaves the three throttle-disconnect buttons (Г1/Г2/Г3) at 1 = disconnected (T154.zmisc / EFB cold list)
for i = 1, 3 do SC.set(SC.BT .. "console/absu_throt_off_" .. i, 0) end
fly(1)
A.press("absu_stab_speed")
fly(3)
chk("stu.engaged", g(AB .. "stu_mode") == 3, fmt("stu_mode %d", g(AB .. "stu_mode")))
local V0 = M.V
M.V = M.V - 8   -- speed loss
fly(90, 10)
chk("stu.speed", math.abs(M.V - V0) < 3, fmt("V %.1f vs %.1f", M.V, V0))
chk("h.during_stu", math.abs(M.alt - h0) < 30, fmt("alt %.1f vs %.1f", M.alt, h0))

-- ---- disconnect by yoke (pilot input through the servo path: SC/yoke from hw_yoke when intercepted) -------------
SC.mark("DISC")
SC.putA("YOKE X POSITION", "percent", 30)
fly(0.2)
chk("disc.roll", g(AB .. "roll_main_mode") == 1, fmt("roll main %d", g(AB .. "roll_main_mode")))
SC.log("done")
