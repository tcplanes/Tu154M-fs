// Tu-154M native, ABSU (03/12 night): MSFS servo output of the ABSU (RA-56 actuators -> MSFS flight controls).
//
// Why: in xp154, flight_controls.lua owns the X-Plane surfaces (override_control_surfaces) and adds the RA-56 outputs
// absu/contr_pitch|roll|yaw to the pilot's yoke + trim. In MSFS (CORE decision AF-1) MSFS flies the surfaces from the
// pilot's axes and flight_controls.cpp writes nothing, so the ABSU (and the cockpit trim switches, int_*_trim) never
// reached the sim: "the autopilot does nothing".
//
// How (same pattern as the hardware throttle, hw_throttle): the bridge intercepts (masks) the hardware flight-control
// key events (AXIS_ELEVATOR_SET, AXIS_AILERONS_SET, AXIS_RUDDER_SET, *_SET, keyboard steps, centering) and calls
// hw_yoke*() below. The module then owns the MSFS yoke:
//   - slot 92 (after sc_controls 91, before absu 96 and flight_controls 202): SC/yoke_*_ratio = the pilot's hardware
//     (sc_controls copies YOKE X/Y / RUDDER PEDAL POSITION, which now echo our own output -> feedback; we overwrite)
//   - slot 208 (after flight_controls 202 / trimmers 203): one K:AXIS_*_SET per axis and frame (change-only) with
//       pitch = pilot + yoke_offset + int_pitch_trim + w_p * contr_pitch * 0.6 / max(0.3, tune/elev_k)   (xp154 pitch_cmd)
//       roll  = pilot + int_roll_trim + w_r * contr_roll                                               (xp154 roll_cmd)
//       yaw   = pilot + int_yaw_trim  + w_y * contr_yaw          (pedal units; xp154 rud_cmd = -(pedals + contr_yaw))
//     w_p / w_r: 0..1 weight, 1 while that ABSU channel is engaged (main mode 2), faded at 2/s (no bump on engage /
//     disconnect). In main mode 1 (dampers only, pilot flying) xp154's contr also carries a filtered copy of the pilot's
//     own yoke (absu_controls roll_mode 1 / pitch_mode 1); MSFS's manual handling was tuned without it, so pitch / roll
//     are applied only in mode 2. The yaw damper (no pilot copy) is applied whenever the roll channel is powered.
//     Gains (dyn datarefs, default 1): tu154b2/custom/absu/servo_gain_pitch|roll|yaw; servo_on = 0 -> pass-through.
// Until the bridge reports the intercept (hw_yoke_watch(true)) nothing is sent: MSFS keeps flying the raw axes.
// Sign: AXIS_*_SET raw vs YOKE X/Y / RUDDER PEDAL POSITION is learned from the echo (s = +-1 per axis, YOKE = s * raw);
// defaults: elevator -1 (raw > 0 = push), ailerons / rudder +1. The pilot part is forwarded raw, so a wrong guess can
// only flip the ABSU part, and the echo corrects it within a few frames.
#include "../inst/inst.h"
#include "../../core/sc_hooks.h"
#include "../../core/core_int.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>

namespace t154 {
namespace absu_servo {
using namespace ::t154::inst;

static bool g_watch = false;          // bridge intercepts the hardware flight-control events
static double g_raw[3] = {0, 0, 0};   // last hardware axis value, raw / 16383 (sim axis convention)
static double g_kbd[3] = {0, 0, 0};   // keyboard steps (YOKE convention), cleared by a hardware axis value
static double g_sign[3] = {-1, -1, -1}; // YOKE = sign * raw (sim-measured 03/12 01:05: MSFS AXIS raw + = push / left / left)
static int g_flip_n[3] = {0, 0, 0};
static double g_sent[3] = {NAN, NAN, NAN};   // last raw sent (/16383)
static double g_sent_prev[3] = {NAN, NAN, NAN};
static double g_w[2] = {0, 0};               // pitch / roll weights
static double g_act[3] = {NAN, NAN, NAN};    // booster (actuator) positions, YOKE units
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

// slot 92: pilot input for absu_mode (disconnect on yoke > 0.2), absu_controls (roll_cmd) and flight_controls
static void update_in() {
  if (!g_watch) return;
  if (G(D_tu154b2_crew_hascontrol_1) == 1) return;   // sc_controls: only the crew member with control copies the yoke
  // STAB press: xp154 centers the X-Plane yoke (absu_mode yoke_reset); here the keyboard part
  bool stab = G(D_buttons_console_absu_stab) == 1;
  if (stab && !g_stab_last) { g_kbd[0] = g_kbd[1] = 0; }
  g_stab_last = stab;
  P(D_SC_yoke_pitch_ratio, pilot(0)); P(D_SC_yoke_roll_ratio, pilot(1)); P(D_SC_yoke_heading_ratio, pilot(2));
}

// learn the event sign from the echo: YOKE readback vs what we sent one/two frames ago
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

// COORD 03/12 night: our own K:AXIS_*_SET transmits never reached MSFS while the same events are masked by the bridge
// key group (in-sim: elevator/aileron stayed 0 under hardware input). The surfaces are set directly instead:
// A:ELEVATOR / AILERON / RUDDER POSITION are settable and hold while the axes are masked (sim-tested).
// kPos = MSFS position per YOKE unit (+ = nose up / right); verify in flight (log line at first engage).
static const char *const kPosVar[3] = {"ELEVATOR POSITION", "AILERON POSITION", "RUDDER POSITION"};
static const double kPos[3] = {1, 1, 1};   // sim-measured 03/12 01:05: ELEV/AIL/RUD POSITION + = nose up / roll right / yaw right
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

// slot 208: pilot + trim + ABSU -> MSFS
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
  // 03/12 (user: "the yoke moves, but controls physically take longer to respond"): the cockpit yoke / pedals animate
  // from the pilot's raw input (L:T154_YOKE_IN_Y/X/Z, YOKE convention, + = nose up / right / right), not from
  // A:YOKE X/Y POSITION, so the yoke follows the hand at once while the surfaces lag behind through the booster below
  // (tools/fix_yoke_anim.js points the model at these L:vars). Without the intercept MSFS flies the raw axes: copy them.
  {
    static int lid[3] = {-1, -1, -1};
    static double last[3] = {NAN, NAN, NAN};
    static const char *const kIn[3] = {"T154_YOKE_IN_Y", "T154_YOKE_IN_X", "T154_YOKE_IN_Z"};
    for (int a = 0; a < 3; a++) {
      if (lid[a] < 0) lid[a] = lvar_id(kIn[a]);
      double v = g_watch ? pilot(a) : sim(yoke_rb[a]);
      v = std::round(clamp1(v) * 1000) / 1000;
      if (schook::slave) continue;   // shared cockpit crew: the host's yoke input arrives (bridge/share_link.cpp M_YOKE)
      if (!(v == last[a])) { lvar_set(lid[a], v); last[a] = v; }
    }
  }
  if (!g_watch || sim_paused()) return;
  if (G(D_tu154b2_crew_hascontrol_1) == 1) return;
  // (echo sign learning off: YOKE X/Y no longer echo our output, see send())
  // RC-21 (05/12 user: "pitch is very very sensitive, same with roll ... make sure both feel similar" to X-Plane): pilot
  // gains matched to the X-Plane reference step responses (same harness, 85 t, yoke step 0.15 pitch / 0.25 roll):
  //   pitch: clean 319 kt already equal (dq 4.8 dps) -> 1.0; flaps 28 at ~185 kt MSFS was ~1.7x -> 0.55 in the air.
  //     Scheduled on flap angle, airborne only: on the ground the full gain stays (MSFS rotation already needs more pull
  //     than X-Plane), blended at 0.15 / s after lift-off / touchdown.
  //   roll: MSFS roll power grows faster with speed than X-Plane (5 dps at 184 kt, 5.4 dps at 311 kt there):
  //     gain 0.445 at <= 180 kt .. 0.33 at >= 320 kt, booster k 1.3 / s at <= 180 kt .. 2.6 / s at >= 320 kt (X-Plane 90 % roll rate in 1.8 s at 184 kt, 1.0 s at 311 kt).
  // Env overrides (tests): T154_PG28, T154_RLO, T154_RHI, T154_RK, T154_RKHI.
  auto envd = [](const char *n, double d) { const char *e = getenv(n); return e ? atof(e) : d; };
  static const double kPG28 = envd("T154_PG28", 0.55), kRLo = envd("T154_RLO", 0.445), kRHi = envd("T154_RHI", 0.33);
  static const double kRK = envd("T154_RK", 2.0), kRKHi = envd("T154_RKHI", 3.2);   // 06/12 user ("roll quite sloppy"): booster 1.3 / 2.6 -> 2.0 / 3.2 per s
  // RC-22 (05/12 user: "less sensitive ... more weight, not a paper plane ... more inertia" when hand flying): on top of
  // the X-Plane match, the pilot's yoke (not the ABSU) is softened and smoothed: pitch gain x kFeelP in the air (ground
  // rotation unchanged), roll gain x kFeelR, and a first-order lag on the pilot input (kTauP / kTauR seconds) so the
  // aircraft answers a stick movement progressively instead of at once. Env T154_FEEL_P/R, T154_TAU_P/R.
  // 05/12 user flying RC-22: "unflyable by hand, extremely springy". The RC-22 input lag (0.35 / 0.45 s) in series with
  // the booster lag + rate limit delayed every correction by ~0.6 s -> overshoot and pilot-induced oscillation. Weight
  // now comes from lower gain, the expo centre and pitch / roll RATE damping (adds stability, no delay); the input lag
  // is only a 0.08 s noise filter.
  static const double kFeelP = envd("T154_FEEL_P", 0.75), kFeelR = envd("T154_FEEL_R", 1.2);   // RC-24 user: pitch perfect, roll 20 % lighter (0.75 -> 0.9); 06/12 user: "increase the roll effectiveness, leave the pitch feel" -> 1.2 (+33 %)
  static const double kTauP = envd("T154_TAU_P", 0.08), kTauR = envd("T154_TAU_R", 0.08);
  static double fp = 0, fr = 0;
  // 05/12 user ("pitch on rotation feels very sudden and 0-1 like ... rotation should feel heavy"): the pitch input gets
  // the same expo curve as the cockpit yoke animation (0.45 x + 0.55 x^3: half deflection -> 0.29 elevator), so the first
  // part of the pull is soft and only a firm pull gives full elevator. Env T154_EXPO_P (0 = linear).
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
  // 05/12: pitch-rate damping on the pilot's channel (a heavy aircraft resists a pitch rate: tail damping + inertia that
  // the MSFS model underplays at liftoff). Nose-up rate Q (deg/s, + up) takes kDampQ per deg/s off the elevator, faded
  // in from 60 to 100 kt (no effect while taxiing) and out while the ABSU pitch channel holds the aircraft (g_w[0]).
  // At a 3 deg/s rotation that is 0.12 yoke against the pull, so the nose comes up progressively. Env T154_DAMP_Q.
  static const double kDampQ = envd("T154_DAMP_Q", 0.04);
  static const SimRef q_dps = XP("sim/flightmodel/position/Q");
  const double qfade = std::fmin(1.0, std::fmax(0.0, (ias_k - 60) / 40)) * (1 - std::fmin(1.0, std::fmax(0.0, g_w[0])));
  double qd = q_dps();
  if (!(qd == qd)) qd = 0;
  const double damp_p = clampv(kDampQ * qd * qfade, -0.3, 0.3);
  double out_p = clamp1(fp * pg - damp_p + G(D_controlls_yoke_offset) + G(D_trimmers_int_pitch_trim) + ap_p);
  // 03/12 (pilot report "way too twitchy in roll and pitch"): xp154 flight_controls.lua scales the aileron travel with
  // Mach (ail_corr = 1 - 0.625 M: 0.81 at M0.3, 0.5 at M0.8) and moves every surface through a first-order RM-100
  // booster lag (pitch 7 - 0.002 x IAS km/h, roll 7, rudder 10 per second). Both were missing: the stick drove the MSFS
  // surfaces 1:1 and instantly. The ABSU term stays unscaled (its loop gains were tuned on the surface command).
  double ail_corr = std::fmax(0.45, 1 - 0.625 * std::fmax(0.0, G(D_svs_machno)));
  // 05/12: roll-rate damping on the pilot's channel (same idea as damp_p): kDampP aileron per deg/s of roll rate P
  // (+ right), faded in from 60 to 100 kt and out while the ABSU roll channel is engaged. Env T154_DAMP_P.
  static const double kDampP = envd("T154_DAMP_P", 0.0108);   // RC-24: 0.015 -> 0.012 (roll 20 % lighter) -> 0.0108 (user 05/12: another -10 %)
  static const SimRef p_dps = XP("sim/flightmodel/position/P");
  double pd = p_dps();
  if (!(pd == pd)) pd = 0;
  const double pfade = std::fmin(1.0, std::fmax(0.0, (ias_k - 60) / 40)) * (1 - std::fmin(1.0, std::fmax(0.0, g_w[1])));
  const double damp_r = clampv(kDampP * pd * pfade, -0.25, 0.25);
  double out_r = clamp1((fr * kRG * kFeelR + G(D_trimmers_int_roll_trim)) * ail_corr - damp_r + ap_r);
  // GitHub #9 (06/12, "rudder still steers the nose gear even with the tiller-only option"): MSFS steers the nose wheel
  // from the rudder as well as from its steering (tiller) axis; X-Plane's nosewheel.lua steers from the tiller only when
  // EFB "Separate tiller axis" (have_pedals = 1) and the 63 deg selector (turn_sel = 1) are set. Then, on the ground below
  // 30 kt, the pedals' part of the rudder is faded out (back in by 50 kt), so only the MSFS tiller axis turns the wheel.
  // The cockpit pedals still animate from the raw input (T154_YOKE_IN_Z). 10 deg mode (takeoff / landing): unchanged.
  static double ped_w = 1;
  {
    const bool tiller_only = G(D_have_pedals) == 1 && G(D_switchers_nosewheel_turn_sel) == 1 && on_gnd() > 0.5;
    const double want_w = tiller_only ? std::fmin(1.0, std::fmax(0.0, (ias_k - 30) / 20)) : 1.0;
    ped_w += clampv(want_w - ped_w, -2 * passed, 2 * passed);
  }
  double out_y = clamp1(pilot(2) * ped_w + G(D_trimmers_int_yaw_trim) + ap_y);
  const double ias_kmh = ias_kt() * 1.852;
  // 03/12 eve (user: still "too quick to react"): slower booster + a rate limit (a hydraulic actuator moves at a finite
  // speed). Time constant ~0.24 s pitch at low speed (0.4 s at 900 km/h), 0.25 s roll, 0.2 s rudder; full travel
  // (-1 -> +1) takes at least 1.4 s pitch, 1.2 s roll, 1.4 s rudder. Tunable: tu154b2/custom/absu/servo_lag
  // (multiplies the time constants, default 1, 0 = no lag).
  double lag = G((D)kLag);
  if (!(lag == lag) || lag < 0) lag = 1;
  const double k[3] = {std::fmax(2.5, 4.2 - ias_kmh * 0.0018), kRKs, 5.0};
  // 05/12: on the ground above 60 kt (takeoff roll / rotation) the elevator moves at most 0.8 per second, so a sudden
  // full pull (keyboard / button / quick yoke) still lifts the nose wheel progressively. Env T154_ROT_RATE.
  static const double kRotRate = envd("T154_ROT_RATE", 0.8);
  const double prate = (on_gnd() > 0.5 && ias_k > 60) ? kRotRate : 1.45;   // air unchanged (a slower rate limit = more PIO)
  const double rate[3] = {prate, 2.3, 1.45};   // 06/12: roll rate limit 1.7 -> 2.3 (roll effectiveness)   // YOKE units per second
  const double want[3] = {out_p, out_r, out_y};
  for (int a = 0; a < 3; a++) {
    if (!(g_act[a] == g_act[a]) || lag == 0) g_act[a] = want[a];   // first frame / intercept change / lag off: no lag
    double f = std::fmin(1.0, k[a] / std::fmax(lag, 1e-3) * passed);
    double d = (want[a] - g_act[a]) * f, rl = rate[a] / std::fmax(lag, 1e-3) * passed;
    g_act[a] += clampv(d, -rl, rl);
    send(a, g_act[a]);
  }
}

}  // namespace absu_servo

// ---- bridge entry points (sc_keys.cpp hw_key / sc_api.cpp watch, coordinator patch) --------------------------------
// axis 0 elevator, 1 ailerons, 2 rudder; v = raw event value / 16383 (-1..1)
void hw_yoke(int axis, double v) {
  if (axis < 0 || axis > 2) return;
  { static double lt[3] = {-100, -100, -100}; double t = run_time(); if (t - lt[axis] > 5) { lt[axis] = t; log("absu_servo: hw axis %d raw %.3f", axis, v); } }
  absu_servo::g_raw[axis] = v < -1 ? -1 : (v > 1 ? 1 : v);
  absu_servo::g_kbd[axis] = 0;
  absu_servo::g_events++;
}
// keyboard step in YOKE convention (+ = nose up / right)
void hw_yoke_step(int axis, double d) {
  if (axis < 0 || axis > 2) return;
  double &k = absu_servo::g_kbd[axis];
  k += d;
  double p = absu_servo::g_sign[axis] * absu_servo::g_raw[axis];
  if (p + k > 1) k = 1 - p; else if (p + k < -1) k = -1 - p;
}
// centering keys: mask bit 0 elevator, 1 ailerons, 2 rudder
void hw_yoke_center(int mask) {
  for (int a = 0; a < 3; a++) if (mask & (1 << a)) { absu_servo::g_raw[a] = 0; absu_servo::g_kbd[a] = 0; }
}
void hw_yoke_watch(bool on) {
  if (on != absu_servo::g_watch) log("absu_servo: hardware flight controls %s", on ? "intercepted (ABSU drives MSFS)" : "released");
  absu_servo::g_watch = on;
  for (int a = 0; a < 3; a++) { absu_servo::g_sent[a] = NAN; absu_servo::g_act[a] = NAN; }
}
}  // namespace t154

T154_SYSTEM(absu_servo_in, 92, ::t154::absu_servo::init_in, ::t154::absu_servo::update_in)
namespace t154 { namespace absu_servo { static void init_out() {} } }
T154_SYSTEM(absu_servo_out, 208, ::t154::absu_servo::init_out, ::t154::absu_servo::update_out)
