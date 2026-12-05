// Tu-154M native, INST: port of xp154 main_panel/usvp.lua (USVP true air / ground speed needle).
#include "inst.h"
namespace t154 { namespace inst { namespace usvp {
static double act;
void init() { act = 0; }
void update() {
  double spd = G(D_svs_true_airspeed);
  if (G(D_gauges_speed_speed_mid_flag) == 1) spd = G(D_nvu_diss_groundspeed);
  act = act + (spd - act) * dt() * 5;
  P(D_gauges_speed_speed_mid_needle, act / 1000 * 360);
}
}}}
