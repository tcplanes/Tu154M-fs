-- TEST scenario (AVX, asked 02/12): UNS-1 power-up and init. GPU, kln_on (bus 27 V right), both FMS boot; INIT page,
-- ACCEPT the position (LSK L5 = row 11 left) on FMS1 and FMS2; both must be accepted with a valid position.
-- Both sides (keys are the tu154 commands); FMS / CDU state from SC.avx() natively. ~4 min. run_scenario.cmd avx_uns_init --stream avx
local V = SC.dofile("lib/avx.lua")
SC.trace_every(10)
V.power()
SC.mark("uns_boot")
for u = 1, 2 do
	SC.wait(function() return V.ok(function(a) return a["fms" .. u].view_on == 1 and a["fms" .. u].on == 1 end) end, SC.secs(120))
end
SC.frame(SC.secs(30))
SC.check("uns.boot", V.ok(function(a) return a.fms1.on == 1 and a.fms2.on == 1 end), "FMS1 " .. V.state(1) .. " || FMS2 " .. V.state(2))
for u = 1, 2 do
	SC.mark("accept_" .. u)
	V.key("lsk_l5", u)
	SC.frame(SC.secs(5))
	SC.check("uns.accept_" .. u, V.ok(function(a) local f = a["fms" .. u]; return f.accepted == 1 and f.pos_valid == 1 end), V.state(u))
end
SC.mark("nav")
for u = 1, 2 do V.key("nav", u) end
SC.frame(SC.secs(20))
SC.check("uns.nav", V.ok(function(a) return a.fms1.accepted == 1 and a.fms2.accepted == 1 end), "FMS1 " .. V.state(1) .. " || FMS2 " .. V.state(2))
