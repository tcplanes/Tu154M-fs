#include <cmath>
#include <cstdio>
#include "../../core/t154.h"
#include "../../core/core_int.h"
#include "anim_util.h"
#include "../efb/efb.h"
#include "../efb/texts.gen.h"

namespace t154 { namespace ext_anim {

static const double PI = 3.14159265358979323846;
static const anim::Pt main_gear_ext_corr_tbl[] = {{-1, 1.12}, {0.227, 1.12}, {0.42, 1.05}, {1, 1.05}};
static const char *const SLIDER = "sim/cockpit2/switches/custom_slider_on";

static double wing_flx_act_L, wing_flx_act_R, wiper_pos_L, wiper_pos_R, claw_L = -11, claw_R = -11;

static double clamp01(double v) { return v > 1 ? 1 : (v < 0 ? 0 : v); }

static void init() {
  wing_flx_act_L = wing_flx_act_R = wiper_pos_L = wiper_pos_R = 0;
  claw_L = -11 * (1 - clamp01(get(D_sc_gear_defl_eff_1) / 0.03));
  claw_R = -11 * (1 - clamp01(get(D_sc_gear_defl_eff_2) / 0.03));
}

static void door(D pos_id, int slider, bool may_open, double open_div, double close_div, double passed, D slide = (D)0, bool window = false) {
  double pos = get(pos_id);
  const double pos0 = pos;
  const double cmd = sim(SLIDER, slider);
  if ((pos == 0 && may_open) || pos > 0) {
    if (cmd == 1) pos = pos + (cmd * 2 - 1) * passed / open_div;
    else pos = pos + (cmd * 2 - 1) * passed / close_div;
  }
  if (window && cmd == 1 && pos0 <= 0.25 && pos > 0.25 && get(slide) < 1) pos = 0.25;
  if (pos <= 0.01 && !may_open && cmd == 1) {
    sim_set(SLIDER, 0, slider);
    char c[112]; snprintf(c, sizeof c, "0 (>L:T154W_sim_cockpit2_switches_custom_slider_on_%d, number)", slider);
    plat::calc(c);
    static double last_note = -100;
    const double diff = get(D_gauges_airbleed_cabin_diff_new);
    log("door slider %d refused: cabin pressurised (diff %.3f)", slider, diff);
    if (run_time() - last_note > 5) {
      last_note = run_time();
      char m[96]; snprintf(m, sizeof m, "Cabin pressurised (%.2f) - open the outflow valves / release pressure first", diff);
      efb::toast("Doors", m, efb::GL_g_door);
    }
  }
  set(pos_id, clamp01(pos));
}

static void update() {
  const double passed = get(D_time_frame_time);
  const double G_force = sim("sim/flightmodel2/misc/gforce_normal");

  const double defl_F = get(D_sc_gear_defl_eff_0) * 1.1;
  set(D_anim_lg_front_turn, sim("sim/flightmodel2/gear/tire_steer_command_deg", 0));
  set(D_anim_lg_front_pos, sim("sim/flightmodel2/gear/deploy_ratio", 0));
  static const double NOSE_STRUT_K = 0.72, MAIN_STRUT_K = 0.815;
  set(D_anim_lg_front_defl, defl_F * 10 * NOSE_STRUT_K);

  const double deflect_L = get(D_sc_gear_defl_eff_1);
  const double deflect_R = get(D_sc_gear_defl_eff_2);
  const double pos_L = sim("sim/flightmodel2/gear/deploy_ratio", 1);
  const double pos_R = sim("sim/flightmodel2/gear/deploy_ratio", 2);
  const double defl_L = deflect_L * anim::interpolate(main_gear_ext_corr_tbl, deflect_L);
  const double defl_R = deflect_R * anim::interpolate(main_gear_ext_corr_tbl, deflect_R);

  const double stuff_angle = (defl_F - 0.215 - (deflect_L + deflect_R - 0.2341 * 2) / 2) * 3.03;
  set(D_anim_ground_stuff_angle, -stuff_angle);

  set(D_anim_lg_main_pos_left, pos_L < 0.999 ? pos_L : -defl_L * 10 * MAIN_STRUT_K - 1);
  set(D_anim_lg_main_pos_right, pos_R < 0.999 ? pos_R : -defl_R * 10 * MAIN_STRUT_K - 1);

  const double claw_k = passed > 0 ? std::fmin(1.0, passed * 6) : 0;
  const double claw_tgt_L = -11 * (1 - clamp01(deflect_L / 0.03)), claw_tgt_R = -11 * (1 - clamp01(deflect_R / 0.03));
  claw_L += (claw_tgt_L - claw_L) * claw_k;
  claw_R += (claw_tgt_R - claw_R) * claw_k;
  double rot_L = claw_L;
  double rot_R = claw_R;
  if (pos_L < 0.9) rot_L = -11;
  if (pos_R < 0.9) rot_R = -11;
  set(D_anim_lg_main_rot_left, rot_L);
  set(D_anim_lg_main_rot_right, rot_R);

  const double rudder_L = 1 - std::fmax(get(D_sc_rev_eff_0) - 0.5, 0) * get(D_gauges_engine_rpm_high_1) * 0.015;
  const double rudder_R = 1 - std::fmax(get(D_sc_rev_eff_2) - 0.5, 0) * get(D_gauges_engine_rpm_high_3) * 0.015;
  set(D_anim_rudder_anim,
      sim("sim/flightmodel/controls/vstab2_rud1def") / (rudder_L + rudder_R) * 2 / get(D_controlls_rudder_coeff));

  set(D_anim_elev_anim_L, get(D_controlls_elev_L_phys));
  set(D_anim_elev_anim_R, get(D_controlls_elev_R_phys));

  const double IAS = sim("sim/flightmodel/position/indicated_airspeed");
  const bool on_gnd = sim("sim/flightmodel/failures/onground_all") == 1;
  const double spd_f = std::fmin(1.0, std::fmax(0.0, IAS / 150.0));
  const double lift_g = on_gnd ? std::fmax(0.0, G_force) * spd_f * spd_f : G_force;
  const double mass_f = std::fmin(1.3, std::fmax(0.6, sim("sim/flightmodel/weight/m_total") / 80000.0));
  const double wing_flx = 1.5 * lift_g * mass_f;
  const double tank_coef = 0.00005, ail_coef = 0.00003;
  const double left_flx = wing_flx - G_force * sim("sim/flightmodel/weight/m_fuel", 5) * tank_coef +
                          sim("sim/flightmodel/controls/wing3l_ail1def") * IAS * ail_coef;
  const double right_flx = wing_flx - G_force * sim("sim/flightmodel/weight/m_fuel", 4) * tank_coef +
                           sim("sim/flightmodel/controls/wing3r_ail1def") * IAS * ail_coef;
  const double k_flx = std::fmin(1.0, passed * 5);
  wing_flx_act_L = wing_flx_act_L + (std::fmax(-3.0, std::fmin(5.0, left_flx)) - wing_flx_act_L) * k_flx;
  wing_flx_act_R = wing_flx_act_R + (std::fmax(-3.0, std::fmin(5.0, right_flx)) - wing_flx_act_R) * k_flx;
  set(D_anim_wing_flx_left, wing_flx_act_L);
  set(D_anim_wing_flx_right, wing_flx_act_R);

  const double press = get(D_gauges_airbleed_cabin_diff_new);
  const bool door_may_open = press < 0.01;
  const bool window_may_open = press < 0.05;
  door(D_anim_cockpit_window_left, 0, window_may_open, 4.5, 2.5, passed, D_simc_anim_cockpit_window_left_slide, true);
  door(D_anim_cockpit_window_right, 1, window_may_open, 4.5, 2.5, passed, D_simc_anim_cockpit_window_right_slide, true);
  door(D_anim_cargo_1, 2, door_may_open, 5, 5, passed);
  door(D_anim_cargo_2, 3, door_may_open, 5, 5, passed);
  door(D_anim_pax_door_1, 4, door_may_open, 5, 5, passed);
  door(D_anim_pax_door_2, 5, door_may_open, 5, 5, passed);
  door(D_anim_pax_door_3, 6, door_may_open, 5, 5, passed);
  { static double *const gd3 = slot_of("sim/custom/anim/pax_door_3", -1); *gd3 = get(D_anim_pax_door_3); }

  set(D_anim_cockpit_door, clamp01(get(D_anim_cockpit_door) + (sim(SLIDER, 7) * 2 - 1) * passed / 3));

  set(D_controlls_brake_emerg_L, get(D_controlls_brake_emerg));
  set(D_controlls_brake_emerg_R, get(D_controlls_brake_emerg));

  set(D_anim_rise_chair_arm_L, clamp01(get(D_anim_rise_chair_arm_L) + (sim(SLIDER, 10) * 2 - 1) * passed));
  set(D_anim_rise_chair_arm_R, clamp01(get(D_anim_rise_chair_arm_R) + (sim(SLIDER, 11) * 2 - 1) * passed));

  set(D_anim_show_yokes, 1 - sim(SLIDER, 8));

  const double wip_power_L = anim::bool2int(get(D_elec_bus27_volt_left) > 13 && get(D_elec_bus115_1_volt) > 110);
  const double wip_power_R = anim::bool2int(get(D_elec_bus27_volt_right) > 13 && get(D_elec_bus115_3_volt) > 110);
  double wip_spd_L = 0, wip_spd_R = 0;
  const double wl = get(D_switchers_wiper_left), wr = get(D_switchers_wiper_right);
  if (wl == -1) wip_spd_L = 1.5 * wip_power_L;
  else if (wl == 1) wip_spd_L = 3 * wip_power_L;
  else if (wiper_pos_L > 0.1) wip_spd_L = 1 * wip_power_L;
  if (wr == -1) wip_spd_R = 1.5 * wip_power_R;
  else if (wr == 1) wip_spd_R = 3 * wip_power_R;
  else if (wiper_pos_R > 0.1) wip_spd_R = 1 * wip_power_R;
  wiper_pos_L = wiper_pos_L + wip_spd_L * passed;
  if (wiper_pos_L > 1) wiper_pos_L = wiper_pos_L - 1;
  wiper_pos_R = wiper_pos_R + wip_spd_R * passed;
  if (wiper_pos_R > 1) wiper_pos_R = wiper_pos_R - 1;
  set(D_anim_wiper_angle_left, (std::cos(PI * wiper_pos_L * 2 - PI) + 1) * 0.5 * 62);
  set(D_anim_wiper_angle_right, (std::cos(PI * wiper_pos_R * 2 - PI) + 1) * 0.5 * 62);

  double table_pos_L = get(D_anim_cockpit_table_1), table_pos_R = get(D_anim_cockpit_table_2);
  const double table_sw_L = get(D_anim_table_up_L), table_sw_R = get(D_anim_table_up_R);
  if (table_pos_L < 1 && table_sw_L == 1) table_pos_L = table_pos_L + passed * 0.5;
  else if (table_pos_L > 0 && table_sw_L == 0) table_pos_L = table_pos_L - passed * 0.5;
  if (table_pos_R < 1 && table_sw_R == 1) table_pos_R = table_pos_R + passed * 0.5;
  else if (table_pos_R > 0 && table_sw_R == 0) table_pos_R = table_pos_R - passed * 0.5;
  set(D_anim_cockpit_table_1, table_pos_L);
  set(D_anim_cockpit_table_2, table_pos_R);

  set(D_anim_reverse_mid, (get(D_controlls_revers_L) + get(D_controlls_revers_R)) / 2);
}

}}

T154_SYSTEM(ext_anim, 110, ::t154::ext_anim::init, ::t154::ext_anim::update)
