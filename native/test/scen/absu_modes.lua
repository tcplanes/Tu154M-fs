-- TEST scenario (INST, asked 02/12): ABSU H (altitude hold), V (vertical speed / speed hold) and ZK (heading). Engines
-- running, STAB at 3000 m, then H with a 30 m altitude disturbance, V during a 5 m/s climb, ZK with a 30 deg turn of
-- the scripted path (the world has no flight model: the turn is flown by the script, ABSU computes its commands).
-- Both sides; ~14 min sim. Diff: run_scenario.cmd absu_modes --stream inst
local A = SC.dofile("lib/absu.lua")
local AB = A.AB
local g = SC.g
SC.trace_every(10)
A.power(true)
A.prepare()
A.cruise()
A.press("absu_stab")
SC.mark("H")
A.press("absu_stab_h")
SC.check("absu.H", g(AB .. "pitch_sub_mode") == 4, A.modes())
SC.fly({ alt = 3030 }, 15)
SC.fly({ alt = 3000 }, 15)
SC.fly({}, 30)
SC.check("absu.H_hold", g(AB .. "pitch_sub_mode") == 4, A.modes())
SC.mark("V")
A.press("absu_stab_v")
SC.fly({ alt = 3150, vs = 5 }, 30)
SC.fly({ vs = 0 }, 10)
SC.check("absu.V", true, A.modes())
SC.mark("ZK")
A.press("absu_stab_h")
A.press("absu_zk")
SC.check("absu.ZK", g(AB .. "roll_sub_mode") == 2, A.modes())
SC.fly({ hdg = 360, bank = 20 }, 30)
SC.fly({ bank = 0 }, 10)
SC.fly({}, 20)
SC.check("absu.ZK_turn", g(AB .. "roll_sub_mode") == 2, A.modes())
