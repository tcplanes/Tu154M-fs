#include "../electric/elec_util.h"

namespace t154 { void ext_beacon_flash(double top, double belly); }
namespace t154 { void ext_white_flash(double l, double r); }
namespace t154 { namespace lights { namespace ext {

using namespace ::t154::elec;

static const char *const LLS = "sim/cockpit2/switches/landing_lights_switch";
static const char *const GLS = "sim/cockpit2/switches/generic_lights_switch";
static const char *const DEP = "sim/aircraft/parts/acf_gear_deploy";

static double beacon_counter_B, beacon_counter_T, nav_counter, lan_light_counter_L, lan_light_counter_R;

static void init() {
  simsetf("sim/cockpit2/switches/strobe_lights_on", 0);
  for (int i = 3; i <= 6; i++) simsetf(DEP, 0, i);
  beacon_counter_B = beacon_counter_T = nav_counter = lan_light_counter_L = lan_light_counter_R = 0;
}

static void update() {
  const double nws = std::fmin(1.0, get(D_switchers_nosewheel_turn_sel) - get(D_lights_strobe_set) + 1);
  simsetf("sim/cockpit2/switches/strobe_lights_on", 1 - nws);
  const double passed = dt();
  const double coef_27_L = get(D_elec_bus27_volt_left) / 28;
  const double coef_27_R = get(D_elec_bus27_volt_right) / 28;
  double coef_115 = 0;
  if (get(D_elec_bus115_1_volt) > 110) coef_115 = 1;
  const double fail_FL = get(D_failures_lan_lamp_fail_FL);
  const double fail_FR = get(D_failures_lan_lamp_fail_FR);
  const double fail_WL = get(D_failures_lan_lamp_fail_WL);
  const double fail_WR = get(D_failures_lan_lamp_fail_WR);
  const double lights_on = 1 - get(D_lights_landing_light_off);
  const double extL = get(D_lights_landing_ext_set_L), extR = get(D_lights_landing_ext_set_R);

  if (extL == 1 && lan_light_counter_L < 1) lan_light_counter_L = lan_light_counter_L + passed * 0.1 * coef_27_L;
  else if (extL == 0 && lan_light_counter_L > 0) lan_light_counter_L = lan_light_counter_L - passed * 0.1 * coef_27_L;
  if (lan_light_counter_L > 1) lan_light_counter_L = 1;
  else if (lan_light_counter_L < 0) lan_light_counter_L = 0;
  if (extR == 1 && lan_light_counter_R < 1) lan_light_counter_R = lan_light_counter_R + passed * 0.1 * coef_27_R;
  else if (extR == 0 && lan_light_counter_R > 0) lan_light_counter_R = lan_light_counter_R - passed * 0.1 * coef_27_R;
  if (lan_light_counter_R > 1) lan_light_counter_R = 1;
  else if (lan_light_counter_R < 0) lan_light_counter_R = 0;
  setf(D_anim_light_open_left, lan_light_counter_L);
  simsetf(DEP, lan_light_counter_L, 3);
  simsetf(DEP, lan_light_counter_L, 5);
  setf(D_anim_light_open_right, lan_light_counter_R);
  simsetf(DEP, lan_light_counter_R, 4);
  simsetf(DEP, lan_light_counter_R, 6);

  double lan_light_WL = 0, lan_light_WR = 0, lan_light_FL = 0, lan_light_FR = 0, taxi_lit_L = 0, taxi_lit_R = 0;
  const double swL = get(D_lights_landing_mode_set_L), swR = get(D_lights_landing_mode_set_R);
  const double hingeL = std::fmax(0.0, std::fmin(1.0, (lan_light_counter_L - 0.6) / 0.4));
  const double hingeR = std::fmax(0.0, std::fmin(1.0, (lan_light_counter_R - 0.6) / 0.4));
  if (swL == 1) {
    lan_light_WL = coef_27_L * extL * hingeL * (1 - fail_WL) * lights_on;
    lan_light_WR = coef_27_L * extL * hingeL * (1 - fail_WR) * lights_on;
  } else if (swL == -1) {
    taxi_lit_L = coef_27_L;
  }
  if (swR == 1) {
    lan_light_FL = coef_27_R * extR * hingeR * (1 - fail_FL) * lights_on;
    lan_light_FR = coef_27_R * extR * hingeR * (1 - fail_FR) * lights_on;
  } else if (swR == -1) {
    taxi_lit_R = coef_27_R;
  }

  const double flight_lit = get(D_lights_light_signal_set) * (coef_27_L + coef_27_R) * 0.5;
  simsetf("sim/cockpit2/switches/spot_light_on", flight_lit);
  double nav_lit = get(D_lights_nav_lights_set) * coef_27_R * b2i(sim("sim/operation/failures/rel_lites_nav") != 6);
  if (nav_lit > 0) nav_lit = 1;
  simsetf("sim/cockpit2/switches/navigation_lights_on", nav_lit);
  const double gdefl = get(D_tu154b2_crew_ismaster) == 1 ? get(D_sc_gear_defl_host)
                                                          : sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1);
  const bool wing = get(D_switchers_eng_wing_light) == 1;
  if (nav_counter < 1 && nav_lit == 1 && gdefl > 0.05 && wing) {
    seti(D_lights_white_light_left, 1);
    seti(D_lights_white_light_right, 0);
  } else if (nav_counter > 1 && nav_lit == 1 && gdefl > 0.05 && wing) {
    seti(D_lights_white_light_left, 0);
    seti(D_lights_white_light_right, 1);
  } else {
    seti(D_lights_white_light_left, 0);
    seti(D_lights_white_light_right, 0);
  }
  ::t154::ext_white_flash(get(D_lights_white_light_left), get(D_lights_white_light_right));
  nav_counter = nav_counter + passed;
  if (nav_counter > 2) nav_counter = 0;

  double beacons_lit = get(D_lights_strobe_set) * coef_27_R * coef_115 * b2i(sim("sim/operation/failures/rel_lites_beac") != 6);
  if (beacons_lit > 0) beacons_lit = 1;
  simsetf("sim/cockpit2/switches/beacon_on", beacons_lit);
  seti(D_lights_beacon_light_B, (beacon_counter_B < 0.2 && beacons_lit == 1) ? 1 : 0);
  beacon_counter_B = beacon_counter_B + passed;
  if (beacon_counter_B > 1.3) beacon_counter_B = 0;
  seti(D_lights_beacon_light_T, (beacon_counter_T < 0.2 && beacons_lit == 1) ? 1 : 0);
  ::t154::ext_beacon_flash(get(D_lights_beacon_light_T), get(D_lights_beacon_light_B));
  beacon_counter_T = beacon_counter_T + passed;
  if (beacon_counter_T > 1.4) beacon_counter_T = 0;

  const double logo_lit = get(D_lights_tail_light_set) * coef_27_R;
  simsetf(GLS, logo_lit, 0);
  const double wing_L_lit = get(D_lights_wing_light_left_set) * coef_27_L;
  const double wing_R_lit = get(D_lights_wing_light_right_set) * coef_27_R;
  const double cargo_1_lit = get(D_lights_cargo_light_1_set) * coef_27_L;
  const double cargo_2_lit = get(D_lights_cargo_light_2_set) * coef_27_R;
  const double current_L = (lan_light_WL + lan_light_FL) * 1000.0 / 27 + taxi_lit_L * 230.0 / 27 + flight_lit * coef_27_L * 16 +
                           wing_L_lit * 217.0 / 27 + cargo_1_lit * 2;
  const double current_R = (lan_light_WR + lan_light_FR) * 1000.0 / 27 + taxi_lit_R * 230.0 / 27 + flight_lit * coef_27_R * 16 +
                           nav_lit * 164.0 / 27 + logo_lit * 140.0 / 27 + wing_R_lit * 177.0 / 27 + cargo_2_lit * 2;
  if (sim("sim/flightmodel2/gear/deploy_ratio", 0) < 0.1) {
    taxi_lit_L = 0;
    taxi_lit_R = 0;
  }
  simsetf(LLS, lan_light_FL * 1.5, 7);
  simsetf(LLS, lan_light_FR * 1.5, 6);
  simsetf(LLS, lan_light_WL * 1.5, 5);
  simsetf(LLS, lan_light_WR * 1.5, 4);
  simsetf(LLS, taxi_lit_L * 1, 9);
  simsetf(LLS, taxi_lit_R * 1, 8);
  simsetf(GLS, wing_L_lit, 1);
  simsetf(GLS, wing_R_lit, 2);
  simsetf(GLS, cargo_1_lit, 3);
  simsetf(GLS, cargo_2_lit, 4);
  simsetf(LLS, (lan_light_WL + lan_light_WR + lan_light_FL + lan_light_FR > 0) ? 1 : 0, 0);
  setf(D_elec_ext_light_cc_left, current_L);
  setf(D_elec_ext_light_cc_right, current_R);
}

}
}
}

T154_SYSTEM(lights_ext, 133, ::t154::lights::ext::init, ::t154::lights::ext::update)
