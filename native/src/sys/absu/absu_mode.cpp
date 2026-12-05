// Tu-154M native, INST: port of xp154 main_panel/absu/absu_mode.lua update() (ABSU roll / pitch channel main modes and
// sub-modes, arming (NVU / AZ1 / AZ2 / approach / glideslope / TOGA), failure handling and signal lamps, KOLC).
// TOGA_mode / TOGA_button / AP_button are the module locals the sim/engines/TOGA_power and sim/autopilot/fdir_toggle
// overrides change: CLICKS registers those handlers (cmd_sim.cpp) and both sides share clicks::absu_cmd_state().
// Lua globals zach_arm / gliss_arm start as nil in xp154 (set(nil) writes 0) -> 0 here.
#include "../inst/inst.h"
#include "../../core/logx.h"
#include "../clicks/clicks_state.h"
namespace t154 { namespace absu { namespace mode {
using namespace ::t154::inst;
static const SimRef autopilot_mode = XP("sim/cockpit/autopilot/autopilot_mode"), freq_1 = XP("sim/cockpit2/radios/actuators/nav1_frequency_hz"),
  freq_2 = XP("sim/cockpit2/radios/actuators/nav2_frequency_hz"), flap_inn_L = XP("sim/flightmodel/controls/wing1l_fla1def"),
  flap_inn_R = XP("sim/flightmodel/controls/wing1r_fla1def"), manip_pitch = XP("sim/cockpit2/controls/yoke_pitch_ratio"),
  manip_roll = XP("sim/cockpit2/controls/yoke_roll_ratio"), outer_marker = XP("sim/cockpit/misc/outer_marker_lit"),
  uns_dist = XP("sim/cockpit2/radios/indicators/gps_dme_distance_nm");
static D kKlnFlag, kKlnFlag2;
static double roll_mode_main, pitch_mode_main, signal_timer, at_signal_timer, at_block_timer;
static double NVU_mode_arm, AZ1_mode_arm, AZ2_mode_arm, Land_mode_arm, GS_arm, toga_arm, gs_block, gs_captured, kolc_timer, power_36_prev;
static double zach_arm, gliss_arm;
static bool power27_prev, yoke_reset, state_checked;
static double roll_submode, pitch_submode, pitch_wheel_last, roll_handle_last, power_counter, marker_passed, yaw_damp_failed, stu_test_timer;

void init() {
  kKlnFlag = (D)dyn("tu154b2/custom/kln90/kln_flag", 'i'); kKlnFlag2 = (D)dyn("tu154b2/custom/kln90/kln_fail_flag", 'i');
  roll_mode_main = pitch_mode_main = 1; signal_timer = at_signal_timer = at_block_timer = 0;
  NVU_mode_arm = AZ1_mode_arm = AZ2_mode_arm = Land_mode_arm = GS_arm = toga_arm = gs_block = gs_captured = kolc_timer = power_36_prev = 0;
  zach_arm = gliss_arm = 0; power27_prev = false;
  roll_submode = pitch_submode = 1;
  pitch_wheel_last = G(D_switchers_console_absu_pitch_wheel); roll_handle_last = G(D_switchers_console_absu_turn_handle);
  power_counter = 0; state_checked = false; yoke_reset = false; marker_passed = 0; yaw_damp_failed = 0; stu_test_timer = 0;
}

void update() {
  clicks::AbsuCmdState &A = clicks::absu_cmd_state();
  autopilot_mode.put(0);
  if (G(D_tu154b2_crew_ismaster) == 1) return;
  roll_mode_main = G(D_absu_roll_main_mode); pitch_mode_main = G(D_absu_pitch_main_mode);
  roll_submode = G(D_absu_roll_sub_mode); pitch_submode = G(D_absu_pitch_sub_mode);
  if (outer_marker() > 0) marker_passed = 1;
  bool sau_sw = G(D_switchers_ovhd_sau_stu_on) == 1;
  bool power = G(D_elec_bus27_volt_left) > 19 && G(D_elec_bus115_1_volt) > 100 && G(D_elec_bus36_volt_left) > 30 && sau_sw;
  bool power27 = G(D_elec_bus27_volt_left) > 19 && sau_sw;
  double passed = dt();
  double f1 = freq_1(), f2 = freq_2();
  bool az1_flag = G(D_radio_nav1_cs_flag) > 0 || isILS(f1);
  bool az2_flag = G(D_radio_nav2_cs_flag) > 0 || isILS(f2);
  bool kurs_flag = G(D_radio_nav1_cs_flag) > 0 || !isILS(f1);
  if (G(D_absu_use_second_nav) == 1) kurs_flag = G(D_radio_nav2_cs_flag) > 0 || !isILS(f2);
  bool stab_btn = G(D_buttons_console_absu_stab) == 1;
  if (stab_btn && !yoke_reset) {
    manip_pitch.put(-G(D_controlls_yoke_offset)); manip_roll.put(0);
    yoke_reset = true;
  } else yoke_reset = false;
  bool pitch_sw = G(D_switchers_console_absu_pitch_ch_on) == 1, roll_sw = G(D_switchers_console_absu_roll_ch_on) == 1;
  double roll_handle = G(D_switchers_console_absu_turn_handle);
  bool rud_toga = G(D_controlls_throttle_1) + G(D_controlls_throttle_2) + G(D_controlls_throttle_3) > 0.99 * 3;
  bool nav_prep = G(D_switchers_console_absu_nav_on) == 1, land_prep = G(D_switchers_console_absu_landing_on) == 1;
  double flaps = (flap_inn_L() + flap_inn_R()) / 2;
  bool reset_but = G(D_buttons_console_absu_reset) == 1;
  if (sau_sw && roll_mode_main == 0 && G(D_failures_absu_damp_roll_fail) == 0) { roll_mode_main = 1; P(D_absu_absu_fail_signal, 0); }
  if (sau_sw && pitch_mode_main == 0 && G(D_failures_absu_damp_pitch_fail) == 0) { pitch_mode_main = 1; P(D_absu_absu_fail_signal, 0); }
  if (sau_sw && yaw_damp_failed == 1 && G(D_failures_absu_damp_yaw_fail) == 0) { yaw_damp_failed = 0; P(D_absu_absu_fail_signal, 0); }
  if (roll_mode_main == 1 && stab_btn && roll_sw) roll_mode_main = 2;
  if (roll_mode_main == 2 && std::fabs(G(D_SC_yoke_roll_ratio)) > 0.2) roll_mode_main = 1;
  if (pitch_mode_main == 2 && std::fabs(G(D_SC_yoke_pitch_ratio) + G(D_controlls_yoke_offset)) > 0.2) {
    pitch_mode_main = 1;
    if (pitch_submode >= 2 && pitch_submode <= 4) pitch_submode = 1;
  }
  if (roll_mode_main == 2 && !roll_sw) roll_mode_main = 1;
  power_counter += passed;
  if (power_counter > 15 && !state_checked) {
    if (power && pitch_mode_main == 0 && roll_mode_main == 0) { pitch_mode_main = 1; roll_mode_main = 1; }
    state_checked = true;
  }
  PB(D_absu_use_second_nav, G(D_radio_nav1_cs_flag) == 1 && isILS(f2) && G(D_radio_nav2_cs_flag) == 0);
  double nvu_flag = 0, mp1_flag = 0, mp2_flag = 0;
  bool bns_roll = G(D_failures_bns_gam_fail) == 1;
  if (G(D_switchers_nav_select) == 1) {
    double sg = G(D_anim_show_gns);
    if (sg == 0) { if (G(kKlnFlag2) > 0 || G(kKlnFlag) == 0) nvu_flag = 1; }
    else if (sg == 1) nvu_flag = G(D_SC_GNS430_flag);
    else if (sg >= 2) nvu_flag = G(D_SC_GTN750_flag);
  } else if (G(D_b2_kontur_on) == 1) {
    if (G(D_uns1_on) == 0 || uns_dist() <= 0 || bns_roll) nvu_flag = 1;
  } else {
    if (G(D_nvu_nvu_mode) * (1 - G(D_failures_nvu_fail)) == 0 || bns_roll) nvu_flag = 1;
  }
  double pnp_mode = G(D_absu_absu_pnp_mode_1);
  if (reset_but || !power) {
    P(D_absu_absu_pnp_mode_1, 0);
    Land_mode_arm = NVU_mode_arm = AZ1_mode_arm = AZ2_mode_arm = GS_arm = zach_arm = gliss_arm = 0;
  } else if (land_prep && NVU_mode_arm + AZ1_mode_arm + AZ2_mode_arm == 0 && pnp_mode != 4) P(D_absu_absu_pnp_mode_1, 4);
  else if (!land_prep && Land_mode_arm == 0 && pnp_mode == 4) P(D_absu_absu_pnp_mode_1, 0);
  else if (G(D_buttons_console_absu_app) == 1) {
    zach_arm = 1; Land_mode_arm = 1; NVU_mode_arm = AZ1_mode_arm = AZ2_mode_arm = 0; roll_submode = 1; gs_captured = 0;
  } else if (G(D_buttons_console_absu_gs) == 1 && land_prep) { GS_arm = 1; gliss_arm = 1; }
  else if (G(D_buttons_console_absu_nvu) == 1 && gs_block == 0) {
    Land_mode_arm = zach_arm = gliss_arm = 0; NVU_mode_arm = 1; AZ1_mode_arm = AZ2_mode_arm = GS_arm = 0; roll_submode = 1;
  } else if (G(D_buttons_console_absu_az1) == 1 && mp1_flag == 0 && gs_block == 0) {
    Land_mode_arm = zach_arm = gliss_arm = NVU_mode_arm = 0; AZ1_mode_arm = 1; AZ2_mode_arm = GS_arm = 0; roll_submode = 1;
  } else if (G(D_buttons_console_absu_az2) == 1 && mp2_flag == 0 && gs_block == 0) {
    Land_mode_arm = zach_arm = gliss_arm = NVU_mode_arm = AZ1_mode_arm = 0; AZ2_mode_arm = 1; GS_arm = 0; roll_submode = 1;
  }
  if (Land_mode_arm == 1 && pnp_mode != 4 && !kurs_flag) P(D_absu_absu_pnp_mode_1, 4);
  else if (NVU_mode_arm == 1 && pnp_mode != 1 && nvu_flag == 0) P(D_absu_absu_pnp_mode_1, 1);
  else if (AZ1_mode_arm == 1 && pnp_mode != 2 && !az1_flag) P(D_absu_absu_pnp_mode_1, 2);
  else if (AZ2_mode_arm == 1 && pnp_mode != 3 && !az2_flag) P(D_absu_absu_pnp_mode_1, 3);
  else if (Land_mode_arm == 1 && !kurs_flag && (std::fabs(roll_handle) < 1 || !land_prep) && roll_submode != 6) zach_arm = 2;
  else if (GS_arm == 1 && pitch_submode != 5 && land_prep) gliss_arm = 1;
  else if (GS_arm == 1 && !land_prep) { GS_arm = 0; gliss_arm = 0; }
  bool FAIL_mp1 = G(D_failures_nav1_fail) == 1, FAIL_mp2 = G(D_failures_nav2_fail) == 1;
  bool power_mp1 = G(D_switchers_ovhd_curs_np_on_1) == 1 && G(D_elec_bus36_volt_pts250_2) > 30 && G(D_elec_bus115_1_volt) > 100;
  bool power_mp2 = G(D_switchers_ovhd_curs_np_on_2) == 1 && G(D_elec_bus36_volt_right) > 30 && G(D_elec_bus115_3_volt) > 100;
  if (FAIL_mp1 || !power_mp1 || bns_roll) mp1_flag = 1;
  if (FAIL_mp2 || !power_mp2 || bns_roll) mp2_flag = 1;
  bool hand0 = std::fabs(roll_handle) < 1;
  if (power) {
    if (roll_submode == 0) roll_submode = 1;
    if (G(D_buttons_console_absu_zk) == 1 && roll_mode_main == 2 && hand0 && gs_block == 0) {
      roll_submode = 2; P(D_absu_absu_pnp_mode_1, 0);
      NVU_mode_arm = AZ1_mode_arm = AZ2_mode_arm = Land_mode_arm = GS_arm = zach_arm = gliss_arm = 0;
    } else if ((G(D_buttons_console_absu_nvu) == 1 || NVU_mode_arm == 1) && nvu_flag == 0 && nav_prep && hand0 && gs_block == 0 && roll_submode != 3) {
      roll_submode = 3; AZ1_mode_arm = AZ2_mode_arm = Land_mode_arm = GS_arm = 0;
    } else if ((G(D_buttons_console_absu_az1) == 1 || AZ1_mode_arm == 1) && nav_prep && mp1_flag == 0 && hand0 && gs_block == 0 && !az1_flag && roll_submode != 4) {
      roll_submode = 4; NVU_mode_arm = AZ2_mode_arm = Land_mode_arm = GS_arm = 0;
    } else if ((G(D_buttons_console_absu_az2) == 1 || AZ2_mode_arm == 1) && nav_prep && mp2_flag == 0 && hand0 && gs_block == 0 && !az2_flag && roll_submode != 5) {
      roll_submode = 5; NVU_mode_arm = AZ1_mode_arm = Land_mode_arm = GS_arm = 0;
    } else if (G(D_buttons_console_absu_app) + Land_mode_arm > 0 && land_prep && !kurs_flag && hand0 && roll_submode != 6) {
      roll_submode = 6; NVU_mode_arm = AZ1_mode_arm = AZ2_mode_arm = 0;
    } else if ((roll_submode == 6 || Land_mode_arm == 1) && std::fabs(roll_handle) > 0.2) {
      Land_mode_arm = 0; zach_arm = 0; roll_submode = 1;
    } else if (reset_but || (std::fabs(roll_handle) > 1 && nav_prep) || (std::fabs(roll_handle) > 1 && roll_submode == 2)) {
      if (reset_but || (roll_mode_main > 1 && nav_prep)) { P(D_absu_absu_pnp_mode_1, 0); NVU_mode_arm = AZ1_mode_arm = AZ2_mode_arm = 0; }
      roll_submode = 1;
    } else if (roll_submode > 2 && roll_submode < 6 && !nav_prep) roll_submode = 1;
    else if (roll_submode == 6 && !land_prep) roll_submode = 1;
    else if (toga_arm == 1 && roll_mode_main >= 1 && pitch_mode_main >= 1 && (rud_toga || A.TOGA_mode)) {
      roll_mode_main = 2; pitch_mode_main = 2; roll_submode = 1; pitch_submode = 6; toga_arm = 0;
      Land_mode_arm = zach_arm = gliss_arm = GS_arm = NVU_mode_arm = AZ1_mode_arm = AZ2_mode_arm = 0;
    } else if (roll_submode == 2 && roll_mode_main != 2) roll_submode = 1;
    else if (roll_submode == 6 && G(D_gauges_compas_pkp_course_flag_L) > 0) roll_submode = 1;
  } else roll_submode = 0;
  if (roll_submode == 4 && roll_mode_main == 2 && az1_flag) roll_submode = 1;
  else if (roll_submode == 5 && roll_mode_main == 2 && az2_flag) roll_submode = 1;
  if (pitch_mode_main == 1 && stab_btn && pitch_sw) pitch_mode_main = 2;
  if (pitch_mode_main == 2 && !pitch_sw) { pitch_mode_main = 1; if (pitch_submode >= 2 && pitch_submode <= 4) pitch_submode = 1; }
  double wheel = G(D_switchers_console_absu_pitch_wheel);
  double gsf1 = G(D_radio_nav1_gs_flag), gsf2 = G(D_radio_nav2_gs_flag), use2 = G(D_absu_use_second_nav);
  { static double gsd_t = 0; gsd_t += dt();
    if (roll_submode == 6 && pitch_submode != 5 && (gsd_t > 2 || std::fabs(G(D_radio_nav1_gs)) < 0.05)) { gsd_t = 0;
      logx(LOGL_DEBUG, "absu", "GS capture wait: gs %.3f flag %.0f flaps %.1f capt %.0f block %.0f ps %.0f land %d pwr %d gsbtn %.0f", G(D_radio_nav1_gs), gsf1, flaps, (double)gs_captured, (double)gs_block, (double)pitch_submode, (int)land_prep, (int)power, G(D_buttons_console_absu_gs)); } }
  if (power) {
    if (pitch_submode == 0) pitch_submode = 1;
    if (G(D_buttons_console_absu_gs) == 1 && land_prep && G(D_failures_absu_calc_toga_fail) == 0) toga_arm = 1;
    bool svs = G(D_svs_svs_ready) > 0;
    bool gs_valid = (isILS(f1) && gsf1 == 0) || (use2 == 1 && gsf2 == 0);
    if (G(D_buttons_console_absu_stab_v) == 1 && pitch_mode_main == 2 && G(D_failures_absu_speed_fail) == 0) { pitch_submode = 2; GS_arm = gliss_arm = 0; }
    else if (G(D_buttons_console_absu_stab_m) == 1 && pitch_mode_main == 2 && svs) { pitch_submode = 3; GS_arm = gliss_arm = 0; }
    else if (G(D_buttons_console_absu_stab_h) == 1 && pitch_mode_main == 2 && G(D_failures_absu_alt_fail) == 0) { pitch_submode = 4; GS_arm = gliss_arm = 0; }
    else if ((G(D_buttons_console_absu_gs) == 1 || GS_arm == 1) && land_prep && gs_valid && pitch_submode != 5) { pitch_submode = 5; toga_arm = 1; }
    else if (land_prep && gsf1 == 0 && roll_submode == 6 && std::fabs(G(D_radio_nav1_gs)) < 0.02 && flaps > 31 && pitch_submode != 5 && gs_captured == 0 && gs_block == 0) {
      pitch_submode = 5; toga_arm = 1; gs_captured = 1;
    } else if (pitch_submode == 10 && land_prep && gs_valid) { pitch_submode = 5; gliss_arm = 1; }
    else if (pitch_wheel_last != wheel || (reset_but && pitch_submode >= 5) || ((pitch_submode == 2 || pitch_submode == 3) && G(D_absu_stu_mode) > 2)) {
      pitch_submode = 1; marker_passed = 0; GS_arm = gliss_arm = 0;
    } else if (pitch_mode_main == 1 && (pitch_submode == 2 || pitch_submode == 3 || pitch_submode == 4)) { pitch_submode = 1; marker_passed = 0; }
    else if (pitch_submode == 5 && (!land_prep || G(D_gauges_compas_pkp_gs_flag_L) > 0)) { pitch_submode = 1; marker_passed = 0; }
    if (G(D_buttons_console_absu_gs) == 1) gs_block = 1;
    else if (pitch_wheel_last != wheel && land_prep && gs_block == 1) gs_block = 0;
  } else { pitch_submode = 0; toga_arm = 0; gs_block = 0; marker_passed = 0; }
  if (reset_but) {
    roll_submode = 1; toga_arm = 0; gs_block = 0;
    if (pitch_submode < 2 || pitch_submode > 4) pitch_submode = 1;
    marker_passed = 0;
  }
  if (pitch_submode != 6) A.TOGA_mode = false;
  if (pitch_mode_main == 2 && (!isILS(f1) || !land_prep || gsf1 == 1) && pitch_submode == 5) {
    pitch_submode = 1; pitch_mode_main = 1;
    if (gsf1 == 1 || !isILS(f1)) { P(D_absu_man_pitch_lamp, 1); P(D_absu_absu_fail_signal, 1); }
  }
  PB(D_absu_damp_roll_lamp, power27 && G(D_failures_absu_damp_roll_fail) > 0);
  PB(D_absu_damp_pitch_lamp, power27 && G(D_failures_absu_damp_pitch_fail) > 0);
  PB(D_absu_damp_yaw_lamp, power27 && G(D_failures_absu_damp_yaw_fail) > 0);
  PB(D_absu_roll_contr_lamp, power27 && G(D_failures_bshu_gam_fail) == 1);
  PB(D_absu_pitch_contr_lamp, power27 && G(D_failures_bshu_tet_fail) == 1);
  auto fail_roll = [&]() { P(D_absu_man_roll_lamp, 1); P(D_absu_absu_fail_signal, 1); };
  auto fail_pitch = [&]() { P(D_absu_man_pitch_lamp, 1); P(D_absu_absu_fail_signal, 1); };
  double calc_roll = G(D_failures_absu_calc_roll_fail), contr_roll = G(D_failures_absu_contr_roll_fail);
  double tks2 = G(D_tks_fail_left) + G(D_tks_fail_right);
  if (power27 && roll_mode_main == 2) {
    if (contr_roll == 1 || G(D_failures_absu_bap_roll_fail) == 1) { roll_mode_main = 1; fail_roll(); }
    if (calc_roll == 1 && roll_submode > 2 && roll_submode < 6) { roll_submode = 1; fail_roll(); }
  }
  if ((calc_roll == 1 || G(D_radio_nav1_cs_flag) == 1 || tks2 == 2 || bns_roll || contr_roll == 1) && roll_submode == 6 && roll_mode_main == 2) {
    roll_submode = 1; zach_arm = 0; fail_roll();
  }
  if (roll_mode_main == 2 && roll_submode != 3 && tks2 == 2) roll_submode = 1;
  double contr_pitch = G(D_failures_absu_contr_pitch_fail), toga_fail = G(D_failures_absu_calc_toga_fail);
  if (power27 && pitch_mode_main == 2) {
    if (contr_pitch == 1 || G(D_failures_absu_bap_pitch_fail) == 1) { pitch_mode_main = 1; fail_pitch(); }
  }
  if (power27 && pitch_mode_main == 2) {
    if ((G(D_failures_absu_speed_fail) == 1 && pitch_submode == 2) || (G(D_failures_absu_alt_fail) == 1 && pitch_submode == 4) ||
        (pitch_submode == 3 && G(D_svs_svs_ready) == 0)) {
      pitch_submode = 1; pitch_mode_main = 1; fail_pitch();
    }
  }
  if (power27) {
    if ((G(D_failures_absu_calc_pitch_fail) == 1 || gsf1 == 1 ||
         (G(D_gauges_alt_radioalt_flag_left) + G(D_gauges_alt_radioalt_flag_right) > 1 && marker_passed > 0) || contr_pitch == 1 ||
         G(D_failures_bns_tet_fail) == 1) && pitch_submode == 5 && pitch_mode_main == 2) {
      pitch_mode_main = 1; pitch_submode = 1; gliss_arm = 0; fail_pitch();
    }
    if (toga_fail == 1 && pitch_submode == 6) { pitch_mode_main = 1; pitch_submode = 1; fail_pitch(); }
  }
  if (power27 && G(D_absu_stu_mode) > 2 && (G(D_failures_absu_at_fail) > 0 || G(D_failures_absu_speed_fail) > 0 || G(D_failures_absu_bdlu_fail) > 0)) {
    P(D_absu_at_fail_signal, 1); P(D_failures_absu_man_at, 1);
  }
  if (G(D_buttons_console_absu_speed_test_2) > 0) stu_test_timer = 1;
  else if (stu_test_timer > 0) stu_test_timer -= passed;
  if (power27 && land_prep) {
    PB(D_absu_man_toga_lamp, (toga_fail == 1 && stu_test_timer <= 0) || pitch_mode_main == 0 || !pitch_sw || G(D_failures_absu_at_fail) == 1);
  } else P(D_absu_man_toga_lamp, 0);
  if (G(D_misc_rv5_alt_left) < 60 && power && ((roll_submode == 6 && roll_mode_main == 2) || (pitch_submode == 5 && pitch_mode_main == 2)) &&
      (G(D_absu_man_pitch_lamp) == 1 || G(D_absu_man_roll_lamp) == 1 || G(D_absu_course_out) == 1 || G(D_absu_gs_out) == 1))
    P(D_absu_triangle_lamp_signal, 1);
  if (power27 && G(D_failures_absu_damp_pitch_fail) == 1 && pitch_mode_main > 0) {
    P(D_absu_absu_fail_signal, 1); if (pitch_mode_main == 2) P(D_absu_man_pitch_lamp, 1); pitch_mode_main = 0;
  }
  if (power27 && G(D_failures_absu_damp_roll_fail) == 1 && roll_mode_main > 0) {
    P(D_absu_absu_fail_signal, 1); if (roll_mode_main == 2) P(D_absu_man_roll_lamp, 1); roll_mode_main = 0;
  }
  if (power27 && G(D_failures_absu_damp_yaw_fail) == 1 && yaw_damp_failed == 0) { P(D_absu_absu_fail_signal, 1); yaw_damp_failed = 1; }
  if (roll_submode == 6 && bns_roll) { roll_submode = 1; fail_roll(); }
  double nvu_vor = 0;
  bool diss_bad = G(D_nvu_diss_cc) * (1 - G(D_failures_diss_fail)) == 0;
  if (G(D_lights_button_absu_az1) > 0 && nav_prep && (bns_roll || tks2 == 2 || diss_bad || mp1_flag > 0 || calc_roll == 1 || contr_roll == 1 || az1_flag)) { roll_submode = 1; nvu_vor = 1; }
  if (G(D_lights_button_absu_az2) > 0 && nav_prep && (bns_roll || tks2 == 2 || diss_bad || mp2_flag > 0 || calc_roll == 1 || contr_roll == 1 || az2_flag)) { roll_submode = 1; nvu_vor = 1; }
  if (G(D_lights_button_absu_nvu) > 0 && nav_prep && (bns_roll || nvu_flag == 1 || calc_roll == 1 || contr_roll == 1)) { roll_submode = 1; nvu_vor = 1; }
  P(D_failures_nvu_vor_avtomat_fail, nvu_vor);
  if (G(D_absu_absu_fail_signal) == 1 && signal_timer > 8) { P(D_absu_absu_fail_signal, 0); signal_timer = 0; }
  if (G(D_absu_at_fail_signal) == 1 && at_signal_timer > 8) { P(D_absu_at_fail_signal, 0); at_signal_timer = 0; }
  if (G(D_failures_absu_at_blocked) == 1 && at_block_timer > 8) { P(D_failures_absu_at_blocked, 0); at_block_timer = 0; }
  if (!power27 || A.AP_button) {
    P(D_absu_absu_fail_signal, 0); P(D_absu_man_roll_lamp, 0); P(D_absu_man_pitch_lamp, 0); P(D_absu_triangle_lamp_signal, 0); signal_timer = 0;
  }
  if (pitch_submode == 6 || A.TOGA_button) P(D_absu_triangle_lamp_signal, 0);
  if (G(D_absu_absu_fail_signal) == 1) signal_timer += passed; else signal_timer = 0;
  if (G(D_absu_at_fail_signal) == 1) at_signal_timer += passed; else at_signal_timer = 0;
  if (G(D_failures_absu_at_blocked) == 1) at_block_timer += passed; else at_block_timer = 0;
  if (G(D_absu_absu_fail_signal) == 1 && pitch_submode == 1 && pitch_mode_main == 2 && pitch_wheel_last != wheel) {
    P(D_absu_absu_fail_signal, 0); P(D_absu_man_pitch_lamp, 0);
  }
  if (G(D_absu_absu_fail_signal) == 1 && roll_submode == 1 && roll_mode_main == 2 && roll_handle != roll_handle_last) {
    P(D_absu_absu_fail_signal, 0); P(D_absu_man_roll_lamp, 0);
  }
  pitch_wheel_last = wheel; roll_handle_last = roll_handle;
  if (contr_roll == 1 && roll_mode_main == 2) roll_mode_main = 1;
  if (contr_pitch == 1 && pitch_mode_main == 2) pitch_mode_main = 1;
  if (toga_fail == 1 && pitch_mode_main >= 1 && pitch_submode == 6) pitch_submode = 1;
  if (calc_roll == 1 && roll_mode_main >= 1) roll_submode = 1;
  if (G(D_failures_absu_calc_pitch_fail) == 1 && pitch_mode_main >= 1) pitch_submode = 1;
  if (!sau_sw) { roll_mode_main = 0; roll_submode = 0; pitch_mode_main = 0; pitch_submode = 0; }
  P(D_absu_absu_pnp_mode_2, G(D_switchers_console_absu_speed_mode) * b2i(power));
  double kolc_avt = G(D_switchers_eng_hydro_circuit_auto_man);
  double power_36 = b2i(G(D_elec_bus36_volt_left) > 30);
  if (kolc_timer > 0) { kolc_timer -= passed; kolc_avt = 1; }
  if (power_36 > power_36_prev && power27_prev) kolc_timer = 1.5;
  power_36_prev = power_36; power27_prev = power27;
  P(D_absu_roll_main_mode, roll_mode_main); P(D_absu_pitch_main_mode, pitch_mode_main);
  P(D_absu_roll_sub_mode, roll_submode); P(D_absu_pitch_sub_mode, pitch_submode);
  PB(D_absu_power_cc, power); PB(D_absu_power_27, power27);
  P(D_buttons_console_absu_nvu_arm, NVU_mode_arm); P(D_buttons_console_absu_az1_arm, AZ1_mode_arm); P(D_buttons_console_absu_az2_arm, AZ2_mode_arm);
  P(D_buttons_console_absu_app_arm, zach_arm); P(D_buttons_console_absu_gs_arm, gliss_arm);
  P(D_absu_kolc, kolc_avt);
}
}}}
