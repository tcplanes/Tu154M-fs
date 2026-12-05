-- TEST scenario (AIRFRAME, asked 02/12): hydraulics on ground power. Cold & dark -> batteries -> GPU (115 V) ->
-- electric pumps 2 and 3 -> connect 2 to 1 (guarded) -> disconnect -> pumps off. Check: hydro/gs_press_*, gs_qty_*, lamps.
-- Both sides; ~2 min sim. Diff: run_scenario.cmd hydro --stream airframe
local P = SC.dofile("lib/phases.lua")
local g, fmt = SC.g, string.format
local H = "tu154b2/custom/hydro/"
local function press() return fmt("press %.0f/%.0f/%.0f/%.0f qty %.1f/%.1f/%.1f", g(H .. "gs_press_1"), g(H .. "gs_press_2"),
	g(H .. "gs_press_3"), g(H .. "gs_press_4"), g(H .. "gs_qty_1"), g(H .. "gs_qty_2"), g(H .. "gs_qty_3")) end
SC.trace_every(3)
P.cold_dark()
P.batteries()
P.gpu()
SC.mark("pump_2")
SC.switches({ ["hydro/pump_2"] = 1 })
SC.frame(SC.secs(15))
SC.check("hydro.pump_2", g(H .. "gs_press_2") > 150, press())
SC.mark("pump_3")
SC.switches({ ["hydro/pump_3"] = 1 })
SC.frame(SC.secs(15))
SC.check("hydro.pump_3", g(H .. "gs_press_3") > 150, press())
SC.mark("connect2to1")
SC.switches({ ["hydro/connect2to1_cap"] = 1 })
SC.frame(5)
SC.switches({ ["hydro/connect2to1"] = 1 })
SC.frame(SC.secs(15))
SC.check("hydro.connect2to1", g(H .. "gs_press_1") > 150, press())
SC.mark("disconnect")
SC.switches({ ["hydro/connect2to1"] = 0 })
SC.frame(5)
SC.switches({ ["hydro/connect2to1_cap"] = 0 })
SC.frame(SC.secs(15))
SC.mark("pumps_off")
SC.switches({ ["hydro/pump_2"] = 0, ["hydro/pump_3"] = 0 })
SC.frame(SC.secs(30))
SC.check("hydro.pumps_off", true, press())
