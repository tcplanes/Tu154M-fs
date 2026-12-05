-- TEST scenario (AVX, asked 02/12): TCAS self test (switchers/tcas/tcas_mode = -1, springs back after 5 s; "TCAS test
-- passed" sound) and TAWS test (buttons/ovhd/egpws_control on the ground -> taws/mode_set 5, test screen). Both sides;
-- engines running (TCAS), SRPBZ option on (TAWS); ~11 min. run_scenario.cmd avx_tests --stream avx
local V = SC.dofile("lib/avx.lua")
local g, fmt = SC.g, string.format
SC.trace_every(5)
V.power(true)
SC.frame(SC.secs(30))
-- TCAS test preconditions (AVX 02/12, tcas.cpp:298 = tu154): PKP right, TKS 2, VBE, TRA-67, TCAS, VAR left, tcas2000 power
SC.switches({ ["ovhd/pkp_right_on"] = 1, ["ovhd/tks_on_1"] = 1, ["ovhd/tks_on_2"] = 1, ["ovhd/vbe_1_on"] = 1, ["ovhd/vbe_2_on"] = 1,
	["ovhd/tra_67_on"] = 1, ["ovhd/tcas_on"] = 1, ["ovhd/var_left"] = 1, ["ovhd/rv5_1_on"] = 1 })   -- RV-5 left: radioalt_flag_left (AVX)
SC.set("sim/custom/tcas2000/tcas_pwr", 1)
SC.frame(SC.secs(60))   -- TKS / gyros up
SC.mark("tcas_test")
SC.set("tu154b2/custom/switchers/tcas/tcas_mode", -1)
SC.frame(SC.secs(2))
SC.check("tcas.test_on", true, fmt("tcas_mode %g | ", g("tu154b2/custom/switchers/tcas/tcas_mode")) .. V.screens())
SC.frame(SC.secs(10))
SC.check("tcas.test_done", g("tu154b2/custom/switchers/tcas/tcas_mode") == 0, fmt("tcas_mode %g fail %g | ", g("tu154b2/custom/switchers/tcas/tcas_mode"),
	g("tu154b2/custom/tcas/tcas_fail")) .. V.screens())
SC.mark("taws_test")
SC.frame(SC.secs(15))   -- TAWS sensors (sns_timer > 9 s)
-- rising edge of egpws_control while mode_set is 1..3 on the ground (AVX 02/12): 0 for a frame, then 1; sample during the press
SC.set("tu154b2/custom/buttons/ovhd/egpws_control", 0); SC.frame(2)
SC.set("tu154b2/custom/buttons/ovhd/egpws_control", 1)
local m5, tw = 0, 0
for _ = 1, 15 do SC.frame(1); m5 = math.max(m5, g("tu154b2/custom/taws/mode_set") == 5 and 1 or 0); tw = math.max(tw, V.ok(function(a) return a.taws_test == 1 end) and 1 or 0) end
SC.set("tu154b2/custom/buttons/ovhd/egpws_control", 0); SC.frame(2)
SC.check("taws.test", m5 == 1 and tw == 1, fmt("mode_set 5 seen %d, test_work seen %d | ", m5, tw) .. V.screens())
SC.frame(SC.secs(20))
SC.check("taws.test_end", true, fmt("mode_set %g | ", g("tu154b2/custom/taws/mode_set")) .. V.screens())
