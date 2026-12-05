-- TEST scenario (INST, asked 02/12): autothrottle (STU). Engines running, STAB + H at 3000 m and 300 km/h (83 m/s),
-- speed prepare on (guarded), speed hold (STAB SPEED), the scripted IAS disturbed +-10 km/h, then the crew overrides
-- the throttles (throttle_ratio moved by hand) and the throttle-off buttons. Check: absu_thro lamps, modes.
-- Both sides; ~13 min sim. Diff: run_scenario.cmd absu_at --stream inst
local A = SC.dofile("lib/absu.lua")
local P = A.P
local SW = SC.SW
SC.trace_every(10)
A.power(true)
A.prepare()
A.cruise(3000, 83.3)
A.press("absu_stab")
A.press("absu_stab_h")
SC.mark("speed_prepare")
SC.set(SW .. "console/absu_speed_prepare_cap", 1); SC.frame(5)
SC.set(SW .. "console/absu_speed_prepare", 1); SC.frame(SC.secs(5))
SC.check("at.prepare", true, A.modes())
SC.mark("speed_hold")
A.press("absu_stab_speed")
SC.fly({ ias = 86 }, 20)
SC.fly({ ias = 80.5 }, 20)
SC.fly({ ias = 83.3 }, 20)
SC.check("at.hold", true, A.modes())
SC.mark("throttle_override")
P.throttles(0.95)
SC.fly({}, 10)
SC.check("at.override", true, A.modes())
SC.mark("throttle_off")
A.press("absu_throt_off_1"); A.press("absu_throt_off_2"); A.press("absu_throt_off_3")
SC.fly({}, 10)
SC.check("at.off", true, A.modes())
