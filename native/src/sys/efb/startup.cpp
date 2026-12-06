// Tu-154M native EFB: aircraft startup states (efb_win/efb_startup.lua) - Cold and dark / Turnaround (on APU) / Ready
// for departure, applied through the aircraft's own switch datarefs (the reset lists of the panels = cold, the
// dataref_creator defaults = engines running; tools/efb_gen_startup.js), the APU panel and the hot-start items.
// Load-time default (efb_startup.txt in \work\): early phase decided before 0.25 s (the panels reset at 0.3 s), engines
// put into the wanted state during the first 2.5 s, the full state applied at 11 s.
// Commands: tu154b2/custom/efb_win/state/{cold_dark, turnaround, ready_departure, cancel},
// tu154b2/custom/startup/apply_{cold_dark, turnaround, ready}.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include "efb.h"
#include "startup.h"
#include "texts.gen.h"
#include "../misc/work_file.h"
#include "../../core/core_int.h"

namespace t154 {
namespace inst { namespace pkp { void erect(); } namespace mgv { void erect(); } }   // Ready: gyros erected
namespace efb {

// ---- name-bound refs (custom datarefs -> dyn id, X-Plane sim/... -> sim(); bound in init) -------------------------------
struct R {
  int id = -1; const char *simn = nullptr; int idx = -1;
  double v() const { return id >= 0 ? get((D)id) : simn ? sim(simn, idx) : 0; }
  void s(double x) const { if (id >= 0) set((D)id, x); else if (simn) sim_set(simn, x, idx); }
};
static char gPool[4096];
static int gPoolN = 0;
static const char *keep(const char *s, int n) {
  if (gPoolN + n + 1 > (int)sizeof gPool) return "";
  char *p = gPool + gPoolN; memcpy(p, s, n); p[n] = 0; gPoolN += n + 1; return p;
}
static R ref(const char *name) {
  R r;
  if (!strncmp(name, "sim/", 4) && strncmp(name, "sim/custom/", 11)) {
    const char *b = strchr(name, '[');
    if (b) { r.simn = keep(name, (int)(b - name)); r.idx = atoi(b + 1); } else r.simn = keep(name, (int)strlen(name));
  } else r.id = dyn(name, 'f');
  return r;
}

static const char *SW = "tu154b2/custom/switchers/";
static R sw(const char *n) { char b[128]; snprintf(b, sizeof b, "%s%s", SW, n); return ref(b); }

static R LIST[160];
static R BATS[4], VUS[2], GENS[3];
static R N2[3], N1[3], RUN[3], BURN[3], MIX[3], FUEL_IN[3], EGT[3];
static R apu_n1, apu_ready, apu_doors, apu_bleed_doors, apu_start_btn, apu_stop_btn, rt12_hold, frame_time;
static R onground_all, onground_any, gs, y_agl, oat, ismaster, thr_all, fire_vlv_open[3];
static R pump_t1[4], fire_valve[3], fire_main, apu_main, apu_mode, apu_rap, apu_gen, apu_air_bleed, apu_fire_crane, apu_fire_cap;
static R air_valve_l, air_valve_r, air_valve_both, eng_valve[3], tks_state, cold_seq, bus27_connect, starter, gpu_on, park;
static R taxi_ext[2], taxi_mode[2], groza1, groza2, wxr_mode, hyd_p2, hyd_p3, hyd_conn, accum_fill, antiice_eng[3];
static R slider[7], anim_d[8];   // catering, fuel_tanker, ladder_1, ladder_2, gear_blocks, sensors_caps, engine_caps, gpu_present
static bool power_item[160];
enum { A_CATER, A_TANKER, A_LAD1, A_LAD2, A_CHOCK, A_SENS, A_ENGC, A_GPU };

struct XtItem { const char *dr; double cold, ready; };   // ready NAN = left as it is
static const XtItem XT[] = {
  {"sim/custom/kontur/left_power", 0, 1}, {"sim/custom/kontur/right_power", 0, 1}, {"sim/custom/ubs/left_power", 0, 1},
  {"sim/custom/ubs/right_power", 0, 1}, {"sim/custom/uns1_on", 0, 1}, {"sim/custom/uns2_on", 0, 1}, {"sim/custom/tcas2000/mode", 0, 5},
  {"sim/custom/tcas2000/tcas_pwr", 0, 1}, {"sim/custom/kontur/weather_sys", 0, 1}, {"sim/custom/kontur/weather_mode", 0, 1},
  {"sim/custom/switchers/eng/szt_1", 0, 1}, {"sim/custom/switchers/eng/szt_2", 0, 1}, {"sim/custom/switchers/eng/szt_3", 0, 1},
  {"tu154b2/custom/buttons/console/absu_throt_off_1", 1, 0}, {"tu154b2/custom/buttons/console/absu_throt_off_2", 1, 0},
  {"tu154b2/custom/buttons/console/absu_throt_off_3", 1, 0}, {"sim/custom/gauges/eng/eng1_temp_ctrl", 0, 1},
  {"sim/custom/gauges/eng/eng2_temp_ctrl", 0, 1}, {"sim/custom/gauges/eng/eng3_temp_ctrl", 0, 1}, {"sim/custom/b2/vvr_1", 0, 1},
  {"sim/custom/b2/vvr_2", 0, 1}, {"sim/custom/b2/art", 0, 1}, {"sim/custom/gauges/eng/vibro_pwr1", 0, 1},
  {"sim/custom/gauges/eng/vibro_pwr2", 0, 1}, {"sim/custom/gauges/eng/vibro_pwr3", 0, 1}, {"tu154b2/custom/kontur/srpbz", 0, NAN},
};
static const int XTN = sizeof XT / sizeof XT[0];
static R XTR[XTN];

// turnaround exceptions: value, or DEF (= the engines-running default)
static const double DEF = 1e30;
struct Ovr { const char *dr; double v; };
static const Ovr OVR_TURN[] = {
  {"tu154b2/custom/lights/nav_lights_set", 1}, {"tu154b2/custom/lights/tail_light_set", 1},
  {"tu154b2/custom/switchers/ovhd/sign_nosmoke", 1}, {"tu154b2/custom/switchers/ovhd/sign_belts", 0},
  {"tu154b2/custom/switchers/ovhd/spu_on", 1}, {"tu154b2/custom/switchers/ovhd/vhf_1_on", 1}, {"tu154b2/custom/switchers/ovhd/vhf_2_on", 1},
  {"tu154b2/custom/switchers/ovhd/sgs_on", 1}, {"tu154b2/custom/switchers/eng/fire_main_switch", 1},
  {"tu154b2/custom/switchers/fuel/fuel_meter_on", 1}, {"tu154b2/custom/switchers/fuel/fuel_meter_mech_on", 1},
  {"tu154b2/custom/switchers/airbleed/cockpit_mode_set", DEF}, {"tu154b2/custom/switchers/airbleed/cabin1_mode_set", DEF},
  {"tu154b2/custom/switchers/airbleed/cabin2_mode_set", DEF}, {"tu154b2/custom/switchers/airbleed/left_sys_mode_set", DEF},
  {"tu154b2/custom/switchers/airbleed/right_sys_mode_set", DEF}, {"tu154b2/custom/switchers/airbleed/psvp_left_on", DEF},
  {"tu154b2/custom/switchers/airbleed/psvp_right_on", DEF},
};
static signed char ovr_turn[160];   // index into OVR_TURN, -1 none
static signed char ready_antiice[160];

static const double IDLE_N2 = 61.5;
static bool eng_running(int i) { return N2[i].v() > 50 && BURN[i].v() > 0; }
static int n_running() { int n = 0; for (int i = 0; i < 3; i++) n += eng_running(i); return n; }
static bool any_turning() { for (int i = 0; i < 3; i++) if (N2[i].v() > 5) return true; return false; }
static bool apu_running() { return apu_n1.v() > 90; }
static bool on_ground() { return onground_all.v() == 1; }
static bool stopped() { return gs.v() < 1.0; }
static bool guest() { return ismaster.v() == 1; }
static void set_all(R *l, int n, double v) { for (int i = 0; i < n; i++) l[i].s(v); }
static bool cold_oat() { return oat.v() <= 5; }

static void apply_list(int kind) {   // kind 0 cold, 1 turn, 2 ready
  for (int i = 0; i < kSwListN && i < 160; i++) {
    if (power_item[i]) continue;
    double v = kind == ST_READY ? kSwList[i].def : kSwList[i].cold;
    if (kind == ST_TURN && ovr_turn[i] >= 0) { double o = OVR_TURN[ovr_turn[i]].v; v = o == DEF ? kSwList[i].def : o; }
    if (kind == ST_READY && ready_antiice[i]) v = cold_oat() ? 1 : 0;
    if (!std::isnan(v)) LIST[i].s(v);
  }
}
static void apply_xt(int kind) {
  for (int i = 0; i < XTN; i++) { double v = kind == ST_READY ? XT[i].ready : XT[i].cold; if (!std::isnan(v)) XTR[i].s(v); }
}
static void ground(int kind) {
  if (kind == ST_COLD) {
    for (int k = 0; k < 7; k++) slider[k].s(0);
    anim_d[A_CATER].s(0); anim_d[A_TANKER].s(0); anim_d[A_LAD1].s(0); anim_d[A_LAD2].s(0);
    anim_d[A_CHOCK].s(1); anim_d[A_SENS].s(1); anim_d[A_ENGC].s(1); anim_d[A_GPU].s(1);
  } else if (kind == ST_TURN) {
    anim_d[A_CHOCK].s(1); slider[4].s(1); anim_d[A_LAD1].s(1); slider[2].s(1); slider[3].s(1); slider[6].s(1);
    anim_d[A_CATER].s(1); anim_d[A_TANKER].s(1);
    anim_d[A_SENS].s(0); anim_d[A_ENGC].s(0); anim_d[A_GPU].s(0);
  } else {
    ipad_btn(4, 1, BEGIN); ipad_btn(4, 1, END);   // t154_efb/x/gnd_remove_all
    for (int k = 0; k < 7; k++) slider[k].s(0);
    for (int k = 0; k < 8; k++) anim_d[k].s(0);
  }
}
static void extras(int kind) {
  starter.s(0); gpu_on.s(0); park.s(1);
  bool taxi = kind == ST_READY;
  taxi_ext[0].s(taxi ? 1 : 0); taxi_ext[1].s(taxi ? 1 : 0);
  taxi_mode[0].s(taxi ? -1 : 0); taxi_mode[1].s(taxi ? -1 : 0);
  if (kind == ST_TURN) for (int k = 0; k < 3; k++) eng_valve[k].s(0);
  if (kind != ST_COLD) bus27_connect.s(1);
  if (kind == ST_COLD) {
    hyd_p2.s(0); hyd_p3.s(0); hyd_conn.s(0); accum_fill.s(0);
    for (int k = 0; k < 3; k++) eng_valve[k].s(0);
    air_valve_l.s(0); air_valve_r.s(0); air_valve_both.s(0); apu_air_bleed.s(0);
  }
  groza1.s(kind == ST_COLD ? 0 : 1);
  groza2.s(kind == ST_READY ? 1 : 0);
  wxr_mode.s(kind == ST_READY ? 1 : 0);
  apply_xt(kind);
}
static void apu_switches_off() { apu_air_bleed.s(0); apu_main.s(0); apu_mode.s(0); apu_rap.s(0); apu_gen.s(0); }
// 06/12 user (MSFS 2020 native, cold & dark at load: engine 3 stop lever open + starter cranking): the A:var write of the
// mixture did not close a lever MSFS 2020 brought along at load - the key event goes too.
static void mix_close_k(int i) { char c[48]; snprintf(c, sizeof c, "0 (>K:MIXTURE%d_SET)", i + 1); plat::calc(c); }
static void engines_stop() { for (int i = 0; i < 3; i++) { MIX[i].s(0); mix_close_k(i); } }

// ---- job runner -----------------------------------------------------------------------------------------------------
struct Step {
  int text;                       // Tx or -1 (keep)
  bool (*skip)();
  double delay;
  void (*fn)();
  void (*each)(double);
  double hold;                    // > 0: done after hold s
  bool (*cond)(double);
  double timeout;
  void (*on_timeout)();
  bool started; double t0;
};
struct Job {
  bool active; int kind; Step steps[24]; int n, i; double t, t_step; int text; char warn[200];
  bool rt12, apu_failed, hot[3], from_load;
};
static Job J;
static int gDefault = ST_COLD;   // -1 none, else StartState; 05/12 user: cold and dark unless the EFB default says otherwise
static double gClock = 0;
static bool gLoadDone = false;
static int gEarly = -1;      // -1 undecided, 0 no, 1 yes
static int gLastKey = -1, gLastState = 0;
static double gLastT = -100;
static D d_sb = (D)-1;

static const Tx STATE_NAME[3] = {TX_ss_cold, TX_ss_turn, TX_ss_ready};
static void warn_add(const char *s) {
  size_t l = strlen(J.warn);
  if (l) { strncat(J.warn, "; ", sizeof J.warn - l - 1); l = strlen(J.warn); }
  strncat(J.warn, s, sizeof J.warn - l - 1);
}
static void rt12_restore() { if (J.rt12) { rt12_hold.s(0); J.rt12 = false; } }
static void release() {
  rt12_restore();
  apu_start_btn.s(0); apu_stop_btn.s(0);
  if (apu_air_bleed.v() != 0) apu_air_bleed.s(0);
  air_valve_l.s(0); air_valve_r.s(0);
}
static void finish(Tx key, int glyph) {
  if (!J.active) return;
  apu_start_btn.s(0);
  release();
  J.active = false;
  gLastKey = key; gLastState = J.kind; gLastT = now();
  char m[300];
  snprintf(m, sizeof m, "%s%s%s", L(key), J.warn[0] ? " - " : "", J.warn);
  toast(L(STATE_NAME[J.kind]), m, glyph);
  log("efb: startup state %d: %s", J.kind, kTxKey[key]);
  dirty();
}
void startup_cancel() { if (J.active) finish(TX_ss_cancelled, GL_warn); }

static void job_tick(double dt) {
  J.t += dt;
  if (J.i >= J.n) { finish(TX_ss_done, GL_check); return; }
  Step &s = J.steps[J.i];
  if (!s.started) {
    if (s.skip && s.skip()) { J.i++; J.t_step = J.t; return; }
    if (J.t - J.t_step < s.delay) return;
    s.started = true; s.t0 = J.t;
    if (s.text >= 0) J.text = s.text;
    dirty();
    if (s.fn) s.fn();
  }
  double el = J.t - s.t0;
  if (s.each) s.each(el);
  bool done = true;
  if (s.hold > 0) done = el >= s.hold;
  else if (s.cond) done = s.cond(el);
  if (!done && s.timeout > 0 && el > s.timeout) { if (s.on_timeout) s.on_timeout(); done = true; }
  if (done) { J.i++; J.t_step = J.t; }
}

static Step &add(int text) {
  Step &s = J.steps[J.n < 24 ? J.n++ : 23];
  memset(&s, 0, sizeof s);
  s.text = text;
  return s;
}
static void hot_start_steps() {
  Step *s = &add(TX_st_fuel);
  s->skip = [] { return n_running() == 3; };
  s->fn = [] {
    for (int k = 0; k < 4; k++) pump_t1[k].s(1);
    for (int k = 0; k < 3; k++) fire_valve[k].s(1);
    fire_main.s(1);
    if (thr_all.v() > 0.1) warn_add(L(TX_ss_thr_warn));
    J.rt12 = true; rt12_hold.s(1);
    for (int i = 0; i < 3; i++) if (!eng_running(i)) MIX[i].s(0);
  };
  s->cond = [](double t) {
    if (t < 2.5) return false;
    bool ok = true;
    for (int k = 0; k < 3; k++) if (fire_vlv_open[k].v() < 0.95) ok = false;
    return ok || t > 6;
  };
  s = &add(TX_st_eng_start);
  s->skip = [] { return n_running() == 3; };
  s->fn = [] { for (int i = 0; i < 3; i++) J.hot[i] = !eng_running(i); };
  s->each = [](double t) {
    if (t > 2.5) return;
    for (int i = 0; i < 3; i++)
      if (J.hot[i]) { MIX[i].s(1); FUEL_IN[i].s(1); RUN[i].s(1); if (N2[i].v() < IDLE_N2 - 2) N2[i].s(IDLE_N2); }
  };
  s->cond = [](double t) { return t > 4 && n_running() == 3; };
  s->timeout = 15;
  s->on_timeout = [] {
    char bad[16] = "";
    for (int i = 0; i < 3; i++) if (!eng_running(i)) { char d[4]; snprintf(d, sizeof d, "%s%d", bad[0] ? ", " : "", i + 1); strncat(bad, d, sizeof bad - strlen(bad) - 1); }
    if (bad[0]) { char m[160]; snprintf(m, sizeof m, L(TX_ss_eng_fail), bad); warn_add(m); }
  };
  // (EGT settle wait: skipped in xp154 since 2026-11-14)
  s = &add(-1);
  s->fn = [] { rt12_restore(); };
}
static void apu_start_steps() {
  Step *s = &add(TX_st_apu_doors);
  s->skip = apu_running;
  s->fn = [] { apu_fire_crane.s(1); apu_fire_cap.s(0); apu_main.s(1); apu_mode.s(1); };
  s->cond = [](double) { return apu_doors.v() > 0.92; };
  s->timeout = 15;
  s = &add(TX_st_apu_start);
  s->skip = apu_running; s->delay = 0.5;
  s->fn = [] { apu_start_btn.s(1); };
  s->each = [](double t) { if (t > 1.0) apu_start_btn.s(0); };
  s->cond = [](double t) { return t > 1.2 && apu_n1.v() > 92 && apu_ready.v() > 0; };
  s->timeout = 90;
  s->on_timeout = [] { warn_add(L(TX_ss_apu_fail)); J.apu_failed = true; };
  s = &add(TX_st_apu_gen);
  s->skip = [] { return J.apu_failed; };
  s->fn = [] { apu_main.s(1); apu_mode.s(1); apu_rap.s(1); apu_gen.s(1); set_all(VUS, 2, 1); apu_air_bleed.s(1); };
  s->hold = 6;
  s = &add(-1);
  s->fn = [] { apu_air_bleed.s(0); };
}
static void apu_stop_steps() {
  Step *s = &add(TX_st_apu_stop);
  s->skip = [] { return apu_n1.v() < 5 && apu_doors.v() < 0.05 && apu_main.v() == 0; };
  s->fn = [] { apu_air_bleed.s(-1); apu_rap.s(0); apu_gen.s(0); };
  s->cond = [](double t) { return t > 1.5 && (apu_bleed_doors.v() < 0.05 || t > 7); };
  s = &add(-1);
  s->fn = [] { apu_air_bleed.s(0); apu_stop_btn.s(1); };
  s->hold = 1.0;
  s = &add(-1);
  s->fn = [] { apu_stop_btn.s(0); apu_switches_off(); };
  s->hold = 0.5;
}
static void skv_steps() {
  Step *s = &add(TX_st_skv);
  s->fn = [] { air_valve_l.s(1); air_valve_r.s(1); };
  s->hold = 12;
  s = &add(-1);
  s->fn = [] { air_valve_l.s(0); air_valve_r.s(0); };
}
static void build(int kind) {
  memset(&J, 0, sizeof J);
  J.kind = kind; J.text = TX_st_switches;
  if (kind == ST_COLD) {
    Step *s = &add(TX_st_eng_stop);
    s->fn = [] { engines_stop(); set_all(BATS, 4, 1); apply_list(ST_COLD); extras(ST_COLD); ground(ST_COLD); };
    apu_stop_steps();
    s = &add(TX_st_power_off);
    s->fn = [] { apu_switches_off(); apu_fire_crane.s(0); };
    s->cond = [](double t) { return t > 4 && (apu_doors.v() < 0.05 || t > 10); };
    s = &add(-1);
    s->fn = [] { set_all(GENS, 3, 0); set_all(VUS, 2, 0); set_all(BATS, 4, 0); };
    s = &add(TX_st_spin_down);
    s->cond = [](double) { return !any_turning(); };
    s->timeout = 120;
    s = &add(-1);
    s->fn = [] { tks_state.s(2); cold_seq.s(cold_seq.v() + 1); };
  } else if (kind == ST_TURN) {
    Step *s = &add(TX_st_switches);
    s->fn = [] { set_all(BATS, 4, 1); apply_list(ST_TURN); extras(ST_TURN); ground(ST_TURN); };
    apu_start_steps();
    s = &add(TX_st_eng_stop);
    s->fn = [] { engines_stop(); set_all(GENS, 3, 0); };
    skv_steps();
  } else {
    Step *s = &add(TX_st_switches);
    s->fn = [] {
      set_all(BATS, 4, 1); set_all(VUS, 2, 1); set_all(GENS, 3, 1);
      apply_list(ST_READY); extras(ST_READY); ground(ST_READY);
      for (int i = 0; i < 3; i++) MIX[i].s(1);
      inst::pkp::erect(); inst::mgv::erect();   // MSFS port: Ready = verticals erected (BKK vote stays clear)
    };
    hot_start_steps();
    s = &add(-1);
    s->fn = [] { set_all(GENS, 3, 1); set_all(VUS, 2, 1); tks_state.s(1); inst::pkp::erect(); inst::mgv::erect(); };
    apu_stop_steps();
    skv_steps();
  }
  J.active = true;
}

static bool can_apply() { return on_ground() && stopped(); }
static void start_job(int kind, bool from_load) {
  if (!can_apply()) { toast(L(STATE_NAME[kind]), L(TX_ss_refused), GL_warn); sound("error"); return; }
  if (J.active) finish(TX_ss_cancelled, GL_warn);
  build(kind);
  J.from_load = from_load;
  log("efb: startup state %d%s: started", kind, from_load ? " (aircraft load default)" : "");
  dirty();
}
void startup_apply(int which) {
  if (which < 0 || which > 2) return;
  if (guest()) { toast(L(STATE_NAME[which]), L(TX_ss_guest), GL_info); return; }
  start_job(which, false);
}
bool startup_busy() { return J.active; }
const char *startup_step_text() { return J.active ? L((Tx)J.text) : ""; }
float startup_progress() { return J.active ? (float)fmax(0, fmin(1, (double)J.i / (J.n > 0 ? J.n : 1))) : 0.f; }
int startup_kind() { return J.active ? J.kind : -1; }
int startup_last(double &t, int &state) { t = gLastT; state = gLastState; return gLastKey; }
int startup_default() { return gDefault; }
void startup_set_default(int v) {
  gDefault = v < 0 || v > 2 ? -1 : v;
  FILE *f = t154::misc::open_work_file("efb_startup.txt", "w");   // 05/12: the exe work folder (was a raw \work path)
  static const char *N[3] = {"cold", "turn", "ready"};
  if (f) { fprintf(f, "default=%s\n", gDefault < 0 ? "none" : N[gDefault]); fclose(f); }
  dirty();
}
bool startup_can_apply() { return can_apply(); }
int startup_engines_running() { return n_running(); }
bool startup_apu_running() { return apu_running(); }
double startup_apu_n1() { return apu_n1.v(); }
bool startup_batteries() { return BATS[0].v() > 0; }
bool startup_on_ground() { return on_ground(); }
bool startup_stopped() { return stopped(); }

static bool ground_at_load() { return (onground_any.v() == 1 || y_agl.v() < 3) && stopped(); }
// COORD 03/12: loaded (or the exe restarted) while airborne with the sim's engines turning: X-Plane's xp154 then runs its
// panels' "engines running" positions (startup_running = 1). Without this every switch stayed at its cold default and the
// fuel shut-off flamed the engines out. Flight configuration, no ground items (no park brake / taxi lights / chocks).
static int gAir = -1;   // -1 undecided, 0 no, 1 yes (engines already running at load: airborne, runway start, exe restart)
static bool gAirGround = false;
static void air_flight_config(bool lists) {
  set_all(BATS, 4, 1); set_all(VUS, 2, 1); set_all(GENS, 3, 1);
  for (int k = 0; k < 4; k++) pump_t1[k].s(1);
  for (int i = 0; i < 3; i++) { fire_valve[i].s(1); MIX[i].s(1); FUEL_IN[i].s(1); RUN[i].s(1); }
  if (!lists) return;
  apply_list(ST_READY); apply_xt(ST_READY);
  starter.s(0); if (!gAirGround) { gpu_on.s(0); park.s(0); } bus27_connect.s(1); groza1.s(1); groza2.s(1); wxr_mode.s(1);
  tks_state.s(1);
}
static void load_tick() {
  int def = gDefault;
  if (gAir < 0 && gClock < 0.25) {
    bool turning = false;
    for (int i = 0; i < 3; i++) if (N2[i].v() > 50) turning = true;
    if (turning && !guest()) { gAir = 1; gAirGround = ground_at_load() || on_ground(); }
  }
  if (gAir == 1) {
    if (gClock < 2.5) air_flight_config(false);
    // 03/12 sim: kskv_cond puts the chocks on during its first 10 s while N2 < 10, and N2 reads 0 until SimConnect data
    // arrives -> a runway start had chocks = park brake held at full thrust. Engines running: no chocks / covers.
    if (gClock < 11) { anim_d[A_CHOCK].s(0); anim_d[A_SENS].s(0); anim_d[A_ENGC].s(0); }
    if (!gLoadDone && gClock >= 1.0) { air_flight_config(true); gLoadDone = true; log("efb: %s load: flight configuration applied (engines running)", gAirGround ? "ground" : "airborne"); }
    return;
  }
  if (gEarly < 0 || (gEarly == 0 && gClock < 0.25)) {
    gEarly = (def >= 0 && ground_at_load() && !guest()) ? 1 : 0;
    if (gEarly == 1) log("efb: startup state %d: early phase at %.2f s", def, gClock);
  }
  if (gEarly == 1 && gClock < 2.5) {
    if (def == ST_READY) {
      set_all(BATS, 4, 1); set_all(VUS, 2, 1); set_all(GENS, 3, 1);
      for (int k = 0; k < 4; k++) pump_t1[k].s(1);
      for (int i = 0; i < 3; i++) {
        fire_valve[i].s(1); MIX[i].s(1); FUEL_IN[i].s(1); RUN[i].s(1);
        if (N2[i].v() < IDLE_N2 - 2) N2[i].s(IDLE_N2);
        if (gClock < 1.0 && N1[i].v() < 26) N1[i].s(26);
      }
    } else if (gClock < 1.0) {
      static bool kSent = false;
      for (int i = 0; i < 3; i++) {
        MIX[i].s(0);
        if (!kSent && gClock >= 0.2) mix_close_k(i);
        if (N2[i].v() > 0.5 || RUN[i].v() > 0) { RUN[i].s(0); N2[i].s(0); N1[i].s(0); }
      }
      if (gClock >= 0.2) kSent = true;
    }
  }
  if (gClock >= 11) {
    gLoadDone = true;
    if (def < 0) return;
    if (gEarly != 1) log("efb: startup state %d: early phase NOT run", def);
    if (guest()) return;
    if (!can_apply()) { toast(L(TX_ss_load_applied), L(TX_ss_load_skipped), GL_warn); return; }
    start_job(def, true);
    toast(L(TX_ss_load_applied), L(STATE_NAME[def]), GL_check);
  }
}

static const char *CMDS[4] = {"tu154b2/custom/efb_win/state/cold_dark", "tu154b2/custom/efb_win/state/turnaround",
                              "tu154b2/custom/efb_win/state/ready_departure", "tu154b2/custom/efb_win/state/cancel"};
static const char *ALIAS[3] = {"tu154b2/custom/startup/apply_cold_dark", "tu154b2/custom/startup/apply_turnaround", "tu154b2/custom/startup/apply_ready"};

static void init() {
  // default from \work\efb_startup.txt
  FILE *f = t154::misc::open_work_file("efb_startup.txt", "r");
  if (f) {
    char b[64] = "";
    if (fgets(b, sizeof b, f)) {
      if (strstr(b, "default=cold")) gDefault = ST_COLD;
      else if (strstr(b, "default=turn")) gDefault = ST_TURN;
      else if (strstr(b, "default=ready")) gDefault = ST_READY;
      else if (strstr(b, "default=none")) gDefault = -1;
    }
    fclose(f);
  }
  static const char *BN[4] = {"eng/bat1_on", "eng/bat2_on", "eng/bat3_on", "eng/bat4_on"};
  for (int i = 0; i < 4; i++) BATS[i] = sw(BN[i]);
  VUS[0] = sw("eng/bus27_vu1"); VUS[1] = sw("eng/bus27_vu2");
  GENS[0] = sw("eng/gen_1_on"); GENS[1] = sw("eng/gen_2_on"); GENS[2] = sw("eng/gen_3_on");
  for (int i = 0; i < kSwListN && i < 160; i++) {
    LIST[i] = ref(kSwList[i].dr);
    power_item[i] = false;
    for (R *r : {&BATS[0], &BATS[1], &BATS[2], &BATS[3], &VUS[0], &VUS[1], &GENS[0], &GENS[1], &GENS[2]}) if (r->id == LIST[i].id && r->id >= 0) power_item[i] = true;
    ovr_turn[i] = -1;
    for (int k = 0; k < (int)(sizeof OVR_TURN / sizeof OVR_TURN[0]); k++) if (!strcmp(OVR_TURN[k].dr, kSwList[i].dr)) ovr_turn[i] = (signed char)k;
    ready_antiice[i] = !strncmp(kSwList[i].dr, "tu154b2/custom/switchers/eng/antiice_eng_", 41);
  }
  char b[128];
  for (int i = 0; i < 3; i++) {
    snprintf(b, sizeof b, "sim/flightmodel/engine/ENGN_N2_[%d]", i); N2[i] = ref(b);
    snprintf(b, sizeof b, "sim/flightmodel/engine/ENGN_N1_[%d]", i); N1[i] = ref(b);
    snprintf(b, sizeof b, "sim/flightmodel/engine/ENGN_running[%d]", i); RUN[i] = ref(b);
    snprintf(b, sizeof b, "sim/flightmodel2/engines/engine_is_burning_fuel[%d]", i); BURN[i] = ref(b);
    snprintf(b, sizeof b, "sim/cockpit2/engine/actuators/mixture_ratio[%d]", i); MIX[i] = ref(b);
    snprintf(b, sizeof b, "tu154b2/custom/start/fuel_in_%d", i + 1); FUEL_IN[i] = ref(b);
    snprintf(b, sizeof b, "tu154b2/custom/lights/engines/egt_nk8_%d", i + 1); EGT[i] = ref(b);
    snprintf(b, sizeof b, "tu154b2/custom/fuel/fire_vlv_open_%d", i + 1); fire_vlv_open[i] = ref(b);
    snprintf(b, sizeof b, "fuel/fire_valve_%d", i + 1); fire_valve[i] = sw(b);
    snprintf(b, sizeof b, "airbleed/eng_valve_%d", i + 1); eng_valve[i] = sw(b);
    snprintf(b, sizeof b, "eng/antiice_eng_%d", i + 1); antiice_eng[i] = sw(b);
  }
  for (int k = 0; k < 4; k++) { snprintf(b, sizeof b, "fuel/pump_tank1_%d", k + 1); pump_t1[k] = sw(b); }
  apu_n1 = ref("tu154b2/custom/eng/apu_n1"); apu_ready = ref("tu154b2/custom/eng/apu_ready");
  apu_doors = ref("tu154b2/custom/anim/apu_doors"); apu_bleed_doors = ref("tu154b2/custom/eng/apu_air_doors");
  apu_start_btn = ref("tu154b2/custom/buttons/eng/apu_start"); apu_stop_btn = ref("tu154b2/custom/buttons/eng/apu_stop");
  rt12_hold = ref("tu154b2/custom/startup/rt12_hold");
  onground_all = ref("sim/flightmodel/failures/onground_all"); onground_any = ref("sim/flightmodel/failures/onground_any");
  gs = ref("sim/flightmodel2/position/groundspeed"); y_agl = ref("sim/flightmodel/position/y_agl");
  oat = ref("sim/weather/temperature_ambient_c"); ismaster = ref("tu154b2/crew/ismaster");
  thr_all = ref("sim/cockpit2/engine/actuators/throttle_ratio_all");
  fire_main = sw("eng/fire_main_switch"); apu_main = sw("eng/apu_main_switch"); apu_mode = sw("eng/apu_start_mode");
  apu_rap = ref("sim/custom/gauges/elec/apu_rap_sel"); apu_gen = sw("eng/apu_gen_on"); apu_air_bleed = sw("eng/apu_air_bleed");
  apu_fire_crane = ref("sim/custom/b2/apu_fire_crane"); apu_fire_cap = ref("sim/custom/b2/apu_fire_crane_cap");
  air_valve_l = sw("airbleed/air_valve_left"); air_valve_r = sw("airbleed/air_valve_right"); air_valve_both = sw("airbleed/air_valve_both");
  tks_state = ref("tu154b2/custom/tks/startup_state"); cold_seq = ref("tu154b2/custom/startup/cold_seq");
  bus27_connect = sw("eng/bus27_connect"); starter = sw("eng/starter_switch"); gpu_on = sw("eng/gpu_on");
  park = ref("tu154b2/custom/controll/parking_brake");
  taxi_ext[0] = ref("tu154b2/custom/lights/landing_ext_set_L"); taxi_ext[1] = ref("tu154b2/custom/lights/landing_ext_set_R");
  taxi_mode[0] = ref("tu154b2/custom/lights/landing_mode_set_L"); taxi_mode[1] = ref("tu154b2/custom/lights/landing_mode_set_R");
  groza1 = ref("sim/custom/switchers/ovhd/groza_1"); groza2 = ref("sim/custom/switchers/ovhd/groza_2"); wxr_mode = ref("tu154b2/custom/wxr/mode");
  hyd_p2 = sw("hydro/pump_2"); hyd_p3 = sw("hydro/pump_3"); hyd_conn = sw("hydro/connect2to1");
  accum_fill = ref("tu154b2/custom/buttons/hydro/accum_fill");
  for (int k = 0; k < 7; k++) { snprintf(b, sizeof b, "sim/cockpit2/switches/custom_slider_on[%d]", k); slider[k] = ref(b); }
  static const char *AN[8] = {"catering_call", "fuel_tanker_call", "ladder_1_call", "ladder_2_call", "gear_blocks", "sensors_caps", "engine_caps", "gpu_present"};
  for (int k = 0; k < 8; k++) { snprintf(b, sizeof b, "tu154b2/custom/anim/%s", AN[k]); anim_d[k] = ref(b); }
  for (int i = 0; i < XTN; i++) XTR[i] = ref(XT[i].dr);
  for (int k = 0; k < 3; k++) {
    on_command_name(CMDS[k], [](Phase ph, void *ud) { if (ph == BEGIN) startup_apply((int)(intptr_t)ud); }, (void *)(intptr_t)k);
    on_command_name(ALIAS[k], [](Phase ph, void *ud) { if (ph == BEGIN) run_command_name(CMDS[(int)(intptr_t)ud], BEGIN), run_command_name(CMDS[(int)(intptr_t)ud], END); }, (void *)(intptr_t)k);
  }
  on_command_name(CMDS[3], [](Phase ph, void *) { if (ph == BEGIN && !guest()) startup_cancel(); });
  log("efb: startup states: %d switches from the aircraft's own reset lists", kSwListN);
}

static void update() {
  {   // 06/12 diagnosis (MSFS 2020 native: engine 3 starter + stop lever on at a cold load): what MSFS still holds at 30 s
    static double t = 0; static bool chk = false;
    if (!chk) {
      double d = frame_dt(); if (d > 0 && d < 0.5) t += d;
      if (t >= 30) {
        chk = true;
        for (int i = 0; i < 3; i++)
          if (sim("sim/flightmodel2/engines/starter_is_running", i) > 0.5 || (MIX[i].v() > 0.05 && !eng_running(i)))
            log("efb: load check: engine %d starter %.0f stop lever %.2f N2 %.0f (not running)", i + 1,
                sim("sim/flightmodel2/engines/starter_is_running", i), MIX[i].v(), N2[i].v());
      }
    }
  }
  if (gLoadDone && !J.active) return;
  double dt = frame_dt();
  if (dt < 0 || dt > 0.5) dt = 0;
  if (!gLoadDone) { gClock += dt; load_tick(); }
  if (J.active) {
    if (guest()) { finish(TX_ss_cancelled, GL_warn); return; }
    job_tick(dt);
  }
}

// order 12: before the panels' load-time resets (0.3 s) and every system reading the engine state
T154_SYSTEM(efb_startup, 12, init, update)

}  // namespace efb
}  // namespace t154
