// Tu-154M native, INST: port of xp154 main_panel/diss/diss_panel.lua (DISS wind drums + memory lamp).
// sw_reset (switch positions at 0.3 s, engines stopped) is done by CLICKS sw_init (init group 10); switch / button
// sounds belong to the sounds stream.
#include "inst.h"
namespace t154 { namespace inst { namespace diss_panel {
void init() {}
static void drums(double v, double &d1, double &d10, double &d100) {
  d1 = lmod(v, 10);
  d10 = std::floor(lmod(v, 100) * 0.1) + std::fmax(std::fmax(d1 - 9, 0), 0);
  d100 = std::floor(lmod(v, 1000) * 0.01) + std::fmax(std::fmax(d10 - 9, 0), 0);
}
void update() {
  double ca = G(D_rotary_console_wind_set), a, b, c;
  drums(std::fmax(-ca, 0), a, b, c); P(D_gauges_misc_diss_plus_angle_1, a); P(D_gauges_misc_diss_plus_angle_10, b);
  drums(std::fmax(ca, 0), a, b, c); P(D_gauges_misc_diss_minus_angle_1, a); P(D_gauges_misc_diss_minus_angle_10, b);
  double wc = G(D_nvu_diss_wind_course) + ca;
  if (wc >= 360) wc -= 360; else if (wc < 0) wc += 360;
  drums(wc, a, b, c); P(D_gauges_misc_diss_abs_angle_1, a); P(D_gauges_misc_diss_abs_angle_10, b); P(D_gauges_misc_diss_abs_angle_100, c);
  drums(G(D_nvu_diss_wind_spd), a, b, c); P(D_gauges_misc_diss_wind_spd_1, a); P(D_gauges_misc_diss_wind_spd_10, b); P(D_gauges_misc_diss_wind_spd_100, c);
  double tb = G(D_buttons_lamp_test_front) * std::fmax((G(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  double dn = 1 - G(D_lights_day_night_set) * 0.25;
  double brt = std::fmax((std::fmax(G(D_elec_bus27_volt_left), G(D_elec_bus27_volt_right)) - 10) / 18.5, 0) * dn;
  double m = G(D_nvu_diss_mode);
  P(D_lights_diss_memory, std::fmax(b2i(m == 2 || m == 10) * brt, tb));
}
}}}
