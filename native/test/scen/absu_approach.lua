-- TEST scenario (INST, asked 02/12): ABSU approach on an ILS (EPWA 33-like: inbound 330 true, 110.90 MHz). Engines
-- running, STAB + H at 600 m, the ILS SimVars of the world scripted (NAV:1 localizer / glide slope, CDI and GSI
-- deviations closing to zero), landing mode on, APP pressed -> LOC capture, then glide slope capture and descent.
-- Both sides; ~14 min sim. Diff: run_scenario.cmd absu_approach --stream inst
local A = SC.dofile("lib/absu.lua")
local AB = A.AB
local g, fmt = SC.g, string.format
SC.trace_every(10)
A.power(true)
A.prepare()
A.cruise(600, 90)
local put = SC.putA
local ils = { cdi = 80, gsi = -110 }   -- NAV CDI / GSI raw units (+-127 full scale), GSI < 0: below... above the beam
local function nav()
	put("NAV ACTIVE FREQUENCY:1", "mhz", 110.9); put("NAV HAS NAV:1", "bool", 1); put("NAV HAS LOCALIZER:1", "bool", 1)
	put("NAV HAS GLIDE SLOPE:1", "bool", 1); put("NAV LOCALIZER:1", "degrees", 330); put("NAV OBS:1", "degrees", 324)
	put("NAV CDI:1", "number", ils.cdi); put("NAV GSI:1", "number", ils.gsi); put("NAV TOFROM:1", "enum", 1)
	put("NAV DME:1", "nautical miles", 10); put("NAV HAS DME:1", "bool", 1)
end
local function fly_ils(target, secs)   -- like SC.fly, plus the ILS deviations
	local n = SC.secs(secs)
	local c0, g0 = ils.cdi, ils.gsi
	for i = 1, n do
		ils.cdi = c0 + ((target.cdi or c0) - c0) * i / n
		ils.gsi = g0 + ((target.gsi or g0) - g0) * i / n
		nav()
		SC.fly({}, 1 / 30)
	end
end
SC.set(SC.SW .. "ovhd/curs_np_on_1", 1)   -- KURS-MP 1 power (INST 02/12: nav1_cs_flag needs it + 36 V PTS-250 #2 + 115 V)
nav()
A.press("absu_stab")
A.press("absu_stab_h")
SC.mark("landing_mode")
SC.set(SC.SW .. "console/absu_landing_on", 1)
SC.set(SC.SW .. "console/absu_nav_on", 1)
SC.set(SC.SW .. "console/absu_turn_handle", 0)   -- turn handle centred (APP needs |handle| < 1)
fly_ils({}, 5)
SC.mark("APP")
A.press("absu_app")
SC.check("absu.app_armed", true, A.modes())
SC.mark("LOC_capture")
fly_ils({ cdi = 0 }, 60)
SC.check("absu.loc", true, A.modes() .. fmt(", CDI %.0f", ils.cdi))
SC.mark("GS_capture")
fly_ils({ gsi = 0 }, 40)
SC.check("absu.gs", true, A.modes() .. fmt(", GSI %.0f", ils.gsi))
SC.mark("GS_descent")
SC.fly({ alt = 300, vs = -3.5 }, 60)
SC.check("absu.gs_descent", true, A.modes())
