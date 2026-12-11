#include "../inst/inst.h"
namespace t154 { namespace absu { namespace panel {
using namespace ::t154::inst;
static double passed, stu_test_1_cntr, stu_test_2_cntr, triangle_timer, triangle_lit;
void init() { passed = dt(); stu_test_1_cntr = stu_test_2_cntr = triangle_timer = triangle_lit = 0; }

static void switchers() {
  double wheel = G(D_switchers_console_absu_pitch_wheel) + G(D_switchers_console_absu_pitch_wheel_dir) * dt() * 10;
  while (wheel > 20) wheel -= 20;
  while (wheel < -20) wheel += 20;
  P(D_switchers_console_absu_pitch_wheel, wheel);
  if (std::fabs(G(D_switchers_console_absu_turn_handle)) <= 1) P(D_switchers_console_absu_turn_handle, 0);
}
static void caps() {
  if (G(D_switchers_eng_hydro_circuit_auto_man_cap) == 0) P(D_switchers_eng_hydro_circuit_auto_man, 0);
  if (G(D_switchers_eng_hydro_long_control_cap) == 0) P(D_switchers_eng_hydro_long_control, 1);
}
static void gauges() {
  P(D_gauges_console_absu_roll_mode, G(D_absu_roll_main_mode));
  P(D_gauges_console_absu_pitch_mode, G(D_absu_pitch_main_mode));
}
static void lamps() {
  double power = b2i(G(D_absu_power_27) > 0);
  bool power115 = G(D_absu_power_cc) > 0;
  double bL = G(D_elec_bus27_volt_left), bR = G(D_elec_bus27_volt_right);
  double test_btn = G(D_buttons_lamp_test_front) * std::fmax((bR - 10) / 18.5, 0);
  double day_night = 1 - G(D_lights_day_night_set) * 0.25;
  double brt = std::fmax((std::fmax(bL, bR) - 10) / 18.5, 0) * day_night;
  double roll_mode = G(D_absu_roll_main_mode), pitch_mode = G(D_absu_pitch_main_mode);
  double rs = G(D_absu_roll_sub_mode), ps = G(D_absu_pitch_sub_mode);
  double pnp_mode = G(D_absu_absu_pnp_mode_1);
  double nvu_arm = G(D_buttons_console_absu_nvu_arm), az1_arm = G(D_buttons_console_absu_az1_arm), az2_arm = G(D_buttons_console_absu_az2_arm),
         app_arm = G(D_buttons_console_absu_app_arm), gs_arm = G(D_buttons_console_absu_gs_arm);
  auto L = [&](bool c) { return std::fmax(b2i(c) * brt * day_night, 0); };
  P(D_lights_button_absu_zk, L(power115 && rs == 2));
  P(D_lights_button_absu_reset, L(power115 && rs == 1 && ps < 5 && nvu_arm + az1_arm + az2_arm + app_arm + gs_arm == 0));
  P(D_lights_button_absu_nvu, L(power115 && (rs == 3 || (nvu_arm == 1 && pnp_mode == 1))));
  P(D_lights_button_absu_az1, L(power115 && (rs == 4 || (az1_arm == 1 && pnp_mode == 2))));
  P(D_lights_button_absu_az2, L(power115 && (rs == 5 || az2_arm == 1)));
  P(D_lights_button_absu_app, L(power115 && (rs == 6 || rs == 10 || app_arm == 2)));
  P(D_lights_button_absu_gz, L(power115 && (ps == 5 || ps == 10)));
  P(D_lights_button_absu_stab_m, L(power115 && ps == 3));
  P(D_lights_button_absu_stab_v, L(power115 && ps == 2));
  P(D_lights_button_absu_stab_h, L(power115 && ps == 4));
  P(D_lights_button_absu_stab, L(power115 && (roll_mode == 2 || pitch_mode == 2)));
  double AT_mode = G(D_absu_stu_mode);
  P(D_lights_button_absu_stab_spd, L(AT_mode > 2));
  P(D_lights_button_absu_thro1, L(AT_mode > 2 && G(D_buttons_console_absu_throt_off_1) == 1));
  P(D_lights_button_absu_thro2, L(AT_mode > 2 && G(D_buttons_console_absu_throt_off_2) == 1));
  P(D_lights_button_absu_thro3, L(AT_mode > 2 && G(D_buttons_console_absu_throt_off_3) == 1));
  bool nav_prep = G(D_switchers_console_absu_nav_on) == 1, land_prep = G(D_switchers_console_absu_landing_on) == 1;
  if (G(D_buttons_console_absu_speed_test_2) == 1 && land_prep) stu_test_1_cntr += passed; else stu_test_1_cntr = 0;
  P(D_failures_absu_stu_test, stu_test_1_cntr > 1 ? 1 : 0);
  P(D_failures_absu_vu_test, stu_test_1_cntr > 0.3 ? 1 : 0);
  P(D_lights_small_stu_roll, L((land_prep || nav_prep) && G(D_failures_absu_calc_roll_fail) == 0 && power115));
  P(D_lights_small_stu_pitch, L(land_prep && G(D_failures_absu_calc_pitch_fail) == 0 && power115));
  P(D_lights_small_stu_toga, L(land_prep && G(D_failures_absu_calc_toga_fail) == 0 && power115));
  double at_off = G(D_switchers_console_absu_speed_off);
  if (G(D_buttons_console_absu_speed_test_1) == 1 && AT_mode > 1) stu_test_2_cntr += passed; else stu_test_2_cntr = 0;
  P(D_lights_small_at_1, L(AT_mode > 1 && at_off != 1 && stu_test_2_cntr < 8 && G(D_failures_absu_at1_fail) == 0));
  P(D_lights_small_at_2, L(AT_mode > 1 && at_off != -1 && stu_test_2_cntr < 8.2 && G(D_failures_absu_at2_fail) == 0));
  P(D_failures_absu_bdlu_fail, stu_test_2_cntr > 8.3 ? 1 : 0);
  double trim_fail = b2i(pitch_mode == 2 && G(D_controll_elev_trimm_switcher) != 0);
  if (G(D_tu154b2_crew_ismaster) != 1) P(D_lights_wrong_trimm, std::fmax(trim_fail * brt * day_night, test_btn));
  auto T = [&](double v) { return std::fmax(v * brt * day_night, test_btn); };
  P(D_lights_controll_roll, T(G(D_absu_man_roll_lamp)));
  P(D_lights_controll_pitch, T(G(D_absu_man_pitch_lamp)));
  P(D_lights_yoke_sign, T(G(D_absu_man_toga_lamp)));
  if (G(D_absu_triangle_lamp_signal) == 1) {
    triangle_timer += passed;
    if (triangle_timer > 0.3) { triangle_lit = 1 - triangle_lit; triangle_timer = 0; }
  } else { triangle_lit = 0; triangle_timer = 0; }
  P(D_lights_triangle, T(triangle_lit));
  P(D_lights_controll_thrust, T(G(D_failures_absu_man_at)));
  P(D_lights_toga, T(b2i(pitch_mode == 2 && ps == 6)));
  P(D_lights_course_lim, T(G(D_absu_course_out)));
  P(D_lights_gs_lim, T(G(D_absu_gs_out)));
  P(D_lights_course, T(b2i(roll_mode == 2 && rs == 6)));
  P(D_lights_glideslope, T(b2i(pitch_mode == 2 && ps == 5)));
  P(D_lights_zk_lamp, T(b2i(roll_mode == 2 && rs == 2)));
  P(D_lights_thrust_automat, T(b2i(AT_mode > 2)));
  P(D_lights_stab_roll, T(b2i(roll_mode == 2 && (rs == 1 || rs == 10))));
  P(D_lights_stab_pitch, T(b2i(pitch_mode == 2 && (ps == 1 || ps == 10))));
  P(D_lights_nvu_lamp, T(b2i(roll_mode == 2 && rs == 3)));
  P(D_lights_vor_lamp, T(b2i(roll_mode == 2 && (rs == 4 || rs == 5))));
  P(D_lights_sns_lamp, T(b2i(roll_mode >= 1 && rs == 3 && G(D_switchers_nav_select) == 1)));
  P(D_lights_stab_h, T(b2i(pitch_mode == 2 && ps == 4)));
  P(D_lights_stab_v, T(b2i(pitch_mode == 2 && ps == 2)));
  P(D_lights_stab_m, T(b2i(pitch_mode == 2 && ps == 3)));
  P(D_lights_pitch_control_fail, T(std::fmax(G(D_absu_pitch_contr_lamp), 1 - G(D_switchers_eng_hydro_long_control))));
  P(D_lights_roll_control_fail, T(G(D_absu_roll_contr_lamp)));
  P(D_lights_absu_work, std::fmax(G(D_failures_absu_work_state) * brt * day_night, 0));
  double test_eng = G(D_buttons_lamp_test_pa56) * std::fmax(bR - 10 / 18.5, 0);
  const bool bus27 = bL > 19;
  const double v36 = b2i(G(D_elec_bus36_volt_left) > 30);
  auto E = [&](D f, D sw) {
    const double off = b2i(bus27 && G(sw) * v36 == 0);
    return std::fmax(std::fmax(b2i(G(f) == 1) * power, off) * brt * day_night, test_eng);
  };
  P(D_lights_ra56_roll_fail_1, E(D_failures_absu_ra1_roll_fail, D_switchers_eng_hydro_ra56_ail_1));
  P(D_lights_ra56_roll_fail_2, E(D_failures_absu_ra2_roll_fail, D_switchers_eng_hydro_ra56_ail_2));
  P(D_lights_ra56_roll_fail_3, E(D_failures_absu_ra3_roll_fail, D_switchers_eng_hydro_ra56_ail_3));
  P(D_lights_ra56_pitch_fail_1, E(D_failures_absu_ra1_pitch_fail, D_switchers_eng_hydro_ra56_elev_1));
  P(D_lights_ra56_pitch_fail_2, E(D_failures_absu_ra2_pitch_fail, D_switchers_eng_hydro_ra56_elev_2));
  P(D_lights_ra56_pitch_fail_3, E(D_failures_absu_ra3_pitch_fail, D_switchers_eng_hydro_ra56_elev_3));
  P(D_lights_ra56_course_fail_1, E(D_failures_absu_ra1_yaw_fail, D_switchers_eng_hydro_ra56_rud_1));
  P(D_lights_ra56_course_fail_2, E(D_failures_absu_ra2_yaw_fail, D_switchers_eng_hydro_ra56_rud_2));
  P(D_lights_ra56_course_fail_3, E(D_failures_absu_ra3_yaw_fail, D_switchers_eng_hydro_ra56_rud_3));
  P(D_lights_nvu_no_reserve, test_eng);
}
void update() {
  switchers();
  caps();
  lamps();
  gauges();
  passed = dt();
}
}}}
