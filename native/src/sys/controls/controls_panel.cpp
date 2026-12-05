// Tu-154M native: port of xp154 Custom Module/controls/controls_panel.lua (component 1 of `controls`).
// Flight-control panel gauges (stabilizer, elevator, flap indicators) and lamps (stab work, flap channels, spoilers,
// flap / slat state, take-off loaders, trim neutral, gear red / green, gear-not-extended warning, the gear / flaps
// take-off siren signal).
// swichers_check() / caps_check() sounds through the SND API. Not here (CLICKS owns them): reset_switchers() startup
// positions and the caps_check() guards / BUSTERS cap auto-open (init_values.gen.cpp, sw_panels.cpp).
#include "../../core/t154.h"
#include "../sounds/snd.h"
#include "af_util.h"

namespace t154 { namespace controls_panel {
using namespace af;

static double passed;
static void sounds_init();
static bool below_250;
static bool stab_work_lit; static double stab_work_timer, stab_pos_last;
static bool forcer_lit; static double forcer_timer;
static bool forcer_rud_lit; static double forcer_timer_rud;
static bool slats_lit; static double slats_timer, slats_last;
static double gear_timer;
static double stab_ind_act, elev_ind_act, flap_ind_L_act, flap_ind_R_act, flap_ind_L, flap_ind_R, stabil_ind, elev_ind;

static const Pt ind_tbl[] = {{-20, -20}, {-15, -15}, {-10, -10}, {-5, -5}, {0, 0},  {5, 5},
                             {10, 10},   {15, 14},   {20, 16},   {25, 17.8}, {30, 20}, {100, 20}};

static const char *STAB = "sim/flightmodel2/controls/elevator_trim";
static const char *GEAR = "sim/aircraft/parts/acf_gear_deploy";
static const char *DEFL = "sim/flightmodel2/gear/tire_vertical_deflection_mtr";

static void init() {
  passed = get(D_time_frame_time);
  below_250 = true;
  stab_work_lit = false; stab_work_timer = 0; stab_pos_last = sim(STAB);
  forcer_lit = false; forcer_timer = 0;
  forcer_rud_lit = false; forcer_timer_rud = 0;
  slats_lit = false; slats_timer = 0; slats_last = 0;
  gear_timer = 0;
  stab_ind_act = elev_ind_act = flap_ind_L_act = flap_ind_R_act = flap_ind_L = flap_ind_R = stabil_ind = elev_ind = 0;
  sounds_init();
}

static double L(double c, double brt, double test) { return maxd(c * brt, test); }

static void lamps() {
  const bool master = get(D_tu154b2_crew_ismaster) != 1;
  const double test_btn = get(D_buttons_lamp_test_front) * maxd((get(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  const double test_btn_eng = get(D_buttons_lamp_test_upper_gear) * maxd((get(D_elec_bus27_volt_right) - 10) / 18.5, 0);
  const double lamps_brt = maxd((maxd(get(D_elec_bus27_volt_left), get(D_elec_bus27_volt_right)) - 10) / 18.5, 0);

  // stabilizer moving
  const double stab_pos_now = sim(STAB);
  if (std::fabs(stab_pos_now - stab_pos_last) > 0.01 * passed) {
    stab_work_timer = stab_work_timer + passed;
    if (stab_work_timer > 0.5) { stab_work_timer = 0; stab_work_lit = !stab_work_lit; }
  } else {
    stab_work_timer = 0;
    stab_work_lit = false;
  }
  if (master) set(D_lights_stab_work, L(b2i(stab_work_lit), lamps_brt, test_btn));
  stab_pos_last = stab_pos_now;

  const double flap_pos_now_L = sim("sim/flightmodel/controls/wing1l_fla1def");
  const double flap_pos_now_R = sim("sim/flightmodel/controls/wing1r_fla1def");
  if (master) set(D_lights_flaps_1_valve, L(get(D_controlls_flap_chan_1), lamps_brt, test_btn));
  if (master) set(D_lights_flaps_2_valve, L(get(D_controlls_flap_chan_2), lamps_brt, test_btn));

  set(D_lights_spoilers_mid_left, L(mind(1, sim("sim/flightmodel/controls/wing2l_spo2def")), lamps_brt, test_btn));
  set(D_lights_spoilers_mid_right, L(mind(1, sim("sim/flightmodel/controls/wing2r_spo2def")), lamps_brt, test_btn));
  set(D_lights_spoilers_inn_left, L(mind(1, sim("sim/flightmodel/controls/wing1l_spo1def")), lamps_brt, test_btn));
  set(D_lights_spoilers_inn_right, L(mind(1, sim("sim/flightmodel/controls/wing1r_spo1def")), lamps_brt, test_btn));

  set(D_lights_flaps_unsync, L(b2i(std::fabs(flap_pos_now_L - flap_pos_now_R) >= 3), lamps_brt, test_btn));
  set(D_lights_slats_unsync, L(0, lamps_brt, test_btn));

  const double slats_now = sim("sim/flightmodel2/controls/slat1_deploy_ratio");
  if (std::fabs(slats_now - slats_last) != 0) {
    slats_timer = slats_timer + passed;
    if (slats_timer > 0.5) { slats_timer = 0; slats_lit = !slats_lit; }
  } else if (slats_now > 0.1) {
    slats_timer = 0;
    slats_lit = true;
  } else {
    stab_work_timer = 0;   // xp154 resets the stab timer here (kept)
    slats_lit = false;
  }
  slats_last = slats_now;
  if (master) set(D_lights_slats_extended, L(b2i(slats_lit), lamps_brt, test_btn));

  double to_rudder_brt = 0, to_elevator_brt = 0;
  const double forcer_pos = get(D_controls_control_force_pos);
  if (forcer_pos < 1 && forcer_pos > 0) {
    forcer_timer = forcer_timer + passed;
    if (forcer_timer > 0.5) { forcer_timer = 0; forcer_lit = !forcer_lit; }
  } else if (forcer_pos == 0) {
    forcer_lit = true;
  } else {
    forcer_lit = false;
  }
  if (forcer_lit) to_elevator_brt = 1;
  const double forcer_rud_pos = get(D_controls_control_force_pos_rud);
  if (forcer_rud_pos < 1 && forcer_rud_pos > 0) {
    forcer_timer_rud = forcer_timer_rud + passed;
    if (forcer_timer_rud > 0.5) { forcer_timer_rud = 0; forcer_rud_lit = !forcer_rud_lit; }
  } else if (forcer_rud_pos == 0) {
    forcer_rud_lit = true;
  } else {
    forcer_rud_lit = false;
  }
  if (forcer_rud_lit) to_rudder_brt = 1;
  set(D_lights_to_rudder, L(to_rudder_brt, lamps_brt, test_btn));
  set(D_lights_to_elevator, L(to_elevator_brt, lamps_brt, test_btn));

  set(D_lights_trimm_zero_course, L(b2i(std::fabs(get(D_trimmers_int_yaw_trim)) < 0.002), lamps_brt, test_btn));
  set(D_lights_trimm_zero_roll, L(b2i(std::fabs(get(D_trimmers_int_roll_trim)) < 0.002), lamps_brt, test_btn));
  set(D_lights_trimm_zero_pitch, L(b2i(std::fabs(get(D_trimmers_int_pitch_trim)) < 0.004), lamps_brt, test_btn));

  const double gear_F_pos = sim(GEAR, 0);
  const double gear_L_pos = sim(GEAR, 1);
  const double gear_R_pos = sim(GEAR, 2);
  const double rv5 = get(D_misc_rv5_alt_left), rv_test = get(D_gauges_alt_radioalt_button_left);
  if (rv5 < 250 && rv_test == 0 && !below_250) below_250 = true;
  else if (rv5 > 250 && rv_test == 0 && below_250) below_250 = false;

  const double rud1 = get(D_controlls_throttle_1), rud2 = get(D_controlls_throttle_2), rud3 = get(D_controlls_throttle_3);
  const bool any_unlocked = gear_F_pos < 0.99 || gear_L_pos < 0.99 || gear_R_pos < 0.99;
  const bool ruds_low = rud1 < 0.77 && rud2 < 0.77 && rud3 < 0.77;
  bool gear_not_ext = any_unlocked && ruds_low && below_250;
  if (get(D_simc_b2_kontur_pa_off) == 0)
    gear_not_ext = any_unlocked && ruds_low &&
                   (sim("sim/cockpit2/gauges/indicators/airspeed_kts_copilot") * 1.852 < 325 || get(D_controll_flaps_lever) > 2);
  if (gear_not_ext) gear_timer = gear_timer + passed;
  else gear_timer = 0;
  if (gear_timer > 0.6) gear_timer = 0;
  set(D_lights_gears_not_ext, maxd(b2i(gear_timer > 0.3) * lamps_brt, test_btn));

  auto red = [](double p) { return b2i(p < 0.99 && p > 0.01); };
  auto green = [](double p) { return b2i(p >= 0.99); };
  set(D_lights_gears_red_left, L(red(gear_L_pos), lamps_brt, test_btn));
  set(D_lights_gears_red_front, L(red(gear_F_pos), lamps_brt, test_btn));
  set(D_lights_gears_red_right, L(red(gear_R_pos), lamps_brt, test_btn));
  set(D_lights_gears_green_left, L(green(gear_L_pos), lamps_brt, test_btn));
  set(D_lights_gears_green_front, L(green(gear_F_pos), lamps_brt, test_btn));
  set(D_lights_gears_green_right, L(green(gear_R_pos), lamps_brt, test_btn));
  set(D_lights_gears_red_left_eng, L(red(gear_L_pos), lamps_brt, test_btn_eng));
  set(D_lights_gears_red_front_eng, L(red(gear_F_pos), lamps_brt, test_btn_eng));
  set(D_lights_gears_red_right_eng, L(red(gear_R_pos), lamps_brt, test_btn_eng));
  set(D_lights_gears_green_left_eng, L(green(gear_L_pos), lamps_brt, test_btn_eng));
  set(D_lights_gears_green_front_eng, L(green(gear_F_pos), lamps_brt, test_btn_eng));
  set(D_lights_gears_green_right_eng, L(green(gear_R_pos), lamps_brt, test_btn_eng));

  const bool rud_alarm = (rud1 > 0.63 && rud2 > 0.63) || (rud2 > 0.63 && rud3 > 0.63) || (rud1 > 0.63 && rud3 > 0.63);
  const bool sound_alarm = gear_not_ext || ((flap_pos_now_L < 14 || flap_pos_now_R < 14 || slats_now < 0.5) && rud_alarm &&
                                            maxd(sim(DEFL, 1), sim(DEFL, 2)) > 0.05);
  if (master) set(D_alarm_main_gear_flaps, b2i(sound_alarm));
}

static void gauges() {
  if (get(D_elec_bus36_volt_left) > 30) {
    stabil_ind = sim(STAB) * 5.5;
    elev_ind = -get(D_controlls_elev_L_phys);
    flap_ind_L = sim("sim/flightmodel/controls/wing1l_fla1def");
    flap_ind_R = sim("sim/flightmodel/controls/wing1r_fla1def");
  }
  stab_ind_act = stab_ind_act + (stabil_ind - stab_ind_act) * passed * 10;
  elev_ind_act = elev_ind_act + (elev_ind - elev_ind_act) * passed * 10;
  flap_ind_L_act = flap_ind_L_act + (flap_ind_L - flap_ind_L_act) * passed * 10;
  flap_ind_R_act = flap_ind_R_act + (flap_ind_R - flap_ind_R_act) * passed * 10;
  if (get(D_tu154b2_crew_ismaster) != 1) {
    set(D_gauges_misc_stab_ind, stab_ind_act);
    set(D_gauges_misc_elevator_ind, interpolate(ind_tbl, elev_ind_act));
    set(D_gauges_misc_flap_left_ind, flap_ind_L_act);
    set(D_gauges_misc_flap_right_ind, flap_ind_R_act);
  }
}

// ---- switch / cap sounds (xp154 swichers_check / caps_check sound parts; guards are CLICKS) ----------------------------
static const double glare_x = 0, glare_z = -22.931004, ovhd_left_x = -0.21616736, ovhd_left_z = -22.862213;
static const double ovhd_x = 0.07941604, ovhd_z = -22.850542, bust_x = -0.09960743, bust_z = -22.998503;
static const double trimm_x = -0.09647793, trimm_z = -22.479979, azs_x = -0.9031849, azs_z = -21.92727;
static const double yoke_x = -0.6186783, yoke_z = -22.8614;
static int s_sw_L, s_sw_R, s_sw2_L, s_sw2_R, s_cap_L, s_cap_R, s_trimm_L, s_trimm_R;
static double c_glare, c_ovhd, c_ovhd_left, c_bust, c_emer, c_trimm;                       // caps_check *_prev
static double w_glare, w_glare2, w_ovhd, w_ovhd_left, w_bust, w_emer, w_nws, w_azs;       // swichers_check *_prev_sw
static double sim_start_timer;

static void sounds_init() {
  s_sw_L = snd::load("Custom Sounds/metal_switch_L.wav");
  s_sw2_L = snd::load("Custom Sounds/metal_switch2_L.wav");
  s_cap_L = snd::load("Custom Sounds/cap_L.wav");
  s_trimm_L = snd::load("Custom Sounds/trimm_up_L.wav");
  s_sw_R = snd::load("Custom Sounds/metal_switch_R.wav");
  s_sw2_R = snd::load("Custom Sounds/metal_switch2_R.wav");
  s_cap_R = snd::load("Custom Sounds/cap_R.wav");
  s_trimm_R = snd::load("Custom Sounds/trimm_up_R.wav");
  c_glare = c_ovhd = c_ovhd_left = c_bust = c_emer = c_trimm = 0;
  w_glare = w_glare2 = w_ovhd = w_ovhd_left = w_bust = w_emer = w_nws = w_azs = 0;
  sim_start_timer = 0;
}

static void chk(double &prev, double now, int hL, int hR, double x, double z) {
  if (prev != now) pan_play(hL, hR, x, z);
  prev = now;
}

static void swichers_check() {
  const double glare = get(D_controll_stab_setting) + get(D_controll_contr_force_set);
  const double glare2 = get(D_controll_ail_trimm_sw) + get(D_controll_rudd_trimm_sw) + get(D_controll_stab_manual);
  const double ovhd_left = get(D_switchers_nosewheel_turn_sel) + get(D_switchers_slat_man);
  const double ovhd = get(D_switchers_gears_ext_3GS) + get(D_switchers_flaps_sel) + get(D_switchers_gears_retr_lock) + get(D_simc_b2_flaps_power);
  const double bust = get(D_switchers_console_buster_on_1) + get(D_switchers_console_buster_on_2) + get(D_switchers_console_buster_on_3);
  chk(w_glare, glare, s_sw_L, s_sw_R, glare_x, glare_z);
  chk(w_glare2, glare2, s_sw2_L, s_sw2_R, glare_x, glare_z);
  chk(w_ovhd, ovhd, s_sw_L, s_sw_R, ovhd_x, ovhd_z);
  chk(w_ovhd_left, ovhd_left, s_sw_L, s_sw_R, ovhd_left_x, ovhd_left_z);
  chk(w_bust, bust, s_sw_L, s_sw_R, bust_x, bust_z);
  chk(w_nws, get(D_switchers_nosewheel_turn_enable), s_sw_L, s_sw_R, yoke_x, yoke_z);
  chk(w_emer, get(D_switchers_console_emerg_elev_trimm), s_sw2_L, s_sw2_R, trimm_x, trimm_z);
  chk(w_azs, get(D_simc_switchers_emerg_trimm_azs), s_sw_L, s_sw_R, azs_x, azs_z);
}

static void caps_check() {
  const double glare = get(D_controll_stab_man_cap) + get(D_controll_contr_force_cap);
  const double ovhd = get(D_switchers_gears_retr_lock_cap) + get(D_switchers_gears_ext_3GS_cap) + get(D_switchers_flaps_sel_cap) +
                      get(D_simc_b2_flaps_power_cap);
  const double ovhd_left = get(D_switchers_nosewheel_turn_cap) + get(D_switchers_slat_man_cap);
  chk(c_glare, glare, s_cap_L, s_cap_R, glare_x, glare_z);
  chk(c_ovhd, ovhd, s_cap_L, s_cap_R, ovhd_x, ovhd_z);
  chk(c_ovhd_left, ovhd_left, s_cap_L, s_cap_R, ovhd_left_x, ovhd_left_z);
  chk(c_bust, get(D_switchers_console_busters_cap), s_cap_L, s_cap_R, bust_x, bust_z);
  chk(c_emer, get(D_switchers_console_emerg_elev_trimm_cap), s_cap_L, s_cap_R, trimm_x, trimm_z);
  chk(c_trimm, get(D_controll_elev_trimm_switcher), s_trimm_L, s_trimm_R, yoke_x, yoke_z);
}

static void update() {
  passed = get(D_time_frame_time);
  sim_start_timer = sim_start_timer + passed;
  if (sim_start_timer > 0.3) {
    swichers_check();
    caps_check();
  }
  gauges();
  lamps();
}

}}  // namespace t154::controls_panel

T154_SYSTEM(controls_panel, 201, ::t154::controls_panel::init, ::t154::controls_panel::update)
