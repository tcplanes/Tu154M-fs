-- TEST scenario (EFB, asked 02/12): EFB logic, both sides. GPU power, EFB tablet enabled + cable, payload set in the
-- load & balance datarefs (zones, holds, galleys, cabin crew), slow boarding pressed, block fuel; ground services,
-- doors, EFB window, cockpit look. Then (native only, the tu154 reference has no MSFS menu) the toolbar menu L:vars
-- T154M_CMD / ARG / ARG2 -> T154M_ST_*: each command must be consumed (CMD back to 0) and show up in its status L:var.
-- ~6 min sim. Diff: run_scenario.cmd efb --stream efb   (or --stream xtlua for the T154.* datarefs)
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local PL, EF, AN = "tu154b2/custom/payload/", "sim/custom/t154_efb/", "tu154b2/custom/anim/"
SC.trace_every(5)
P.cold_dark()
P.batteries()
P.gpu()
SC.mark("efb_on")
SC.set(EF .. "enabled", 1); SC.frame(SC.secs(2))
SC.set(EF .. "cable_connect", 1); SC.frame(SC.secs(5))
SC.set("tu154b2/custom/efb_win/shown", 1); SC.frame(SC.secs(2))
SC.check("efb.on", true, fmt("enabled %g cable %g shown %g", g(EF .. "enabled"), g(EF .. "cable_connect"), g("tu154b2/custom/efb_win/shown")))

SC.mark("payload")
local zones = { zone_1 = 12, zone_2 = 30, zone_4 = 33, zone_5 = 29, zone_6 = 8 }
for _, k in ipairs({ "zone_1", "zone_2", "zone_4", "zone_5", "zone_6" }) do SC.set(PL .. k, zones[k]) end
SC.set(PL .. "cargo_1", 2500); SC.set(PL .. "cargo_2", 1800); SC.set(PL .. "kitchens", 600); SC.set(PL .. "cabin_num", 5)
SC.frame(SC.secs(2))
SC.check("lb.computed", true, fmt("ZFW %.0f TOW %.0f CG nf %.2f to %.2f cr %.2f ld %.2f", g(EF .. "nofuel_weight"), g(EF .. "takeoff_weight"),
	g(EF .. "cax_nf"), g(EF .. "cax_to"), g(EF .. "cax_cr"), g(EF .. "cax_ld")))
SC.mark("boarding")
SC.button("sim/custom/payload/load_slow_btn_new", 8)
SC.frame(SC.secs(90))
SC.check("lb.boarded", true, fmt("ZFW %.0f TOW %.0f pax_req %g cargo_req %g smooth %g", g(EF .. "nofuel_weight"), g(EF .. "takeoff_weight"),
	g("sim/custom/pax_req"), g("sim/custom/cargo_req"), g("sim/custom/start_smooth_loading")))

SC.mark("ground")
for _, k in ipairs({ "gpu_present", "gear_blocks", "ladder_1_call", "ladder_2_call", "fuel_tanker_call", "catering_call", "sensors_caps", "engine_caps" }) do
	SC.set(AN .. k, 1); SC.frame(SC.secs(3))
end
for i = 0, 6 do SC.set("sim/cockpit2/switches/custom_slider_on", 1, i); SC.frame(SC.secs(2)) end
SC.frame(SC.secs(20))
for _, k in ipairs({ "fuel_tanker_call", "catering_call", "sensors_caps", "engine_caps", "ladder_2_call" }) do SC.set(AN .. k, 0); SC.frame(SC.secs(2)) end
for i = 0, 6 do SC.set("sim/cockpit2/switches/custom_slider_on", 0, i) end
SC.frame(SC.secs(20))
SC.check("ground.services", true, fmt("gpu %g chocks %g ladder1 %g", g(AN .. "gpu_present"), g(AN .. "gear_blocks"), g(AN .. "ladder_1_call")))

SC.mark("look")
SC.set("tu154b2/custom/cockpit/look", 1); SC.frame(SC.secs(10))
SC.set("tu154b2/custom/cockpit/look", 0); SC.frame(SC.secs(10))
SC.set("tu154b2/custom/efb_win/shown", 0); SC.frame(SC.secs(2))
SC.mark("end_shared")
SC.frame(SC.secs(5))

-- toolbar menu (native only): code, ARG, ARG2, status L:var, expected status (nil = only check that CMD went back to 0)
if SC.side == "native" then
	SC.mark("menu")
	local M = {
		{ 1, 10, 0, "T154M_ST_PAX_1", 10 }, { 1, 40, 1, "T154M_ST_PAX_2", 40 }, { 2, 3000, 0, "T154M_ST_CARGO_1", 3000 },
		{ 3, 700, 0, "T154M_ST_KITCHEN", 700 }, { 4, 6, 0, "T154M_ST_CABIN", 6 }, { 5, 2, 0, "T154M_ST_PAX_1" },
		{ 6, 18000, 0, "T154M_ST_FUEL_PLAN" }, { 8, 0, 0, "T154M_ST_ZFW" },
		{ 23, 1, 0, "T154M_ST_DOOR_0", 1 }, { 23, 0, 0, "T154M_ST_DOOR_0", 0 }, { 24, 0, 0, "T154M_ST_GPU", 0 }, { 24, 1, 0, "T154M_ST_GPU", 1 },
		{ 25, 1, 0, "T154M_ST_CHOCKS", 1 }, { 26, 1, 2, "T154M_ST_STAIRS_2", 1 }, { 28, 1, 1, "T154M_ST_SVC_1", 1 }, { 28, 0, 1, "T154M_ST_SVC_1", 0 },
		{ 42, 1, 0, "T154M_ST_EFB_SHOWN", 1 }, { 42, 0, 0, "T154M_ST_EFB_SHOWN", 0 }, { 45, 1, 0, "T154M_ST_CABIN_LIGHT_0", 1 },
		{ 60, 0.5, 0, "T154M_ST_ACFT_VOL" }, { 61, 1, 0, "T154M_ST_CREW_VO", 1 }, { 80, 1, 0, "T154M_ST_EFB_LANG", 1 },
		{ 81, 0, 0, "T154M_ST_FAIL_LEVEL", 0 },
	}
	for _, m in ipairs(M) do
		local code, a, a2, st, want = m[1], m[2], m[3], m[4], m[5]
		SC.lset("T154M_ARG", a); SC.lset("T154M_ARG2", a2); SC.lset("T154M_CMD", code)
		SC.frame(2)
		local consumed = SC.lget("T154M_CMD") == 0
		SC.frame(SC.secs(1))   -- status at 5 Hz
		local v = SC.lget(st)
		SC.check(fmt("menu.%d_%s", code, st:sub(10)), consumed and (want == nil or math.abs(v - want) < 1e-6),
			fmt("CMD %s, %s = %g%s", consumed and "consumed" or "NOT consumed", st, v, want and fmt(" (want %g)", want) or ""))
	end
end
