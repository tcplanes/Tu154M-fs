// Tu-154M native, INST: port of xp154 main_panel/rv5.lua (RV-5 radio altimeters, left + right instance).
#include "inst.h"
namespace t154 { namespace inst { namespace rv5 {
static const double alt2angle[] = {-100000, 0, 0, 0, 20, 30, 50, 80, 100, 160, 700, 314, 700, 314, 800, 340, 8000000, 340};
struct Ids { SimRef altitude; D dh_set, test_btn, rv_on, rv_fail, bus27, bus115, rv_angle, rv_flag, rv5_alt, dh_signal, rv_lamp, rv_cc; };
static const Ids kIds[2] = {
  {"sim/cockpit2/gauges/indicators/radio_altimeter_height_ft_pilot", D_gauges_alt_radioalt_dh_left, D_gauges_alt_radioalt_button_left,
   D_switchers_ovhd_rv5_1_on, D_failures_rv1_fail, D_elec_bus27_volt_left, D_elec_bus115_1_volt, D_gauges_alt_radioalt_needle_left,
   D_gauges_alt_radioalt_flag_left, D_misc_rv5_alt_left, D_misc_rv5_dh_signal_left, D_lights_small_rv5_left_dh, D_elec_rv5_left_cc},
  {"sim/cockpit2/gauges/indicators/radio_altimeter_height_ft_copilot", D_gauges_alt_radioalt_dh_right, D_gauges_alt_radioalt_button_right,
   D_switchers_ovhd_rv5_2_on, D_failures_rv2_fail, D_elec_bus27_volt_right, D_elec_bus115_3_volt, D_gauges_alt_radioalt_needle_right,
   D_gauges_alt_radioalt_flag_right, D_misc_rv5_alt_right, D_misc_rv5_dh_signal_right, D_lights_small_rv5_right_dh, D_elec_rv5_right_cc},
};
struct St { double alt_angle, alt_angle_act, start_timer, alt; };
static St st[2];
static const SimRef press_alt = XP("sim/flightmodel2/position/pressure_altitude");
void init() { st[0] = St{}; st[1] = St{}; }
static void upd(const Ids &I, St &s) {
  double passed = dt();
  double ra = sim(I.altitude);
  bool power = G(I.bus27) > 13 && G(I.bus115) > 100 && G(I.rv_on) == 1 && G(I.rv_fail) == 0;
  bool test = power && G(I.test_btn) == 1 && (G(D_absu_roll_sub_mode) != 6 || G(D_absu_roll_main_mode) != 2);
  if (power) {
    s.start_timer += passed;
    if (s.start_timer < 20) {
      s.alt_angle = 340; s.alt = 800;
      if (test) { s.alt = 15; s.alt_angle = INTERP(alt2angle, s.alt); }
    } else if (s.start_timer <= 30) {
      s.alt_angle = 340 - (s.start_timer - 20) * 34;
      s.alt = ra * 0.3048;
      if (s.alt_angle < INTERP(alt2angle, s.alt)) s.alt_angle = INTERP(alt2angle, s.alt);
      if (test) { s.alt = 15; s.alt_angle = INTERP(alt2angle, s.alt); }
    } else {
      s.alt = clampv(ra * 0.3048, 0, 800);
      if (test) s.alt = 15;
      s.alt_angle = INTERP(alt2angle, s.alt);
      if (s.start_timer > 50) s.start_timer = 50;
    }
    P(I.rv_cc, 1 * b2i(press_alt() < 3850 * 3.28 || G(D_simc_b2_kontur_90th) > 0));
  } else {
    s.start_timer -= passed;
    if (s.start_timer < 20) s.start_timer = 0;
    P(I.rv_cc, 0);
  }
  s.alt_angle_act += (s.alt_angle - s.alt_angle_act) * passed * 4;
  double flag = b2i(!power || (s.start_timer <= 30 && !test) || ra > 4900 + 100000 * G(D_simc_b2_kontur_90th));
  P(I.rv_flag, flag);
  double lamp = b2i(s.alt_angle < G(I.dh_set) - 1 && power);
  double coef = std::fmax((G(I.bus27) - 10) / 18.5, 0);
  if (G(D_tu154b2_crew_ismaster) != 1) { P(I.rv_lamp, lamp * coef); P(I.dh_signal, lamp); P(I.rv_angle, s.alt_angle_act); P(I.rv5_alt, s.alt); }
}
void update_l() { upd(kIds[0], st[0]); }
void update_r() { upd(kIds[1], st[1]); }
}}}
