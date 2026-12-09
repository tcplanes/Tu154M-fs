#include "inst.h"
namespace t154 { namespace inst { namespace vers {
static const SimRef ttf = XP("sim/time/total_flight_time_sec");
void init() {}
void update() { if (ttf() > 10) P(D_simc_optimize, 0); }
}}}
