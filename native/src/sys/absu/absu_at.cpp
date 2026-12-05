// Tu-154M native, INST: port of xp154 main_panel/absu/absu_at.lua (ABSU autothrottle, STU modes:
// -1 fail, 0 off, 1 prepare, 2 ready, 3 speed hold, 4 go-around; hardware override 10 %; yellow IAS markers;
// throttle lever speeds rud_N_spd for engines/rud_logic).
// The sim/engines/throttle_up / throttle_down handlers (registered in xp154 when ismaster ~= 1 at load) drop STU 3/4 -> 2.
// math.random(95, 105) per lever -> rnd_int (the ref diff cannot match it).
#include "../inst/inst.h"
namespace t154 { namespace absu { namespace at {
using namespace ::t154::inst;
static const SimRef g_ax = XP("sim/flightmodel2/misc/gforce_axil"), loc_ax = XP("sim/flightmodel/position/local_ax"),
  loc_ay = XP("sim/flightmodel/position/local_ay"), loc_az = XP("sim/flightmodel/position/local_az"),
  loc_vx = XP("sim/flightmodel/position/local_vx"), loc_vy = XP("sim/flightmodel/position/local_vy"),
  loc_vz = XP("sim/flightmodel/position/local_vz"), tas_ref = XP("sim/flightmodel/position/true_airspeed");
static const int TUNE_GAIN_TABLE = 1, TUNE_AX_MODE = 0;
static const double PD_gain_tbl[] = {0, 0.33, 300, 0.33, 330, 0.5, 400, 1, 1000, 1};
static const double T_FILT = 0.1, HW_OVERRIDE = 0.10;
static double AT_mode, IAS_smth, prepare_counter, rud_last, rud_last_1, rud_last_2, rud_last_3, marker_act_L, marker_act_R, IAS_last;
static double acc_smth, acc_last, ax_mode_last, stab_counter, stab_unpr, spd_diff_ind_L, spd_diff_ind_R;
static bool rud_chng;
// ABSU_AT
static const double K_E = 0.003, K_A = 0.06, T_DEAD = 1.8, T_ENG = 9.0, B_LEV = 2.27, K_PRED = 0.5, T_ACC = 1.0;
static double at_acc; static bool lev_set; static double lev_d, lev_e;

static void thr_hnd(Phase ph, void *) {
  if (ph == 1 && G(D_absu_stu_mode) > 2) P(D_absu_stu_mode, 2);
}
void init() {
  AT_mode = 0;
  if (G(D_tu154b2_crew_ismaster) != 1) {
    on_sim_command("sim/engines/throttle_down", thr_hnd);
    on_sim_command("sim/engines/throttle_up", thr_hnd);
  }
  IAS_smth = 0; prepare_counter = 0; rud_chng = false;
  rud_last_1 = G(D_SC_engine_ENGN_thro_0); rud_last_2 = G(D_SC_engine_ENGN_thro_1); rud_last_3 = G(D_SC_engine_ENGN_thro_2);
  rud_last = rud_last_1 + rud_last_2 + rud_last_3;
  marker_act_L = G(D_gauges_speed_ias_left); marker_act_R = G(D_gauges_speed_ias_right);
  IAS_last = 0; acc_smth = 0; acc_last = 0; ax_mode_last = 0; stab_counter = 0; stab_unpr = 0; spd_diff_ind_L = spd_diff_ind_R = 0;
  at_acc = 0; lev_set = false; lev_d = lev_e = 0;
}
void update() {
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  double accel_body = -(g_ax() + std::sin(G(D_bkk_bkk_pitch) * M_PI / 180)) * 9.81 * 3.6;
  double vx = loc_vx(), vy = loc_vy(), vz = loc_vz();
  double v_path = std::sqrt(vx * vx + vy * vy + vz * vz);
  double accel_path = 0;
  if (v_path > 1) accel_path = (loc_ax() * vx + loc_ay() * vy + loc_az() * vz) / v_path * 3.6;
  double ax_mode = TUNE_AX_MODE, accel = 0;
  if (ax_mode == 1) accel = accel_body; else if (ax_mode == 2) accel = accel_path;
  if (ax_mode != ax_mode_last) { acc_smth = accel; acc_last = accel; ax_mode_last = ax_mode; }
  acc_smth = accel * passed / (T_FILT + passed) + acc_smth * T_FILT / (T_FILT + passed);
  acc_last = acc_smth;
  double channel_off = G(D_switchers_console_absu_speed_off);
  bool power = G(D_elec_bus36_volt_left) > 30 && G(D_elec_bus115_1_volt) > 110 && G(D_elec_bus27_volt_left) > 13 && G(D_absu_power_cc) > 0;
  double at_1_work = b2i(G(D_elec_bus27_volt_left) > 13 && channel_off != 1 && G(D_failures_absu_at1_fail) == 0);
  double at_2_work = b2i(G(D_elec_bus27_volt_right) > 13 && channel_off != -1 && G(D_failures_absu_at2_fail) == 0);
  bool prepare = G(D_switchers_console_absu_speed_prepare) == 1;
  double rud_now_1 = G(D_SC_engine_ENGN_thro_0), rud_now_2 = G(D_SC_engine_ENGN_thro_1), rud_now_3 = G(D_SC_engine_ENGN_thro_2);
  double rud_now = rud_now_1 + rud_now_2 + rud_now_3;
  double off1 = G(D_buttons_console_absu_throt_off_1), off2 = G(D_buttons_console_absu_throt_off_2), off3 = G(D_buttons_console_absu_throt_off_3);
  double rud_work_1 = 1 - off1, rud_work_2 = 1 - off2, rud_work_3 = 1 - off3;
  bool stu_pitch_ready = G(D_absu_pitch_main_mode) > 0 && G(D_switchers_console_absu_landing_on) == 1;
  bool stab_button = G(D_buttons_console_absu_stab_speed) == 1;
  bool lock_on = G(D_controlls_throttle_lock) > 0;
  double r1 = G(D_controlls_throttle_1), r2 = G(D_controlls_throttle_2), r3 = G(D_controlls_throttle_3);
  AT_mode = G(D_absu_stu_mode);
  if (power && !prepare && MASTER) { P(D_absu_at_fail_signal, 0); P(D_failures_absu_man_at, 0); P(D_failures_absu_at_blocked, 0); }
  double works = rud_work_1 + rud_work_2 + rud_work_3;
  if (!power) AT_mode = 0;
  else if (at_1_work + at_2_work == 0) AT_mode = -1;
  else if (prepare && (G(D_failures_absu_at_fail) > 0 || G(D_failures_absu_speed_fail) > 0)) AT_mode = 1;
  else if (prepare_counter < 1 && power) AT_mode = 1;
  else if (power && prepare && prepare_counter >= 1 && AT_mode == 1) AT_mode = 2;
  else if (power && prepare && works > 1 && stab_button && AT_mode == 2 && lock_on) { if (MASTER) P(D_failures_absu_at_blocked, 1); }
  else if (power && prepare && works > 1 && stab_button && AT_mode == 2 && stab_counter > 0.1 && r1 > 0.09 && r2 > 0.09 && r3 > 0.09) {
    AT_mode = 3; rud_last = rud_now; rud_last_1 = rud_now_1; rud_last_2 = rud_now_2; rud_last_3 = rud_now_3; stab_counter = 0;
  } else if (power && prepare && AT_mode == 3 && stu_pitch_ready && G(D_absu_pitch_sub_mode) == 6) {
    AT_mode = 4; rud_last = rud_now; rud_last_1 = rud_now_1; rud_last_2 = rud_now_2; rud_last_3 = rud_now_3; stab_counter = 0;
  } else if (works < 2 && AT_mode >= 3) { AT_mode = 2; stab_counter = 0; }
  else if ((rud_chng || lock_on) && AT_mode >= 3) { AT_mode = 2; stab_counter = 0; }
  else if (AT_mode == 4 && r1 > 0.98 * rud_work_1 && r2 > 0.98 * rud_work_2 && r3 > 0.98 * rud_work_3) { AT_mode = 2; stab_counter = 0; }
  else if (power && prepare && off1 + off2 + off3 == 2 && stab_button && AT_mode == 2 && stab_counter > 0.1) {
    if (MASTER) {
      P(D_lights_button_absu_stab_spd, 1);
      if (off1 > 0) P(D_lights_button_absu_thro1, 1);
      if (off2 > 0) P(D_lights_button_absu_thro2, 1);
      if (off3 > 0) P(D_lights_button_absu_thro3, 1);
    }
    stab_unpr = 1;
  }
  if (!lock_on && G(D_failures_absu_at_blocked) > 0 && MASTER) { P(D_failures_absu_at_blocked, 0); P(D_absu_at_fail_signal, 0); }
  if (stab_unpr == 1 && !stab_button && MASTER) {
    P(D_lights_button_absu_thro1, 0); P(D_lights_button_absu_thro2, 0); P(D_lights_button_absu_thro3, 0); P(D_lights_button_absu_stab_spd, 0);
    stab_unpr = 0;
  }
  if (!stab_button) stab_counter += passed;
  if (MASTER) P(D_absu_stu_mode, AT_mode);
  if (power && prepare) prepare_counter += passed; else prepare_counter = 0;
  if (prepare_counter > 1) prepare_counter = 1;
  if (AT_mode >= 3) {
    double dev = std::fmax(std::fmax(std::fabs(rud_last_1 - rud_now_1) * rud_work_1, std::fabs(rud_last_2 - rud_now_2) * rud_work_2),
                           std::fabs(rud_last_3 - rud_now_3) * rud_work_3);
    rud_chng = passed > 0 && dev > HW_OVERRIDE;
  } else { rud_last_1 = rud_now_1; rud_last_2 = rud_now_2; rud_last_3 = rud_now_3; rud_last = rud_now; rud_chng = false; }
  double IAS = G(D_gauges_speed_ias_left);
  marker_act_L = G(D_gauges_speed_ias_yellow_left); marker_act_R = G(D_gauges_speed_ias_yellow_right);
  double source = 1 - G(D_switchers_console_absu_speed_us_right_left);
  if (source == 1) IAS = G(D_gauges_speed_ias_right);
  IAS_smth += (IAS - IAS_smth) * passed * 2;
  double gain = TUNE_GAIN_TABLE == 0 ? INTERP(PD_gain_tbl, IAS * 1.885) : INTERP(PD_gain_tbl, IAS * 2.5 + 125);
  if (AT_mode != 3) lev_set = false;
  double wsum = (at_1_work + at_2_work) * 0.6;
  if (AT_mode == 1 || AT_mode == 2) {
    marker_act_L += (IAS_smth - marker_act_L) * passed * 2; marker_act_R += (IAS_smth - marker_act_R) * passed * 2;
    if (MASTER) { P(D_absu_rud_1_spd, 0); P(D_absu_rud_2_spd, 0); P(D_absu_rud_3_spd, 0); }
    spd_diff_ind_L -= spd_diff_ind_L * passed; spd_diff_ind_R -= spd_diff_ind_R * passed;
  } else if (AT_mode == 3) {
    double work_spd = 0, chg = G(D_switchers_console_absu_speed_change);
    if (source == 0) {
      marker_act_L += chg * passed * 4; marker_act_R += (IAS_smth - marker_act_R) * passed * 2;
      work_spd = marker_act_L; spd_diff_ind_L = IAS_smth - marker_act_L; spd_diff_ind_R -= spd_diff_ind_R * passed;
    } else {
      marker_act_R += chg * passed * 4; marker_act_L += (IAS_smth - marker_act_L) * passed * 2;
      work_spd = marker_act_R; spd_diff_ind_L -= spd_diff_ind_L * passed; spd_diff_ind_R = IAS_smth - marker_act_R;
    }
    double Pe = work_spd - IAS_smth;
    IAS_last = IAS_smth;
    double ias_kmh = IAS_smth * 2.5 + 125;
    double tas = std::fmax(tas_ref(), 50);
    double ratio = std::fmax(0.3, std::fmin(1.2, ias_kmh / 3.6 / tas));
    double rud_avg = (r1 + r2 + r3) / 3;
    if (!lev_set) { lev_d = rud_avg; lev_e = rud_avg; lev_set = true; at_acc = accel_path * ratio; }
    at_acc += (accel_path * ratio - at_acc) * passed / (T_ACC + passed);
    lev_d += (rud_avg - lev_d) * passed / (T_DEAD + passed);
    lev_e += (lev_d - lev_e) * passed / (T_ENG + passed);
    double acc_pred = at_acc + K_PRED * B_LEV * 3.6 * ratio * (rud_avg - lev_e);
    double main_rud_spd = clampv((K_E * Pe * 2.5 - K_A * acc_pred) * gain / 1.2, -0.3, 0.3);
    if (rud_avg > 0.95 && main_rud_spd > 0) main_rud_spd = 0;
    if (main_rud_spd < 0 && ((r1 < 0.15 && rud_work_1 == 1) || (r2 < 0.15 && rud_work_2 == 1) || (r3 < 0.15 && rud_work_3 == 1))) main_rud_spd = 0;
    double s1 = main_rud_spd * rnd_int(95, 105) * 0.01, s2 = main_rud_spd * rnd_int(95, 105) * 0.01, s3 = main_rud_spd * rnd_int(95, 105) * 0.01;
    if (MASTER) { P(D_absu_rud_1_spd, s1 * rud_work_1 * wsum); P(D_absu_rud_2_spd, s2 * rud_work_2 * wsum); P(D_absu_rud_3_spd, s3 * rud_work_3 * wsum); }
  } else if (AT_mode == 4) {
    marker_act_L += (IAS_smth - marker_act_L) * passed * 2; marker_act_R += (IAS_smth - marker_act_R) * passed * 2;
    if (MASTER) { P(D_absu_rud_1_spd, 0.3 * rud_work_1 * wsum); P(D_absu_rud_2_spd, 0.3 * rud_work_2 * wsum); P(D_absu_rud_3_spd, 0.3 * rud_work_3 * wsum); }
    spd_diff_ind_L -= spd_diff_ind_L * passed; spd_diff_ind_R -= spd_diff_ind_R * passed;
  } else {
    if (MASTER) { P(D_absu_rud_1_spd, 0); P(D_absu_rud_2_spd, 0); P(D_absu_rud_3_spd, 0); }
    spd_diff_ind_L -= spd_diff_ind_L * passed; spd_diff_ind_R -= spd_diff_ind_R * passed;
  }
  marker_act_L = clampv(marker_act_L, 0, 350); marker_act_R = clampv(marker_act_R, 0, 350);
  if (MASTER) {
    P(D_gauges_speed_ias_yellow_left, marker_act_L); P(D_gauges_speed_ias_yellow_right, marker_act_R);
    if (G(D_absu_toga_comm) == 1 && AT_mode != 4) { P(D_absu_rud_1_spd, -0.00001); P(D_absu_rud_2_spd, -0.00001); P(D_absu_rud_3_spd, -0.00001); }
    P(D_absu_at_dif_left, spd_diff_ind_L); P(D_absu_at_dif_right, spd_diff_ind_R);
    P(D_absu_at_power_cc, b2i(power && channel_off != 1) + b2i(power && channel_off != -1) * G(D_switchers_console_absu_speed_prepare));
  }
  (void)rud_last;
}
}}}
