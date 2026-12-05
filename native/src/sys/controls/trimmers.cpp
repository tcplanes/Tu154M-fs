// Tu-154M native: port of xp154 Custom Module/controls/trimmers.lua (component 3 of `controls`).
// Pitch (manual, ABSU auto-trim in STAB mode, emergency), roll and yaw trim motors, their bus loads, and the
// sim/flight_controls/*_trim_* command handlers (consumed, as xp154 returns 0).
// Trim motor (trimm_EL / trimm_RN) and pedal-adjust loops through the SND API.
#include "../../core/t154.h"
#include "../sounds/snd.h"
#include "af_util.h"

namespace t154 { namespace trimmers {
using namespace af;

static double trimm_pitch_last, trimm_roll_last, trimm_yaw_last;
static const bool pitch_trim_power = true, roll_trim_power = true, yaw_trim_power = true;

static int s_el, s_rn, s_pL_L, s_pL_R, s_pR_L, s_pR_R;
static bool external;                                       // xp154: read once at module load
static const double panel_x = -0.5033667, panel_z = -23.238739;

static void loop(bool on, int hL, int hR, double src_x) {
  if (on) {
    pan_gain(hL, hR, src_x, panel_z, 500);
    if (!snd::playing(hL)) { snd::play(hL); snd::play(hR); }
  } else {
    snd::stop(hL);
    snd::stop(hR);
  }
}

static void sw(Phase ph, D id, double on) { set(id, (ph == BEGIN || ph == CONTINUE) ? on : 0); }

// MSFS hardware trim (03/12, user: "trim does not work"): ELEV_TRIM_UP/DN, AILERON/RUDDER_TRIM_LEFT/RIGHT (key or button,
// repeated while held) hold the matching trim switch; a first press runs the motor 0.6 s, repeats keep it running.
// Absolute trim axes/wheels set the trim position directly. Called from the bridge key dispatch (systems thread).
static double clk = 0, hw_until[3] = {0, 0, 0}, hw_last[3] = {-1e9, -1e9, -1e9};
static int hw_dir[3] = {0, 0, 0};
static const D kTrimSw[3] = {D_controll_elev_trimm_switcher, D_controll_ail_trimm_sw, D_controll_rudd_trimm_sw};
static const D kTrimPos[3] = {D_trimmers_int_pitch_trim, D_trimmers_int_roll_trim, D_trimmers_int_yaw_trim};
static void hw_release() {
  for (int a = 0; a < 3; a++)
    if (hw_dir[a] != 0 && clk > hw_until[a]) { set(kTrimSw[a], 0); hw_dir[a] = 0; }
}
}}  // namespace t154::trimmers

namespace t154 {
void hw_trim_step(int axis, int dir) {   // 0 pitch (+ nose up), 1 roll (+ right), 2 yaw (+ right)
  using namespace trimmers;
  if (axis < 0 || axis > 2 || dir == 0) return;
  const bool fresh = clk - hw_last[axis] > 0.6 || hw_dir[axis] != dir;
  hw_until[axis] = clk + (fresh ? 0.6 : 0.15);
  hw_last[axis] = clk;
  hw_dir[axis] = dir;
  set(kTrimSw[axis], dir);
}
void hw_trim_set(int axis, double v) {   // v -1..1 (+ nose up / right)
  using namespace trimmers;
  if (axis < 0 || axis > 2) return;
  v = v > 1 ? 1 : (v < -1 ? -1 : v);
  static const double up[3] = {0.517, 0.24, 0.2}, dn[3] = {0.344, 0.24, 0.2};
  set(kTrimPos[axis], v >= 0 ? v * up[axis] : v * dn[axis]);
}
}  // namespace t154

namespace t154 { namespace trimmers {

static void init() {
  s_el = snd::load("Custom Sounds/new_snds/trimm_EL.wav");
  s_rn = snd::load("Custom Sounds/new_snds/trimm_RN.wav");
  s_pL_L = snd::load("Custom Sounds/new_snds/trimm_L.wav");
  s_pL_R = snd::load("Custom Sounds/new_snds/trimm_R.wav");
  s_pR_L = snd::load("Custom Sounds/new_snds/trimm_L.wav");
  s_pR_R = snd::load("Custom Sounds/new_snds/trimm_R.wav");
  external = view_external();
  trimm_pitch_last = trimm_roll_last = trimm_yaw_last = 0;
  on_sim_command("sim/flight_controls/pitch_trim_up", [](Phase ph, void *) { sw(ph, D_controll_elev_trimm_switcher, 1); });
  on_sim_command("sim/flight_controls/pitch_trim_down", [](Phase ph, void *) { sw(ph, D_controll_elev_trimm_switcher, -1); });
  on_sim_command("sim/flight_controls/pitch_trim_takeoff", [](Phase ph, void *) {
    if ((ph == BEGIN || ph == CONTINUE) && pitch_trim_power) set(D_trimmers_int_pitch_trim, 0);
  });
  on_sim_command("sim/flight_controls/aileron_trim_left", [](Phase ph, void *) { sw(ph, D_controll_ail_trimm_sw, -1); });
  on_sim_command("sim/flight_controls/aileron_trim_right", [](Phase ph, void *) { sw(ph, D_controll_ail_trimm_sw, 1); });
  on_sim_command("sim/flight_controls/aileron_trim_center", [](Phase ph, void *) {
    if ((ph == BEGIN || ph == CONTINUE) && roll_trim_power) set(D_trimmers_int_roll_trim, 0);
  });
  on_sim_command("sim/flight_controls/rudder_trim_left", [](Phase ph, void *) { sw(ph, D_controll_rudd_trimm_sw, -1); });
  on_sim_command("sim/flight_controls/rudder_trim_right", [](Phase ph, void *) { sw(ph, D_controll_rudd_trimm_sw, 1); });
  on_sim_command("sim/flight_controls/rudder_trim_center", [](Phase ph, void *) {
    if ((ph == BEGIN || ph == CONTINUE) && yaw_trim_power) set(D_trimmers_int_yaw_trim, 0);
  });
}

static void update() {
  const bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  const double passed = get(D_time_frame_time);
  clk += passed;
  hw_release();
  const double power_27_L = b2i(get(D_elec_bus27_volt_left) > 13);
  const double power_27_R = b2i(get(D_elec_bus27_volt_right) > 13);
  const double power36_L = b2i(get(D_elec_bus36_volt_left) > 30);
  const double power36_R = b2i(get(D_elec_bus36_volt_right) > 30);
  const double CC_27L = get(D_control_ctr_27_L_cc);
  const double CC_27R = get(D_control_ctr_27_R_cc);
  double elev_tr_sw = get(D_controll_elev_trimm_switcher);
  double emer_tr_sw = get(D_switchers_console_emerg_elev_trimm);
  double absu_tr_pt = get(D_absu_absu_pitch_trimm);
  if (get(D_gauges_console_absu_pitch_mode) != 2) absu_tr_pt = 0;
  if (get(D_gauges_console_absu_pitch_mode) == 2) { elev_tr_sw = 0; emer_tr_sw = 0; }

  // pitch
  const double pitch_trim_eng = 2;
  double pitch_trim_pos = get(D_trimmers_int_pitch_trim);
  const double pitch_trimm_work =
      b2i(sim("sim/operation/failures/rel_trim_elv") != 6 && get(D_simc_b2_elev_trimm_1_pk) + get(D_simc_b2_elev_trimm_2_pk) < 2);
  pitch_trim_pos += elev_tr_sw * passed * power_27_L * power_27_R * (power36_L + power36_R) * pitch_trim_eng * 0.011 * pitch_trimm_work;
  pitch_trim_pos += absu_tr_pt * passed * power_27_L * power_27_R * (power36_L + power36_R) * pitch_trim_eng * 0.005 * pitch_trimm_work;
  pitch_trim_pos += emer_tr_sw * passed * power_27_L * power36_L * 0.03 * (1 - get(D_failures_trim_emerg_elv_fail));
  if (pitch_trim_pos > 0.517) pitch_trim_pos = 0.517;
  else if (pitch_trim_pos < -0.344) pitch_trim_pos = -0.344;
  if (MASTER) set(D_trimmers_int_pitch_trim, pitch_trim_pos);
  if (pitch_trim_pos != trimm_pitch_last) {
    set(D_control_ctr_36L_cc, power36_L);
    set(D_control_ctr_36R_cc, power36_R);
  } else {
    set(D_control_ctr_36L_cc, 0);
    set(D_control_ctr_36R_cc, 0);
  }
  trimm_pitch_last = pitch_trim_pos;

  // roll
  double roll_trim_pos = get(D_trimmers_int_roll_trim) +
                         get(D_controll_ail_trimm_sw) * passed * power_27_L * 0.02 * b2i(sim("sim/operation/failures/rel_trim_ail") != 6);
  if (roll_trim_pos > 0.24) roll_trim_pos = 0.24;
  else if (roll_trim_pos < -0.24) roll_trim_pos = -0.24;
  if (MASTER) set(D_trimmers_int_roll_trim, roll_trim_pos);
  if (roll_trim_pos != trimm_roll_last) set(D_control_ctr_27_L_cc, CC_27L + 3);
  trimm_roll_last = roll_trim_pos;

  // yaw
  double yaw_trim_pos = get(D_trimmers_int_yaw_trim) +
                        get(D_controll_rudd_trimm_sw) * passed * power_27_R * 0.02 * b2i(sim("sim/operation/failures/rel_trim_rud") != 6);
  if (yaw_trim_pos > 0.2) yaw_trim_pos = 0.2;
  else if (yaw_trim_pos < -0.2) yaw_trim_pos = -0.2;
  if (MASTER) set(D_trimmers_int_yaw_trim, yaw_trim_pos);
  if (yaw_trim_pos != trimm_yaw_last) set(D_control_ctr_27_R_cc, CC_27R + 3);
  trimm_yaw_last = yaw_trim_pos;

  // sounds (xp154 order: gains, pedal loops, trim motor loops)
  const double dist = -(sim("sim/aircraft/view/acf_peZ") - 0.6142) + 1.42 + 9;
  snd::gain(s_el, 10 * maxd(dist * 13.52 - 377.2, 0));
  snd::gain(s_rn, 10 * maxd(dist * 13.52 - 377.2, 0));
  const double plp = get(D_simc_other_pedal_left_pos), prp = get(D_simc_other_pedal_right_pos);
  loop(!external && get(D_simc_other_pedal_left_sw) != 0 && get(D_elec_bus36_volt_left) > 15 && plp < 1 && plp > 0, s_pL_L, s_pL_R, panel_x);
  loop(!external && get(D_simc_other_pedal_right_sw) != 0 && get(D_elec_bus36_volt_right) > 5 && prp < 1 && prp > 0, s_pR_L, s_pR_R, -panel_x);
  if (!external && get(D_controll_ail_trimm_sw) != 0 && get(D_elec_bus27_volt_left) > 13 && roll_trim_pos > -0.24 && roll_trim_pos < 0.24) {
    if (!snd::playing(s_el)) snd::play(s_el);
  } else snd::stop(s_el);
  if (!external && get(D_controll_rudd_trimm_sw) != 0 && get(D_elec_bus27_volt_right) > 13 && yaw_trim_pos > -0.2 && yaw_trim_pos < 0.2) {
    if (!snd::playing(s_rn)) snd::play(s_rn);
  } else snd::stop(s_rn);
}

}}  // namespace t154::trimmers

T154_SYSTEM(trimmers, 203, ::t154::trimmers::init, ::t154::trimmers::update)
