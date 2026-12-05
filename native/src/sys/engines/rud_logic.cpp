// Tu-154M native: port of xp154 Custom Module/engines_system/rud_logic.lua (throttle levers incl. autothrottle /
// hardware pick-up, reverse levers, stop lever, KPP bleed valves, N2 PID governor, TU-154M-CE reference thrust model
// (FM_REFERENCE), thrust limits, idle stop, SC thrust outputs). Component 3 of engines_system (order 153).
// X-Plane sim datarefs / commands through sim() / sim_set() / on_sim_command(); xp154's "throttle_up/down" before-handler
// returns 1, so X-Plane's own action runs too: run_sim_default().
#include "eng_util.h"

namespace t154 { namespace rud_logic {
using namespace eu;

static const Pt n2_native_tbl[] = {{0, 0}, {20, 18}, {62.23, 60.5}, {81.78, 82.25}, {87.51, 86.75}, {89.89, 88.75},
                                   {94.55, 91.9}, {96.73, 94.0}, {99.30, 95.25}, {101, 98.5}, {200, 98.5}};
static double n2_native_to_real(double x) { return interpolate(n2_native_tbl, x); }
static const bool FM_REFERENCE = true, IDLE_CAL = true, TO_LAPSE = true;

static double ref_alt_m() {
  return sim("sim/flightmodel/position/elevation") +
         (29.92 - sim("sim/weather/region/sealevel_pressure_pas") / 3386.389) * 304.8;
}

// ---- REF (TU-154M-CE thrust reference) -----------------------------------------------------------------------------
static const Pt REF_fwd[] = {{-10000, 0.00}, {0.0, 0.16}, {0.5, 0.55}, {0.6, 0.637}, {0.65, 0.72}, {0.7, 0.805},
                             {0.8, 0.886}, {1.0, 0.995}, {1.1, 1.0}, {1.2, 1.2}, {100000, 1.3}};
static const Pt REF_rev[] = {{-10000, 0.04}, {0.0, 0.141}, {0.5, 0.141}, {0.6, 0.8}, {1.0, 0.8}, {100000, 0.8}};
static const Pt REF_rate[] = {{-10000, 10}, {-60, 10}, {0, 1}, {40, 0.4}, {60, 0.3}, {100000, 0.1}};
static double REF_blend, REF_tgt[3], REF_act[3], REF_thro[3], REF_tmax, REF_n2trim;
static const Pt IDLE_PTS[] = {{-10000, 0.0}, {0, 0.0}, {2500, 0.0}, {4000, 0.08}, {7500, 0.33}, {11000, 0.45}, {100000, 0.45}};
static const double IDLE_N2_MIN = 62.9, FWD_J = 0.25, FWD_V = 0.355;
static const Pt TO_LAPSE_TBL[] = {{-1, 0.978}, {0, 0.978}, {0.2, 0.915}, {0.3, 0.915}, {0.45, 1.0}, {5, 1.0}};

static double ref_line(double x, double x1, double y1, double x2, double y2) {
  if (x2 - x1 != 0) return (x - x1) * (y2 - y1) / (x2 - x1) + y1;
  return 0;
}
static double ref_fwd(double j, double lo) {
  const double f = interpolate(REF_fwd, j);
  if (!IDLE_CAL || lo >= 0.16 || j >= FWD_J) return f;
  return lo + (f - 0.16) * (FWD_V - lo) / (FWD_V - 0.16);
}
static double to_lapse_factor() {
  const double a = fmax2(fmax2(REF_act[0], REF_act[1]), REF_act[2]);
  const double w = fmax2(0, fmin2(1, (a - 0.80) / 0.15));
  if (w <= 0) return 1;
  const double m = sim("sim/cockpit2/gauges/indicators/mach_pilot");
  return 1 - w * (1 - interpolate(TO_LAPSE_TBL, m));
}

static void ref_thrust(double passed, double alt_m, double oat, bool rev_L, bool rev_R, double j1, double j2, double j3,
                       bool locked) {
  const double alt = fmax2(0, fmin2(11000, alt_m));
  double stop_air = IDLE_CAL ? interpolate(IDLE_PTS, alt) : ref_line(alt, 0, 0.20, 11000, 0.45);
  const double stop_test = get(D_tune_idle_stop_test);
  const double on_ground = sim("sim/flightmodel/failures/onground_any");
  if (IDLE_CAL) {
    double n2 = 200;
    const double a = sim("sim/flightmodel2/engines/N2_percent", 0), b = sim("sim/flightmodel2/engines/N2_percent", 1),
                 c = sim("sim/flightmodel2/engines/N2_percent", 2);
    if (a > 50 && a < n2) n2 = a;
    if (b > 50 && b < n2) n2 = b;
    if (c > 50 && c < n2) n2 = c;
    if (n2 < 200 && on_ground == 0) REF_n2trim = fmax2(0, fmin2(0.16, REF_n2trim + (IDLE_N2_MIN - n2) * 0.006 * passed));
    else REF_n2trim = fmax2(0, REF_n2trim - 0.02 * passed);
    stop_air = fmax2(stop_air, REF_n2trim);
  }
  if (stop_test >= 0) stop_air = fmin2(1, stop_test);
  const double tgt = on_ground == 1 ? 0 : 1;
  REF_blend = REF_blend + (tgt - REF_blend) * fmin2(1, passed * 0.2);
  const double idle_out = 0.16 + (stop_air - 0.16) * REF_blend;
  put(D_engines_idle_stop, idle_out);
  double v[3];
  v[0] = rev_L ? interpolate(REF_rev, j1) : fmax2(idle_out, ref_fwd(j1, idle_out));
  v[1] = (rev_L || rev_R) ? idle_out : fmax2(idle_out, ref_fwd(j2, idle_out));
  v[2] = rev_R ? interpolate(REF_rev, j3) : fmax2(idle_out, ref_fwd(j3, idle_out));
  const double fails[3] = {sim("sim/operation/failures/rel_comsta0"), sim("sim/operation/failures/rel_comsta1"),
                           sim("sim/operation/failures/rel_comsta2")};
  const double rate = fmax2(0.5, fmin2(1.1, interpolate(REF_rate, oat)));
  for (int i = 0; i < 3; i++) {
    double mn = 0.02, mx = 1;
    if (fails[i] == 6) { mn = 0; mx = 0.05; }
    if (!locked) REF_tgt[i] = mn + (mx - mn) * v[i];
    const double t = REF_tgt[i];
    double r = rate;
    if (t < REF_act[i]) r = r * 1.6;
    REF_act[i] = REF_act[i] + (t - REF_act[i]) * fmin2(1, passed * r);
    REF_thro[i] = ref_line(alt, 0, REF_act[i], 11000, ref_line(REF_act[i], 0, 0, 1, 1.1));
  }
  REF_tmax = 102970 * 1.118 * ref_line(alt, 0, 1, 11000, 1.05);
  if (TO_LAPSE) REF_tmax = REF_tmax * to_lapse_factor();
}

// ---- module state --------------------------------------------------------------------------------------------------
static double corr_temp, mach_corr, kpp_[3], kvd_prev[3], min_idle, contr[3], i_kvd[3], n2_tgt[3], n2_[3];
static const Pt kpp_table[] = {{-1, 0}, {0, 0}, {50, 0.0}, {55.5, 0.0}, {74.5, -0.1}, {200, -0.1}};
static const Pt kpp_idle_corr_table[] = {{-1000, 1.2}, {0, 1.2}, {4, 0.0}, {100, 0.0}};
static const Pt ISA_table[] = {{-2, 15}, {0, 15}, {0.5, 11.8}, {1, 8.5}, {1.5, 5.3}, {2, 2}, {2.5, -1.2}, {3, -4.5},
                               {3.5, -7.7}, {4, -11}, {4.5, -14.2}, {5, -17.5}, {5.5, -20.7}, {6, -24}, {6.5, -27.2},
                               {7, -30.5}, {7.5, -33.7}, {8, -37}, {8.5, -40.2}, {9, -43.5}, {9.5, -46.7}, {10, -50},
                               {10.5, -53.2}, {11, -56.5}, {11.5, -56.5}, {12, -56.5}, {15, -56.5}};
static const Pt reverse_table[] = {{-10000, 0.04}, {0.0, 0.49}, {1.0, 0.85}, {100000, 0.85}};
static const Pt M_thrust_alt_tbl[] = {{-10, 0.970}, {0, 0.970}, {2.6, 0.984}, {5, 0.981}, {7, 0.991}, {8.8, 1.008},
                                      {10, 0.959}, {11.1, 0.926}, {20, 0.926}};
static const Pt idle_rat_tbl[] = {{-10000, 0.3}, {3, 0.3}, {8, 0.86}, {100, 0.86}};

static double thro_anim[3], thro_1_pos_ENG, thro_3_pos_ENG, rev_L_pos, rev_R_pos;
static double joy_pos_last[3], virtual_rud_act[3], joy_rud_pos[3];
static const double PICK_NEAR = 0.03, PICK_MOVE = 0.10;
static bool hw_pick[3], at_had[3], kbd_take;
static double hw_ref[3];
static double rud_lim;
static const double ACC_GND_LOW = 0.12, ACC_GND_HIGH = 0.20, ACC_FLT_LOW = 0.25, ACC_FLT_HIGH = 0.40, DEC_RATE = 0.60;
static const double D_FADE_LO = 3, D_FADE_HI = 7;
static int bp_connected_id, crew_active_id;
static const D kTroComm[3] = {D_SC_engine_ENGN_thro_0, D_SC_engine_ENGN_thro_1, D_SC_engine_ENGN_thro_2};

// xp154 rud_lever(): autothrottle drive vs hardware lever pick-up
static double rud_lever(int i, double pos, double spd, double joy, double joy_last, bool at_on, double passed) {
  if (spd != 0 || at_on) {
    if (!at_had[i]) { hw_ref[i] = joy; at_had[i] = true; log("rud: engine %d lever driven by ABSU (spd %.3f, at %d, lever %.3f)", i + 1, spd, (int)at_on, pos); }
    hw_pick[i] = false;
    return pos + spd * passed;
  }
  at_had[i] = false;
  if (kbd_take) hw_pick[i] = true;
  // MSFS (02/12 night): the hardware lever is unknown until its first axis event, which can come long after load (one
  // jitter event at 64 % after the EFB "Ready" start -> 65 % thrust, brakes off, aircraft rolled). The first value seen
  // only becomes the reference; the lever is taken when it is near the cockpit lever or moved PICK_MOVE away from it.
  if (std::isnan(hw_ref[i]) && std::fabs(joy - joy_last) > 0.001) hw_ref[i] = joy;
  if (!hw_pick[i] && !std::isnan(hw_ref[i]) && (std::fabs(joy - pos) < PICK_NEAR || std::fabs(joy - hw_ref[i]) > PICK_MOVE)) {
    hw_pick[i] = true;
    log("rud: engine %d hardware lever taken (joy %.3f, lever %.3f, ref %.3f%s)", i + 1, joy, pos, hw_ref[i], kbd_take ? ", key" : "");
    return joy;
  }
  if (hw_pick[i] && std::fabs(joy - joy_last) > 0.001) return joy;
  return pos;
}

static void thr_cmd_before(Phase ph, void *ud) {
  if (ph == BEGIN || ph == CONTINUE) {
    if (!(hw_pick[0] && hw_pick[1] && hw_pick[2]))
      for (int i = 0; i < 3; i++) sim_set("sim/flightmodel/engine/ENGN_thro", joy_rud_pos[i], i);
    kbd_take = true;
  }
  run_sim_default((const char *)ud, ph);   // xp154 handler returns 1: X-Plane's throttle command runs as well
}

static double n2_from_uprt(double v, double ct, double delta_idle) {
  const double delta = delta_idle * (1 - fmin2(0.3, v) / 0.3);
  return 5.55591102513438954702e+01 + delta + 7.99028629407774815263e+01 * v + 2.09369633330851222588e-03 * (ct + 5) -
         6.63522155383856784283e+01 * std::pow(v, 2) + 3.53168063572906976155e-01 * v * (ct + 5) -
         1.97333333333351659843e-05 * std::pow((ct + 5), 2) + 2.52813221631643436638e+01 * std::pow(v, 3) -
         2.39783522205208154965e-01 * std::pow(v, 2) * (ct + 5) - 2.96799999999976260329e-04 * v * std::pow((ct + 5), 2);
}

static double d_fade(double err) {
  const double e = std::fabs(err);
  if (e <= D_FADE_LO) return 1;
  if (e >= D_FADE_HI) return 0;
  return 1 - (e - D_FADE_LO) / (D_FADE_HI - D_FADE_LO);
}
static double get_rud_lim(double kvd) { return kvd < 72 ? 0.15 : 0.30; }

static void init() {
  bp_connected_id = dyn("bp/connected", 'i');             // Tug plugin (X-Plane plugin): absent = 0
  crew_active_id = dyn("crewsc/control/active", 'i');    // CrewSC plugin: absent = 0
  REF_blend = sim("sim/flightmodel/failures/onground_any") == 1 ? 0 : 1;
  for (int i = 0; i < 3; i++) REF_tgt[i] = REF_act[i] = REF_thro[i] = 0.02;
  REF_tmax = 102970 * 1.118;
  REF_n2trim = 0;
  corr_temp = -3; mach_corr = 1;
  kpp_[0] = get(D_engine_kpp1); kpp_[1] = get(D_engine_kpp2); kpp_[2] = get(D_engine_kpp3);
  for (int i = 0; i < 3; i++) {
    kvd_prev[i] = 0; contr[i] = 0; i_kvd[i] = 0; n2_tgt[i] = 55; n2_[i] = 55; thro_anim[i] = 0;
    joy_pos_last[i] = get(kTroComm[i]);
    virtual_rud_act[i] = 0.02;
    joy_rud_pos[i] = get(kTroComm[i]);
    hw_pick[i] = false; hw_ref[i] = NAN; at_had[i] = false;   // MSFS: lever unknown until it moves (see rud_lever)
  }
  min_idle = 0;
  thro_1_pos_ENG = thro_3_pos_ENG = rev_L_pos = rev_R_pos = 0;
  kbd_take = false;
  rud_lim = 0.15;
  if (get(D_tu154b2_crew_ismaster) != 1) {
    on_sim_command("sim/engines/throttle_up", thr_cmd_before, (void *)"sim/engines/throttle_up");
    on_sim_command("sim/engines/throttle_down", thr_cmd_before, (void *)"sim/engines/throttle_down");
  }
  // xp154 onModuleInit
  sim_set("sim/operation/override/override_throttles", 1);
  sim_set("sim/operation/override/override_FADEC", FM_REFERENCE ? 0 : 1);
}

static void update() {
  // engine_smoke_update(): SMOKE_ENABLED = false in xp154 -> nothing
  const double eng_rt[3] = {get(D_SC_engine_rt_red1), get(D_SC_engine_rt_red2), get(D_SC_engine_rt_red3)};
  const double passed = get(D_time_frame_time);
  const double stop_lever = get(D_controlls_throttle_lock);
  const bool kp_fail[3] = {get(D_failures_kpp_1_fail) > 0, get(D_failures_kpp_2_fail) > 0, get(D_failures_kpp_3_fail) > 0};
  const bool rev_L = sim("sim/flightmodel/engine/ENGN_propmode", 0) == 3;
  const bool rev_R = sim("sim/flightmodel/engine/ENGN_propmode", 2) == 3;
  double alt_baro = sim("sim/flightmodel2/position/pressure_altitude") / 3.28084;
  if (alt_baro > 12000) alt_baro = 12000;
  const double oat = sim("sim/weather/temperature_ambient_c");
  const double d_isa = oat - interpolate(ISA_table, alt_baro / 1000);
  const double rud_spd[3] = {get(D_absu_rud_1_spd), get(D_absu_rud_2_spd), get(D_absu_rud_3_spd)};
  const double joy_pos[3] = {get(D_SC_engine_ENGN_thro_0), get(D_SC_engine_ENGN_thro_1) * (1 - b2i(rev_L)) * (1 - b2i(rev_R)),
                             get(D_SC_engine_ENGN_thro_2)};
  if (hw_throttle_key_take()) kbd_take = true;   // 03/12: discrete MSFS throttle key = take the levers (fns.cpp)
  if (stop_lever < 0.2) {
    const bool at_on = get(D_absu_stu_mode) >= 3;
    for (int i = 0; i < 3; i++) joy_rud_pos[i] = rud_lever(i, joy_rud_pos[i], rud_spd[i], joy_pos[i], joy_pos_last[i], at_on, passed);
    kbd_take = false;
  }
  for (int i = 0; i < 3; i++)
    if (std::fabs(joy_pos_last[i] - joy_pos[i]) > 0.001) joy_pos_last[i] = joy_pos[i];
  for (int i = 0; i < 3; i++) {
    if (joy_rud_pos[i] > 1) joy_rud_pos[i] = 1;
    else if (joy_rud_pos[i] < 0) joy_rud_pos[i] = 0;
  }
  double kvdn[3], kvd[3];
  for (int i = 0; i < 3; i++) {
    kvdn[i] = sim("sim/flightmodel2/engines/N2_percent", i);
    kvd[i] = n2_native_to_real(kvdn[i]);
  }
  double temp = oat;
  const double press = sim("sim/weather/rho") * 287 * (temp + 273) / 133.3;
  temp = temp + (760 - press) / 40 * 6.5 - 4.5;
  if (temp > 0 || alt_baro > 4000) corr_temp = 0;
  else corr_temp = temp;
  const double mid_idle_isa_corr = 0.12 * d_isa;
  min_idle = fmax2(60.5, 1.59090909091e+00 * alt_baro / 1000 + 6.05000000000e+01 + mid_idle_isa_corr);
  const double kpp_idle_corr = interpolate(kpp_idle_corr_table, 73 - min_idle);
  const double thr_max = fmin2(97.5, 97.5 - b2i(alt_baro < 4000) * (30 - temp - 4.5) * 0.1411);
  const double thr_max1 = thr_max;

  static const double kUp[3] = {74.6, 74.1, 74.55}, kDn[3] = {73, 73.5, 73.8};
  for (int i = 0; i < 3; i++) {
    if (kvd[i] > kUp[i] && kpp_[i] > 0 && !kp_fail[i]) {
      kpp_[i] = kpp_[i] - passed;
      if (kpp_[i] < 0) kpp_[i] = 0;
    } else if (kvd[i] < kDn[i] && kpp_[i] < 1) {
      kpp_[i] = kpp_[i] + passed;
      if (kpp_[i] > 1) kpp_[i] = 1;
    }
  }
  double kpp_corr[3], low_corr[3];
  for (int i = 0; i < 3; i++) {
    kpp_corr[i] = 1 + interpolate(kpp_table, kvd[i]) * kpp_[i];
    low_corr[i] = -4.63359148458209409746e-05 * std::pow(kvd[i], 3) + 1.02922062449861389383e-02 * std::pow(kvd[i], 2) -
                  7.49400726146798312755e-01 * kvd[i] + 1.87922209831368292043e+01;
    if (kvd[i] <= 55 || kvd[i] >= 83) low_corr[i] = 1;
  }
  const double k_p = 0.5 * 0.45, k_d = 10 * 0.03, k_i = 0.01 * 0.001;
  const double nom_rpm = n2_from_uprt(0.89, corr_temp, 0);
  double shift_2 = -2.06867257022685768764e-01 * std::pow(virtual_rud_act[1], 3) +
                   3.94331203513414607631e-01 * std::pow(virtual_rud_act[1], 2) -
                   1.87463946490728866623e-01 * virtual_rud_act[1] + 1.57562652318455550893e-16;
  double shift_3 = -2.06867257022685768764e-01 * std::pow(virtual_rud_act[2], 3) +
                   3.94331203513414607631e-01 * std::pow(virtual_rud_act[2], 2) -
                   1.87463946490728866623e-01 * virtual_rud_act[2] + 1.57562652318455550893e-16;
  if (get(D_engines_thro_spread) > 1) put(D_engines_thro_spread, 1);
  else if (get(D_engines_thro_spread) < 0) put(D_engines_thro_spread, 0);
  const double spread_coeff = get(D_engines_thro_spread) * 3;
  shift_2 = shift_2 * spread_coeff;
  shift_3 = shift_3 * spread_coeff / 2;
  const double vr[3] = {virtual_rud_act[0], virtual_rud_act[1] + shift_2, virtual_rud_act[2] + shift_3};
  const double didle[3] = {-spread_coeff / 2, -spread_coeff / 3, -spread_coeff};
  for (int i = 0; i < 3; i++) {
    if (vr[i] <= 0.89) {
      n2_tgt[i] = n2_from_uprt(vr[i], corr_temp, didle[i]);
      n2_[i] = n2_tgt[i];
    } else {
      n2_[i] = nom_rpm + (thr_max1 - nom_rpm) * (vr[i] - 0.89) / 0.11;
    }
  }
  for (int i = 0; i < 3; i++) n2_[i] = fmax2(min_idle + kpp_idle_corr * kpp_[i], n2_[i]);
  for (int i = 0; i < 3; i++) n2_[i] = n2_[i] - eng_rt[i] * 60;
  double p_kvd[3], d_kvd[3] = {0, 0, 0};
  for (int i = 0; i < 3; i++) p_kvd[i] = n2_[i] - kvd[i];
  for (int i = 0; i < 3; i++) i_kvd[i] = i_kvd[i] + p_kvd[i] * passed;
  for (int i = 0; i < 3; i++) {
    if (i_kvd[i] > 1) i_kvd[i] = 1;
    else if (i_kvd[i] < -1) i_kvd[i] = -1;
  }
  if (passed != 0)
    for (int i = 0; i < 3; i++) d_kvd[i] = (kvd[i] - kvd_prev[i]) / passed;
  for (int i = 0; i < 3; i++) d_kvd[i] = d_kvd[i] * d_fade(p_kvd[i]);
  const double lo_lim[3] = {95, 94.75, 94.9};
  static const D kLow[3] = {D_gauges_engine_rpm_low_1, D_gauges_engine_rpm_low_2, D_gauges_engine_rpm_low_3};
  double cs[3];
  for (int i = 0; i < 3; i++) cs[i] = p_kvd[i] * k_p - k_d * d_kvd[i] + i_kvd[i] * k_i - fmax2(0, get(kLow[i]) - lo_lim[i]);
  rud_lim = get_rud_lim(kvd[0]);
  const double sdiv[3] = {spread_coeff / 2, spread_coeff / 3, spread_coeff};
  double idle_lim[3];
  for (int i = 0; i < 3; i++) {
    idle_lim[i] = 2 * b2i(kvdn[i] > 55.5 - sdiv[i] - 1.3);
    if (kvdn[i] < 55.5 - sdiv[i] - idle_lim[i]) cs[i] = -rud_lim;
  }
  for (int i = 0; i < 3; i++)
    if (kvd[i] < min_idle) cs[i] = fmin2(cs[i], rud_lim / (1 + alt_baro / 2000));
  const bool gnd = sim("sim/flightmodel/failures/onground_any") == 1;
  for (int i = 0; i < 3; i++) {
    double up;
    if (kvd[i] < min_idle) up = get_rud_lim(kvd[i]);
    else if (gnd) up = kvd[i] < 72 ? ACC_GND_LOW : ACC_GND_HIGH;
    else up = kvd[i] < 72 ? ACC_FLT_LOW : ACC_FLT_HIGH;
    if (cs[i] > up) cs[i] = up;
  }
  for (int i = 0; i < 3; i++)
    if (cs[i] < -DEC_RATE) cs[i] = -DEC_RATE;
  for (int i = 0; i < 3; i++) kvd_prev[i] = kvd[i];

  if (stop_lever < 0.2) {
    for (int i = 0; i < 3; i++) thro_anim[i] = joy_rud_pos[i];
    if (rev_L) {
      thro_1_pos_ENG = -interpolate(reverse_table, joy_rud_pos[0]) * 0.4;
      rev_L_pos = -thro_1_pos_ENG * 2.5;
    } else {
      thro_1_pos_ENG = joy_rud_pos[0];
      rev_L_pos = 0;
    }
    if (rev_R) {
      thro_3_pos_ENG = -interpolate(reverse_table, joy_rud_pos[2]) * 0.4;
      rev_R_pos = -thro_3_pos_ENG * 2.5;
    } else {
      thro_3_pos_ENG = joy_rud_pos[2];
      rev_R_pos = 0;
    }
  }
  virtual_rud_act[0] = joy_rud_pos[0] * (1 - 0.25 * b2i(rev_L));
  virtual_rud_act[1] = joy_rud_pos[1];
  virtual_rud_act[2] = joy_rud_pos[2] * (1 - 0.25 * b2i(rev_R));
  for (int i = 0; i < 3; i++) {
    contr[i] = contr[i] + cs[i] * passed;
    if (contr[i] < 0) contr[i] = 0;
    else if (contr[i] > 1) contr[i] = 1;
  }
  if (FM_REFERENCE) {
    ref_thrust(passed, ref_alt_m(), oat, rev_L, rev_R, joy_rud_pos[0], joy_rud_pos[1], joy_rud_pos[2], stop_lever >= 0.2);
    for (int i = 0; i < 3; i++) contr[i] = REF_thro[i];
  }

  const bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  if (MASTER) {
    put(D_SC_engine_nk8_kvd1, kvd[0]);
    put(D_SC_engine_nk8_kvd2, kvd[1]);
    put(D_SC_engine_nk8_kvd3, kvd[2]);
    put(D_controlls_throttle_1, thro_anim[0] * (1 - b2i(rev_L)));
    put(D_controlls_throttle_2, thro_anim[1]);
    put(D_controlls_throttle_3, thro_anim[2] * (1 - b2i(rev_R)));
    put(D_controlls_throttle_1_ENG, thro_1_pos_ENG);
    put(D_controlls_throttle_2_ENG, thro_anim[1]);
    put(D_controlls_throttle_3_ENG, thro_3_pos_ENG);
    put(D_controlls_throttle_lock, stop_lever);
    put(D_controlls_revers_L, rev_L_pos);
    put(D_controlls_revers_R, rev_R_pos);
    put(D_engine_kpp1, kpp_[0]);
    put(D_engine_kpp2, kpp_[1]);
    put(D_engine_kpp3, kpp_[2]);
    for (int i = 0; i < 3; i++)
      sim_set("sim/flightmodel/engine/ENGN_thro_use", kvdn[i] < 54.2 - idle_lim[i] ? 0 : contr[i], i);
    put(D_engines_flight_idle, min_idle);
    put(D_tu154b2_engine_max_KVD, thr_max);
    put(D_tu154b2_engine_nom_KVD, nom_rpm);
    sim_set("sim/operation/failures/rel_revloc1", 6);
    sim_set("sim/operation/failures/rel_revers1", 6);
    const double mach = sim("sim/cockpit2/gauges/indicators/mach_pilot");
    const double isa_corr = 2.3983880284e-05 * std::pow(d_isa, 2) - 6.0735439748e-03 * d_isa + 9.9799650000e-01;
    if (mach > 0.8) mach_corr = fmin2(-16.37 * std::pow(mach, 2) + 31.55 * mach - 13.76, 1.26);
    const double ak = alt_baro / 1000;
    const double alt_corr = 1.00943185601002083374e+00 + 2.17077353169746432859e-02 * ak + 1.60251757334447381131e-02 * mach +
                            6.38370262726087930177e-03 * std::pow(ak, 2) + 3.38232763963872695712e-02 * ak * mach -
                            1.85057468238811667627e-01 * std::pow(mach, 2) - 8.65832042503102681553e-04 * std::pow(ak, 3) +
                            3.02859551021578696575e-03 * std::pow(ak, 2) * mach - 1.40241084927201324628e-02 * ak * std::pow(mach, 2) +
                            2.70879760642303218997e-05 * std::pow(ak, 4) - 5.91704912403564348145e-05 * std::pow(ak, 3) * mach -
                            6.33359617173550443724e-04 * std::pow(ak, 2) * std::pow(mach, 2);
    const double bleed_loss_coef = 0.015;
    const double bl[3] = {bleed_loss_coef * (1 - get(D_bleedair_eng_1_bleed) / 440),
                          bleed_loss_coef * (1 - get(D_bleedair_eng_2_bleed) / 440),
                          bleed_loss_coef * (1 - get(D_bleedair_eng_3_bleed) / 440)};
    const double climb_corr = interpolate(M_thrust_alt_tbl, ak);
    const double idle_rt = interpolate(idle_rat_tbl, ak);
    const bool pbConnect = get((D)bp_connected_id) == 1;
    const double push = pbConnect ? 1 - 0.7 : 1;
    const double ice[3] = {1 - sim("sim/flightmodel/failures/inlet_ice_per_engine", 0) * 0.4,
                           1 - sim("sim/flightmodel/failures/inlet_ice_per_engine", 1) * 0.3,
                           1 - sim("sim/flightmodel/failures/inlet_ice_per_engine", 2) * 0.4};
    if (!FM_REFERENCE) {
      sim_set("sim/aircraft2/engine/high_idle_ratio", idle_rt);
      sim_set("sim/aircraft2/engine/low_idle_ratio", idle_rt);
    }
    if (FM_REFERENCE) {
      const double tm = REF_tmax * push;
      sim_set("sim/aircraft/engine/acf_tmax", tm);
      for (int i = 0; i < 3; i++) sim_set("sim/aircraft/engine/acf_tmax_per_engine", tm, i);
    } else {
      for (int i = 0; i < 3; i++)
        sim_set("sim/aircraft/engine/acf_tmax_per_engine",
                105371.0 * alt_corr * kpp_corr[i] * (climb_corr + bl[i]) * isa_corr * low_corr[i] * push * ice[i], i);
    }
    put(D_engines_d_isa_temp, d_isa);
    put(D_SC_thrust_1, sim("sim/cockpit2/engine/indicators/thrust_dry_n", 0));
    put(D_SC_thrust_2, sim("sim/cockpit2/engine/indicators/thrust_dry_n", 1));
    put(D_SC_thrust_3, sim("sim/cockpit2/engine/indicators/thrust_dry_n", 2));
  } else {
    if (!(get((D)crew_active_id) == 1) && get(D_tu154b2_crew_hascontrol_1) == 2)
      for (int i = 0; i < 3; i++)
        sim_set("sim/flightmodel/engine/ENGN_thro_use", kvdn[i] < 54.2 - idle_lim[i] ? 0 : contr[i], i);
  }
}

}}  // namespace t154::rud_logic

T154_SYSTEM(rud_logic, 153, ::t154::rud_logic::init, ::t154::rud_logic::update)
