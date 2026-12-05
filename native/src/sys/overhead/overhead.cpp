// Tu-154M native, stream ENV: xp154 Custom Module/overhead/overhead.lua - nothing left to port here.
// The module only does three things, all owned elsewhere in the native port:
//   sw_reset()   cold-start reset of the overhead switches / caps 0.3 s after load (all N1 < 5): CLICKS
//                (src/sys/clicks, generated from init_values: "sasl/overhead/overhead.lua" rows)
//   caps()       closed guard -> switch forced (bkk_contr, bkk_on, sau_stu_on, pkp_left/right_on, mgv_contr): CLICKS
//                guards (sw_panels.cpp)
//   switchers()  switch click sounds (loadSample / playSample with head-position balance): SND
// No system is registered for it (order 100 stays free).
