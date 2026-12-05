-- TEST scenario (AVX, asked 02/12; FPL keys from AVX: LSK L1 = cursor on the empty end row, ident, ENTER; next L2): UNS-1 flight plan EPWA -> EPLL entered with the FPL page keys on FMS1 (desk read_file
-- serves the packaged nav/ files, so the airports should be found). Check FPL items, LNAV TO item and the MFD route legs.
-- Both sides; ~5 min. run_scenario.cmd avx_fpl --stream avx
local V = SC.dofile("lib/avx.lua")
SC.trace_every(10)
V.power()
SC.wait(function() return V.ok(function(a) return a.fms1.on == 1 end) end, SC.secs(120))
SC.frame(SC.secs(30))
V.key("lsk_l5", 1); SC.frame(SC.secs(5))
SC.mark("fpl")
V.key("fpl", 1); SC.frame(SC.secs(2))
V.key("lsk_l1", 1); V.type("EPWA", 1); V.key("enter", 1); SC.frame(SC.secs(3))
V.key("enter", 1); SC.frame(SC.secs(2))   -- confirm the airport page that ENTER opens (title = the ident)
SC.check("fpl.orig", V.ok(function(a) return a.fms1.fpl_n >= 1 and a.fms1.has_orig == 1 end), V.state(1))
V.key("lsk_l2", 1); V.type("EPLL", 1); V.key("enter", 1); SC.frame(SC.secs(3))
V.key("enter", 1); SC.frame(SC.secs(10))
SC.check("fpl.dest", V.ok(function(a) return a.fms1.fpl_n >= 2 end), V.state(1))
SC.mark("lnav")
SC.frame(SC.secs(20))
-- MFD route legs: 0 is correct for ORIG + DEST only (AVX 02/12, tu154 uns_mfd.lua route_legs skips the origin ARP); an
-- enroute fix between them gives n_legs >= 2. Info only here.
SC.check("fpl.lnav_mfd", V.ok(function(a) return a.fms1.to_it > 0 and a.fms1.ln_mode == "FPL" and a.mfd_fms_ok == 1 end), V.state(1) .. " || " .. V.screens())
