// Tu-154M native: port of xp154 Custom Module/flaps.lua (top-level file, component 4 of `controls`).
// Flap lever detents -> two-channel flap drive (auto / manual / re-sync, asymmetry stop), slats (auto / manual, two
// drives), stabilizer sequencing per take-off / landing band and stab setting, drive bus loads.
// sim/flight_controls/flaps_up / flaps_down: xp154's handlers only play the lever sound and return 0 (consumed); the
// same consuming handlers are registered here and play the lever sound through the SND API.
#include "../../core/t154.h"
#include "../sounds/snd.h"
#include "af_util.h"

namespace t154 { namespace flaps {
using namespace af;

static const Pt flap_lever_tbl[] = {{-50000, 0}, {0, 0},     {0.20, 15}, {0.25, 15}, {0.30, 15}, {0.45, 28}, {0.50, 28},
                                    {0.55, 28},  {0.70, 36}, {0.75, 36}, {0.80, 36}, {0.95, 45}, {1.00, 45}, {10000, 45}};
static const Pt mid_flap_tbl[] = {{0, 0}, {15, 13}, {28, 25}, {36, 32}, {45, 40}};

static const double mkv_1 = 1.5, mkv_2 = 3.0, mkv_3 = 5.5;
static const double slats_spd = 0.087 * 0.381;

static const char *FL_L = "sim/flightmodel/controls/wing1l_fla1def";
static const char *FL_R = "sim/flightmodel/controls/wing1r_fla1def";
static const char *SLATS = "sim/flightmodel2/controls/slat1_deploy_ratio";
static const char *STAB = "sim/cockpit2/controls/elevator_trim";

static double flaps_pos_cmd, auto_retract, flaps_dir_1, flaps_dir_2;
static double flap_pos_L_last, flap_pos_R_last;
static double slats_pos_cmd, slats_dirr, slats_prev;
static double stab_pos_now, stab_dirr, stab_vel;
static struct { double band, cmd, sel_last, dir; } STAB_REF;
static double flaps_lever_last, flap_desync, resync_timer, drive_pos_now;

static double flap_rate(double) { return 2.0; }   // xp154: flat 2.0 deg/s (segment table unused)

static int s_fl_L, s_fl_R;
static const double fpanel_x = -0.0023969451, fpanel_z = -22.866001;
static void lever_snd(Phase ph, void *) {
  if (ph == BEGIN && !view_external()) pan_play(s_fl_L, s_fl_R, fpanel_x, fpanel_z);
}

static bool gAdopted;
// flaps / slats / stab positions from the sim; SimConnect data arrives after init, so update() re-adopts once at 1 s
static void adopt() {
  flaps_pos_cmd = sim(FL_L); flap_pos_L_last = flap_pos_R_last = drive_pos_now = flaps_pos_cmd;
  slats_pos_cmd = sim(SLATS);
  stab_pos_now = sim(STAB) * 5.5; STAB_REF.cmd = stab_pos_now;
}
static void init() {
  gAdopted = false;
  s_fl_L = snd::load("Custom Sounds/flaps_hnd_L.wav");
  s_fl_R = snd::load("Custom Sounds/flaps_hnd_R.wav");
  on_sim_command("sim/flight_controls/flaps_up", lever_snd);
  on_sim_command("sim/flight_controls/flaps_down", lever_snd);
  flaps_pos_cmd = sim(FL_L);
  auto_retract = 0;
  flaps_dir_1 = flaps_dir_2 = 0;
  flap_pos_L_last = flap_pos_R_last = flaps_pos_cmd;
  slats_pos_cmd = sim(SLATS);
  slats_dirr = 0;
  slats_prev = 0;
  stab_pos_now = sim(STAB) * 5.5;
  stab_dirr = 0;
  stab_vel = 0;
  STAB_REF.band = 0; STAB_REF.cmd = sim(STAB) * 5.5; STAB_REF.sel_last = get(D_controll_stab_setting); STAB_REF.dir = 0;
  flaps_lever_last = get(D_controll_flaps_lever);
  flap_desync = 0;
  resync_timer = 0;
  drive_pos_now = 0;
}

static double ref_stab_angle(double band, double sel) {
  if (band == 2) { if (sel == 2) return mkv_3; if (sel == 1) return 3; return 0; }
  if (band == 1) { if (sel == 2) return mkv_2; if (sel == 1) return mkv_1; return 0; }
  return 0;
}

static void update() {
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  if (!gAdopted) {
    if (run_time() < 1.0) return;   // no writes before the first sim data (an in-flight exe restart kept flaps 36 -> 0)
    adopt(); gAdopted = true;
    if (flaps_pos_cmd > 1 || stab_pos_now != 0) log("flaps: adopted flaps %.1f slats %.2f stab %.2f from the sim", flaps_pos_cmd, slats_pos_cmd, stab_pos_now);
  }
  const double passed = get(D_time_frame_time);
  const double flap_mode_sw = get(D_switchers_flaps_sel);
  double flaps_mode_1 = flap_mode_sw, flaps_mode_2 = flap_mode_sw;
  const double flap_mech_L_fail = get(D_failures_flap_fail_left);
  const double flap_mech_R_fail = get(D_failures_flap_fail_right);
  const double power27_L = b2i(get(D_elec_bus27_volt_left) > 13);
  const double power27_R = b2i(get(D_elec_bus27_volt_right) > 13);
  const double power36_L = b2i(get(D_elec_bus36_volt_left) > 30);
  const double power36_R = b2i(get(D_elec_bus36_volt_right) > 30);
  const double power115_1 = b2i(get(D_elec_bus115_1_volt) > 110);
  const double power115_3 = b2i(get(D_elec_bus115_3_volt) > 110);
  double CC_115_1 = 0, CC_115_3 = 0;
  if (power36_L == 0 && flaps_mode_1 == 0) flaps_mode_1 = 1;
  if (power36_R == 0 && flaps_mode_2 == 0) flaps_mode_2 = 1;

  // flaps
  // (xp154 also reads the main-gear deflection for the auto-retract trigger, which is disabled there)
  const bool revers = get(D_controlls_revers_L) > 0.05 && get(D_controlls_revers_R) > 0.05;
  const double gs_1 = get(D_hydro_gs_press_1);
  const double gs_2 = get(D_hydro_gs_press_2);
  const double HS1 = mind(gs_1 * 0.01, 1) * b2i(gs_1 > 40);
  const double HS2 = mind(gs_2 * 0.01, 1) * b2i(gs_2 > 40);
  // xp154: `get(flaps_power) > 0 and (power27_L or power27_R)` - Lua numbers are always true, so this is flaps_power > 0
  const bool flap_power = get(D_simc_b2_flaps_power) > 0;

  const double flap_lever_pos = interpolate(flap_lever_tbl, sim("sim/cockpit2/controls/flap_ratio"));
  if (auto_retract == 1 && flap_lever_pos - flaps_pos_cmd < 2 && !revers) auto_retract = 0;
  set(D_controll_flaps_lever, flap_lever_pos);
  flaps_pos_cmd = auto_retract > 0 ? 28 : flap_lever_pos;

  const double flap_pos_now_L = sim(FL_L);
  const double flap_pos_now_R = sim(FL_R);
  double power_1 = 0, power_2 = 0;
  if (flaps_mode_1 == 0 && flap_power) {
    if (drive_pos_now < flaps_pos_cmd - 0.35 || flaps_pos_cmd > 44) { flaps_dir_1 = 1; power_1 = 1 - flap_desync; }
    else if (drive_pos_now > flaps_pos_cmd + 0.35 || flaps_pos_cmd < 1) { flaps_dir_1 = -1; power_1 = 1 - flap_desync; }
    else flaps_dir_1 = 0;
  } else if (flaps_mode_1 == 1 && flap_power) {
    if (flap_lever_pos > 40) { flaps_dir_1 = 1; power_1 = 1 - flap_desync; }
    else if (flap_lever_pos < 5) { flaps_dir_1 = -1; power_1 = 1 - flap_desync; }
    else flaps_dir_1 = 0;
  } else if (flaps_mode_1 == -1) {   // resync mode
    if (resync_timer > 5) {
      resync_timer = 0;
    } else if (resync_timer > 0 && resync_timer < 0.5) {
      if (flap_mech_L_fail > 0) {
        if (flap_pos_now_R > flap_pos_now_L) { flaps_dir_1 = -1; power_1 = 1; }
        else { flaps_dir_1 = 0; resync_timer = 0; }
      } else {
        if (flap_pos_now_L > flap_pos_now_R) { flaps_dir_1 = -1; power_1 = 1; }
        else { flaps_dir_1 = 0; resync_timer = 0; }
      }
      resync_timer = resync_timer + passed;
    } else {
      resync_timer = resync_timer + passed;
    }
  }
  if (flaps_mode_2 == 0 && flap_power) {
    if (drive_pos_now < flaps_pos_cmd - 0.1) { flaps_dir_2 = 1; power_2 = 1 - flap_desync; }
    else if (drive_pos_now > flaps_pos_cmd) { flaps_dir_2 = -1; power_2 = 1 - flap_desync; }
    else flaps_dir_2 = 0;
  } else if (flaps_mode_2 == 1 && flap_power) {
    if (flap_lever_pos > 40) { flaps_dir_2 = 1; power_2 = 1 - flap_desync; }
    else if (flap_lever_pos < 5) { flaps_dir_2 = -1; power_2 = 1 - flap_desync; }
    else flaps_dir_2 = 0;
  }
  { // xp154 latches on one frame; MSFS L/R angles can differ for a frame while SimConnect data arrives (exe restart),
    // so the split must persist 1 s (a real mechanical desync does)
    static double split_t = 0;
    if (std::fabs(flap_pos_now_L - flap_pos_now_R) > 2.91) split_t += passed; else split_t = 0;
    if (split_t > 1.0 && flap_desync == 0) { flap_desync = 1; log("flaps: L/R split %.1f / %.1f -> desync latched", flap_pos_now_L, flap_pos_now_R); }
  }

  if (flap_power && power36_L == 1 && power36_R == 1 && flaps_mode_1 == flaps_mode_2 && flaps_mode_1 >= 0 && flap_desync == 0) {
    drive_pos_now = drive_pos_now + passed * flaps_dir_2 * maxd(mind(gs_1 * 0.15, 1), mind(gs_2 * 0.15, 1)) * flap_rate(drive_pos_now);
    if (flaps_dir_2 == 0) { power_1 = 0; power_2 = 0; }
  } else {
    drive_pos_now = drive_pos_now + passed * (flaps_dir_1 * HS1 * power_1 + flaps_dir_2 * HS2 * power_2) / 2 * flap_rate(drive_pos_now);
  }
  if (drive_pos_now >= 45) {
    drive_pos_now = 45;
    if (flaps_dir_1 > 0) power_1 = 0;
    if (flaps_dir_2 > 0) power_2 = 0;
  } else if (drive_pos_now <= 0) {
    drive_pos_now = 0;
    if (flaps_dir_1 < 0) power_1 = 0;
    if (flaps_dir_2 < 0) power_2 = 0;
  }
  if (flaps_dir_1 == 1) stab_dirr = 1;
  else if (flaps_dir_1 == -1) stab_dirr = -1;
  else if (get(D_controll_stab_man_cap) == 1) stab_dirr = 0;   // xp154 also has `or not power27_L`: a Lua number, never true
  (void)stab_dirr;

  if (!flap_power) {
    flaps_dir_1 = flaps_dir_2 = 0;
    flap_desync = 0;
    resync_timer = 0;
    power_1 = power_2 = 0;
  }
  if (flaps_lever_last != flap_lever_pos && (flap_lever_pos == 0 || flap_lever_pos == 15 || flap_lever_pos == 28 ||
                                             flap_lever_pos == 36 || flap_lever_pos == 45))
    pan_play(s_fl_L, s_fl_R, fpanel_x, fpanel_z);   // detent sound
  flaps_lever_last = flap_lever_pos;

  if (flap_mech_L_fail == 0) flap_pos_L_last = drive_pos_now;
  if (flap_mech_R_fail == 0) flap_pos_R_last = drive_pos_now;
  sim_set(FL_L, flap_pos_L_last);
  sim_set(FL_R, flap_pos_R_last);
  sim_set("sim/flightmodel/controls/wing2l_fla2def", interpolate(mid_flap_tbl, flap_pos_L_last));
  sim_set("sim/flightmodel/controls/wing2r_fla2def", interpolate(mid_flap_tbl, flap_pos_R_last));
  set(D_controlls_flap_chan_1, power_1);
  set(D_controlls_flap_chan_2, power_2);

  // slats
  double slats_pos = sim(SLATS);
  const double stats_eng = 2 - get(D_failures_slats_fail);
  if (get(D_switchers_slat_man_cap) == 0) {
    if (flap_lever_pos >= 5) slats_pos_cmd = 1;
    else if (flap_lever_pos < 5 && flap_pos_L_last <= 14 && flap_pos_R_last <= 14) slats_pos_cmd = 0;
    if (slats_pos_cmd > slats_pos + 0.01) slats_dirr = 1;
    else if (slats_pos_cmd < slats_pos) slats_dirr = -1;
    else slats_dirr = 0;
  } else {
    slats_dirr = get(D_switchers_slat_man);
    slats_pos_cmd = slats_pos;
  }
  slats_dirr = slats_dirr * b2i(power27_L + power27_R > 0);
  slats_pos = slats_pos + slats_dirr * passed * slats_spd *
                              (b2i(stats_eng > 1) * power115_1 * power27_L + b2i(stats_eng > 0) * power115_3 * power27_R);
  if (slats_pos != slats_prev) {
    if (stats_eng > 1) CC_115_1 = 6;
    if (stats_eng > 0) CC_115_3 = 6;
  }
  slats_prev = slats_pos;
  if (slats_pos > 1) slats_pos = 1;
  else if (slats_pos < 0) slats_pos = 0;
  sim_set(SLATS, slats_pos);

  // stabilizer
  const double stab_mechs = 2 - get(D_failures_stab_eng_fail);
  double stab_move = 0;
  if (get(D_controll_stab_man_cap) == 0 && get(D_failures_stab_automatic_fail) == 0) {
    const double stab_set = get(D_controll_stab_setting);
    const double fl_R = flap_pos_R_last;
    if (flap_lever_pos > flap_pos_L_last + 0.1 && flap_lever_pos > fl_R + 0.1) {
      if (flap_lever_pos >= 15 && flap_lever_pos <= 28) { STAB_REF.band = 1; STAB_REF.cmd = ref_stab_angle(1, stab_set); }
      else if (flap_lever_pos >= 36 && flap_pos_L_last >= 31 && fl_R >= 31) { STAB_REF.band = 2; STAB_REF.cmd = ref_stab_angle(2, stab_set); }
    } else if (flap_lever_pos < flap_pos_L_last - 0.1 && flap_lever_pos < fl_R - 0.1) {
      if (flap_lever_pos <= 28 && flap_pos_L_last <= 34 && fl_R <= 34) { STAB_REF.band = 1; STAB_REF.cmd = ref_stab_angle(1, stab_set); }
    }
    if (flap_lever_pos < 5 && flap_pos_L_last < 25 && fl_R < 25) { STAB_REF.band = 0; STAB_REF.cmd = 0; }
    if (stab_set != STAB_REF.sel_last) STAB_REF.cmd = ref_stab_angle(STAB_REF.band, stab_set);
    STAB_REF.sel_last = stab_set;
    const double tgt = STAB_REF.cmd;
    if (tgt > stab_pos_now + 0.01) stab_move = 1;
    else if (tgt < stab_pos_now) stab_move = -1;
    STAB_REF.dir = stab_move;
  } else if (get(D_controll_stab_man_cap) == 1) {
    STAB_REF.dir = get(D_controll_stab_manual);
    STAB_REF.cmd = stab_pos_now;
  }
  stab_move = STAB_REF.dir;
  const double stab_move_act = STAB_REF.dir;
  const double stab_rate = 0.11;
  const double stab_v_full = (b2i(stab_mechs > 0) * power115_1 + b2i(stab_mechs > 1) * power115_3) * stab_rate;
  stab_vel = stab_move_act * stab_v_full;
  stab_pos_now = stab_pos_now + stab_vel * passed;
  if (stab_move != 0) {
    if (stab_mechs > 1) CC_115_1 = CC_115_1 + 6.5;
    if (stab_mechs > 0) CC_115_3 = CC_115_3 + 6.5;
  }
  if (stab_pos_now > 5.5) stab_pos_now = 5.5;
  else if (stab_pos_now < 0) stab_pos_now = 0;
  sim_set(STAB, stab_pos_now / 5.5);
  if (stab_pos_now != stab_pos_now) { stab_pos_now = 0; stab_vel = 0; }
  set(D_control_ctr_115_1_cc, CC_115_1);
  set(D_control_ctr_115_3_cc, CC_115_3);
}

}}  // namespace t154::flaps

T154_SYSTEM(flaps, 204, ::t154::flaps::init, ::t154::flaps::update)
