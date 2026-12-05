-- TEST scenario (AVX, asked 02/12; FPL keys from AVX: LSK L1 = cursor on the empty end row, ident, ENTER; next L2): NVU power + the flight plan of avx_fpl (EPWA -> EPLL), then the NVU plan legs and
-- the PA-3 map marks (nvu_screen()). Both sides; ~5 min. run_scenario.cmd avx_nvu --stream avx
local V = SC.dofile("lib/avx.lua")
SC.trace_every(10)
V.power()
SC.wait(function() return V.ok(function(a) return a.fms1.on == 1 end) end, SC.secs(120))
SC.frame(SC.secs(30))
V.key("lsk_l5", 1); SC.frame(SC.secs(5))
V.key("fpl", 1); SC.frame(SC.secs(2))
V.key("lsk_l1", 1); V.type("EPWA", 1); V.key("enter", 1); SC.frame(SC.secs(3)); V.key("enter", 1); SC.frame(SC.secs(2))
V.key("lsk_l2", 1); V.type("EPLL", 1); V.key("enter", 1); SC.frame(SC.secs(3)); V.key("enter", 1); SC.frame(SC.secs(10))
SC.mark("nvu")
SC.frame(SC.secs(30))
SC.check("nvu.plan", V.ok(function(a) return a.nvu_legs > 0 and a.nvu_marks > 0 end), V.screens())
