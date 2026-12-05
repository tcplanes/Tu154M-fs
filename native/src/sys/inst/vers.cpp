// Tu-154M native, INST: port of xp154 main_panel/vers.lua (sim/custom/optimize: always written 0 after 10 s).
#include "inst.h"
namespace t154 { namespace inst { namespace vers {
static const SimRef ttf = XP("sim/time/total_flight_time_sec");
void init() {}
void update() { if (ttf() > 10) P(D_simc_optimize, 0); }   // both branches of xp154 set 0
}}}
