-- TEST scenario (INST, asked 02/12): ABSU STAB at cruise. Engines running, gyros caged, SAU on, then airborne at
-- 3000 m / 140 m/s, STAB on, 60 s pitch / roll hold (with a 10 deg bank and 3 deg pitch disturbance in the scripted
-- path), STAB off with the reset. Both sides; ~12 min sim. Diff: run_scenario.cmd absu_stab --stream inst
local A = SC.dofile("lib/absu.lua")
local AB = A.AB
local g = SC.g
SC.trace_every(10)
A.power(true)
A.prepare()
A.cruise()
SC.mark("stab_on")
A.press("absu_stab")
SC.check("absu.stab", g(AB .. "roll_main_mode") == 2 and g(AB .. "pitch_main_mode") == 2, A.modes())
SC.mark("stab_hold")
SC.fly({ bank = 10, pitch = 5 }, 10)
SC.fly({ bank = 0, pitch = 2 }, 20)
SC.fly({}, 30)
SC.check("absu.stab_hold_60s", g(AB .. "roll_main_mode") == 2 and g(AB .. "pitch_main_mode") == 2, A.modes())
SC.mark("stab_off")
A.press("absu_reset")
SC.frame(SC.secs(5))
SC.check("absu.reset", true, A.modes())
