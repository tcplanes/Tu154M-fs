#include <cmath>
#include "inst.h"
namespace t154 { namespace inst { namespace clock24 {
static const SimRef utc = XP("sim/time/zulu_time_sec");
void init() { P(D_gauges_clock_24_red, rnd_int(1, 360)); }
static double w180(double a) { a = std::fmod(a, 360.0); if (a > 180) a -= 360; else if (a <= -180) a += 360; return a; }
void update() {
  double t = utc();
  P(D_gauges_clock_24_mins, w180(t * 0.1));
  P(D_gauges_clock_24_hours, w180(t * 360 / (60 * 60 * 24)));
}
}}}
