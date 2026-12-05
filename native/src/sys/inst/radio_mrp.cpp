// Tu-154M native, INST: port of xp154 main_panel/radio/mrp.lua update() (marker receiver lamps, sim marker failure).
// Marker tones -> SND.
#include "inst.h"
namespace t154 { namespace inst { namespace mrp {
static const SimRef om = XP("sim/cockpit/misc/outer_marker_lit"), mm = XP("sim/cockpit/misc/middle_marker_lit"),
  im = XP("sim/cockpit/misc/inner_marker_lit"), agl = XP("sim/flightmodel/position/y_agl"), fail = XP("sim/operation/failures/rel_marker");
static double out_lit, mid_lit, in_lit;
void init() { out_lit = mid_lit = in_lit = 0; }
void update() {
  double alt = agl();
  bool work = alt < 5000 && alt > 10;
  bool power = G(D_failures_mrp_fail) == 0 && G(D_radio_nav1_pow_cc) + G(D_radio_nav2_pow_cc) > 0;
  if (power) {
    P(D_xap_An24_gauges_mrp_cc, 2); fail.put(0);
    out_lit = om() * b2i(work); mid_lit = mm() * b2i(work); in_lit = im() * b2i(work);
  } else {
    P(D_xap_An24_gauges_mrp_cc, 0); fail.put(6);
    out_lit = mid_lit = in_lit = 0;
  }
  double bL = G(D_elec_bus27_volt_left), bR = G(D_elec_bus27_volt_right);
  double test_btn = G(D_buttons_lamp_test_front) * std::fmax(bR - 10 / 18.5, 0);   // xp154 precedence kept
  double day_night = 1 - G(D_lights_day_night_set) * 0.25;
  double brt = std::fmax((std::fmax(bL, bR) - 10) / 18.5, 0) * day_night;
  P(D_lights_marker_1, std::fmax(out_lit * brt, test_btn));
  P(D_lights_marker_2, std::fmax(mid_lit * brt, test_btn));
  P(D_lights_marker_3, std::fmax(in_lit * brt, test_btn));
}
}}}
