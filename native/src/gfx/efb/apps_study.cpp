// Tu-154M native EFB: the "System study" app = xp154 engine_study popups (Engine / Fuel / Hydraulic / Electrical / ABSU)
// as pages of the laptop (CORE GFX-6 decision 02/12). Each page keeps its xp154 layout in its own px (y up) and is scaled
// to fit the window under a tab strip; values are sampled at 5 Hz while the app is drawn (xp154: 5 Hz while the popup is
// open). This file: the app frame + the Engine page (engine_study.lua). The other pages: apps_study_sys.cpp.
// DISPLAY ONLY: no dataref writes.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <MSFS/Render/nanovg.h>
#include "apps.h"
#include "study_lib.h"

namespace t154 {
namespace efbg {

namespace sl {
// page hooks (apps_study_sys.cpp)
void fuel_sample(); void fuel_render();
void hydro_sample(); void hydro_render();
void elec_sample(); void elec_render();
void absu_sample(); void absu_render();

// ==== Engine page (engine_study.lua) =========================================================================================
namespace eng {
static const float W = 1400, H = 900;
static const Col EC[3] = {{1.0f, 0.60f, 0.25f, 1}, {0.48f, 0.86f, 0.42f, 1}, {0.42f, 0.70f, 1.0f, 1}};
static const Col CRUN = {0.13f, 0.30f, 0.20f, 1}, CIDLE = {0.17f, 0.19f, 0.23f, 1}, CREDF = {0.45f, 0.10f, 0.09f, 1},
                 CSEL = {0.20f, 0.32f, 0.46f, 1}, CATT = {0.32f, 0.25f, 0.08f, 1};
struct EH {
  int n1g, n2g, n1, n2, egtg, egt, ff, fp, op, ot, oq, vib, lever, thro, thrust, burn, starter, apd, igniter, ignition, rev, kpp,
      vna33, rt_red, rt_stop, bleed_sw, bleed_vlv, bleed_p, ai_sw, ice, fire_sw, fire_open, cutoff, fpress, chip, hot, sfail,
      runtime, revlev;
};
struct EV {
  double n1g, n2g, n1, n2, egtg, egt, ff, fp, op, ot, oq, vib, lever, thro, thrust, burn, starter, apd, igniter, ignition, rev,
      kpp, vna33, rt_red, rt_stop, bleed_sw, bleed_vlv, bleed_p, ai_sw, ice, fire_sw, fire_open, cutoff, fpress, chip, hot, sfail,
      runtime, revlev;
  int reg; char regname[40];
  int fst[18];
};
static EH E[3];
static int d_idle_stop, d_idle_test, d_gnd, d_palt, d_mach, d_ias, d_oat, d_baro, d_fadec, d_thr_ovr, d_lock, d_stu, d_fail,
    d_start_p, d_apu_n1, d_feed[4], d_tank1;
// failures per engine and element
enum { F_INLET, F_FAN, F_HPC, F_COMB, F_TURB, F_REV, F_FEED, F_LPP, F_FILT, F_FCU, F_FFM, F_OILP, F_OILT, F_CHIP, F_START,
       F_BLEED, F_GEN, F_HYD, NF };
static FS FL[3][NF][5];
static int FN[3][NF];
static struct { double s, palt, mach, ias, oat, gnd, idle_stop, idle_test, fadec, thr_ovr, lock, stu, fail_lvl, start_p, apu_n1, feed, tank1, total; bool ias_ok; EV e[3]; } S;
static int sel = 2;
static bool bound = false;

static void add(int i, int el, const char *name, const char *dr, bool sim, bool rnd = false) {
  if (FN[i][el] < 5) fs_bind(FL[i][el][FN[i][el]++], name, dr, sim, rnd);
}
static void bind() {
  bound = true;
  for (int i = 0; i < 3; i++) {
    int n = i + 1, k = i;
    EH &e = E[i];
    e.n1g = efb::sref("tu154b2/custom/gauges/engine/rpm_low_%d", n); e.n2g = efb::sref("tu154b2/custom/gauges/engine/rpm_high_%d", n);
    e.n1 = efb::sref("sim/flightmodel/engine/ENGN_N1_[%d]", k); e.n2 = efb::sref("sim/flightmodel/engine/ENGN_N2_[%d]", k);
    e.egtg = efb::sref("sim/custom/gauges/eng/egt_%d_new", n); e.egt = efb::sref("sim/flightmodel2/engines/EGT_deg_cel[%d]", k);
    e.ff = efb::sref("sim/cockpit2/engine/indicators/fuel_flow_kg_sec[%d]", k);
    e.fp = efb::sref("tu154b2/custom/gauges/eng/fuel_press_%d", n); e.op = efb::sref("tu154b2/custom/gauges/eng/oil_press_%d", n);
    e.ot = efb::sref("tu154b2/custom/gauges/eng/oil_temp_%d", n); e.oq = efb::sref("tu154b2/custom/failures/engn_oil_qty_%d", n);
    e.vib = efb::sref("tu154b2/custom/eng/vibration_%d", n); e.lever = efb::sref("tu154b2/custom/controlls/throttle_%d", n);
    e.thro = efb::sref("sim/flightmodel/engine/ENGN_thro_use[%d]", k); e.thrust = efb::sref("sim/flightmodel/engine/POINT_thrust[%d]", k);
    e.burn = efb::sref("sim/flightmodel2/engines/engine_is_burning_fuel[%d]", k);
    e.starter = efb::sref("sim/flightmodel2/engines/starter_is_running[%d]", k);
    e.apd = efb::sref("tu154b2/custom/start/apd_working_%d", n);
    e.igniter = efb::sref("sim/cockpit2/engine/actuators/igniter_on[%d]", k); e.ignition = efb::sref("sim/cockpit2/engine/actuators/ignition_on[%d]", k);
    e.rev = efb::sref("sim/flightmodel2/engines/thrust_reverser_deploy_ratio[%d]", k);
    e.kpp = efb::sref("tu154b2/custom/engine/kpp%d", n); e.vna33 = efb::sref("tu154b2/custom/lights/engines/eng%d_vna33", n);
    e.rt_red = efb::sref("tu154b2/custom/SC/engine/rt_red%d", n); e.rt_stop = efb::sref("tu154b2/custom/SC/engine/rt_stop%d", n);
    e.bleed_sw = efb::sref("tu154b2/custom/switchers/airbleed/eng_valve_%d", n);
    e.bleed_vlv = efb::sref("tu154b2/custom/bleed/eng_airvalve_%d", n); e.bleed_p = efb::sref("tu154b2/custom/bleedair/eng_%d_bleed", n);
    e.ai_sw = efb::sref("tu154b2/custom/switchers/eng/antiice_eng_%d", n);
    e.ice = efb::sref("sim/flightmodel/failures/inlet_ice_per_engine[%d]", k);
    e.fire_sw = efb::sref("tu154b2/custom/switchers/fuel/fire_valve_%d", n); e.fire_open = efb::sref("tu154b2/custom/fuel/fire_vlv_open_%d", n);
    e.cutoff = efb::sref("tu154b2/custom/controlls/fuel_cutoff_%d", n); e.fpress = efb::sref("tu154b2/custom/fuel/eng_fuel_press_%d", n);
    e.chip = efb::sref("sim/cockpit/warnings/annunciators/chip_detected[%d]", k);
    e.hot = efb::sref("tu154b2/custom/engine/hotstart_%d", n); e.sfail = efb::sref("tu154b2/custom/engine/startfail_%d", n);
    e.runtime = efb::sref("tu154b2/custom/failures/engine_runtime_%d", n);
    e.revlev = i == 0 ? efb::sref("tu154b2/custom/controlls/revers_L") : i == 2 ? efb::sref("tu154b2/custom/controlls/revers_R") : -1;
    // failures (engine_study.lua FAIL; names stay in the pool for the life of the module)
    const char *P = "sim/operation/failures/";
    static char NAMES[3][40][96];
    int nn = 0;
    auto nm = [&](const char *f, ...) -> const char * {
      char *o = NAMES[i][nn++ % 40];
      va_list ap; va_start(ap, f); vsnprintf(o, 96, f, ap); va_end(ap);
      return o;
    };
    add(i, F_INLET, "Inlet heat (XP)", i == 0 ? nm("%srel_ice_inlet_heat", P) : nm("%srel_ice_inlet_heat%d", P, n), true);
    add(i, F_FAN, "Compressor stall (XP)", nm("%srel_comsta%d", P, k), true, true);
    add(i, F_FAN, "Engine seize (XP)", nm("%srel_seize_%d", P, k), true);
    add(i, F_HPC, "Bypass valve KPP (custom)", nm("tu154b2/custom/failures/kpp_%d_fail", n), false);
    add(i, F_COMB, "Flameout (XP)", nm("%srel_engfla%d", P, k), true);
    add(i, F_COMB, "Igniter (XP)", nm("%srel_ignitr%d", P, k), true);
    add(i, F_COMB, "Hot start (XP)", nm("%srel_hotsta%d", P, k), true);
    add(i, F_COMB, "Hung start (XP)", nm("%srel_hunsta%d", P, k), true);
    add(i, F_COMB, "Engine fire (XP)", nm("%srel_engfir%d", P, k), true, true);
    add(i, F_TURB, "Engine failure (XP)", nm("%srel_engfai%d", P, k), true, true);
    add(i, F_TURB, "Runaway EGT (XP)", nm("%srel_runITT%d", P, k), true);
    if (i != 1) {
      add(i, F_REV, "Reverser (XP)", nm("%srel_revers%d", P, k), true);
      add(i, F_REV, "Reverser deploy (XP)", nm("%srel_revdep%d", P, k), true);
    }
    add(i, F_LPP, "Engine fuel pump (custom)", nm("tu154b2/custom/failures/eng_fuel_pmp_fail_%d", n), false, true);
    add(i, F_FILT, "Fuel filter (XP)", nm("%srel_eng_lo%d", P, k), true);
    add(i, F_FCU, "Fuel flow fluctuation (XP)", nm("%srel_fuelfl%d", P, k), true);
    add(i, F_FFM, "Fuel flowmeter (custom)", nm("tu154b2/custom/failures/fuel_flowmeter_%d_fail", n), false, true);
    add(i, F_OILP, "Oil pump (XP)", nm("%srel_oilpmp%d", P, k), true, true);
    add(i, F_OILT, "Oil leak (custom)", nm("tu154b2/custom/failures/engn_oil_leak_%d", n), false, true);
    add(i, F_CHIP, "Chip detector (XP)", nm("%srel_chipdet%d", P, k), true);
    add(i, F_START, "Starter (XP)", nm("%srel_startr%d", P, k), true);
    add(i, F_BLEED, "Engine air bleed (custom)", nm("tu154b2/custom/failures/airbleed_%d", n), false);
    add(i, F_GEN, "Generator (XP)", nm("%srel_genera%d", P, k), true);
    if (i == 0) {
      add(i, F_HYD, "Hydraulic pump 1-1 (custom)", "tu154b2/custom/failures/hydro_pump_fail_11", false);
      add(i, F_HYD, "Hydraulic pump 1-2 (custom)", "tu154b2/custom/failures/hydro_pump_fail_12", false);
    } else add(i, F_HYD, nm("Hydraulic pump %d (custom)", n), nm("tu154b2/custom/failures/hydro_pump_fail_%d", n), false);
    add(i, F_FEED, "Tank 1 fuel pumps (custom)", "tu154b2/custom/failures/fuel_pump_1_fail", false);
  }
  d_idle_stop = efb::sref("tu154b2/custom/engines/idle_stop"); d_idle_test = efb::sref("tu154b2/custom/tune/idle_stop_test");
  d_gnd = efb::sref("sim/flightmodel/failures/onground_any"); d_palt = efb::sref("tu154b2/custom/svs/altitude");
  d_mach = efb::sref("tu154b2/custom/svs/machno"); d_ias = efb::sref("tu154b2/custom/gauges/speed/ias_left");
  d_oat = efb::sref("sim/weather/temperature_ambient_c"); d_baro = efb::sref("sim/weather/barometer_current_inhg");
  d_fadec = efb::sref("sim/operation/override/override_FADEC"); d_thr_ovr = efb::sref("sim/operation/override/override_throttles");
  d_lock = efb::sref("tu154b2/custom/controlls/throttle_lock"); d_stu = efb::sref("tu154b2/custom/absu/stu_mode");
  d_fail = efb::sref("tu154b2/custom/failures/failures_enabled");
  d_start_p = efb::sref("tu154b2/custom/start/starter_pressure"); d_apu_n1 = efb::sref("sim/cockpit/engine/APU_N1");
  for (int j = 0; j < 4; j++) d_feed[j] = efb::sref("tu154b2/custom/fuel/pump_tank1_%d_work", j + 1);
  d_tank1 = efb::sref("sim/flightmodel/weight/m_fuel[0]");
}
// engine_study.lua fstate: XP 0 ok / 1..5 armed / 6 failed; custom > 0 failed
static int est(FS &f) {
  double v = efb::sv(f.h, 0);
  if (f.sim) return fstate(f);
  if (v > 0) { snprintf(f.txt, sizeof f.txt, "FAILED"); return f.st = 2; }
  snprintf(f.txt, sizeof f.txt, "ok"); return f.st = 0;
}
static void sample() {
  if (!bound) bind();
  using efb::sv;
  double pr = sv(d_baro, 29.92) / 29.92;
  S.s = fmax(0, fmin(1, (1 - pr) / (1 - 0.2234)));
  S.palt = sv(d_palt);
  double ia = sv(d_ias);
  S.mach = sv(d_mach); S.ias_ok = ia >= 9.9; S.ias = ia * 2.5 + 125;
  S.oat = sv(d_oat); S.gnd = sv(d_gnd);
  S.idle_stop = sv(d_idle_stop, 0.16); S.idle_test = sv(d_idle_test, -1);
  S.fadec = sv(d_fadec); S.thr_ovr = sv(d_thr_ovr); S.lock = sv(d_lock); S.stu = sv(d_stu); S.fail_lvl = sv(d_fail);
  S.start_p = sv(d_start_p); S.apu_n1 = sv(d_apu_n1);
  S.feed = 0; for (int j = 0; j < 4; j++) S.feed += sv(d_feed[j]);
  S.tank1 = sv(d_tank1);
  double tot = 0;
  for (int i = 0; i < 3; i++) {
    const EH &h = E[i]; EV &v = S.e[i];
    v.n1g = sv(h.n1g); v.n2g = sv(h.n2g); v.n1 = sv(h.n1); v.n2 = sv(h.n2); v.egtg = sv(h.egtg); v.egt = sv(h.egt);
    v.ff = sv(h.ff) * 3600; v.fp = sv(h.fp); v.op = sv(h.op); v.ot = sv(h.ot); v.oq = sv(h.oq); v.vib = sv(h.vib);
    v.lever = sv(h.lever); v.revlev = sv(h.revlev); v.thro = sv(h.thro); v.thrust = sv(h.thrust);
    v.burn = sv(h.burn); v.starter = sv(h.starter); v.apd = sv(h.apd); v.igniter = sv(h.igniter); v.ignition = sv(h.ignition);
    v.rev = sv(h.rev); v.kpp = sv(h.kpp); v.vna33 = sv(h.vna33); v.rt_red = sv(h.rt_red); v.rt_stop = sv(h.rt_stop);
    v.bleed_sw = sv(h.bleed_sw); v.bleed_vlv = sv(h.bleed_vlv); v.bleed_p = sv(h.bleed_p); v.ai_sw = sv(h.ai_sw); v.ice = sv(h.ice);
    v.fire_sw = sv(h.fire_sw); v.fire_open = sv(h.fire_open, 1); v.cutoff = sv(h.cutoff); v.fpress = sv(h.fpress);
    v.chip = sv(h.chip); v.hot = sv(h.hot); v.sfail = sv(h.sfail); v.runtime = sv(h.runtime);
    v.reg = efb::study_regime(v.n2g, v.burn, S.s, v.regname, sizeof v.regname);
    tot += v.thrust;
    for (int el = 0; el < NF; el++) {
      int worst = 0;
      for (int j = 0; j < FN[i][el]; j++) { int st = est(FL[i][el][j]); if (st > worst) worst = st; }
      v.fst[el] = worst;
    }
  }
  S.total = tot;
}

static void box(float x, float y, float w, float h, const char *title) {
  R(x, y, w, h, C.panel); FR(x, y, w, h, C.grid);
  if (title) T(x + 8, y + h - 17, title, 13, C.cyan, BOLD);
}
static const char *onoff(double v, const char *a = "ON", const char *b = "off") { return v > 0.5 ? a : b; }
static double lerp(double a, double b, double s) { return a + (b - a) * s; }

static void draw_header() {
  R(0, H - 34, W, 34, C.panel2);
  T(12, H - 23, "Tu-154M  STUDY  -  ENGINES  D-30KU-154 (x3)", 15, C.txt, BOLD);
  T(430, H - 23, fmt("H %5.0f m (press.)   M %.3f   IAS %s km/h   OAT %+5.1f C   p/p0 %.3f   %s", S.palt, S.mach,
                     S.ias_ok ? fmt("%3.0f", S.ias) : "<150", S.oat, 1 - S.s * 0.7766, S.gnd == 1 ? "ON GROUND" : "AIRBORNE"),
    13, C.dim, MONO);
  TR(W - 12, H - 23, "display only", 12, C.dim, REG);
}

static const float PX = 8, PY = 470, PW = 514, PH = 388;
static const char *row_val(int r, const EV &v, int i, Col &col) {
  col = C.txt;
  switch (r) {
    case 0: return fmt("%5.1f|%5.1f", v.n1g, v.n1);
    case 1: return fmt("%5.1f|%5.1f", v.n2g, v.n2);
    case 2: return fmt("%4.0f|%4.0f", v.egtg, v.egt);
    case 3: return fmt("%6.0f", v.ff);
    case 4: return fmt("%5.2f", v.fp);
    case 5: return fmt("%5.2f", v.op);
    case 6: return fmt("%5.1f", v.ot);
    case 7: return fmt("%5.1f", v.oq);
    case 8: return fmt("%5.1f", v.vib);
    case 9: return v.revlev > 0.02 ? fmt("REV %.2f", v.revlev) : fmt("%5.3f", v.lever);
    case 10: return fmt("%5.3f", v.thro);
    case 11: return v.regname;
    case 12:
      if (v.rt_stop > 0.5) { col = C.red; return "RT-12 STOP"; }
      if (v.rt_red > 0.01) { col = C.amber; return fmt("RT-12 -%.2f", v.rt_red); }
      col = C.green; return "N2 gov";
    case 13: return fmt("%s %s", v.kpp > 0.5 ? "KPP open" : "KPP shut", v.vna33 > 0.5 ? "33" : "0");
    case 14: return fmt("%s %3.0f", onoff(v.bleed_vlv, "open", "shut"), v.bleed_p);
    case 15:
      if (v.starter > 0.5) { col = C.amber; return "RUNNING"; }
      if (v.apd > 0.5) { col = C.amber; return "APD on"; }
      return "off";
    case 16: return fmt("%s / %s", onoff(v.ignition, "ign", "-"), onoff(v.igniter, "SPARK", "-"));
    case 17:
      if (i == 1) return "none";
      if (v.rev > 0.02) { col = C.amber; return fmt("DEPLOY %.0f%%", v.rev * 100); }
      return "stowed";
    case 18: return fmt("%s %.0f%%", onoff(v.ai_sw), v.ice * 100);
    default: col = v.fire_open > 0.5 ? C.txt : C.amber; return v.fire_open > 0.5 ? "open" : "CLOSED";
  }
}
static const char *const ROWS[20] = {"N1 %  gauge | XP", "N2 %  gauge | XP", "EGT C gauge | XP", "Fuel flow kg/h", "Fuel press (gauge)",
  "Oil press kgf/cm2", "Oil temp C", "Oil quantity L", "Vibration (gauge)", "Throttle lever", "Commanded thro_use", "Regime (by N2)",
  "Governor / RT-12", "Bypass KPP / IGV", "Bleed valve / airflow", "Starter", "Ignition / igniter", "Reverser",
  "Anti-ice / inlet ice", "Fuel shut-off valve"};
static void draw_params() {
  box(PX, PY, PW, PH, "ENGINE PARAMETERS");
  float x0 = PX + 160, cw = 116;
  for (int i = 0; i < 3; i++) TC(x0 + (i + 0.5f) * cw, PY + PH - 17, fmt("ENG %d", i + 1), 13, EC[i], BOLD);
  float y = PY + PH - 36, DY = 15.4f;
  for (int r = 0; r < 20; r++) {
    if (r % 2 == 1) R(PX + 2, y - 3, PW - 4, DY, Col{1, 1, 1, 0.025f});
    T(PX + 8, y, ROWS[r], 12, C.dim);
    for (int i = 0; i < 3; i++) {
      const EV &v = S.e[i];
      Col col;
      const char *s = row_val(r, v, i, col);
      if (r == 11) T(x0 + i * cw + 4, y, s, 11, v.reg > 0 ? C.green : v.reg == 0 ? C.dim : C.amber, REG);
      else TR(x0 + (i + 1) * cw - 6, y, s, 12, col);
    }
    y -= DY;
  }
  L(PX + 6, y + DY - 4, PX + PW - 6, y + DY - 4, C.grid);
  const char *st = S.gnd == 1 ? fmt("GROUND %.3f", S.idle_stop) : fmt("AIRBORNE %.3f", S.idle_stop);
  if (S.idle_test >= 0) st = fmt("%s  (test hook %.2f)", st, S.idle_test);
  T(PX + 8, y, "Idle stop (rud_logic)", 12, C.dim); T(x0 + 4, y, st, 12, S.idle_test >= 0 ? C.amber : C.txt, MONO);
  y -= DY;
  T(PX + 8, y, "FCU (NR-30KU)", 12, C.dim);
  T(x0 + 4, y, fmt("%s%s", S.fadec > 0.5 ? "FADEC OVERRIDDEN" : "X-Plane native N2 governor", S.thr_ovr > 0.5 ? ", thro_use set by rud_logic" : ""), 12, C.txt);
  y -= DY;
  T(PX + 8, y, "Levers", 12, C.dim);
  T(x0 + 4, y, fmt("%s%s", (S.stu == 3 || S.stu == 4) ? "AT drives levers" : "manual levers", S.lock >= 0.2 ? ", LOCKED" : ""), 12, C.txt);
}

static const float TX = 530, TY = 470, TW = 430, TH = 388;
static void draw_thrust() {
  box(TX, TY, TW, TH, "THRUST (net, X-Plane POINT_thrust)");
  float y = TY + TH - 40;
  TR(TX + 150, y, "kN", 12, C.dim); TR(TX + 230, y, "kgf", 12, C.dim); TR(TX + 310, y, "% nom now", 12, C.dim);
  y -= 19;
  double nomnow = lerp(efb::STUDY_RTE[1].kg, efb::STUDY_RTE[1].ka, S.s);
  for (int i = 0; i < 3; i++) {
    const EV &v = S.e[i];
    T(TX + 8, y, fmt("ENG %d", i + 1), 13, EC[i], BOLD);
    TR(TX + 150, y, fmt("%6.1f", v.thrust / 1000), 14); TR(TX + 230, y, fmt("%6.0f", v.thrust / 9.80665), 14);
    TR(TX + 310, y, fmt("%4.0f%%", 100 * v.thrust / 9.80665 / nomnow), 13, C.dim);
    T(TX + 322, y, v.regname, 11, v.reg > 0 ? C.green : C.amber);
    y -= 19;
  }
  L(TX + 8, y + 12, TX + TW - 8, y + 12, C.grid);
  T(TX + 8, y - 2, "TOTAL", 13, C.txt, BOLD);
  TR(TX + 150, y - 2, fmt("%6.1f", S.total / 1000), 14, C.white); TR(TX + 230, y - 2, fmt("%6.0f", S.total / 9.80665), 14, C.white);
  y -= 30;
  T(TX + 8, y, "D-30KU-154 RATINGS (RTE 072.00.00 s5.9.1)", 12, C.cyan, BOLD);
  y -= 17;
  T(TX + 8, y, "regime", 11, C.dim); TR(TX + 188, y, "N2% H0", 11, C.dim, REG); TR(TX + 250, y, "N2% 11km", 11, C.dim, REG);
  TR(TX + 296, y, "kgf H0", 11, C.dim, REG); TR(TX + 336, y, "11km", 11, C.dim, REG); TR(TX + 384, y, "now est", 11, C.dim, REG);
  y -= 16;
  for (int r = 0; r < 7; r++) {
    const efb::StudyRte &t = efb::STUDY_RTE[r];
    int inrow[3], ni = 0;
    for (int i = 0; i < 3; i++) if (S.e[i].reg == r + 1) inrow[ni++] = i;
    if (ni > 0) R(TX + 3, y - 4, TW - 6, 16, CSEL);
    T(TX + 8, y, t.name, 11, C.txt);
    auto band = [](const double *b) { return b[0] == b[1] ? fmt("%.1f", b[0]) : fmt("%.1f-%.1f", b[0], b[1]); };
    TR(TX + 188, y, band(t.n2g), 10, C.dim); TR(TX + 250, y, band(t.n2a), 10, C.dim);
    TR(TX + 296, y, fmt("%d", (int)t.kg), 11); TR(TX + 336, y, fmt("%d", (int)t.ka), 11);
    TR(TX + 384, y, fmt("%d", (int)floor(lerp(t.kg, t.ka, S.s) + 0.5)), 11, C.amber);
    for (int n = 0; n < ni; n++) circle(TX + TW - 18 + (n + 1 - ni) * 9, y + 4, 3.5f, EC[inrow[n]]);
    y -= 16;
  }
  y -= 4;
  T(TX + 8, y, "S1 p.17 ground H0 M0 ISA, S2 p.18 H 11 km M 0.8 ISA (uninstalled).", 10, C.dim);
  y -= 13;
  T(TX + 8, y, fmt("Regime by gauge N2 (RTE note 5). 'now est' = blend s=%.2f on p/p0.", S.s), 10, C.dim);
  y -= 13;
  T(TX + 8, y, "RTE has no 0.85 nom regime (0.9 nom listed).", 10, C.dim);
}

static const float GX = 968, GW = 424;
static const float LEVER_PTS[5][2] = {{0.0f, 7}, {0.5f, 5}, {0.65f, 4}, {0.7f, 2}, {1.0f, 1}};
static void draw_graph_lever() {
  box(GX, 668, GW, 190, "THRUST vs LEVER (kgf per engine)");
  float ax = GX + 44, ay = 668 + 22, aw = GW - 54, ah = 190 - 46;
  const float ymin = -1000, ymax = 12000;
  auto px = [&](double l) { return ax + aw * (float)fmax(0, fmin(1, l)); };
  auto py = [&](double k) { return ay + ah * (float)((fmax(ymin, fmin(ymax, k)) - ymin) / (ymax - ymin)); };
  for (int k = 0; k <= 12000; k += 3000) { L(ax, py(k), ax + aw, py(k), C.grid); TR(ax - 4, py(k) - 4, fmt("%d", k), 10, C.dim); }
  for (int q = 0; q <= 4; q++) { double l = q * 0.25; L(px(l), ay, px(l), ay + ah, C.grid); TC(px(l), ay - 13, fmt("%.2f", l), 10, C.dim); }
  L(ax, py(0), ax + aw, py(0), C.dim);
  float pg[10], pa[10], pn[10];
  for (int p = 0; p < 5; p++) {
    const efb::StudyRte &t = efb::STUDY_RTE[(int)LEVER_PTS[p][1] - 1];
    pg[2 * p] = pa[2 * p] = pn[2 * p] = px(LEVER_PTS[p][0]);
    pg[2 * p + 1] = py(t.kg); pa[2 * p + 1] = py(t.ka); pn[2 * p + 1] = py(lerp(t.kg, t.ka, S.s));
  }
  wpoly(pg, 5, 1.2f, Col{0.85f, 0.85f, 0.85f, 0.6f});
  wpoly(pa, 5, 1.2f, Col{0.55f, 0.55f, 0.6f, 0.6f});
  wpoly(pn, 5, 1.5f, Col{1.0f, 0.72f, 0.2f, 0.7f});
  for (int p = 0; p < 5; p++) { circle(pg[2 * p], pg[2 * p + 1], 2.5f, C.txt); circle(pa[2 * p], pa[2 * p + 1], 2.5f, C.dim); }
  const efb::StudyHist &HI = efb::STUDY_HIST;
  for (int i = 0; i < 3; i++) {
    int n = HI.n < 30 ? HI.n : 30;
    Col col = A(EC[i], 0.35f);
    for (int j = 0; j < n; j++) {
      int idx = ((HI.head - 1 - j) % 360 + 360) % 360;
      circle(px(HI.lev[i][idx]), py(HI.thr[i][idx] / 9.80665), 1.6f, col);
    }
    circle(px(S.e[i].lever), py(S.e[i].thrust / 9.80665), 4.5f, EC[i]);
  }
  T(ax + 6, ay + ah - 12, "RTE H0", 10, C.txt); T(ax + 50, ay + ah - 12, "RTE 11 km", 10, C.dim); T(ax + 112, ay + ah - 12, "RTE now est", 10, C.amber);
}
static void draw_graph_time() {
  box(GX, 470, GW, 190, "THRUST vs TIME (kN per engine, last 180 s)");
  float ax = GX + 44, ay = 470 + 22, aw = GW - 54, ah = 190 - 46;
  const efb::StudyHist &HI = efb::STUDY_HIST;
  int n = HI.n;
  double vmax = 20, vmin = 0;
  for (int i = 0; i < 3; i++) for (int j = 0; j < n; j++) { double v = HI.thr[i][j] / 1000; vmax = fmax(vmax, v); vmin = fmin(vmin, v); }
  vmax = ceil(vmax / 20) * 20; vmin = floor(vmin / 10) * 10;
  auto py = [&](double v) { return ay + ah * (float)((v - vmin) / (vmax - vmin)); };
  double step = (vmax - vmin) > 80 ? 40 : 20;
  for (double v = vmin; v <= vmax + 1e-6; v += step / 2) { L(ax, py(v), ax + aw, py(v), C.grid); TR(ax - 4, py(v) - 4, fmt("%d", (int)v), 10, C.dim); }
  L(ax, py(0), ax + aw, py(0), C.dim);
  double tnow = HI.head > 0 ? HI.t[HI.head - 1] : 0;
  for (int s = 0; s <= 180; s += 30) { float x = ax + aw - aw * s / 180.f; L(x, ay, x, ay + ah, C.grid); TC(x, ay - 13, s == 0 ? "now" : fmt("-%d", s), 10, C.dim); }
  static float pts[720];
  for (int i = 0; i < 3; i++) {
    int np = 0;
    for (int j = n - 1; j >= 0; j--) {
      int idx = ((HI.head - 1 - j) % 360 + 360) % 360;
      double t = HI.t[idx], v = HI.thr[i][idx];
      if (tnow - t <= 180 && tnow - t >= 0) { pts[2 * np] = ax + aw - aw * (float)((tnow - t) / 180); pts[2 * np + 1] = py(v / 1000); np++; }
    }
    if (np >= 2) wpoly(pts, np, 1.6f, EC[i]);
  }
}

static const float SX = 8, SY = 8, SW = 1000, SH = 454, LX = 1016, LW = 376;
static const float TABX[3] = {140, 200, 260};
static void elem(float x, float y, float w, float h, const char *name, const char *val, int st, int fk, int i) {
  int fs = fk >= 0 ? S.e[i].fst[fk] : 0;
  bool failable = fk >= 0 && FN[i][fk] > 0;
  Col fill = st == 1 ? CRUN : st == 2 ? CATT : CIDLE;
  if (fs == 2) fill = CREDF;
  R(x, y, w, h, fill);
  if (fs == 2) { FR(x, y, w, h, C.red); FR(x + 1, y + 1, w - 2, h - 2, C.red); }
  else if (fs == 1) { FR(x, y, w, h, C.amber); FR(x + 1, y + 1, w - 2, h - 2, C.amber); }
  else if (failable) FR(x, y, w, h, C.cyan);
  else FR(x, y, w, h, C.grid);
  TC(x + w / 2, y + h - 15, name, 11, C.txt, BOLD);
  if (val) TC(x + w / 2, y + h - 29, val, 11, fs == 2 ? C.red : C.txt, MONO);
  if (fs == 2) TC(x + w / 2, y + 4, "FAILED", 10, C.red, BOLD);
  else if (fs == 1) TC(x + w / 2, y + 4, "ARMED", 10, C.amber, BOLD);
  if (failable && fs == 0) {
    bool rnd = false;
    for (int j = 0; j < FN[i][fk]; j++) if (FL[i][fk][j].rnd) rnd = true;
    bool r = rnd && S.fail_lvl > 0;
    T(x + w - 9, y + 3, r ? "R" : "F", 9, r ? C.amber : C.cyan, BOLD);
  }
}
static void flow(float x1, float y1, float x2, float y2, bool on, Col col = Col{0.38f, 0.78f, 0.98f, 1}) {
  WL(x1, y1, x2, y2, on ? 3 : 1.5f, on ? col : C.off);
}
static void draw_schematic() {
  box(SX, SY, SW, SH, "SCHEMATIC");
  for (int k = 0; k < 3; k++) {
    int i = k + 1;
    float x = SX + TABX[k], y = SY + SH - 24;
    R(x, y, 54, 20, i == sel ? CSEL : C.panel2); FR(x, y, 54, 20, i == sel ? EC[k] : C.grid);
    TC(x + 27, y + 5, fmt("ENG %d", i), 12, EC[k], BOLD);
  }
  T(SX + 330, SY + SH - 19, "tap a tab to select the engine", 11, C.dim);
  int i = sel - 1;
  const EV &v = S.e[i];
  bool run = v.burn > 0.5, spin = v.n2 > 5;
  float ox = SX + 12, oy = SY + 232, ch = 110;
  elem(ox, oy, 70, ch, "INLET", fmt("ice %.0f%%", v.ice * 100), v.ai_sw > 0.5 ? 2 : (spin ? 1 : 0), F_INLET, i);
  TC(ox + 35, oy + 34, v.ai_sw > 0.5 ? "anti-ice ON" : "anti-ice off", 10, v.ai_sw > 0.5 ? C.amber : C.dim);
  elem(ox + 78, oy, 100, ch, "FAN / LPC", fmt("N1 %.1f%%", v.n1g), spin, F_FAN, i);
  TC(ox + 128, oy + 52, "3+4 stages", 10, C.dim);
  float by = oy + ch + 10;
  elem(ox + 186, by, 440, 34, "BYPASS DUCT  (BPR 2.5 real, acf 1.05)", nullptr, spin, -1, i);
  flow(ox + 178, oy + ch - 10, ox + 186, by + 17, spin);
  flow(ox + 626, by + 17, ox + 640, oy + ch - 20, spin);
  elem(ox + 186, oy, 110, ch, "HPC", fmt("N2 %.1f%%", v.n2g), spin, F_HPC, i);
  TC(ox + 241, oy + 52, fmt("%s  IGV %s", v.kpp > 0.5 ? "KPP open" : "KPP shut", v.vna33 > 0.5 ? "33" : "0"), 10, v.kpp > 0.5 ? C.amber : C.dim);
  TC(ox + 241, oy + 38, "11 stages", 10, C.dim);
  elem(ox + 304, oy, 100, ch, "COMBUSTOR", run ? "burning" : "no flame", run ? 2 : 0, F_COMB, i);
  TC(ox + 354, oy + 52, fmt("ign %s%s", onoff(v.ignition, "on", "off"), v.igniter > 0.5 ? " SPARK" : ""), 10, v.igniter > 0.5 ? C.amber : C.dim);
  TC(ox + 354, oy + 38, fmt("EGT %.0f C", v.egtg), 10, C.txt, MONO);
  elem(ox + 412, oy, 90, ch, "HPT", "drives HPC", spin, F_TURB, i);
  elem(ox + 510, oy, 116, ch, "LPT", "drives fan", spin, F_TURB, i);
  TC(ox + 568, oy + 52, v.rt_stop > 0.5 ? "RT-12 STOP" : (v.rt_red > 0.01 ? "RT-12 limiting" : "RT-12 idle"), 10,
     (v.rt_red > 0.01 || v.rt_stop > 0.5) ? C.amber : C.dim);
  elem(ox + 634, oy, 100, ch, "MIXER/NOZZLE", fmt("%.1f kN", v.thrust / 1000), spin, -1, i);
  if (i != 1) {
    elem(ox + 742, oy, 110, ch, "REVERSER", v.rev > 0.02 ? fmt("deploy %.0f%%", v.rev * 100) : "stowed", v.rev > 0.02 ? 2 : 0, F_REV, i);
    TC(ox + 797, oy + 52, fmt("lever %.2f", v.revlev), 10, C.dim);
  } else elem(ox + 742, oy, 110, ch, "REVERSER", "none (eng 2)", 0, -1, i);
  static const float XX[7] = {70, 178, 296, 404, 502, 626, 734};
  for (float xx : XX) flow(ox + xx, oy + ch / 2, ox + xx + 8, oy + ch / 2, spin);
  WL(ox + 128, oy - 8, ox + 568, oy - 8, 2, spin ? C.dim : C.off); T(ox + 140, oy - 22, "LP shaft (N1)  /  HP shaft (N2)", 10, C.dim);
  float bx = ox + 862, byy = oy + 60;
  elem(bx, byy, 112, 50, "BLEED (SKV)", fmt("%s %3.0f", onoff(v.bleed_vlv, "open", "shut"), v.bleed_p), v.bleed_vlv > 0.5, F_BLEED, i);
  bool bon = v.bleed_vlv > 0.5;
  flow(ox + 270, oy + ch, ox + 270, oy + ch + 5, bon, C.amber);
  flow(ox + 270, oy + ch + 5, bx + 56, oy + ch + 5, bon, C.amber);
  flow(bx + 56, oy + ch + 5, bx + 56, byy + 50, bon, C.amber);
  elem(bx, oy - 4, 112, 56, "STARTER (air)", v.starter > 0.5 ? "RUNNING" : fmt("air %.1f", S.start_p), v.starter > 0.5 ? 2 : 0, F_START, i);
  TC(bx + 56, oy + 11, fmt("APU N1 %.0f%%", S.apu_n1), 10, C.dim);
  float fy = SY + 104, fh = 66, fx = ox;
  bool feed_on = S.feed > 0;
  elem(fx, fy, 88, fh, "TANK 1 PUMPS", fmt("%d on  %.0f kg", (int)floor(S.feed + 0.5), S.tank1), feed_on, F_FEED, i);
  bool ov = v.fire_open > 0.5;
  elem(fx + 98, fy, 92, fh, "SHUT-OFF VLV", ov ? "open" : "CLOSED", ov ? 1 : 2, -1, i);
  elem(fx + 200, fy, 92, fh, "LP PUMP", fmt("%.2f", v.fpress), v.fpress > 0.1, F_LPP, i);
  elem(fx + 302, fy, 92, fh, "FILTER", nullptr, v.fpress > 0.1, F_FILT, i);
  elem(fx + 404, fy, 110, fh, "FCU NR-30KU", fmt("thro %.3f", v.thro), run, F_FCU, i);
  elem(fx + 524, fy, 100, fh, "FLOWMETER", fmt("%.0f kg/h", v.ff), run, F_FFM, i);
  static const float FXX[5] = {88, 190, 292, 394, 514};
  for (float xx : FXX) flow(fx + xx, fy + fh / 2, fx + xx + 10, fy + fh / 2, run, C.amber);
  float fly = oy - 34;
  flow(fx + 574, fy + fh, fx + 574, fly, run, C.amber);
  flow(fx + 574, fly, ox + 354, fly, run, C.amber);
  flow(ox + 354, fly, ox + 354, oy, run, C.amber);
  T(ox + 362, fly + 4, "metered fuel to the nozzles", 10, C.dim);
  TC(fx + 459, fy - 13, fmt("cut-off lever %s", v.cutoff > 0.5 ? "OPEN" : "closed"), 10, C.dim);
  float ly = SY + 22, lh = 66;
  elem(ox, ly, 120, lh, "OIL TANK", fmt("%.1f L  %.0f C", v.oq, v.ot), spin, F_OILT, i);
  elem(ox + 130, ly, 110, lh, "OIL PUMP", fmt("%.2f kgf/cm2", v.op), v.op > 0.5, F_OILP, i);
  elem(ox + 250, ly, 110, lh, "CHIP DETECTOR", v.chip > 0.5 ? "CHIPS" : "clean", v.chip > 0.5 ? 2 : 0, F_CHIP, i);
  elem(ox + 370, ly, 100, lh, "BEARINGS", fmt("vib %.1f", v.vib), spin, -1, i);
  flow(ox + 120, ly + lh / 2, ox + 130, ly + lh / 2, spin, C.green);
  flow(ox + 240, ly + lh / 2, ox + 250, ly + lh / 2, spin, C.green);
  flow(ox + 360, ly + lh / 2, ox + 370, ly + lh / 2, spin, C.green);
  elem(ox + 500, ly, 110, lh, "GENERATOR", nullptr, run, F_GEN, i);
  elem(ox + 620, ly, 120, lh, "HYDRAULIC PUMP", i == 0 ? "1-1 / 1-2" : fmt("%d", i + 1), run, F_HYD, i);
  TC(ox + 620, ly + lh + 8, "accessory gearbox (HP shaft)", 10, C.dim);
  float gx = ox + 760, gy = ly + 4;
  auto lg = [&](float dy, Col col, const char *txt, bool frame) {
    if (frame) FR(gx, gy + dy, 14, 10, col); else R(gx, gy + dy, 14, 10, col);
    T(gx + 20, gy + dy, txt, 10, C.dim);
  };
  lg(78, CRUN, "running / normal", false); lg(64, CATT, "active / attention", false); lg(50, CIDLE, "inactive", false);
  lg(36, C.cyan, "failable (F)", true); lg(22, C.amber, "failure ARMED (XP mode)", true); lg(8, C.red, "FAILED", true);
  T(gx, gy - 6, "R = random failures (EFB) can fail it", 10, C.amber);
}
static void draw_faillist() {
  int i = sel - 1;
  box(LX, SY, LW, SH, fmt("FAILURES  ENG %d", sel));
  float y = SY + SH - 38;
  static const char *const LV[4] = {"Off", "Low", "Medium", "High"};
  int lv = (int)floor(S.fail_lvl);
  T(LX + 8, y, fmt("Random failures (EFB): %s", lv >= 0 && lv <= 3 ? LV[lv] : fmt("%g", S.fail_lvl)), 11, S.fail_lvl > 0 ? C.amber : C.dim);
  y -= 16;
  static const int ORDER[NF] = {F_INLET, F_FAN, F_HPC, F_COMB, F_TURB, F_REV, F_FEED, F_LPP, F_FILT, F_FCU, F_FFM, F_OILP, F_OILT,
                                F_CHIP, F_START, F_BLEED, F_GEN, F_HYD};
  for (int el : ORDER) for (int j = 0; j < FN[i][el]; j++) {
    if (y < SY + 30) break;
    const FS &s = FL[i][el][j];
    Col col = s.st == 2 ? C.red : s.st == 1 ? C.amber : C.dim;
    if (s.st == 2) R(LX + 3, y - 4, LW - 6, 15, CREDF);
    T(LX + 8, y, s.name, 11, s.st == 0 ? C.txt : col);
    if (s.rnd) T(LX + 236, y, "R", 10, S.fail_lvl > 0 ? C.amber : C.off, BOLD);
    TR(LX + LW - 8, y, s.txt, 11, s.st == 0 ? C.green : col, MONO);
    y -= 15;
  }
  T(LX + 8, SY + 22, "Inject / repair: EFB > Failures app.", 10, C.dim);
  T(LX + 8, SY + 9, "Engine 2 has no reverser (its reverser is held failed).", 10, C.dim);
}
static void render() {
  R(0, 0, W, H, Col{0.065f, 0.075f, 0.09f, 1});
  draw_header(); draw_params(); draw_thrust(); draw_graph_lever(); draw_graph_time(); draw_schematic(); draw_faillist();
}
}  // namespace eng
}  // namespace sl

// ==== the app ================================================================================================================
static double last_samp = -100;
static int last_page = 0;
static float K_, OX_, OY_, PH_;   // page -> canvas: cx = OX + x * K, cy = OY + (PH - y) * K
static const float PW_[6] = {0, 1400, 1280, 1280, 1280, 1280}, PHT[6] = {0, 900, 800, 800, 800, 800};

static void sample(int p) {
  switch (p) {
    case efb::STUDY_ENGINE: sl::eng::sample(); break;
    case efb::STUDY_FUEL: sl::fuel_sample(); break;
    case efb::STUDY_HYDRO: sl::hydro_sample(); break;
    case efb::STUDY_ELEC: sl::elec_sample(); break;
    default: sl::absu_sample(); break;
  }
}
static void render(int p) {
  switch (p) {
    case efb::STUDY_ENGINE: sl::eng::render(); break;
    case efb::STUDY_FUEL: sl::fuel_render(); break;
    case efb::STUDY_HYDRO: sl::hydro_render(); break;
    case efb::STUDY_ELEC: sl::elec_render(); break;
    default: sl::absu_render(); break;
  }
}
static void eng_tab(const Hit &h, float, float) { sl::eng::sel = h.a; efb::dirty(); }

void study_frame() {   // from apps_frame(): open / close the app on a study toggle command
  int r = efb::STUDY_REQ;
  if (!r) return;
  efb::STUDY_REQ = 0;
  int cur = efb::get_tab(A_STUDY - 1);
  if (efb::W_ST[A_STUDY - 1] == 1 && cur == r) { win_close(A_STUDY); return; }
  efb::set_tab(A_STUDY - 1, r);
  win_open(A_STUDY);
}

void app_study(float w, float h, int i) {
  static const char *labels[5];
  labels[0] = L(TX_st_engine); labels[1] = L(TX_st_fuel); labels[2] = L(TX_st_hydro); labels[3] = L(TX_st_elec); labels[4] = L(TX_st_absu);
  int p = tabs(i, w, labels, 5);
  sl::fonts();
  double t = UI_now;
  if (p != last_page || t - last_samp >= 0.2 || t < last_samp) {
    last_page = p; last_samp = t;
    sample(p);
    sl::phase = fmodf(sl::phase + 0.25f, 1.0f);
  }
  efb::dirty();   // live page: redraw (sampled at 5 Hz)
  float top = 56, aw = w, ah = h - top;
  float pw = PW_[p], ph = PHT[p];
  float k = fminf(aw / pw, ah / ph);
  K_ = k; OX_ = (aw - pw * k) / 2; OY_ = top + (ah - ph * k) / 2; PH_ = ph;
  rect(0, top, w, ah, rgba(0.03f, 0.035f, 0.045f));
  push_clip(0, top, w, ah);
  NVGcontext *V = g::vg();
  if (V) {
    nvgSave(V);
    nvgTranslate(V, G.ox + OX_, G.oy + OY_ + ph * k);
    nvgScale(V, k, -k);   // page px, y up
    render(p);
    nvgRestore(V);
  }
  pop_clip();
  if (p == efb::STUDY_ENGINE) {   // engine tabs of the schematic
    for (int e = 0; e < 3; e++) {
      float x = sl::eng::SX + sl::eng::TABX[e], y = sl::eng::SY + sl::eng::SH - 24;
      hit(OX_ + x * k, OY_ + (ph - y - 20) * k, 54 * k, 20 * k, eng_tab, e + 1);
    }
  }
}

}  // namespace efbg
}  // namespace t154
