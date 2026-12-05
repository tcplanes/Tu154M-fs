// Tu-154M native, INST: port of xp154 main_panel/clock24.lua (24 h clock on the rear side panel).
#include "inst.h"
namespace t154 { namespace inst { namespace clock24 {
static const SimRef utc = XP("sim/time/zulu_time_sec");
void init() { P(D_gauges_clock_24_red, rnd_int(1, 360)); }   // math.random(360)
void update() {
  double t = utc();
  P(D_gauges_clock_24_mins, t * 0.1);
  P(D_gauges_clock_24_hours, t * 360 / (60 * 60 * 24));
}
}}}
