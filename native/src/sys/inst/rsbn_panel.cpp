// Tu-154M native, INST: port of xp154 main_panel/rsbn/rsbn_panel.lua (RSBN azimuth / distance indicators, lamps;
// button / rotary sounds -> SND stream).
#include "inst.h"
namespace t154 { namespace inst { namespace rsbn_panel {
static double az_act, dist_act;
void init() { P(D_lights_dist_autonom, 1); P(D_lights_azimuth_autonom, 1); az_act = 0; dist_act = 0; }
void update() {
  double passed = dt();
  double d = G(D_rsbn_azimuth) - az_act;
  if (d > 180) d -= 360; else if (d < -180) d += 360;
  if (d > 1) az_act += passed * 30; else if (d < -1) az_act -= passed * 30; else az_act += d * passed * 30;
  P(D_gauges_misc_rsbn_azimuth_ind, az_act);
  double dist = G(D_rsbn_distance) * 10;
  double dd = dist - dist_act;
  if (dd > 10) dist_act += passed * 60; else if (dd < -10) dist_act -= passed * 60; else dist_act += dd * passed * 6;
  double d01 = lmod(dist_act, 10);
  double d1 = std::floor(lmod(dist_act, 100) * 0.1) + std::fmax(std::fmax((d01 - 8) / 2, 0), 0);
  double d10 = std::floor(lmod(dist_act, 1000) * 0.01) + std::fmax(std::fmax(d1 - 9, 0), 0);
  double d100 = std::floor(lmod(dist_act, 10000) * 0.001) + std::fmax(std::fmax(d10 - 9, 0), 0);
  P(D_gauges_misc_rsbn_distance_km, d01 * 0.1); P(D_gauges_misc_rsbn_km_one, d1); P(D_gauges_misc_rsbn_km_ten, d10); P(D_gauges_misc_rsbn_km_hun, d100);
  double tb = G(D_buttons_lamp_test_front) * std::fmax((G(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  double dn = 1 - G(D_lights_day_night_set) * 0.25;
  double brt = std::fmax((std::fmax(G(D_elec_bus27_volt_left), G(D_elec_bus27_volt_right)) - 10) / 18.5, 0) * dn;
  double v = std::fmax(b2i(G(D_failures_rsbn_rec) == 0) * brt * G(D_switchers_ovhd_rsbn_on), tb);
  P(D_lights_dist_autonom, v); P(D_lights_azimuth_autonom, v);
}
}}}
