// xp154 xtlua/init/scripts/T154.zmisc3: cabin light switches / lamps / attendant panel, seats and pedals, AGR (AHZ)
// needle smoothing, lavatory alarm, APU oil test, ABSU smooth cap, engineer light angle, UVO-15 / VEM-72 drums, SO-63 /
// SO-70 transponders, SSOS, front window rain / snow, and the cabin light / TKS / ELEC selector commands.
// Kept as xp154: after_physics calls run_after_time(run_10sec, 10) every frame, so run_10sec is pushed back each frame and
// never runs; bus36_sel_up / bus27_sel1_up at the top write a misspelled global (no effect). math.random draws use
// lrand (own sequence): the AGR needles' start offsets, SSOS timeout and test alarm rate.
#include "xt.h"
#include <cstdio>

namespace t154 {
namespace xt {
namespace {

D SW[45], LAMP[14], PUSH[8];   // sim/custom/cabin/sw_N, lampN, push_N (resolved in the chunk)
double ssos_test_alarm, ssos_loc_alarm, ssos_timeout, co63_co70_control_timeout, change_eng_light_angle, lav_test_count,
    lamp7_counter;
const char *const XPDR_CODE = "sim/cockpit/radios/transponder_code", *const XPDR_MODE = "sim/cockpit/radios/transponder_mode";

double sw(int n) { return xg(SW[n]); }
double filt(double target, double cur, double rate) {   // smooth_anim (3.5) / norm_anim (4.5), frame_time
  const double k = std::fmin(1.0, rate * xg(D_time_frame_time));
  if (target >= 1 - 0.001 && cur >= 1 - 0.01) return 1;
  if (target <= 0 + 0.001 && cur <= 0 + 0.01) return 0;
  return cur + (target - cur) * k;
}
void lamp_to(D l, bool up) {   // +-6/s inside the `< 1` / `> 0` guards
  const double v = xg(l);
  if (up) { if (v < 1) xs(l, v + 6 * sp()); }
  else if (v > 0) xs(l, v - 6 * sp());
}

// ---- commands ----
void cabin_light_main(int phase, double) {
  if (phase != 0) return;
  const double on = xg(D_simc_cabin_cent_light_efb) < 1 ? 1 : 0;
  xs(SW[20], on); xs(SW[21], on); xs(D_simc_cabin_cent_light_efb, on);
}
void cabin_light_side(int phase, double) {
  if (phase != 0) return;
  const double on = xg(D_simc_cabin_side_light_efb) < 1 ? 1 : 0;
  xs(SW[22], on); xs(SW[23], on); xs(D_simc_cabin_side_light_efb, on);
}
void cabin_light_stby(int phase, double) {
  if (phase != 0) return;
  const double on = xg(D_simc_cabin_stby_light_efb) < 1 ? 1 : 0;
  xs(SW[25], on); xs(SW[31], on); xs(SW[32], on); xs(SW[33], on); xs(D_simc_cabin_stby_light_efb, on);
}
void tks_left(int phase, double) {
  if (phase == 1) xs(D_switchers_ovhd_tks_course_set, -1);
  else if (phase == 2) xs(D_switchers_ovhd_tks_course_set, 0);
}
void tks_right(int phase, double) {
  if (phase == 1) xs(D_switchers_ovhd_tks_course_set, 1);
  else if (phase == 2) xs(D_switchers_ovhd_tks_course_set, 0);
}
void tks_corr_main(int phase, double) { if (phase == 1) xs(D_switchers_ovhd_tks_mode_right, 1); }
void tks_corr_backup(int phase, double) { if (phase == 1) xs(D_switchers_ovhd_tks_mode_right, 0); }
// selector up / down with xp154's limits (up at the top: bus36 / bus27 sel1 write a misspelled global, nothing happens)
template <D id, int top, bool up_writes> void sel_up(int phase, double) {
  if (phase != 0) return;
  if (xg(id) < top) xs(id, xg(id) + 1);
  else if (up_writes) xs(id, top);
}
template <D id> void sel_dn(int phase, double) {
  if (phase != 0) return;
  xs(id, xg(id) > 0 ? xg(id) - 1 : 0);
}

// ---- after_physics ----
void pedals_move() {
  if (xg(D_elec_bus36_volt_left) > 5) {
    const double s = xg(D_simc_other_pedal_left_sw), p = xg(D_simc_other_pedal_left_pos);
    if (s > 0) xs(D_simc_other_pedal_left_pos, p < 1 ? p + 0.05 * sp() : 1);
    else if (s < 0) xs(D_simc_other_pedal_left_pos, p > 0 ? p - 0.05 * sp() : 0);
  }
  if (xg(D_elec_bus36_volt_right) > 5) {
    const double s = xg(D_simc_other_pedal_right_sw), p = xg(D_simc_other_pedal_right_pos);
    if (s > 0) xs(D_simc_other_pedal_right_pos, p < 1 ? p + 0.05 * sp() : 1);
    else if (s < 0) xs(D_simc_other_pedal_right_pos, p > 0 ? p - 0.05 * sp() : 0);
  }
}
void seats_move() {
  if (xg(D_simc_other_left_seat_move) > 0.2) xs(D_simc_other_left_seat_pos, 0);
  if (xg(D_simc_other_right_seat_move) > 0.2) xs(D_simc_other_right_seat_pos, 0);
  if (xg(D_simc_other_left_seat_move) > 0.7) xs(D_anim_cockpit_table_1, 0);
  if (xg(D_simc_other_right_seat_move) > 0.7) { xs(D_anim_cockpit_table_2, 0); xs(D_switchers_spu_2_power, 1); }
  if (xg(D_simc_other_eng_seat_move) < 0.3 && xg(D_simc_eng_table_move) < 0.7) {
    if (xg(D_simc_anim_rise_chair_arm_eng) < 0.3) xs(D_simc_anim_rise_chair_arm_eng_start, 0);
    else if (xg(D_simc_anim_rise_chair_arm_eng) > 0.7) xs(D_simc_anim_rise_chair_arm_eng_start, 1);
  }
  if (xg(D_simc_other_navi_seat_move) < 0.2) xs(D_simc_other_navi_seat_move, 0.2);
  xs(D_simc_anim_rise_chair_arm_eng, filt(xg(D_simc_anim_rise_chair_arm_eng_start), xg(D_simc_anim_rise_chair_arm_eng), 4.5));
  xs(D_simc_other_left_seat_move, filt(xg(D_simc_other_left_seat_move_start), xg(D_simc_other_left_seat_move), 3.5));
  xs(D_simc_other_right_seat_move, filt(xg(D_simc_other_right_seat_move_start), xg(D_simc_other_right_seat_move), 3.5));
}

void drums(double alt, double knob, D d100, D d1000, D d10000, D p1, D p10, D p100) {
  const double a100 = std::floor(lmod(alt, 1000) * 0.01) + std::fmax(lmod(alt, 100) - 50, 0) / 50;
  xs(d100, a100);
  const double a1000 = std::floor(lmod(alt, 10000) * 0.001) + std::fmax(xg(d100) - 9, 0);
  xs(d1000, a1000);
  xs(d10000, std::floor(lmod(alt, 100000) * 0.0001) + std::fmax(xg(d1000) - 9, 0));
  xs(p1, lmod(knob, 10));
  xs(p10, std::floor(lmod(knob, 100) * 0.1) + std::fmax(xg(p1) - 9, 0));
  xs(p100, std::floor(lmod(knob, 1000) * 0.01) + std::fmax(xg(p10) - 9, 0));
}
void uvo15() {
  xs(D_simc_uvo15_needle, xg(D_svs_svs_alt_rel));
  drums(xg(D_simc_uvo15_needle), xg(D_simc_uvo15_press_knob), D_simc_uvo15_alt_dr_100, D_simc_uvo15_alt_dr_1000,
        D_simc_uvo15_alt_dr_10000, D_simc_uvo15_press_1, D_simc_uvo15_press_10, D_simc_uvo15_press_100);
}
void vem72() {
  drums(xg(D_simc_vem72_needle), xg(D_simc_vem72_press_knob), D_simc_vem72_alt_dr_100, D_simc_vem72_alt_dr_1000,
        D_simc_vem72_alt_dr_10000, D_simc_vem72_press_1, D_simc_vem72_press_10, D_simc_vem72_press_100);
}
void ident_once() {
  run_sim_default("sim/transponder/transponder_ident", BEGIN);
  run_sim_default("sim/transponder/transponder_ident", END);
}
void co63_co70() {
  if (co63_co70_control_timeout > 0) co63_co70_control_timeout = co63_co70_control_timeout - 1 * sp();
  const bool pwr = xg(D_elec_bus27_volt_left) > 15 && xg(D_elec_bus115_1_volt) > 100;
  const double light = sim("sim/cockpit/radios/transponder_light");
  if (xg(D_simc_co70_pwr) < xg(D_simc_co63_pwr) && pwr) {
    sim_set(XPDR_CODE, xg(D_simc_co63_sqwk_1) * 1000 + xg(D_simc_co63_sqwk_2) * 100 + xg(D_simc_co63_sqwk_3) * 10 + xg(D_simc_co63_sqwk_4));
    if (xg(D_simc_co63_mode) == 2) {
      const double m2 = xg(D_simc_co63_mode2);
      if (m2 == 0) sim_set(XPDR_MODE, 1);
      else if (m2 == 1) sim_set(XPDR_MODE, 3);
      else if (m2 == 3) sim_set(XPDR_MODE, 2);
    } else sim_set(XPDR_MODE, 1);
    if (xg(D_simc_co63_sign) > 0) ident_once();
    if (xg(D_simc_co63_control) > 0 && co63_co70_control_timeout < 1) co63_co70_control_timeout = 10;
    if (co63_co70_control_timeout > 2 && co63_co70_control_timeout < 8.5) xs(D_simc_co63_lit_test, 1);
    else if (xg(D_simc_co63_mode) > 0) xs(D_simc_co63_lit_test, light);
    xs(D_simc_co70_lit_test, 0);
  } else if (xg(D_simc_co70_pwr) > 0 && pwr) {
    const double m = xg(D_simc_co70_mode);
    if (m == 0) sim_set(XPDR_MODE, 1);
    else if (m == 1) sim_set(XPDR_MODE, 2);
    else if (m == 3) sim_set(XPDR_MODE, 3);
    sim_set(XPDR_CODE, xg(D_simc_co70_sqwk_1) * 1000 + xg(D_simc_co70_sqwk_2) * 100 + xg(D_simc_co70_sqwk_3) * 10 + xg(D_simc_co70_sqwk_4));
    if (xg(D_simc_co70_sign) > 0) ident_once();
    if (xg(D_simc_co70_control) > 0 && co63_co70_control_timeout < 1) co63_co70_control_timeout = 10;
    xs(D_simc_co70_lit_test, co63_co70_control_timeout > 2 && co63_co70_control_timeout < 8.5 ? 1 : light);
    xs(D_simc_co63_lit_test, 0);
  } else {
    xs(D_simc_co63_lit_test, 0);
    xs(D_simc_co70_lit_test, 0);
    sim_set(XPDR_MODE, 0);
    co63_co70_control_timeout = 0;
  }
}

void agr(D pitch, D roll, D pitch_new, D roll_new, double v36, D pkp_on, double gs) {
  const double rd = lmod(xg(roll) - xg(roll_new) + 540, 360) - 180;
  double k = 0;
  if (v36 > 5 && xg(pkp_on) > 0) k = 5;
  else if (gs > 0.8) k = 2;
  if (k > 0) {
    xs(pitch_new, xg(pitch_new) + (xg(pitch) - xg(pitch_new)) * sp() * k);
    xs(roll_new, xg(roll_new) + rd * sp() * k);
  }
  xs(roll_new, lmod(xg(roll_new) + 180, 360) - 180);
}

void misc() {
  const double gs = sim("sim/flightmodel/position/groundspeed");
  const double v27 = xg(D_elec_bus27_volt_left) + xg(D_elec_bus27_volt_right);
  const double v36l = xg(D_elec_bus36_volt_left), v36r = xg(D_elec_bus36_volt_right), v36 = v36l + v36r;
  if (gs > 0.5) xs(D_simc_gauges_eng_oil_qty_cap, 0);
  const D OL = D_simc_gauges_eng_apu_oil_test_lamp;
  if (v27 > 5) lamp_to(OL, xg(D_simc_gauges_eng_apu_oil_test) > 0 || xg(D_eng_apu_oil_q) < 0.8);
  else lamp_to(OL, false);
  // lavatory
  if (v36 > 5) {
    if (xg(D_simc_cabin_lavatory_test) > 0) lav_test_count = lav_test_count + 2 * sp();
    if (lav_test_count > 1) { xs(D_simc_cabin_lavatory_lamps, 1); xs(D_simc_cabin_lavatory_horn, 1); lav_test_count = 0; }
    if (xg(D_simc_cabin_lavatory_horn_off) > 0 && xg(D_simc_cabin_lavatory_horn) > 0) xs(D_simc_cabin_lavatory_horn, 0);
    if (xg(D_simc_cabin_lavatory_reset) > 0) { xs(D_simc_cabin_lavatory_horn, 0); xs(D_simc_cabin_lavatory_lamps, 0); }
  } else {
    xs(D_simc_cabin_lavatory_horn, 0);
    xs(D_simc_cabin_lavatory_lamps, 0);
  }
  // AGR needles (roll_dR is taken before the left side moves, like xp154)
  {
    const double rdR = lmod(xg(D_gauges_ahz_roll_R) - xg(D_simc_gauges_ahz_roll_R_new) + 540, 360) - 180;
    agr(D_gauges_ahz_pitch_L, D_gauges_ahz_roll_L, D_simc_gauges_ahz_pitch_L_new, D_simc_gauges_ahz_roll_L_new, v36l,
        D_switchers_ovhd_pkp_left_on, gs);
    double k = 0;
    if (v36r > 5 && xg(D_switchers_ovhd_pkp_right_on) > 0) k = 5;
    else if (gs > 0.8) k = 2;
    const D PN = D_simc_gauges_ahz_pitch_R_new, RN = D_simc_gauges_ahz_roll_R_new;
    if (k > 0) {
      xs(PN, xg(PN) + (xg(D_gauges_ahz_pitch_R) - xg(PN)) * sp() * k);
      xs(RN, xg(RN) + rdR * sp() * k);
    }
    xs(RN, lmod(xg(RN) + 180, 360) - 180);
  }
  // cabin lights
  const bool p36 = v36 > 5, p27 = v27 > 5;
  xs(D_simc_cabin_cent_light1, sw(20) > 0 && p36 ? 1 : 0);
  xs(D_simc_cabin_cent_light2, sw(21) > 0 && p36 ? 1 : 0);
  xs(D_simc_cabin_side_light1, sw(22) > 0 && p36 ? 1 : 0);
  xs(D_simc_cabin_side_light2, sw(23) > 0 && p36 ? 1 : 0);
  xs(D_simc_cabin_cargo_light1, sw(24) > 0 && p36 && xg(D_lights_cargo_light_1_set) > 0 ? 1 : 0);
  xs(D_simc_cabin_cargo_light2, p36 && xg(D_lights_cargo_light_2_set) > 0 ? 1 : 0);
  xs(D_simc_cabin_gears_light, p36 && xg(D_lights_gear_nacelle_light_set) > 0 ? 1 : 0);
  {
    double v = 0;
    if (xg(D_anim_pax_door_1) >= 0.05) {
      if (sw(30) > 0 && p36) v = 1;
      else if (sw(25) > 0 && p27) v = 0.5;
    }
    xs(D_simc_cabin_dezhur_vest_light1, v); xs(D_simc_cabin_dezhur_vest_light2, v); xs(D_simc_cabin_dezhur_vest_light3, v);
  }
  if (sw(27) < 1) xs(D_lights_toilet_busy_lamp, 0);
  xs(D_simc_cabin_kitchen_light1, sw(26) > 0 && p36 && sw(43) > 0 ? 1 : 0);
  if (sw(42) > 0 && p36 && xg(D_elec_kitchen_block) == 0) {
    for (int i = 0; i < 6; i++) lamp_to(LAMP[8 + i], sw(36 + i) > 0);
  } else {
    for (int i = 0; i < 6; i++) lamp_to(LAMP[8 + i], false);
  }
  {
    double v1 = 0, v2 = 0;
    if (sw(33) >= 1) v1 = sw(20) > 0 && p36 ? 1 : p27 ? 0.5 : 0;
    if (sw(32) >= 1) v2 = sw(21) > 0 && p36 ? 1 : p27 ? 0.5 : 0;
    xs(D_simc_cabin_dezhur_cabin_light1, v1);
    xs(D_simc_cabin_dezhur_cabin_light2, v2);
  }
  {
    const double v = sw(30) > 0 && p36 ? 1 : 0;
    xs(D_simc_cabin_vest_light1, v); xs(D_simc_cabin_vest_light2, v); xs(D_simc_cabin_vest_light3, v);
    xs(D_simc_cabin_vest_light2, sw(26) > 0 && p36 ? 1 : 0);
  }
  const double stuard = xg(D_lights_stuard_call);
  if (sw(12) > 0 && p27) { lamp_to(LAMP[5], true); lamp_to(LAMP[6], true); }
  else {
    lamp_to(LAMP[5], false);
    if (stuard < 0.5) lamp_to(LAMP[6], false);
  }
  if (sw(3) > 0 && p36 && xg(D_elec_kitchen_block) == 0) {
    if (lamp7_counter < 21) lamp7_counter = lamp7_counter + 0.5 * sp();
    lamp_to(LAMP[7], lamp7_counter < 20);
  } else {
    lamp7_counter = 0;
    lamp_to(LAMP[7], false);
  }
  if (stuard > 0) lamp_to(LAMP[6], true);
  if (v36 > 10) {
    lamp_to(LAMP[1], xg(PUSH[2]) > 0 && sw(11) > 0);
    lamp_to(LAMP[2], xg(PUSH[3]) > 0 && sw(10) > 0);
    lamp_to(LAMP[3], xg(PUSH[4]) > 0 && sw(9) > 0);
    lamp_to(LAMP[4], xg(PUSH[5]) > 0 && sw(8) > 0);
  } else {
    for (int i = 1; i <= 4; i++) xs(LAMP[i], 0);
  }
  if (xg(D_switchers_console_absu_smooth_on_cap) < 1) xs(D_switchers_console_absu_smooth_on, 0);
  // engineer light angle
  if (xg(D_simc_eng_light_angle) != xg(D_simc_eng_light_angle_result) && change_eng_light_angle == 0) change_eng_light_angle = 1;
  if (change_eng_light_angle > 0) {
    xs(D_simc_eng_light_angle_btn, 1);
    change_eng_light_angle = change_eng_light_angle - 1.7 * sp();
  } else if (xg(D_simc_eng_light_angle_btn) == 1) {
    xs(D_simc_eng_light_angle_result, xg(D_simc_eng_light_angle));
    xs(D_simc_eng_light_angle_btn, 0);
    change_eng_light_angle = 0;
  }
  const double sb = xg(D_simc_t154cfg_sync_baro);
  if (sb == 1) xs(D_simc_vem72_press_knob, xg(D_simc_uvo15_press_knob));
  else if (sb == 2) xs(D_simc_uvo15_press_knob, xg(D_simc_vem72_press_knob));
}

void ssos() {
  if (xg(D_switchers_ovhd_rv5_1_on) > 0 && xg(D_elec_rv5_left_cc) > 0) {
    if (ssos_timeout > 0) ssos_timeout = ssos_timeout - 1 * sp();
  } else ssos_timeout = lrand(70, 140);
  if (ssos_timeout < 5 && xg(D_simc_b2_kontur_90th) < 1) {
    xs(D_simc_ssos_test_lit, 1);
    if (xg(D_simc_ssos_test_btn1) + xg(D_simc_ssos_test_btn2) + xg(D_simc_ssos_test_btn3) > 0) {
      if (ssos_test_alarm < 1.1) ssos_test_alarm = ssos_test_alarm + lrand(0, 1) * sp();   // math.random(0.7, 1): ints 0..1
    } else ssos_test_alarm = 0;
    const double h = xg(D_misc_rv5_alt_left), vario = xg(D_simc_gauges_vvi_left_new);
    if (sim("sim/cockpit2/tcas/targets/position/gear_deploy", 0) < 0.1 && h < 250 && vario < 0) ssos_loc_alarm = 1;
    else if (h < 600 && h > 60 && (h - 60) / 72 + 7.5 < vario / -196.85) ssos_loc_alarm = 1;
    else ssos_loc_alarm = 0;
  } else {
    ssos_test_alarm = 0;
    ssos_loc_alarm = 0;
    xs(D_simc_ssos_test_lit, 0);
  }
  xs(D_simc_ssos_alarm, ssos_test_alarm + ssos_loc_alarm);
}

void rain_snow_frtchk() {
  const double rain = xg(D_anim_rain_glass_1), snow = xg(D_anim_rain_glass_2);
  const double wl = xg(D_anim_cockpit_window_left), wr = xg(D_anim_cockpit_window_right);
  auto step = [](D out, double target, double base, double k, double w) {
    const double cur = xg(out);
    if (target - cur > 0.1) xs(out, cur + (base + k * w) * sp());
    else if (target - cur < 0) xs(out, cur - (base + k * w) * sp());
  };
  step(D_simc_anim_rain_glass_1_lf, rain * (1.05 - wl), 0.005, 0.02, wl);
  step(D_simc_anim_rain_glass_2_lf, snow * (1.05 - wl), 0.008, 0.03, wl);
  step(D_simc_anim_rain_glass_1_rf, rain * (1.05 - wr), 0.005, 0.02, wr);
  step(D_simc_anim_rain_glass_2_rf, snow * (1.05 - wr), 0.008, 0.03, wr);
}

void run_10sec() {
  if (sw(20) + sw(21) > 0) xs(D_simc_cabin_cent_light_efb, 1);
  if (sw(22) + sw(23) > 0) xs(D_simc_cabin_side_light_efb, 1);
  if (sw(25) + sw(31) + sw(32) + sw(33) > 1) xs(D_simc_cabin_stby_light_efb, 1);
}

void after_physics() {
  pedals_move();
  seats_move();
  misc();
  ssos();
  rain_snow_frtchk();
  if (xg(D_simc_b2_kontur_90th) < 1) { uvo15(); vem72(); co63_co70(); }
  run_after_time(run_10sec, 10);
}

void chunk() {
  char n[40];
  for (int i = 1; i <= 44; i++) { std::snprintf(n, sizeof n, "sim/custom/cabin/sw_%d", i); SW[i] = xd(n); }
  for (int i = 1; i <= 13; i++) { std::snprintf(n, sizeof n, "sim/custom/cabin/lamp%d", i); LAMP[i] = xd(n); }
  for (int i = 1; i <= 7; i++) { std::snprintf(n, sizeof n, "sim/custom/cabin/push_%d", i); PUSH[i] = xd(n); }
  ssos_test_alarm = ssos_loc_alarm = ssos_timeout = co63_co70_control_timeout = change_eng_light_angle = 0;
  lav_test_count = lamp7_counter = 0;
  xs(D_simc_co70_sel, 1);
  xs(D_simc_sso_sw1, 1);
  xs(D_simc_switchers_sard_sard_pribor_cap1, 1);
  xs(D_simc_other_pedal_left_pos, 0.5);
  xs(D_simc_other_pedal_right_pos, 0.5);
  xs(D_simc_other_left_seat_pos, 0.5);
  xs(D_simc_other_right_seat_pos, 0.5);
  static const signed char ON[45] = {-1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1,
                                     1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, 1, 1, 1};
  for (int i = 1; i <= 44; i++) if (ON[i] >= 0) xs(SW[i], ON[i]);   // sw_36..41 are not set by the chunk
  xs(D_simc_cabin_rt_1, 0.8);
  xs(D_simc_cabin_rt_2, 0.8);
  xs(D_simc_gauges_ahz_pitch_L_new, lrand(0, 2));
  xs(D_simc_gauges_ahz_pitch_R_new, lrand(0, 2));
  xs(D_simc_gauges_ahz_roll_L_new, lrand(0, 2));
  xs(D_simc_gauges_ahz_roll_R_new, lrand(0, 2));
  struct { const char *n; XCmd f; } T[] = {
      {"t154/cabin_light_main", cabin_light_main}, {"t154/cabin_light_side", cabin_light_side},
      {"t154/cabin_light_stndby", cabin_light_stby}, {"t154/TKS_set_left", tks_left},
      {"t154/TKS_set_right", tks_right}, {"t154/TKS_correct_main", tks_corr_main},
      {"t154/TKS_correct_control", tks_corr_backup},
      {"t154/bus115_sel1_up", sel_up<D_switchers_eng_bus115_volt_sel, 9, true>},
      {"t154/bus115_sel1_dn", sel_dn<D_switchers_eng_bus115_volt_sel>},
      {"t154/bus115_sel2_up", sel_up<D_switchers_eng_bus115_volt_phase_sel, 2, true>},
      {"t154/bus115_sel2_dn", sel_dn<D_switchers_eng_bus115_volt_phase_sel>},
      {"t154/bus115_sel3_up", sel_up<D_switchers_eng_bus115_amp_sel, 4, true>},
      {"t154/bus115_sel3_dn", sel_dn<D_switchers_eng_bus115_amp_sel>},
      {"t154/bus115_sel4_up", sel_up<D_switchers_eng_bus115_amp_phase_sel, 2, true>},
      {"t154/bus115_sel4_dn", sel_dn<D_switchers_eng_bus115_amp_phase_sel>},
      {"t154/bus36_sel_up", sel_up<D_switchers_eng_bus36_volt_sel, 8, false>},
      {"t154/bus36_sel_dn", sel_dn<D_switchers_eng_bus36_volt_sel>},
      {"t154/bus27_sel1_up", sel_up<D_simc_switchers_eng_bus27_volt_sel_new, 4, false>},
      {"t154/bus27_sel1_dn", sel_dn<D_simc_switchers_eng_bus27_volt_sel_new>},
      {"t154/bus27_sel2_up", sel_up<D_switchers_eng_bus27_amp2_sel, 3, true>},
      {"t154/bus27_sel2_dn", sel_dn<D_switchers_eng_bus27_amp2_sel>},
  };
  for (auto &t : T) xcmd_name(t.n, t.f);
}

}  // namespace
T154_XT_SCRIPT(zmisc3, "T154.zmisc3", P_ZMISC3, chunk, nullptr, nullptr, after_physics)
}  // namespace xt
}  // namespace t154
