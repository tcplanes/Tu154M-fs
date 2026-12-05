// Tu-154M native, INST: port of xp154 main_panel/absu/absu_controls.lua (ABSU control laws).
//   Pitch sub-modes: STAB, V, M, H (H v8: true VS from tilt-corrected local velocity, adaptive gain), glideslope,
//   go-around.
//   Roll sub-modes: STAB, ZK, NVU (KLN; UNS leg tracker plus X-Plane FD/GPSS bank; GNS430; GTN750), VOR AZ1/AZ2, LOC.
//   Also: yaw damper, pitch-trim follow-up, flight-director bars and flags.
// The xp154 logic is flight-verified, so numbers and order are kept 1:1.
// Lua notes:
//   - The local stubs pitch_holder / roll_holder / yaw_holder are re-bound further down the xp154 file
//     (function x() on a local that is in scope assigns that local), so the real holders run.
//   - The Lua globals thet_azp, thet_gs and I_M start as nil but are always assigned before they are read -> 0.
#include "../inst/inst.h"
#include "../../core/logx.h"
#include "absu_fms.h"
namespace t154 { namespace absu {
static FmsHooks g_fms = {nullptr, nullptr, nullptr};
void set_fms_hooks(const FmsHooks &h) { g_fms = h; }
int fms_count() { return g_fms.count ? g_fms.count() : -1; }
int fms_destination() { return g_fms.destination ? g_fms.destination() : -1; }
bool fms_entry(int i, double &lat, double &lon) { return g_fms.entry ? g_fms.entry(i, lat, lon) : false; }
namespace controls {
using namespace ::t154::inst;
static const SimRef uns_dist_to_wpt = XP("sim/cockpit2/radios/indicators/gps_dme_distance_nm"),
  roll_rate = XP("sim/flightmodel/position/P"), pitch_rate = XP("sim/flightmodel/position/Q"), yaw_rate = XP("sim/flightmodel/position/R"),
  ias = XP("sim/cockpit2/gauges/indicators/airspeed_kts_stby"),
  gps_course_degtm = XP("sim/cockpit/radios/gps_course_degtm"), gps_hdef_dot = XP("sim/cockpit/radios/gps_hdef_dot"),
  lat = XP("sim/flightmodel/position/latitude"), lon = XP("sim/flightmodel/position/longitude"),
  gs = XP("sim/flightmodel/position/groundspeed"), mag_psi = XP("sim/flightmodel/position/mag_psi"),
  true_psi = XP("sim/flightmodel/position/psi"), gps_trk = XP("sim/cockpit2/gauges/indicators/ground_track_mag_pilot"),
  gear1 = XPI("sim/aircraft/parts/acf_gear_deploy", 0), gear2 = XPI("sim/aircraft/parts/acf_gear_deploy", 1),
  gear3 = XPI("sim/aircraft/parts/acf_gear_deploy", 2), flap_inn_L = XP("sim/flightmodel/controls/wing1l_fla1def"),
  flap_inn_R = XP("sim/flightmodel/controls/wing1r_fla1def"), outer_marker = XP("sim/cockpit/misc/outer_marker_lit"),
  gps_dot = XP("sim/cockpit/radios/gps_hdef_nm_per_dot"), v_left = XP("sim/cockpit2/gauges/indicators/airspeed_kts_stby"),
  v_right = XP("sim/cockpit2/gauges/indicators/airspeed_kts_copilot"), p_stat = XP("sim/weather/aircraft/barometer_current_pas"),
  xp_fd_mode = XP("sim/cockpit2/autopilot/flight_director_mode"), xp_gpss_status = XP("sim/cockpit2/autopilot/gpss_status"),
  xp_fd_roll = XP("sim/cockpit2/autopilot/flight_director_roll_deg"),
  lx = XP("sim/flightmodel/position/local_x"), ly = XP("sim/flightmodel/position/local_y"), lz = XP("sim/flightmodel/position/local_z"),
  lvx = XP("sim/flightmodel/position/local_vx"), lvy = XP("sim/flightmodel/position/local_vy"), lvz = XP("sim/flightmodel/position/local_vz"),
  tas_ref = XP("sim/flightmodel/position/true_airspeed");
static D kKlnCourse, kKlnDev;
static const double R2D = 57.29577951308232, D2R = 0.017453292519943295;

// ABSU_TRIM (pitch-trim follow-up); Lua nil fields -> *_set flags
struct Trim { double dir, I; bool t0_set; double t0, KI, ON, OFF, carry, bump_n; bool pn_set; double pn_last; bool sm_set; double sm_last; bool fam_last; };
static Trim TR;
static void trim_reset() { TR.t0_set = false; TR.I = 0; TR.dir = 0; TR.carry = 0; TR.pn_set = false; TR.sm_set = false; }
// ABSU_H (H v8)
struct HHold {
  double KC, KH, ALIM, VZL, KG, KGI, TP, KIH, EI, IHL, HG, KD, GCT, IASR, QMIN, GQA, GNR, GWIN, GDROP, GKMIN, GHOLD, GREC, GCALM;
  double pf, alt_f, h; bool vzc_set; double vzc, ref, ih; bool th_set; double th_prev, th_off;
  double ka, gsg, gt, glast, ghold;
  enum { NREV = 4096 }; double grev[NREV]; int ghead, gn;   // pitch-rate reversal times (Lua list), ring buffer, no allocation
};
static HHold HH;
// xp154 (X-Plane): local_v* are in the flat OpenGL frame of the scenery reference point, so the true vertical speed is the
// velocity projected on the earth radius through the aircraft. MSFS (03/12): VELOCITY WORLD X/Y/Z are already in the
// local level frame at the aircraft (Y = true vertical), while local_x/z are a flat projection around the FIRST position
// (fns.cpp world_to_local): the xp154 projection then adds v_h * dist / R, e.g. 230 m/s * 200 km / 6371 km = 7 m/s of
// false climb -> ALT HOLD settles ~50 m off and drifts with distance flown. Use VELOCITY WORLD Y directly.
static double ABSU_H_vs() {
  (void)lx; (void)ly; (void)lz; (void)lvx; (void)lvz;
  return lvy();
}
static double GTN_turn_dir, GTN_trim, GTN_prev_trk, GTN_trk_rate, GTN_prev_roll, GTN_roll_rate;
static double pitch_base, flaps_prev, flap_timer, theta_dop, pitch_whl_last, PU_pitch, V_stab, V_smth, V_last, M_stab, M_smth, M_last, H_stab;
static double course_stab_timer, course_stab_act, nvu_z_last, kln_frame_timer, kln_Z_last, kln_spd, vor_slip_act, roll_need, pitch_show, roll_show;
static double absu_roll_damp, absu_roll_gain, roll_W_prev, absu_yaw_damp, yaw_W_prev, pitch_submode_prev, gs_caught, cmd_GA, pitch_base_GA, V_GA;
static double pitch_GA_prev, pitch_GA_PI, gps_course_prev, cmd_GA_needle, roll_submode_prev, dev_last, dev_last2, gliss_dev, gliss_dev2;
static double gliss_dev_last, gliss_dev_last2, azp_feedback, loc_dev, loc_dev2, thet_gs_last, thet_hp, elev_cmd_gs, p_s, airspeed, rv_switch;
static double roll_res_need, yaw_res_need, thet_azp, I_M, flaps;
static bool gear_down, MASTER;
// UNS globals (absu_uns_*)
static bool uns_course_set; static double uns_course_smooth, uns_z_smooth; static bool uns_last_dist_set; static double uns_last_dist;
static bool leg_idx_set; static int leg_idx, leg_n_prev; static double leg_bad_time; static bool leg_printed;
static const double leg_bank = 22, leg_rollin = 5, leg_dtk_tol = 10;
static const bool fd_enable = true; static bool fd_owned; static double fd_unused, fd_cmd_t;

static double wrap180(double a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
static bool wpt(int i, double &la, double &lo) {
  if (!fms_entry(i, la, lo)) return false;
  return !(la == 0 && lo == 0);
}
static void gc(double la1, double lo1, double la2, double lo2, double &d, double &c) {
  double p1 = la1 * D2R, p2 = la2 * D2R, dl = (lo2 - lo1) * D2R;
  double a = std::pow(std::sin((p2 - p1) / 2), 2) + std::cos(p1) * std::cos(p2) * std::pow(std::sin(dl / 2), 2);
  d = 2 * 6371000 * std::asin(std::fmin(1, std::sqrt(a)));
  c = std::atan2(std::sin(dl) * std::cos(p2), std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl)) * R2D;
  if (c < 0) c += 360;
}
static bool leg_track(double raw_course, double passed, double &dtk_out, double &xtk_out) {   // false = nil
  int n = fms_count(), xd = fms_destination();
  if (n < 0 || xd < 0 || n < 2) return false;
  int last = n;
  { double a, b; if (wpt(0, a, b)) last = n - 1; }
  if (!leg_printed) { log("ABSU UNS leg tracker: entries=%d dest_index=%d last_index=%d", n, xd, last); leg_printed = true; }
  if (n != leg_n_prev || !leg_idx_set || (leg_idx != xd && leg_idx != xd + 1)) { leg_idx = xd; leg_idx_set = true; }
  leg_n_prev = n;
  double pla = lat(), plo = lon();
  double magoff = wrap180(mag_psi() - true_psi());
  double xla = 0, xlo = 0, bla = 0, blo = 0;
  bool hx = wpt(xd - 1, xla, xlo), hb = wpt(xd, bla, blo);
  bool okleg = false;
  if (hx && hb) { double d_, cxp; gc(xla, xlo, bla, blo, d_, cxp); okleg = std::fabs(wrap180(cxp + magoff - raw_course)) < leg_dtk_tol; }
  if (okleg) leg_bad_time = 0; else leg_bad_time += passed;
  if (leg_bad_time > 2) { leg_idx = xd; return false; }
  if (leg_idx == xd && xd + 1 <= last) {
    double cla, clo;
    if (wpt(xd + 1, cla, clo) && hx && hb) {
      double d_, back, crs_out; gc(bla, blo, xla, xlo, d_, back);
      double crs_in = back + 180;
      gc(bla, blo, cla, clo, d_, crs_out);
      double turn = std::fabs(wrap180(crs_out - crs_in));
      if (turn > 3) {
        double g = std::fmax(gs(), 50);
        double r = g * g / (9.81 * std::tan(leg_bank * D2R));
        double lead = r * std::tan(std::fmin(turn, 120) * D2R / 2) + g * leg_rollin;
        double dpb, cpb; gc(pla, plo, bla, blo, dpb, cpb);
        double along = dpb * std::cos((cpb - crs_in) * D2R);
        if (along <= lead) { leg_idx = xd + 1; log("ABSU UNS leg tracker: turn %.0f deg, lead %.1f km -> leg %d-%d", turn, lead / 1000, xd, xd + 1); }
      }
    }
  }
  double ala, alo, tla, tlo;
  if (!wpt(leg_idx - 1, ala, alo) || !wpt(leg_idx, tla, tlo)) return false;
  double d_, cab, dap, cap; gc(ala, alo, tla, tlo, d_, cab); gc(ala, alo, pla, plo, dap, cap);
  double xtk = std::asin(std::sin(dap / 6371000) * std::sin((cap - cab) * D2R)) * 6371;
  double dtk = cab + magoff;
  if (dtk >= 360) dtk -= 360; else if (dtk < 0) dtk += 360;
  dtk_out = dtk; xtk_out = xtk; return true;
}
static bool finite(double a) { return a == a && a < 1e6 && a > -1e6; }
static bool fd_roll(double passed, double &bank_out) {   // absu_uns_fd_roll; false = nil
  fd_unused = 0;
  if (!fd_enable) return false;
  if (xp_fd_mode() != 1) { xp_fd_mode.put(1); fd_owned = true; }   // flight director only, never servos
  fd_cmd_t += passed;
  double st = xp_gpss_status();
  if (st == 0 && fd_cmd_t > 2) { fd_cmd_t = 0; run_sim_command("sim/autopilot/gpss", BEGIN); run_sim_command("sim/autopilot/gpss", END); }
  if (st != 2) return false;
  double bank = xp_fd_roll();
  if (!finite(bank)) return false;
  bank_out = clampv(bank, -25, 25);
  return true;
}
static void fd_idle(double passed) {
  if (!fd_owned) return;
  fd_unused += passed;
  if (fd_unused > 0.5) { if (xp_fd_mode() == 1) xp_fd_mode.put(0); fd_owned = false; }
}

void init() {
  kKlnCourse = (D)dyn("tu154b2/custom/kln90/kln_course", 'f'); kKlnDev = (D)dyn("tu154b2/custom/kln90/kln_dev", 'f');
  GTN_turn_dir = GTN_trim = GTN_prev_trk = GTN_trk_rate = GTN_prev_roll = GTN_roll_rate = 0;
  pitch_base = G(D_bkk_bkk_pitch);
  gear_down = gear1() + gear2() + gear3() > 0.05;
  flaps = (flap_inn_L() + flap_inn_R()) / 2;
  flaps_prev = 0; flap_timer = 0; theta_dop = 0;
  TR = Trim{}; TR.KI = 0.15; TR.ON = 0.01; TR.OFF = 0.003; trim_reset(); TR.bump_n = 0; TR.fam_last = false;
  HH.KC = 0.15; HH.KH = 0.2; HH.ALIM = 1.2; HH.VZL = 3.0; HH.KG = 5.0; HH.KGI = 0.35; HH.TP = 0.05; HH.KIH = 0.05; HH.EI = 15.0;
  HH.IHL = 3.0; HH.HG = 1.0; HH.KD = 0.1; HH.GCT = 0.25; HH.IASR = 450.0; HH.QMIN = 0.3; HH.GQA = 0.5; HH.GNR = 5; HH.GWIN = 20.0;
  HH.GDROP = 0.8; HH.GKMIN = 0.3; HH.GHOLD = 8.0; HH.GREC = 0.004; HH.GCALM = 30.0;
  HH.pf = 0; HH.alt_f = 0; HH.h = 0; HH.vzc_set = false; HH.vzc = 0; HH.ref = 0; HH.ih = 0; HH.th_set = false; HH.th_prev = 0; HH.th_off = 0;
  HH.ka = 1.0; HH.gsg = 0; HH.gt = 0; HH.glast = -1e9; HH.ghold = 0; HH.ghead = 0; HH.gn = 0;
  P(D_absu_h_gain, 1);   // createGlobalPropertyf("tu154b2/custom/absu/h_gain", 1)
  pitch_whl_last = 0; PU_pitch = 0;
  V_stab = ias() / 1.852; V_smth = V_stab; V_last = V_stab;
  M_stab = G(D_svs_machno); M_smth = M_stab; M_last = M_stab; H_stab = 0;
  course_stab_timer = 0; course_stab_act = G(D_tks_course_gpk);
  nvu_z_last = 0; kln_frame_timer = 0; kln_Z_last = 0; kln_spd = 0; vor_slip_act = 0;
  roll_need = G(D_bkk_bkk_roll); pitch_show = G(D_bkk_bkk_pitch); roll_show = roll_need;
  absu_roll_damp = absu_roll_gain = roll_W_prev = absu_yaw_damp = yaw_W_prev = 0;
  pitch_submode_prev = G(D_absu_pitch_sub_mode);
  gs_caught = 0; cmd_GA = 0; pitch_base_GA = 10; V_GA = 290; pitch_GA_prev = 0; pitch_GA_PI = 0; gps_course_prev = 0;
  uns_course_set = false; uns_course_smooth = 0; uns_z_smooth = 0; uns_last_dist_set = false; uns_last_dist = 0;
  cmd_GA_needle = 0; roll_submode_prev = 0; dev_last = dev_last2 = gliss_dev = gliss_dev2 = gliss_dev_last = gliss_dev_last2 = 0;
  azp_feedback = 0; loc_dev = loc_dev2 = 0; thet_gs_last = 0; thet_hp = 0; elev_cmd_gs = 0; p_s = 101325; airspeed = 0; rv_switch = 1;
  roll_res_need = 0; yaw_res_need = 0; thet_azp = 0; I_M = 0;
  MASTER = G(D_tu154b2_crew_ismaster) != 1;
  leg_idx_set = false; leg_idx = 0; leg_n_prev = -1; leg_bad_time = 0; leg_printed = false;
  fd_owned = false; fd_unused = 0; fd_cmd_t = 0;
}

static double pitch_holder(double elev_cmd) {
  double ps = G(D_absu_pitch_sub_mode);
  bool g80 = gear_down || G(D_simc_b2_kontur_70th) == 1;
  double delta = (elev_cmd - theta_dop * b2i(g80) * b2i(ps < 5)) / 29;
  double roll_part = std::fabs(G(D_bkk_bkk_roll)) * (0.00137 + 0.0031 * b2i(gear_down || rv_switch < 4));
  if (ps == 5) {
    delta = elev_cmd * 4 / 29;
    double lo = 3.5 / 29 * b2i(rv_switch < 3);
    if (delta > 7.0 / 29 - lo) delta = 7.0 / 29 - lo; else if (delta < -7.0 / 29 + lo) delta = -7.0 / 29 + lo;
    roll_part = 0;
  } else if (ps == 6) {
    delta = elev_cmd * 3 / 29;
    if (delta > 17.0 / 29) delta = 17.0 / 29; else if (delta < -7.0 / 29) delta = -7.0 / 29;
    roll_part = 0;
  }
  double damp_fail = G(D_failures_absu_damp_pitch_fail);
  double Dq = pitch_rate() * (1 - damp_fail);
  double K_D = 0.0345;
  if ((ps >= 1 && ps < 5) || ps == 10) K_D = 0.0345 + 0.0655 * b2i(flap_timer > 16 || flap_timer == 0);
  else if (ps == 5 || ps == 6) K_D = 0.1345;
  double PID_part = delta - K_D * Dq;
  if (ps == 4) {
    double hk = b2i(flap_timer > 16 || flap_timer == 0) * (1 - damp_fail);
    PID_part = delta * (1 + (HH.HG - 1) * hk) - (K_D + (HH.KD - 0.1) * hk) * Dq;
  }
  double elev_pos = PID_part + roll_part;
  double tr_now = G(D_trimmers_int_pitch_trim);
  if (!TR.t0_set) { TR.t0 = tr_now; TR.t0_set = true; TR.I = 0; }
  double I = TR.I + delta * TR.KI * dt();
  if (std::fabs(elev_pos + I) < 0.345 || std::fabs(I) < std::fabs(TR.I)) TR.I = std::fmax(-0.3, std::fmin(0.3, I));
  double tr_acc = tr_now - TR.t0;
  elev_pos = clampv(elev_pos + TR.I - tr_acc, -0.345, 0.345);
  if (MASTER) {
    double tr_x = TR.I - tr_acc, tr_d = TR.dir;
    if (tr_x > TR.ON || (tr_d == 1 && tr_x > TR.OFF)) tr_d = 1;
    else if (tr_x < -TR.ON || (tr_d == -1 && tr_x < -TR.OFF)) tr_d = -1;
    else tr_d = 0;
    TR.dir = tr_d;
    P(D_absu_absu_pitch_trimm, tr_d);
  }
  return elev_pos;
}
static double roll_holder(double roll_hold) {
  double rs = G(D_absu_roll_sub_mode), roll_now = G(D_bkk_bkk_roll);
  double Pp = (roll_hold - roll_now) * 2;
  if (rs == 2) Pp = roll_hold * 3.6 - roll_now * 2;
  double roll_W = roll_rate();
  if (G(D_failures_absu_damp_roll_fail) == 1) roll_W = 0;
  return clampv((Pp - roll_W * 1.5) * 1 / 20, -0.5, 0.5);
}
static double yaw_holder() {
  double passed = dt();
  double yaw_W = yaw_rate() * (1 - G(D_failures_absu_damp_yaw_fail));
  absu_yaw_damp = 2.5 / (2.5 + passed) * absu_yaw_damp + 2.5 / (2.5 + passed) * (yaw_W - yaw_W_prev);
  yaw_W_prev = yaw_W;
  double yaw_act = -2.5 / 25 * absu_yaw_damp - 4.5 / 25 * yaw_W * b2i(G(D_absu_pitch_sub_mode) == 5 && G(D_absu_pitch_main_mode) == 2);
  return clampv(yaw_act, -0.4, 0.4);
}
static double std_alt(double p) {
  if (p < 22250) return 11000 + 28.96 * 216.65 * std::log(22250 / p);
  return 288 / 0.0065 * (1 - std::pow(p / 101325, 0.0065 * 28.96));
}

static double pitch_channel(double passed, bool power, double pitch_mode, double pitch_submode, double pitch_now, double pitch_W,
                            double alt, double mach, double absu_smooth, bool g80, bool secondNav, double gliss_spd, double gliss_spd2,
                            double &pitch_need) {
  double pitch_res_need = 0;
  if (!power) {
    if (MASTER) P(D_absu_absu_pitch_trimm, 0);
    theta_dop = 0; pitch_base = G(D_bkk_bkk_pitch); PU_pitch = 0;
    pitch_whl_last = G(D_switchers_console_absu_pitch_wheel);
    trim_reset(); HH.vzc_set = false;
    return 0;
  }
  if (pitch_submode == 1 || pitch_submode == 10) {
    double pitch_whl = G(D_switchers_console_absu_pitch_wheel);
    double pitch_diff = pitch_whl - pitch_whl_last;
    while (pitch_diff > 10) pitch_diff -= 20;
    while (pitch_diff <= -10) pitch_diff += 20;
    pitch_whl_last = pitch_whl;
    PU_pitch += pitch_diff * 0.2;
    if (PU_pitch + pitch_base > 17) PU_pitch = 17 - pitch_base; else if (PU_pitch + pitch_base < -17) PU_pitch = -17 - pitch_base;
    pitch_need = (PU_pitch - pitch_now + pitch_base) * 2;
    V_stab = airspeed; V_smth = V_stab; M_stab = mach; M_smth = M_stab; H_stab = alt;
  } else if (pitch_submode == 2) {
    V_smth = V_smth + (airspeed - V_smth) * passed * 1;
    double I_V = G(D_absu_d_V_integral) * 0.0055, D_V = 0;
    if (passed != 0) D_V = (V_smth - V_last) / passed;
    double PID_part = (V_smth - V_stab) * 0.5 + D_V * 0.6 * (1 - absu_smooth) + I_V;
    pitch_need = PID_part + (PU_pitch - pitch_now + pitch_base) * 2;
    if (pitch_need > 17 * 1) pitch_need = 17 * 1; else if (pitch_need < -17 * 0.5) pitch_need = -17 * 0.5;
    M_stab = mach; M_smth = M_stab; H_stab = alt;
  } else if (pitch_submode == 3) {
    M_smth = M_smth + (mach - M_smth) * passed * 1;
    I_M = G(D_absu_d_M_integral) * 4.6;
    double D_M = 0;
    if (passed != 0) D_M = (M_smth - M_last) / passed;
    pitch_need = (M_smth - M_stab) * 340 + D_M * 420 * (1 - absu_smooth) + I_M + (PU_pitch - pitch_now + pitch_base) * 2;
    if (pitch_need > 17 * 0.8) pitch_need = 17 * 0.8; else if (pitch_need < -17 * 0.5) pitch_need = -17 * 0.5;
    V_stab = airspeed; V_smth = V_stab; H_stab = alt;
  } else if (pitch_submode == 4) {
    double vy_in = ABSU_H_vs();
    if (pitch_submode_prev != 4 || !HH.vzc_set) {
      HH.h = HH.alt_f; H_stab = HH.alt_f;
      double p_i = G(D_svs_p_s_smoothed);
      if (p_i > 1000) { double h_i = std_alt(p_i); if (std::fabs(h_i - HH.alt_f) < 300) H_stab = h_i; }
      HH.vzc = vy_in; HH.vzc_set = true; HH.ih = 0; HH.th_prev = pitch_now; HH.th_set = true; HH.th_off = 0;
      HH.ref = pitch_now - theta_dop / 2 * b2i(g80);
      HH.gn = 0; HH.ghead = 0; HH.gsg = 0; HH.ghold = 0;
    }
    double h_qr = std::fmax(HH.QMIN, std::fmin(1.0, std::pow(airspeed / HH.IASR, 2)));
    HH.gt += passed;
    double g_q = pitch_rate();
    double g_s = g_q > HH.GQA ? 1 : (g_q < -HH.GQA ? -1 : 0);
    if (g_s != 0 && g_s != HH.gsg) {
      if (HH.gsg != 0) {
        if (HH.gn < HHold::NREV) { HH.grev[(HH.ghead + HH.gn) % HHold::NREV] = HH.gt; HH.gn++; }
        else { HH.grev[HH.ghead] = HH.gt; HH.ghead = (HH.ghead + 1) % HHold::NREV; }
        HH.glast = HH.gt;
      }
      HH.gsg = g_s;
    }
    while (HH.gn > 0 && HH.gt - HH.grev[HH.ghead] > HH.GWIN) { HH.ghead = (HH.ghead + 1) % HHold::NREV; HH.gn--; }
    HH.ghold = std::fmax(0, HH.ghold - passed);
    if (HH.gn >= HH.GNR && HH.ghold == 0) { HH.ka = std::fmax(HH.GKMIN, HH.ka * HH.GDROP); HH.gn = 0; HH.ghead = 0; HH.ghold = HH.GHOLD; }
    else if (HH.gt - HH.glast > HH.GCALM) HH.ka = std::fmin(1.0, HH.ka + HH.GREC * passed);
    double h_kg = h_qr * HH.ka;
    P(D_absu_h_gain, h_kg);
    double h_corr = HH.KC * (HH.alt_f - HH.h);
    double vz = vy_in + h_corr;
    HH.h += vz * passed;
    double h_g = 1 - 0.4 * absu_smooth, h_A = HH.ALIM * (1 - 0.2 * absu_smooth);
    double h_e = HH.h - H_stab, h_ae = std::fabs(h_e);
    double vz_tgt = std::fmin(std::fmin(HH.KH * h_g * h_ae, std::sqrt(2 * h_A * 0.7 * h_ae)), HH.VZL);
    if (h_e > 0) vz_tgt = -vz_tgt;
    if (h_ae < HH.EI) HH.ih = std::fmax(-HH.IHL, std::fmin(HH.IHL, HH.ih - HH.KIH * h_g * h_e * passed));
    vz_tgt = std::fmax(-HH.VZL, std::fmin(HH.VZL, vz_tgt + HH.ih));
    HH.vzc = HH.vzc + std::fmax(-h_A * passed, std::fmin(h_A * passed, vz_tgt - HH.vzc));
    double gam_err = (HH.vzc - vz) / std::fmax(tas_ref(), 60) * 57.3;
    double d_ref = HH.KGI * h_kg * h_g * gam_err * passed;
    HH.ref = std::fmax(-10, std::fmin(15, HH.ref + d_ref));
    if (HH.th_set) {
      double d_th = pitch_now - HH.th_prev - pitch_rate() * passed;
      if (std::fabs(d_th) > HH.GCT + 1.0 * passed) { HH.ref += d_th; HH.th_off += d_th; }
    }
    HH.th_prev = pitch_now; HH.th_set = true;
    pitch_need = (PU_pitch + HH.ref + HH.KG * h_kg * h_g * gam_err - pitch_now) * 2;
    if (std::fabs(pitch_need) > 17 * 0.5) HH.ref -= d_ref;
    if (pitch_need > 17 * 0.5) pitch_need = 17 * 0.5; else if (pitch_need < -17 * 0.5) pitch_need = -17 * 0.5;
    V_stab = airspeed; V_smth = V_stab; M_stab = mach; M_smth = M_stab;
  } else if (pitch_submode == 5) {
    const double KZ_gs = 15, KDZ_gs = 150, K_thet1_gs = 2, K_thet2_gs = 0.5;
    double hi = 0.5 + 0.5 * b2i(rv_switch > 2);
    double k_side_gs = gliss_dev * KZ_gs * hi, k_d_side_gs = gliss_spd * KDZ_gs * hi;
    bool bnsp_ok = G(D_failures_bns_tet_fail) == 0;
    if (secondNav) {
      k_side_gs = gliss_dev2 * KZ_gs * hi; k_d_side_gs = gliss_spd2 * KDZ_gs * hi;
      if (rv_switch == 1 && std::fabs(gliss_dev2) > 0.25 && bnsp_ok) P(D_absu_gs_out, 1);
    } else if (rv_switch == 1 && std::fabs(gliss_dev) > 0.25 && bnsp_ok) P(D_absu_gs_out, 1);
    double thet_gs = G(D_bkk_bkk_pitch) + 2.5 * gs_caught;
    thet_hp = 5 / (5 + passed) * thet_hp + 5 / (5 + passed) * (thet_gs - thet_gs_last);
    thet_azp = 10 / (10 + passed) * thet_azp + 10 / (10 + passed) * (thet_gs - thet_gs_last) * K_thet2_gs;
    thet_gs_last = thet_gs;
    double T_lp_gs = 1 + b2i(rv_switch == 1);
    elev_cmd_gs = T_lp_gs / (T_lp_gs + passed) * elev_cmd_gs + passed / (T_lp_gs + passed) * (-k_side_gs - k_d_side_gs - thet_hp * K_thet1_gs);
    pitch_need = elev_cmd_gs - thet_azp * b2i(pitch_mode == 2);
    V_stab = airspeed; V_smth = V_stab; M_stab = mach; M_smth = M_stab; H_stab = alt;
  } else if (pitch_submode == 6 && G(D_failures_absu_calc_toga_fail) == 0) {
    if (flaps < flaps_prev && std::fabs(flaps - 43) < 0.1) { pitch_base_GA = 2; V_GA = 345; pitch_GA_prev = 0; }
    else if (flaps < flaps_prev && std::fabs(flaps - 27) < 0.1) { pitch_base_GA = 2.5; V_GA = 400; pitch_GA_prev = 0; }
    pitch_GA_prev += pitch_base_GA * passed / 15;
    double pitch_GA = std::fmax(0, pitch_base_GA - pitch_GA_prev);
    V_smth = V_smth + (airspeed - V_smth) * passed * 1;
    double P_V = clampv(V_smth - V_GA, -9, 9), D_V = 0;
    if (passed != 0) D_V = (V_smth - V_last) / passed;
    const double K_PV = 0.25, K_DV = 0.35, pitch_tet_GA_lim = 20;
    pitch_GA_PI += G(D_bkk_bkk_pitch) * passed / 17;
    if (pitch_GA_PI > pitch_tet_GA_lim) pitch_GA_PI = pitch_tet_GA_lim;
    double PID_part = P_V * K_PV + D_V * K_DV + pitch_GA;
    if (PID_part > 5.7) PID_part = 5.7; else if (PID_part < -2.4) PID_part = -2.4;
    const double Tp_ga = 0.5;
    cmd_GA = Tp_ga / (Tp_ga + passed) * cmd_GA + passed / (Tp_ga + passed) * PID_part;
    cmd_GA_needle = PID_part;
    pitch_need = cmd_GA - (G(D_bkk_bkk_pitch) - pitch_GA_PI);
    M_stab = mach; M_smth = M_stab; H_stab = alt;
  } else {
    V_stab = airspeed; V_smth = V_stab; M_stab = mach; M_smth = M_stab; H_stab = alt;
  }
  V_last = V_smth; M_last = M_smth;
  if (pitch_mode == 1) {
    double trim = G(D_trimmers_int_pitch_trim);
    double absu_k = std::fmax(2.125 * trim + 0.1667, -0.4);
    double elev_need = (G(D_controlls_yoke_pitch) - trim) * absu_k * G(D_switchers_eng_hydro_long_control) * (1 - G(D_failures_bshu_tet_fail)) - pitch_W * 1 / 30;
    elev_need = clampv(elev_need, -0.345, 0.345);
    if (MASTER) P(D_absu_absu_pitch_trimm, 0);
    pitch_base = G(D_bkk_bkk_pitch); PU_pitch = 0; pitch_whl_last = G(D_switchers_console_absu_pitch_wheel);
    trim_reset(); HH.vzc_set = false;
    V_stab = airspeed; V_smth = V_stab; M_stab = mach; M_smth = M_stab; H_stab = alt;
    pitch_res_need = elev_need;
  } else if (pitch_mode == 2) {
    bool fam = (pitch_submode >= 1 && pitch_submode <= 4) || pitch_submode == 10;
    if (!TR.sm_set || pitch_submode != TR.sm_last) TR.bump_n = (fam && TR.fam_last) ? 2 : 0;
    if (TR.bump_n > 0 && TR.pn_set) { TR.carry -= (pitch_need - TR.pn_last); TR.bump_n -= 1; }
    if (!fam) TR.carry = 0;
    TR.carry = std::fmax(-17, std::fmin(17, TR.carry * std::exp(-passed / 1.5)));
    TR.pn_last = pitch_need; TR.pn_set = true; TR.sm_last = pitch_submode; TR.sm_set = true; TR.fam_last = fam;
    double pn_out = pitch_need + TR.carry;
    if (G(D_failures_absu_calc_pitch_fail) == 0) pitch_res_need = pitch_holder(pn_out);
    else if (MASTER) P(D_absu_absu_pitch_trimm, 0);
  }
  double theta_add = 0;
  if (flaps > 0 && pitch_submode < 5) {
    if (flap_timer < 0.1) theta_add = 5;
    else if (flap_timer < 16 && flap_timer > 0.1) theta_add = 8;
  }
  theta_dop = passed / (1 + passed) * theta_add + theta_dop * 1 / (1 + passed);
  pitch_show = pitch_need;
  return pitch_res_need;
}

static void roll_nvu(double passed, bool nav_on, double &course_now) {   // roll sub-mode 3 (НВУ)
  bool fd_bank_set = false; double fd_bank = 0;   // absu_uns_fd_bank
  double nvu_course = G(D_nvu_nvu_res_course), nvu_z = G(D_nvu_nvu_res_z);
  bool kln_mode = G(D_switchers_nav_select) == 1;
  double nav_unit = G(D_anim_show_gns);
  bool gps_mode = kln_mode && nav_unit >= 1;
  const double KZ = 0.02, KPZ = 0.6;
  if (kln_mode) { nvu_course = G(kKlnCourse); nvu_z = -G(kKlnDev) * 1.852; }
  else if (G(D_b2_kontur_on) == 1) {
    double raw_course = gps_course_degtm();
    double raw_z = -(gps_hdef_dot() * 1.852 * gps_dot());
    if (!finite(raw_course)) raw_course = uns_course_set ? uns_course_smooth : 0;
    if (!finite(raw_z)) raw_z = 0;
    fd_bank_set = fd_roll(passed, fd_bank);
    double leg_course, leg_z;
    if (leg_track(raw_course, passed, leg_course, leg_z)) {
      nvu_course = leg_course; nvu_z = leg_z;
      uns_course_smooth = raw_course; uns_course_set = true; uns_z_smooth = raw_z; uns_last_dist_set = false;
    } else {
      if (!uns_course_set) { uns_course_smooth = raw_course; uns_course_set = true; }
      double course_delta = wrap180(raw_course - uns_course_smooth);
      double uns_alpha = std::fmin(passed / 2, 1);
      double ud = uns_dist_to_wpt();
      bool near = ud > 0 && ud < 0.3;
      bool passed_wpt = near && uns_last_dist_set && ud > uns_last_dist;
      if (passed_wpt) { uns_course_smooth = raw_course; uns_z_smooth = raw_z; uns_alpha = 0; }
      else if (near) uns_alpha = 0;
      else if (ud > 0 && ud < 2) uns_alpha *= std::fmax(ud / 2, 0.6);
      if (ud > 0) { uns_last_dist = ud; uns_last_dist_set = true; }
      uns_course_smooth += course_delta * uns_alpha;
      while (uns_course_smooth >= 360) uns_course_smooth -= 360;
      while (uns_course_smooth < 0) uns_course_smooth += 360;
      uns_z_smooth += (raw_z - uns_z_smooth) * uns_alpha;
      nvu_course = uns_course_smooth;
      const double cap = 1.8;
      nvu_z = cap * uns_z_smooth / (cap + std::fabs(uns_z_smooth));
      double vz_ = -1 * (wrap180(uns_course_smooth - course_now) / 90) * cap;
      if (std::fabs(vz_) > std::fabs(nvu_z)) nvu_z = vz_;
    }
  }
  if (gps_mode && nav_unit >= 2) { nvu_course = G(D_SC_GTN750_dtk); nvu_z = -G(D_SC_GTN750_dev); }
  if (G(D_anim_show_gns) == 1 && kln_mode) { nvu_course = G(D_SC_GNS430_dtk); nvu_z = -G(D_SC_GNS430_dev); }
  double side = clampv(nvu_z * 1000, -2000, 2000);
  double PZ = 0;
  if (!kln_mode || (G(D_anim_show_gns) >= 1 && kln_mode)) {
    if (passed != 0 && std::fabs(nvu_course - gps_course_prev) < 2) PZ = (nvu_z - nvu_z_last) / passed;
  } else {
    if (nvu_z != nvu_z_last) {
      if (kln_frame_timer != 0 && std::fabs(nvu_course - gps_course_prev) < 2) kln_spd = (nvu_z - kln_Z_last) / kln_frame_timer;
      kln_Z_last = nvu_z; kln_frame_timer = 0;
    } else kln_frame_timer += passed;
    PZ = kln_spd;
  }
  gps_course_prev = nvu_course; nvu_z_last = nvu_z;
  double side_spd = clampv(PZ * 1000, -160, 160);
  course_now = G(D_gauges_compas_pkp_gyro_course_L);
  if (gps_mode && nav_unit >= 2) {
    double xte = G(D_SC_GTN750_dev) * 1000, trk = gps_trk();
    if (passed > 0) {
      double d = trk - GTN_prev_trk;
      if (d > 180) d -= 360; else if (d < -180) d += 360;
      if (std::fabs(d) < 20) GTN_trk_rate += (d / passed - GTN_trk_rate) * std::fmin(1, passed / 1.0);
    }
    GTN_prev_trk = trk;
    double dtk_err = nvu_course - (trk + GTN_trk_rate * 3);
    if (dtk_err > 180) dtk_err -= 360; else if (dtk_err < -180) dtk_err += 360;
    if (std::fabs(dtk_err) > 90) {
      if (GTN_turn_dir == 0) {
        if (std::fabs(dtk_err) < 160 || std::fabs(xte) < 300) GTN_turn_dir = dtk_err >= 0 ? 1 : -1;
        else GTN_turn_dir = xte > 0 ? 1 : -1;
      }
    } else if (std::fabs(dtk_err) < 45) GTN_turn_dir = 0;
    double trk_err;
    if (GTN_turn_dir != 0 && std::fabs(dtk_err) > 45) trk_err = GTN_turn_dir * std::fabs(dtk_err);
    else {
      double intercept = clampv(std::atan(xte / 4000) * R2D, -45, 45);
      if (std::fabs(xte) < 1500 && std::fabs(dtk_err) < 20) GTN_trim = clampv(GTN_trim + xte * 0.00003 * passed, -6, 6);
      trk_err = dtk_err + intercept + GTN_trim;
      if (trk_err > 180) trk_err -= 360; else if (trk_err < -180) trk_err += 360;
    }
    if (G(D_SC_GTN750_roll_valid) == 1) {
      double gtn_roll = G(D_SC_GTN750_roll);
      if (passed > 0) { double r = (gtn_roll - GTN_prev_roll) / passed; GTN_roll_rate += (r - GTN_roll_rate) * std::fmin(1, passed / 0.3); }
      GTN_prev_roll = gtn_roll;
      double boost = 0;
      if (std::fabs(gtn_roll) > 15) { boost = (std::fabs(gtn_roll) - 15) * 0.45; if (gtn_roll < 0) boost = -boost; }
      double step = 4 * passed;
      roll_need += clampv(gtn_roll + boost - roll_need, -step, step);
      GTN_turn_dir = 0; GTN_trim = 0;
    } else roll_need = roll_need * 1.5 / (1.5 + passed) + (trk_err * 1.2) * passed / (1.5 + passed);
  } else if (fd_bank_set) roll_need = roll_need * 1.5 / (1.5 + passed) + fd_bank * passed / (1.5 + passed);
  else roll_need = roll_need * 3 / (3 + passed) + (-side * KZ - side_spd * KPZ) * passed / (3 + passed);
  double roll_lim = 25 + b2i(nav_unit >= 1);
  roll_need = clampv(roll_need, -roll_lim, roll_lim);
  roll_show = roll_need;
  if (!nav_on) roll_need = 0;
}

static void roll_channel(double passed, bool power, double roll_mode, double roll_submode, double pitch_submode, double roll_W,
                         double roll_cmd, bool nav_on, bool secondNav, double dev_spd, double dev_spd2) {
  double course_now = G(D_tks_course_gpk);
  if (!power) { roll_res_need = 0; loc_dev = 0; gliss_dev = 0; loc_dev2 = 0; gliss_dev2 = 0; return; }
  double roll_handle = G(D_switchers_console_absu_turn_handle) * 28 / 50;
  if (std::fabs(roll_handle) <= 1 && roll_mode == 2 && roll_submode == 1) course_stab_timer += passed;
  else { course_stab_timer = 0; course_stab_act = course_now; }
  if (roll_submode == 1 || roll_submode == 10) {
    if (course_stab_timer > 0 && course_stab_timer < 8) {
      double diff = course_now - course_stab_act;
      if (diff > 180) diff -= 360; else if (diff < -180) diff += 360;
      course_stab_act += diff * passed * 3;
    }
    if (G(D_switchers_ovhd_tks_course_set) != 0) course_stab_act = course_now;
    double course_diff = course_stab_act - course_now;
    if (course_diff > 180) course_diff -= 360; else if (course_diff < -180) course_diff += 360;
    if (course_stab_timer > 8) roll_need = course_diff;
    else if (std::fabs(roll_handle) <= 1) roll_need = 0;
    else roll_need = roll_handle * passed / (1.6 + passed) + roll_need * 1.6 / (1.6 + passed);
    roll_need = clampv(roll_need, -30, 30);
    roll_show = 0;
  } else if (roll_submode == 2) {
    double zk_course = G(D_gauges_compas_pkp_helper_course_L);
    course_now = G(D_gauges_compas_pkp_gyro_course_L);
    if (G(D_switchers_ZK_select) == 1) { zk_course = G(D_gauges_compas_pkp_helper_course_R); course_now = G(D_gauges_compas_pkp_gyro_course_R); }
    double course_diff = zk_course - course_now;
    if (course_diff > 180) course_diff -= 360; else if (course_diff < -180) course_diff += 360;
    roll_need = clampv(course_diff, -25 * 2 / 3.6, 25 * 2 / 3.6);
    roll_show = 0;
  } else if (roll_submode == 3) {
    roll_nvu(passed, nav_on, course_now);
  } else if (roll_submode == 4 || roll_submode == 5) {
    double slip_angle = G(D_nvu_diss_slip_angle), cn = G(D_tks_course_gpk);
    double course_dev = -loc_dev * 10;
    if (roll_submode == 5) course_dev = -loc_dev2 * 10;
    double pnp_course = G(D_gauges_compas_pkp_obs_L);
    if (G(D_switchers_console_absu_zpu_sel) == 1) pnp_course = G(D_gauges_compas_pkp_obs_R);
    vor_slip_act += (slip_angle - vor_slip_act) * passed * 0.5;
    course_dev = clampv(course_dev, -4, 4);
    double course_diff = pnp_course - cn;
    if (course_diff > 180) course_diff -= 360; else if (course_diff < -180) course_diff += 360;
    roll_need = roll_need * 6 / (6 + passed) + ((course_diff - vor_slip_act) * 1.3 + course_dev * 8) * passed / (6 + passed);
    roll_need = clampv(roll_need, -25, 25);
    roll_show = roll_need;
    if (!nav_on) roll_need = 0;
    course_stab_act = cn; course_stab_timer = 0;
  } else if (roll_submode == 6) {
    double pnp_course = G(D_gauges_compas_pkp_obs_L);
    if (G(D_switchers_console_absu_zpu_sel) == 1) pnp_course = G(D_gauges_compas_pkp_obs_R);
    double kurs_tks = course_now;
    if (kurs_tks < 0) kurs_tks += 360;
    double delta_ZK = kurs_tks - pnp_course;
    if (delta_ZK > 180) delta_ZK -= 360; else if (delta_ZK < -180) delta_ZK += 360;
    double delta_ZK_speed = 0;
    if (passed != 0) delta_ZK_speed = (delta_ZK - nvu_z_last) / passed;
    nvu_z_last = delta_ZK;
    double above250 = b2i(rv_switch > 2), terminal = b2i(pitch_submode == 5 || above250 == 1);
    const double KZ = 20, side_lim = 27;
    double KDZ = 550 * (0.5 + 0.5 * terminal), KZK = 1 * above250, KZK2 = 1 * above250, KDZK = 0.5 + 0.5 * terminal;
    double k_side = loc_dev * KZ - delta_ZK * KZK2, k_d_side = dev_spd * KDZ;
    bool bnsr_ok = G(D_failures_bns_gam_fail) == 0;
    if (secondNav) {
      k_side = loc_dev2 * KZ - delta_ZK * KZK2; k_d_side = dev_spd2 * KDZ;
      if (rv_switch == 1 && std::fabs(loc_dev2) > 0.25 && bnsr_ok) P(D_absu_course_out, 1);
    } else if (rv_switch == 1 && std::fabs(loc_dev) > 0.25 && bnsr_ok) P(D_absu_course_out, 1);
    k_side = clampv(k_side, -side_lim, side_lim);
    double k_zk = delta_ZK * KZK, k_d_zk = delta_ZK_speed * KDZK, k_azp = 0.3 * (1 - above250);
    azp_feedback = azp_feedback - (azp_feedback - roll_need) * passed * 10;
    double roll_calc = -k_side - k_d_side - k_zk - k_d_zk + azp_feedback * k_azp;
    double rl = 8 + 13.5 * above250;
    if (roll_calc > rl) roll_calc = rl; else if (roll_calc < -rl) roll_calc = -rl;
    const double TP_loc = 1;
    roll_need = roll_need * TP_loc / (TP_loc + passed) + roll_calc * passed / (TP_loc + passed);
    roll_show = roll_need;
    { static double rd_t = 0; rd_t += passed; if (rd_t > 2) { rd_t = 0;
      logx(LOGL_DEBUG, "absu", "LOC law: loc %.3f dZK %.1f (tks %.1f obs %.1f) kside %.1f kdside %.1f kzk %.1f kdzk %.1f calc %.1f need %.1f rl %.1f mode %.0f", loc_dev, delta_ZK, kurs_tks, pnp_course, k_side, k_d_side, k_zk, k_d_zk, roll_calc, roll_need, rl, roll_mode); } }
  } else if (roll_submode == 7 && G(D_failures_absu_calc_toga_fail) == 0) {
    double course_diff = course_stab_act - course_now;
    if (course_diff > 180) course_diff -= 360; else if (course_diff < -180) course_diff += 360;
    roll_need = clampv(course_diff * 1.5, -20, 20);
    roll_show = roll_need;
  } else { course_stab_timer = 0; course_stab_act = course_now; roll_show = 0; }
  if (roll_mode == 1) {
    absu_roll_damp = 1.6 / (1.6 + passed) * absu_roll_damp + 1.6 / (1.6 + passed) * (roll_W - roll_W_prev);
    roll_W_prev = roll_W;
    absu_roll_gain = (absu_roll_gain - (absu_roll_gain - roll_cmd) / 0.4 * passed) * (1 - G(D_failures_bshu_gam_fail));
    roll_res_need = clampv(-1.5 / 20 * absu_roll_damp + absu_roll_gain, -0.5, 0.5);
  } else if (roll_mode == 2) {
    if (G(D_failures_absu_calc_roll_fail) == 0) roll_res_need = roll_holder(roll_need);
  }
}

void update() {
  double passed = dt();
  if (fd_owned) fd_idle(passed);
  MASTER = G(D_tu154b2_crew_ismaster) != 1;
  bool secondNav = G(D_absu_use_second_nav) == 1;
  double roll_mode = G(D_absu_roll_main_mode), pitch_mode = G(D_absu_pitch_main_mode);
  double roll_submode = G(D_absu_roll_sub_mode), pitch_submode = G(D_absu_pitch_sub_mode);
  double pitch_now = G(D_bkk_bkk_pitch), roll_now = G(D_bkk_bkk_roll);
  double roll_W = roll_rate(), pitch_W = pitch_rate();
  double pitch_need = G(D_bkk_bkk_pitch);
  bool power = G(D_absu_power_cc) > 0;
  if (G(D_failures_absu_damp_roll_fail) == 1) roll_W = 0;
  if (G(D_failures_absu_damp_pitch_fail) == 1) pitch_W = 0;
  double roll_cmd = G(D_SC_yoke_roll_ratio);
  const double T_kzs = 2;
  double v_kzs = (v_left() + v_right()) / 2 * 1.852;
  airspeed = passed / (T_kzs + passed) * v_kzs + airspeed * T_kzs / (T_kzs + passed);
  double mach = G(D_svs_machno);
  const double T_stat = 1;
  double pst = p_stat();
  p_s = passed / (T_stat + passed) * pst + p_s * T_stat / (T_stat + passed);
  double alt = 288 / 0.0065 * (1 - std::pow(p_s / 101325, 0.0065 * 28.96));
  if (p_s < 22250) alt = 11000 + 28.96 * 216.6500 * std::log(22250 / p_s);
  if (HH.pf <= 0) HH.pf = pst;
  HH.pf = HH.pf + (pst - HH.pf) * passed / (HH.TP + passed);
  if (HH.pf > 0) HH.alt_f = std_alt(HH.pf);
  double RV_alt = G(D_misc_rv5_alt_left);
  if (G(D_gauges_alt_radioalt_flag_left) == 1) RV_alt = G(D_misc_rv5_alt_right);
  if (G(D_gauges_alt_radioalt_button_left) == 0) {
    if (RV_alt > 700 && rv_switch != 4) rv_switch = 4;
    else if (RV_alt >= 250 && RV_alt < 700 && rv_switch != 3) rv_switch = 3;
    else if (RV_alt >= 100 && RV_alt < 250 && rv_switch != 2) rv_switch = 2;
    else if (RV_alt < 100 && rv_switch != 1) rv_switch = 1;
  }
  gear_down = gear1() + gear2() + gear3() > 0.05;
  flaps = (flap_inn_L() + flap_inn_R()) / 2;
  bool nav_on = G(D_switchers_console_absu_nav_on) == 1, app_on = G(D_switchers_console_absu_landing_on) == 1;
  const double T_mp = 1;
  double dev_spd2 = 0, dev_spd = 0, gliss_spd = 0, gliss_spd2 = 0;
  double absu_smooth = G(D_switchers_console_absu_smooth_on);
  bool g80 = gear_down || G(D_simc_b2_kontur_70th) == 1;
  if (power) {
    if (G(D_buttons_console_absu_gs) > 0) gs_caught = 0;
    loc_dev = T_mp / (T_mp + passed) * loc_dev + passed / (T_mp + passed) * -G(D_radio_nav1_cs);
    loc_dev2 = T_mp / (T_mp + passed) * loc_dev2 + passed / (T_mp + passed) * -G(D_radio_nav2_cs);
    gliss_dev = T_mp / (T_mp + passed) * gliss_dev + passed / (T_mp + passed) * G(D_radio_nav1_gs);
    gliss_dev2 = T_mp / (T_mp + passed) * gliss_dev2 + passed / (T_mp + passed) * G(D_radio_nav2_gs);
    if (passed != 0) {
      dev_spd2 = (loc_dev2 - dev_last2) / passed; dev_spd = (loc_dev - dev_last) / passed;
      gliss_spd = (gliss_dev - gliss_dev_last) / passed; gliss_spd2 = (gliss_dev2 - gliss_dev_last2) / passed;
    }
    dev_last2 = loc_dev2; dev_last = loc_dev; gliss_dev_last = gliss_dev; gliss_dev_last2 = gliss_dev2;
  }
  double pitch_res_need = pitch_channel(passed, power, pitch_mode, pitch_submode, pitch_now, pitch_W, alt, mach, absu_smooth, g80,
                                        secondNav, gliss_spd, gliss_spd2, pitch_need);
  if (MASTER) P(D_absu_cmd_pitch, pitch_res_need);
  roll_channel(passed, power, roll_mode, roll_submode, pitch_submode, roll_W, roll_cmd, nav_on, secondNav, dev_spd, dev_spd2);
  if (MASTER) P(D_absu_cmd_roll, roll_res_need);
  yaw_res_need = roll_mode >= 1 ? yaw_holder() : 0;
  if (MASTER) P(D_absu_cmd_yaw, yaw_res_need);

  // ---- director bars / flags ----
  double flag_roll = 0, flag_pitch = 0;
  double pnp_mode = G(D_absu_absu_pnp_mode_1);
  if (nav_on && pnp_mode > 0 && pnp_mode < 4) {
    pitch_show = 10;
    if (roll_submode > 2 && roll_submode < 6) roll_show = roll_show - roll_now; else roll_show = 0;
  } else if (app_on && pnp_mode == 4) {
    if (roll_submode == 6) roll_show = roll_show - roll_now; else roll_show = 0;
    if (pitch_submode == 5) pitch_show = pitch_need; else pitch_show = 0;
  } else { roll_show = 25; pitch_show = 10; }
  if (pitch_submode == 6) { pitch_show = cmd_GA_needle; roll_show = 25; }
  double calc_roll = G(D_failures_absu_calc_roll_fail), contr_roll = G(D_failures_absu_contr_roll_fail);
  if (calc_roll == 1 || G(D_gauges_compas_pkp_course_flag_L) > 0 || contr_roll == 1 || !power) { flag_roll = 1; roll_show = 25; }
  if ((G(D_failures_nvu_vor_avtomat_fail) == 1 || contr_roll == 1 || calc_roll == 1) && nav_on) { flag_roll = 1; roll_show = 25; }
  if (((G(D_failures_absu_calc_pitch_fail) == 1 || G(D_gauges_compas_pkp_gs_flag_L) > 0 ||
        (G(D_gauges_alt_radioalt_flag_left) + G(D_gauges_alt_radioalt_flag_right) > 1 && outer_marker() > 0 && pitch_submode == 5) ||
        G(D_failures_absu_contr_pitch_fail) == 1) && pitch_submode != 6) || !power) { flag_pitch = 1; pitch_show = 10; }
  bool below_dh = G(D_gauges_alt_radioalt_needle_left) <= G(D_gauges_alt_radioalt_dh_left) + 0.5;
  if (below_dh || rv_switch > 1 || G(D_failures_bns_gam_fail) == 1) P(D_absu_course_out, 0);
  if (below_dh || rv_switch > 1 || G(D_failures_bns_tet_fail) == 1) P(D_absu_gs_out, 0);
  if (MASTER) {
    if (power) { P(D_absu_absu_roll_ind, roll_show); P(D_absu_absu_pitch_ind, pitch_show); }
    P(D_absu_absu_roll_flag, flag_roll); P(D_absu_absu_pitch_flag, flag_pitch);
  }
  if (flaps > 0 && flaps_prev == 0) flap_timer = 20;
  flaps_prev = flaps;
  if (flap_timer > 0) { flap_timer -= passed; if (flap_timer < 0) flap_timer = 0; }
  if (pitch_submode != pitch_submode_prev) {
    pitch_base = G(D_bkk_bkk_pitch);
    PU_pitch = theta_dop / 2 * b2i(gear_down || G(D_simc_b2_kontur_70th) == 1);
    thet_hp = 0; elev_cmd_gs = 0; thet_azp = 0; azp_feedback = 0;
    if (pitch_submode != 6) { pitch_base_GA = 10; V_GA = 290; cmd_GA = 0; cmd_GA_needle = 0; pitch_GA_prev = 0; pitch_GA_PI = 0; }
  }
  pitch_submode_prev = pitch_submode;
  if (roll_submode != roll_submode_prev) {
    GTN_turn_dir = 0; GTN_trim = 0; GTN_trk_rate = 0; nvu_z_last = 0; gps_course_prev = 0; roll_need = 0; vor_slip_act = 0;
  }
  roll_submode_prev = roll_submode;
}
}  // namespace controls
}}
