// Tu-154M native, INST: port of xp154 main_panel/bkk.lua (BKK roll monitoring unit: PKP/MGV comparison, bank alarms).
#include "inst.h"
namespace t154 { namespace inst { namespace bkk {
static bool fa, fb, fc, fab, fac, fbc, fa2, fb2, fc2, fab2, fac2, fbc2, flight_mode;
static double roll_res, light_timer, test_ok2;   // test_ok2: a Lua global in xp154 (keeps its value while unpowered)
static const SimRef ias = XP("sim/cockpit2/gauges/indicators/airspeed_kts_pilot");
void init() {
  fa = fb = fc = fab = fac = fbc = fa2 = fb2 = fc2 = fab2 = fac2 = fbc2 = false;
  roll_res = 0; flight_mode = true; light_timer = 0; test_ok2 = 0;
}
void update() {
  double passed = dt();
  bool power = G(D_switchers_ovhd_bkk_on) == 1 && G(D_elec_bus36_volt_pts250_1) > 30;
  double a = G(D_bkk_pkp_roll_left), b = G(D_bkk_pkp_roll_right), c = G(D_gyro_mgv_contr_roll);
  if (power) {
    if (G(D_failures_bkk_fail) == 0) {
      if (std::fabs(a - b) > 7) fab = true;
      if (std::fabs(a - c) > 7) fac = true;
      if (std::fabs(b - c) > 7) fbc = true;
      if (!fa) fa = fab && fac;
      if (!fb) fb = fab && fbc;
      if (!fc) fc = fac && fbc;
    }
    if (G(D_failures_bkk_fail_2) == 0) {
      if (std::fabs(a - b) > 7) fab2 = true;
      if (std::fabs(a - c) > 7) fac2 = true;
      if (std::fabs(b - c) > 7) fbc2 = true;
      if (!fa2) fa2 = fab2 && fac2;
      if (!fb2) fb2 = fab2 && fbc2;
      if (!fc2) fc2 = fac2 && fbc2;
    }
  } else fa = fb = fc = fab = fac = fbc = fa2 = fb2 = fc2 = fab2 = fac2 = fbc2 = false;
  double roll_left = 0, roll_right = 0, pfl = 0, pfr = 0, mgv_fail = 0, bkk_fail = 0, test_ok = 0;
  bool test = G(D_switchers_ovhd_bkk_contr) == 1, test2 = G(D_switchers_ovhd_bkk_contr) == -1;
  double spd = ias() * 1.852, alt = G(D_misc_rv5_alt_left);
  if (G(D_switchers_console_absu_landing_on) == 1) flight_mode = !(alt <= 250);
  else { if (spd >= 340 && !flight_mode) flight_mode = true; else if (spd <= 280 && flight_mode) flight_mode = false; }
  if (power) {
    if (pfl + pfr + mgv_fail < 3)
      roll_res = (a * (1 - pfl) + b * (1 - pfr) + c * (1 - mgv_fail)) / ((1 - pfl) + (1 - pfr) + (1 - mgv_fail));
    roll_left = b2i(light_timer > 0.3 || (roll_res < -33 && flight_mode) || (roll_res < -15 && !flight_mode));
    roll_right = b2i(light_timer > 0.3 || (roll_res > 33 && flight_mode) || (roll_res > 15 && !flight_mode));
    pfl = b2i(fa || fa2 || light_timer > 0.35);
    pfr = b2i(fb || fb2 || light_timer > 0.37);
    mgv_fail = b2i(fc || fc2 || G(D_gyro_mgv_contr_flag) == 1 || light_timer > 0.32);
    test_ok = b2i(test && G(D_failures_bkk_fail) == 0);
    test_ok2 = b2i(test2 && G(D_failures_bkk_fail_2) == 0);
    if (test) fa = fb = fc = fab = fac = fbc = false;
    else if (test2) fa2 = fb2 = fc2 = fab2 = fac2 = fbc2 = false;
  } else {
    bkk_fail = 1;
    mgv_fail = b2i(G(D_gyro_mgv_contr_flag) == 1);
  }
  if (test_ok == 1 || test_ok2 == 1) { if (light_timer < 1) light_timer += passed * 2; }
  else light_timer = 0;
  P(D_bkk_left_roll_big, roll_left); P(D_bkk_right_roll_big, roll_right); P(D_bkk_mgv_contr_fail, mgv_fail);
  P(D_bkk_no_contr_ag, bkk_fail); P(D_bkk_pkp_fail_left, pfl); P(D_bkk_pkp_fail_right, pfr);
  double test_btn = G(D_buttons_lamp_test_front) * std::fmax((G(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  double dn = 1 - G(D_lights_day_night_set) * 0.25;
  double brt = std::fmax((std::fmax(G(D_elec_bus27_volt_left), G(D_elec_bus27_volt_right)) - 10) / 18.5, 0) * dn;
  P(D_lights_roll_left_high, std::fmax(roll_left * brt, test_btn));
  P(D_lights_roll_right_high, std::fmax(roll_right * brt, test_btn));
  P(D_lights_mgv_control_fail, std::fmax(mgv_fail * brt, test_btn));
  P(D_lights_no_ag_controll, std::fmax(bkk_fail * brt, test_btn));
  PB(D_lights_small_bkk_ok, light_timer >= 1);
}
}}}
