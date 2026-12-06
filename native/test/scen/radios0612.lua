-- TEST scenario (06/12 user: "Radios stuck on pretuned frequencies"): desk twin. Power (batteries + APU generator), VHF-1/2
-- and KURS-MP 1/2 on, then every tuning knob command of the cockpit (t154/vhf/*, t154/nav/*, KURS MHz rotary) and check
-- that the K: events reach MSFS (COM_RADIO_SET_HZ / COM2_RADIO_SET_HZ / NAV1_RADIO_SET_HZ / NAV2_RADIO_SET_HZ) with the
-- stepped value, and that the frequency read back from the mock world follows.
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local SW = SC.SW
P.cold_dark()
P.batteries()
P.apu_start()
P.apu_gen()
SC.set(SW .. "ovhd/vhf_1_on", 1); SC.set(SW .. "ovhd/vhf_2_on", 1)
SC.set(SW .. "ovhd/curs_np_on_1", 1); SC.set(SW .. "ovhd/curs_np_on_2", 1)
SC.frame(SC.secs(3))

local function events(from, name)
	local v, n = nil, 0
	for k = from + 1, #MSFS.events do local e = MSFS.events[k]; if e[1] == "K" and e[2] == name then v = e[3]; n = n + 1 end end
	return v, n
end
local function try(label, cmd, ev, dref)
	local f0 = g(dref)
	local n0 = #MSFS.events
	SC.press(cmd)
	SC.frame(SC.secs(1))
	local v, n = events(n0, ev)
	SC.check("radio." .. label, n > 0 and g(dref) ~= f0, fmt("%s: %s %s x%d, %s %.0f -> %.0f", cmd, ev, tostring(v), n, dref, f0, g(dref)))
end
try("com1_fine", "t154/vhf/com1_fine_up", "COM_RADIO_SET_HZ", "sim/cockpit2/radios/actuators/com1_frequency_hz_833")
try("com1_coarse", "t154/vhf/com1_coarse_up", "COM_RADIO_SET_HZ", "sim/cockpit2/radios/actuators/com1_frequency_hz_833")
try("com2_fine", "t154/vhf/com2_fine_up", "COM2_RADIO_SET_HZ", "sim/cockpit2/radios/actuators/com2_frequency_hz_833")
try("com2_coarse", "t154/vhf/com2_coarse_dn", "COM2_RADIO_SET_HZ", "sim/cockpit2/radios/actuators/com2_frequency_hz_833")
try("nav1_fine", "t154/nav/nav1_fine_up", "NAV1_RADIO_SET_HZ", "sim/cockpit2/radios/actuators/nav1_frequency_hz")
try("nav2_fine", "t154/nav/nav2_fine_up", "NAV2_RADIO_SET_HZ", "sim/cockpit2/radios/actuators/nav2_frequency_hz")
-- KURS-MP MHz knob = rotary L:var (wheel +1 in the model)
for u = 1, 2 do
	local d = fmt("sim/cockpit2/radios/actuators/nav%d_frequency_hz", u)
	local f0, n0 = g(d), #MSFS.events
	local r = fmt("tu154b2/custom/rotary/ovhd/nav_%d_left", u)
	SC.set(r, g(r) + 1)
	SC.frame(SC.secs(1))
	local v, n = events(n0, fmt("NAV%d_RADIO_SET_HZ", u))
	SC.check(fmt("radio.nav%d_mhz", u), n > 0 and g(d) ~= f0, fmt("nav_%d_left +1: x%d %s, freq %.0f -> %.0f", u, n, tostring(v), f0, g(d)))
end
-- the values must hold (nothing writes the old frequency back) 10 s later
local c1, n1 = g("sim/cockpit2/radios/actuators/com1_frequency_hz_833"), g("sim/cockpit2/radios/actuators/nav1_frequency_hz")
SC.frame(SC.secs(10))
SC.check("radio.hold", g("sim/cockpit2/radios/actuators/com1_frequency_hz_833") == c1 and g("sim/cockpit2/radios/actuators/nav1_frequency_hz") == n1,
	fmt("com1 %.0f -> %.0f, nav1 %.0f -> %.0f", c1, g("sim/cockpit2/radios/actuators/com1_frequency_hz_833"), n1, g("sim/cockpit2/radios/actuators/nav1_frequency_hz")))

-- ---- 06/12 user (native 2020 + 2024: "cannot tune frequencies", UKF N2 showed 0.000): kontur VHF sets write X-Plane's
-- split COM frequency (MHz part / kHz part); MSFS must get the composed frequency, and the parts read back as parts
SC.set("tu154b2/custom/b2/kontur_on", 1)
SC.set("sim/custom/radios/vhf2_3_switch", 0)
SC.set("sim/custom/radios/vhfnew_2_mhz", 127)
SC.set("sim/custom/radios/vhfnew_2_khz", 350)
SC.frame(SC.secs(2))
local c2 = SC.getA("COM ACTIVE FREQUENCY:2", "kHz") or 0
SC.check("radio.kontur_com2", math.abs(c2 - 127350) < 1 and g("sim/cockpit2/radios/actuators/com2_frequency_Mhz") == 127 and g("sim/cockpit2/radios/actuators/com2_frequency_khz") == 350,
	fmt("MSFS COM2 %.0f kHz, parts %g / %g", c2, g("sim/cockpit2/radios/actuators/com2_frequency_Mhz"), g("sim/cockpit2/radios/actuators/com2_frequency_khz")))
-- kontur_on is forced back to 0 by t154_config every frame, so the step goes through the split part itself
SC.set("sim/cockpit2/radios/actuators/com2_frequency_khz", 975)
SC.frame(SC.secs(2))
c2 = SC.getA("COM ACTIVE FREQUENCY:2", "kHz") or 0
SC.check("radio.kontur_com2_step", math.abs(c2 - 127975) < 1, fmt("MSFS COM2 %.0f kHz, vhfnew khz %g, parts %g / %g", c2, g("sim/custom/radios/vhfnew_2_khz"), g("sim/cockpit2/radios/actuators/com2_frequency_Mhz"), g("sim/cockpit2/radios/actuators/com2_frequency_khz")))
SC.set("tu154b2/custom/b2/kontur_on", 0)

-- ---- 06/12 user: holding a VHF tuning knob repeats the step (vhf_hold.cpp, L:T154R_* held flags from fix_vhf_hold.js)
local h0 = g("sim/cockpit2/radios/actuators/com1_frequency_hz_833")
SC.lset("T154R_t154_vhf_com1_fine_up", 1)
SC.frame(SC.secs(2))
SC.lset("T154R_t154_vhf_com1_fine_up", 0)
SC.frame(SC.secs(1))
local h1 = g("sim/cockpit2/radios/actuators/com1_frequency_hz_833")
local h2v = h1
SC.frame(SC.secs(1))
h2v = g("sim/cockpit2/radios/actuators/com1_frequency_hz_833")
SC.check("radio.hold_repeat", h1 ~= h0 and h2v == h1, fmt("com1 %.0f -> %.0f after a 2 s hold, %.0f 1 s after release", h0, h1, h2v))
