#include "../inst/inst.h"
#include "../../core/sc_hooks.h"
#include "../../core/core_int.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>

namespace t154 {
namespace absu_servo {
using namespace ::t154::inst;

static bool g_watch = false;
static double g_raw[3] = {0, 0, 0};
static double g_kbd[3] = {0, 0, 0};
static double g_sign[3] = {-1, -1, -1};
static int g_flip_n[3] = {0, 0, 0};
static double g_sent[3] = {NAN, NAN, NAN};
static double g_sent_prev[3] = {NAN, NAN, NAN};
static double g_w[2] = {0, 0};
static double g_act[3] = {NAN, NAN, NAN};
static const SimRef ias_kt = XP("sim/cockpit2/gauges/indicators/airspeed_kts_pilot");
static long g_events = 0;
static int kLag = -1;
static int kGainP = -1, kGainR = -1, kGainY = -1, kOn = -1, kDbgP = -1, kDbgR = -1, kDbgY = -1;
static bool g_stab_last = false;
static const char *const kAxisEv[3] = {"AXIS_ELEVATOR_SET", "AXIS_AILERONS_SET", "AXIS_RUDDER_SET"};
static const SimRef yoke_rb[3] = {XP("sim/cockpit2/controls/yoke_pitch_ratio"), XP("sim/cockpit2/controls/yoke_roll_ratio"),
                                  XP("sim/cockpit2/controls/yoke_heading_ratio")};

static double clamp1(double v) { return v > 1 ? 1 : (v < -1 ? -1 : v); }
static double pilot(int a) { return clamp1(g_sign[a] * g_raw[a] + g_kbd[a]); }

static void init_in() {
  kGainP = dyn("tu154b2/custom/absu/servo_gain_pitch", 'f'); kGainR = dyn("tu154b2/custom/absu/servo_gain_roll", 'f');
  kGainY = dyn("tu154b2/custom/absu/servo_gain_yaw", 'f'); kOn = dyn("tu154b2/custom/absu/servo_on", 'i');
  kDbgP = dyn("tu154b2/custom/absu/servo_out_pitch", 'f'); kDbgR = dyn("tu154b2/custom/absu/servo_out_roll", 'f');
  kDbgY = dyn("tu154b2/custom/absu/servo_out_yaw", 'f');
  kLag = dyn("tu154b2/custom/absu/servo_lag", 'f');
  P((D)kGainP, 1); P((D)kGainR, 1); P((D)kGainY, 1); P((D)kOn, 1); P((D)kLag, 1);
  g_w[0] = g_w[1] = 0;
  for (int a = 0; a < 3; a++) { g_sent[a] = g_sent_prev[a] = NAN; g_flip_n[a] = 0; }
}

static void update_in() {
  if (!g_watch) return;
  if (G(D_tu154b2_crew_hascontrol_1) == 1) return;
  bool stab = G(D_buttons_console_absu_stab) == 1;
  if (stab && !g_stab_last) { g_kbd[0] = g_kbd[1] = 0; }
  g_stab_last = stab;
  P(D_SC_yoke_pitch_ratio, pilot(0)); P(D_SC_yoke_roll_ratio, pilot(1)); P(D_SC_yoke_heading_ratio, pilot(2));
}

static void learn(int a) {
  double rb = yoke_rb[a]();
  double s = g_sent_prev[a];
  if (!(s == s) || std::fabs(s) < 0.05 || std::fabs(rb) < 0.03) { if (g_flip_n[a] > 0) g_flip_n[a]--; return; }
  bool same = (rb > 0) == (s * g_sign[a] > 0);
  if (same) { g_flip_n[a] = 0; return; }
  if (++g_flip_n[a] >= 6) {
    g_sign[a] = -g_sign[a]; g_flip_n[a] = 0;
    g_kbd[a] = 0;
    log("absu_servo: axis %d sign learned from the echo -> %+.0f (sent %.3f, yoke %.3f)", a, g_sign[a], s, rb);
  }
}

static const char *const kPosVar[3] = {"ELEVATOR POSITION", "AILERON POSITION", "RUDDER POSITION"};
static const double kPos[3] = {1, 1, 1};
static int g_pos_id[3] = {-2, -2, -2}, g_pos_unit = -2;
static void send(int a, double yoke) {
  double v = clamp1(kPos[a] * yoke);
  g_sent_prev[a] = g_sent[a];
  if (g_sent[a] == v) return;
  g_sent[a] = v;
  if (g_pos_unit == -2) g_pos_unit = plat::unit_id("position");
  if (g_pos_id[a] == -2) g_pos_id[a] = plat::avar_id(kPosVar[a]);
  if (g_pos_id[a] >= 0) plat::avar_set(g_pos_id[a], g_pos_unit, 0, v);
}

static void update_out() {
  double passed = dt();
  double pm = G(D_absu_pitch_main_mode), rm = G(D_absu_roll_main_mode);
  bool on = G((D)kOn) != 0;
  double tw[2] = {b2i(on && pm == 2), b2i(on && rm == 2)};
  for (int i = 0; i < 2; i++) {
    double st = 2 * passed;
    g_w[i] += clampv(tw[i] - g_w[i], -st, st);
  }
  double wy = b2i(on && rm >= 1);
  double ek = std::fmax(0.3, G(D_tune_elev_k));
  double ap_p = g_w[0] * G(D_absu_contr_pitch) * 0.6 / ek * G((D)kGainP);
  double ap_r = g_w[1] * G(D_absu_contr_roll) * G((D)kGainR);
  double ap_y = wy * G(D_absu_contr_yaw) * G((D)kGainY);
  P((D)kDbgP, ap_p); P((D)kDbgR, ap_r); P((D)kDbgY, ap_y);
  {
    static int lid[3] = {-1, -1, -1};
    static double last[3] = {NAN, NAN, NAN};
    static const char *const kIn[3] = {"T154_YOKE_IN_Y", "T154_YOKE_IN_X", "T154_YOKE_IN_Z"};
    for (int a = 0; a < 3; a++) {
      if (lid[a] < 0) lid[a] = lvar_id(kIn[a]);
      static const D kTrim[3] = {D_trimmers_int_pitch_trim, D_trimmers_int_roll_trim, D_trimmers_int_yaw_trim};
      double v = g_watch ? pilot(a) + G(kTrim[a]) : sim(yoke_rb[a]);
      v = std::round(clamp1(v) * 1000) / 1000;
      if (schook::slave) continue;
      if (!(v == last[a])) { lvar_set(lid[a], v); last[a] = v; }
    }
  }
  if (!g_watch || sim_paused()) return;
  if (G(D_tu154b2_crew_hascontrol_1) == 1) return;
  auto envd = [](const char *n, double d) { const char *e = getenv(n); return e ? atof(e) : d; };
  static const double kPG28 = envd("T154_PG28", 0.55), kRLo = envd("T154_RLO", 0.445), kRHi = envd("T154_RHI", 0.33);
  static const double kRK = envd("T154_RK", 2.0), kRKHi = envd("T154_RKHI", 3.2);
  static const double kFeelP = envd("T154_FEEL_P", 0.75), kFeelR = envd("T154_FEEL_R", 1.2);
  static const double kTauP = envd("T154_TAU_P", 0.08), kTauR = envd("T154_TAU_R", 0.08);
  static double fp = 0, fr = 0;
  static const double kExpoP = envd("T154_EXPO_P", 0.55);
  const double pin = pilot(0), pin_s = (1 - kExpoP) * pin + kExpoP * pin * pin * pin;
  fp += (pin_s - fp) * std::fmin(1.0, passed / std::fmax(kTauP, 1e-3));
  fr += (pilot(1) - fr) * std::fmin(1.0, passed / std::fmax(kTauR, 1e-3));
  static const SimRef flap_deg = XP("sim/flightmodel/controls/wing1l_fla1def");
  static const SimRef on_gnd = XP("sim/flightmodel/failures/onground_any");
  static double pg = 1.0;
  {
    const double fl = std::fmin(45.0, std::fmax(0.0, flap_deg()));
    const double air = std::fmax(kPG28, 1.0 - (1.0 - kPG28) * fl / 28.0);
    const double want = on_gnd() > 0.5 ? 1.0 : air * kFeelP;
    pg += clampv(want - pg, -0.15 * passed, 0.15 * passed);
  }
  const double ias_k = ias_kt();
  const double rsp = std::fmin(1.0, std::fmax(0.0, (ias_k - 180) / 140));
  const double kRG = kRLo + (kRHi - kRLo) * rsp, kRKs = kRK + (kRKHi - kRK) * rsp;
  static const double kDampQ = envd("T154_DAMP_Q", 0.04);
  static const SimRef q_dps = XP("sim/flightmodel/position/Q");
  const double qfade = std::fmin(1.0, std::fmax(0.0, (ias_k - 60) / 40)) * (1 - std::fmin(1.0, std::fmax(0.0, g_w[0])));
  double qd = q_dps();
  if (!(qd == qd)) qd = 0;
  const double damp_p = clampv(kDampQ * qd * qfade, -0.3, 0.3);
  double out_p = clamp1(fp * pg - damp_p + G(D_controlls_yoke_offset) + G(D_trimmers_int_pitch_trim) + ap_p);
  double ail_corr = std::fmax(0.45, 1 - 0.625 * std::fmax(0.0, G(D_svs_machno)));
  static const double kDampP = envd("T154_DAMP_P", 0.0108);
  static const SimRef p_dps = XP("sim/flightmodel/position/P");
  double pd = p_dps();
  if (!(pd == pd)) pd = 0;
  const double pfade = std::fmin(1.0, std::fmax(0.0, (ias_k - 60) / 40)) * (1 - std::fmin(1.0, std::fmax(0.0, g_w[1])));
  const double damp_r = clampv(kDampP * pd * pfade, -0.25, 0.25);
  double out_r = clamp1((fr * kRG * kFeelR + G(D_trimmers_int_roll_trim)) * ail_corr - damp_r + ap_r);
  static double ped_w = 1;
  {
    const bool tiller_only = G(D_have_pedals) == 1 && G(D_switchers_nosewheel_turn_sel) == 1 && on_gnd() > 0.5;
    const double want_w = tiller_only ? std::fmin(1.0, std::fmax(0.0, (ias_k - 30) / 20)) : 1.0;
    ped_w += clampv(want_w - ped_w, -2 * passed, 2 * passed);
  }
  double out_y = clamp1(pilot(2) * ped_w + G(D_trimmers_int_yaw_trim) + ap_y);
  const double ias_kmh = ias_kt() * 1.852;
  double lag = G((D)kLag);
  if (!(lag == lag) || lag < 0) lag = 1;
  const double k[3] = {std::fmax(2.5, 4.2 - ias_kmh * 0.0018), kRKs, 5.0};
  static const double kRotRate = envd("T154_ROT_RATE", 0.8);
  const double prate = (on_gnd() > 0.5 && ias_k > 60) ? kRotRate : 1.45;
  const double rate[3] = {prate, 2.3, 1.45};
  const double want[3] = {out_p, out_r, out_y};
  for (int a = 0; a < 3; a++) {
    if (!(g_act[a] == g_act[a]) || lag == 0) g_act[a] = want[a];
    double f = std::fmin(1.0, k[a] / std::fmax(lag, 1e-3) * passed);
    double d = (want[a] - g_act[a]) * f, rl = rate[a] / std::fmax(lag, 1e-3) * passed;
    g_act[a] += clampv(d, -rl, rl);
    send(a, g_act[a]);
  }
}

}

void hw_yoke(int axis, double v) {
  if (axis < 0 || axis > 2) return;
  { static double lt[3] = {-100, -100, -100}; double t = run_time(); if (t - lt[axis] > 5) { lt[axis] = t; log("absu_servo: hw axis %d raw %.3f", axis, v); } }
  absu_servo::g_raw[axis] = v < -1 ? -1 : (v > 1 ? 1 : v);
  absu_servo::g_kbd[axis] = 0;
  absu_servo::g_events++;
}
void hw_yoke_step(int axis, double d) {
  if (axis < 0 || axis > 2) return;
  double &k = absu_servo::g_kbd[axis];
  k += d;
  double p = absu_servo::g_sign[axis] * absu_servo::g_raw[axis];
  if (p + k > 1) k = 1 - p; else if (p + k < -1) k = -1 - p;
}
void hw_yoke_center(int mask) {
  for (int a = 0; a < 3; a++) if (mask & (1 << a)) { absu_servo::g_raw[a] = 0; absu_servo::g_kbd[a] = 0; }
}
void hw_yoke_watch(bool on) {
  if (on != absu_servo::g_watch) log("absu_servo: hardware flight controls %s", on ? "intercepted (ABSU drives MSFS)" : "released");
  absu_servo::g_watch = on;
  for (int a = 0; a < 3; a++) { absu_servo::g_sent[a] = NAN; absu_servo::g_act[a] = NAN; }
}
}

T154_SYSTEM(absu_servo_in, 92, ::t154::absu_servo::init_in, ::t154::absu_servo::update_in)
namespace t154 { namespace absu_servo { static void init_out() {} } }
T154_SYSTEM(absu_servo_out, 208, ::t154::absu_servo::init_out, ::t154::absu_servo::update_out)
