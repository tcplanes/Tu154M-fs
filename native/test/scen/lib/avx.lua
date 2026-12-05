-- TEST stream: AVX helpers (asked by AVX 02/12). UNS-1 keys are the tu154 commands tu154b2/custom/uns[2]/<key> on both
-- sides; SC.avx() (native only, desk avx_probe.cpp) gives FMS / CDU / MFD / NVU / TCAS / TAWS state without a dataref.
-- Nav data is private: log states, counts, page titles and error lines only, never record contents.
local V = {}
local P = SC.dofile("lib/phases.lua")
V.P = P
local fmt = string.format
-- engines: TCAS is forced to STBY while all N1 < 5 (tcas.cpp); TAWS needs the SRPBZ option (kontur/srpbz, anim/show_taws)
function V.power(engines)
	P.cold_dark(); P.batteries()
	if engines then P.fuel_pumps(); P.apu_start(); P.apu_gen(); P.engines(); P.gpu() else P.gpu() end
	-- UNS-1 installed (anim/show_gns 4): the tu154 config boots with 4, the native twin with 0 (config default, reported to AVX)
	SC.set("tu154b2/custom/anim/show_gns", 4)
	SC.set("tu154b2/custom/kontur/srpbz", 1); SC.set("tu154b2/custom/anim/show_taws", 1)
	SC.switches({ ["ovhd/kln_on"] = 1, ["ovhd/svs_on"] = 1, ["ovhd/rv5_2_on"] = 1, ["ovhd/vbe_2_on"] = 1, ["ovhd/tcas_on"] = 1,
		["console/nvu_power_on"] = 1, ["console/nvu_calc_on"] = 1 })
	SC.frame(SC.secs(5))
end
-- key on UNS unit u (1 | 2): digits / letters "A".."Z" / lsk_l1..5, lsk_r1..5 / fpl nav data dto list prev ... / enter back
function V.key(k, u)
	local base = (u == 2) and "tu154b2/custom/uns2/" or "tu154b2/custom/uns/"
	if #k == 1 then k = "key_" .. k end
	SC.press(base .. k, 3); SC.frame(6)
end
function V.type(s, u) for c in s:gmatch(".") do V.key(c, u) end end
-- FMS / screen summary line (native: SC.avx(); Lua: "-")
function V.state(u)
	local a = SC.avx()
	if not a then return "-" end
	local f = a["fms" .. (u or 1)]
	return fmt("on %d state %s accepted %d pos %d LN %s to_it %d FPL %d orig %d dest %d | CDU on %d title [%s] err [%s]",
		f.on, f.state, f.accepted, f.pos_valid, f.ln_mode, f.to_it, f.fpl_n, f.has_orig, f.has_dest, f.view_on, f.title, f.err)
end
function V.screens()
	local a = SC.avx()
	if not a then return "-" end
	return fmt("MFD fms_ok %d legs %d range %d | NVU legs %d marks %d | TAWS test %d [%s] | TCAS L pwr %d mode %d level %d, R pwr %d mode %d",
		a.mfd_fms_ok, a.mfd_legs, a.mfd_range, a.nvu_legs, a.nvu_marks, a.taws_test, a.taws_test_msg, a.tcas_pwr_l, a.tcas_mode_l,
		a.tcas_level_l, a.tcas_pwr_r, a.tcas_mode_r)
end
-- native-only condition (the Lua side has no SC.avx: always true there, the diff compares the datarefs)
function V.ok(fn) local a = SC.avx(); if not a then return true end; return fn(a) and true or false end
return V
