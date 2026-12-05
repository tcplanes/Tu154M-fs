// Tu-154M native EFB: System study pages Fuel / Hydraulic / Electrical / ABSU (xp154 engine_study/study_fuel.lua,
// study_hydro.lua, study_elec.lua, study_absu.lua), 1280 x 800 px each, y up. DISPLAY ONLY. Frame: apps_study.cpp.
#include <cmath>
#include <cstdio>
#include <cstring>
#include "study_lib.h"

namespace t154 {
namespace efbg {
namespace sl {

static const float W = 1280, H = 800;
using efb::sref;
using efb::sv;
static int I(double v) { return (int)floor(v + 0.5); }

// ==== FUEL (study_fuel.lua) =================================================================================================
namespace fuel {
enum { T1, T4, T2R, T2L, T3R, T3L };
static const float CAP[6] = {3350, 6600, 9550, 9550, 5425, 5425};
enum { G2L, G2R, G3L, G3R, G4, G1, NG };
enum Src { B1, B3, AL, AR };
static const char *const SRC_NAME[4] = {"115-1", "115-3", "AUT L", "AUT R"};
struct Pm { int h, fh, idx; Src src; };
static Pm P[NG][4];
static int PN[NG];
static int h_q[6], h_flow_on, h_flow_mode, h_level, h_turn, h_lev2, h_lev3, h_porc, h_trans, h_apu, h_temp1, h_temp2, h_b[4],
    h_v27L, h_v27R, h_gs, h_dm;
static int e_ff[3], e_vlv[3], e_cut[3], e_press[3], e_burn[3];
static FS FL[16];
static FS *FLP[16];
static bool bound = false;
static struct { double q[6], total, turn, lev2, lev3, porc, trans, apu, temp1, temp2, ff, gs, flow_on, flow_mode, level;
                bool pow[4], inlet; int p[NG][4]; bool any[NG]; double eff[3], vlv[3], cut[3], press[3], burn[3];
                const char *gs_tag; int nf, na; } S;

static void pm(int g, const char *work, const char *fail, int idx, Src src) {
  P[g][PN[g]++] = Pm{sref("tu154b2/custom/fuel/%s", work), sref("tu154b2/custom/failures/%s", fail), idx, src};
}
static void bind() {
  bound = true;
  for (int k = 0; k < 6; k++) h_q[k] = sref("sim/flightmodel/weight/m_fuel[%d]", k);
  pm(G2L, "pump_tank2_left_work1", "fuel_pump_2l_fail", 1, B1); pm(G2L, "pump_tank2_left_work2", "fuel_pump_2l_fail", 2, AR);
  pm(G2R, "pump_tank2_right_work1", "fuel_pump_2r_fail", 1, B1); pm(G2R, "pump_tank2_right_work2", "fuel_pump_2r_fail", 2, AR);
  pm(G3L, "pump_tank3_left_work1", "fuel_pump_3l_fail", 1, B3); pm(G3L, "pump_tank3_left_work2", "fuel_pump_3l_fail", 2, AL);
  pm(G3L, "pump_tank3_left_work3", "fuel_pump_3l_fail", 3, B3);
  pm(G3R, "pump_tank3_right_work1", "fuel_pump_3r_fail", 1, B3); pm(G3R, "pump_tank3_right_work2", "fuel_pump_3r_fail", 2, AL);
  pm(G3R, "pump_tank3_right_work3", "fuel_pump_3r_fail", 3, B3);
  pm(G4, "pump_tank4_work1", "fuel_pump_4_fail", 1, AL); pm(G4, "pump_tank4_work2", "fuel_pump_4_fail", 2, B3);
  pm(G1, "pump_tank1_1_work", "fuel_pump_1_fail", 1, B1); pm(G1, "pump_tank1_2_work", "fuel_pump_1_fail", 2, AR);
  pm(G1, "pump_tank1_3_work", "fuel_pump_1_fail", 3, AL); pm(G1, "pump_tank1_4_work", "fuel_pump_1_fail", 4, AR);
  h_flow_on = sref("tu154b2/custom/switchers/fuel/fuel_flow_on"); h_flow_mode = sref("tu154b2/custom/switchers/fuel/fuel_flow_mode");
  h_level = sref("tu154b2/custom/switchers/fuel/fuel_level");
  h_turn = sref("tu154b2/custom/fuel/auto_tanks_turn"); h_lev2 = sref("tu154b2/custom/fuel/auto_tank_level_2");
  h_lev3 = sref("tu154b2/custom/fuel/auto_tank_level_3"); h_porc = sref("tu154b2/custom/fuel/porc_open");
  h_trans = sref("tu154b2/custom/fuel/trans_pos"); h_apu = sref("tu154b2/custom/elec/apu_burning_fuel");
  h_temp1 = sref("tu154b2/custom/gauges/eng/fuel_temp_1"); h_temp2 = sref("tu154b2/custom/gauges/eng/fuel_temp_2");
  h_b[B1] = sref("tu154b2/custom/elec/bus115_1_volt"); h_b[B3] = sref("tu154b2/custom/elec/bus115_3_volt");
  h_b[AL] = sref("tu154b2/custom/elec/avto_L_volt"); h_b[AR] = sref("tu154b2/custom/elec/avto_R_volt");
  h_v27L = sref("tu154b2/custom/elec/bus27_volt_left"); h_v27R = sref("tu154b2/custom/elec/bus27_volt_right");
  h_gs = sref("tu154b2/custom/nvu/diss_groundspeed"); h_dm = sref("tu154b2/custom/nvu/diss_mode");
  for (int i = 0; i < 3; i++) {
    e_ff[i] = sref("sim/cockpit2/engine/indicators/fuel_flow_kg_sec[%d]", i);
    e_vlv[i] = sref("tu154b2/custom/fuel/fire_vlv_open_%d", i + 1); e_cut[i] = sref("tu154b2/custom/controlls/fuel_cutoff_%d", i + 1);
    e_press[i] = sref("tu154b2/custom/fuel/eng_fuel_press_%d", i + 1);
    e_burn[i] = sref("sim/flightmodel2/engines/engine_is_burning_fuel[%d]", i);
  }
  static const char *const FN[16][2] = {
    {"Metering unit (porc)", "tu154b2/custom/failures/fuel_porc_fail"}, {"Automatic consumption", "tu154b2/custom/failures/fuel_auto_fail"},
    {"Automatic levelling", "tu154b2/custom/failures/fuel_level_fail"}, {"Tank 1 feed pumps", "tu154b2/custom/failures/fuel_pump_1_fail"},
    {"Tank 2L pumps", "tu154b2/custom/failures/fuel_pump_2l_fail"}, {"Tank 2R pumps", "tu154b2/custom/failures/fuel_pump_2r_fail"},
    {"Tank 3L pumps", "tu154b2/custom/failures/fuel_pump_3l_fail"}, {"Tank 3R pumps", "tu154b2/custom/failures/fuel_pump_3r_fail"},
    {"Tank 4 pumps", "tu154b2/custom/failures/fuel_pump_4_fail"}, {"Engine 1 fuel pump", "tu154b2/custom/failures/eng_fuel_pmp_fail_1"},
    {"Engine 2 fuel pump", "tu154b2/custom/failures/eng_fuel_pmp_fail_2"}, {"Engine 3 fuel pump", "tu154b2/custom/failures/eng_fuel_pmp_fail_3"},
    {"Fuel flow fluct. eng 1", "sim/operation/failures/rel_fuelfl0"}, {"Fuel flow fluct. eng 2", "sim/operation/failures/rel_fuelfl1"},
    {"Fuel flow fluct. eng 3", "sim/operation/failures/rel_fuelfl2"}, {"Fuel cap", "sim/operation/failures/rel_fuelcap"}};
  for (int k = 0; k < 16; k++) { fs_bind(FL[k], FN[k][0], FN[k][1], k >= 12); FLP[k] = &FL[k]; }
}
static void sample() {
  if (!bound) bind();
  S.total = 0;
  for (int k = 0; k < 6; k++) { S.q[k] = sv(h_q[k]); S.total += S.q[k]; }
  for (int s = 0; s < 4; s++) S.pow[s] = sv(h_b[s]) > 100;
  for (int g = 0; g < NG; g++) {
    S.any[g] = false;
    for (int j = 0; j < PN[g]; j++) {
      bool run = sv(P[g][j].h) > 0.5, failed = sv(P[g][j].fh) >= P[g][j].idx;
      S.p[g][j] = failed ? 3 : run ? 1 : 0;
      if (run) S.any[g] = true;
    }
  }
  S.flow_on = sv(h_flow_on); S.flow_mode = sv(h_flow_mode); S.level = sv(h_level);
  S.turn = sv(h_turn); S.lev2 = sv(h_lev2); S.lev3 = sv(h_lev3); S.porc = sv(h_porc); S.trans = sv(h_trans);
  S.inlet = S.porc > 0.5 || S.trans > 0.9;
  S.apu = sv(h_apu); S.temp1 = sv(h_temp1); S.temp2 = sv(h_temp2);
  double ff = 0;
  for (int i = 0; i < 3; i++) {
    S.eff[i] = sv(e_ff[i]) * 3600; S.vlv[i] = sv(e_vlv[i], 1); S.cut[i] = sv(e_cut[i]); S.press[i] = sv(e_press[i]); S.burn[i] = sv(e_burn[i]);
    ff += S.eff[i];
  }
  S.ff = ff + (S.apu > 0.5 ? 200 : 0);
  S.gs = sv(h_gs);
  int dm = I(sv(h_dm));
  S.gs_tag = dm == 1 ? "" : dm == 2 ? " MEM" : dm == 3 ? " TEST" : dm == 10 ? " FAIL" : " OFF";
  fsample(FL, 16, S.nf, S.na);
}

static const float X0 = 422, FX = 62, XR = X0 - FX;
static float LE(float x) { return 400 + (x - 70) * (200 / (XR - 70)); }
static float TE(float x) { return 340 + (x - 70) * (90 / (XR - 70)); }
static float GY(float x) { return TE(x) + 9; }
static float mx(float x) { return 2 * X0 - x; }
static void tank_quad(float xa, float xb, bool right, float *q) {
  float v[8] = {xa, TE(xa) + 20, xb, TE(xb) + 20, xb, LE(xb) - 10, xa, LE(xa) - 10};
  for (int i = 0; i < 8; i++) q[i] = (right && i % 2 == 0) ? mx(v[i]) : v[i];
}
static const float Q3[2] = {96, 224}, Q2[2] = {238, XR - 4};
static const float T1x = X0 - 40, T1y = 378, T1w = 80, T1h = 92, T4x = X0 - 46, T4y = 522, T4w = 92, T4h = 74;
static const float ENGX[3] = {X0 - FX - 50, X0 - 22, X0 + FX + 6}, ENGY = 204;

static void quad_tank(const float *q, float frac, const char *title, const char *l1, const char *l2, bool warn) {
  float ymin = 1e9f, ymax = -1e9f;
  for (int i = 1; i < 8; i += 2) { ymin = fminf(ymin, q[i]); ymax = fmaxf(ymax, q[i]); }
  sl::poly(q, 4, C.bg2);
  frac = fmaxf(0, fminf(1, frac));
  if (frac > 0.002f) {
    float lvl = ymin + (ymax - ymin) * frac, f[32];
    int n = clip_poly(q, 4, -1e5f, -1e5f, 1e5f, lvl, f, 16);
    if (n >= 3) sl::poly(f, n, mix(C.fuel, C.bg2, 0.6f));
    n = clip_poly(q, 4, -1e5f, lvl - 2.5f, 1e5f, lvl, f, 16);
    if (n >= 3) sl::poly(f, n, mix(C.fuel, C.bg2, 0.15f));
  }
  Col oc = warn ? C.amber : mix(C.fuel, C.edge, 0.6f);
  for (int i = 0; i < 4; i++) { int j = (i + 1) % 4; WL(q[2 * i], q[2 * i + 1], q[2 * j], q[2 * j + 1], 1.6f, oc); }
  float cx = (q[0] + q[2]) / 2, top = q[5] + (q[7] - q[5]) * (cx - q[4]) / (q[6] - q[4]);
  TC(cx, top - 18, title, 12, C.txt, BOLD);
  TC(cx, top - 32, l1, 12, C.txt, MONO);
  if (l2) TC(cx, top - 45, l2, 9, C.dim, REG);
}
static const char *qtxt(double q) { return fmt("%5.0f kg", q); }
static void wing_pumps(const float *xs, int n, bool right, int g) {
  for (int j = 0; j < n; j++) {
    float x = xs[j], y = GY(x) + 26, px = right ? mx(x) : x;
    int st = S.p[g][j];
    WL(px, GY(x), px, y, 3, st == 1 ? C.fuel : C.off);
    Src src = P[g][j].src;
    pump(px, y, 8, st, nullptr, C.green);
    TC(px, y + 11, SRC_NAME[src], 8, S.pow[src] ? C.dim : C.red, MONO);
  }
}
static int gal_state(bool any) { return !any ? 0 : S.inlet ? 2 : 1; }
static void draw_synoptic() {
  card(12, 12, 820, 738, "FUEL SYSTEM  -  TOP VIEW", C.fuel, fmt("total %6.0f kg", S.total));
  Col sil = mix(C.panel2, C.panel, 0.35f);
  { float p[8] = {XR, LE(XR) + 8, XR, TE(XR) - 4, 70, TE(70), 70, LE(70)}; sl::poly(p, 4, sil); }
  { float p[8] = {mx(XR), LE(XR) + 8, mx(70), LE(70), mx(70), TE(70), mx(XR), TE(XR) - 4}; sl::poly(p, 4, sil); }
  rrect(X0 - FX, 186, 2 * FX, 532, FX, sil);
  rframe(X0 - FX, 186, 2 * FX, 532, FX, 1, C.edge);
  { float p[8] = {X0 - 8, 214, X0 + 8, 214, X0 + 120, 176, X0 - 120, 176}; sl::poly(p, 4, sil); }
  TC(X0, 690, "NOSE", 10, C.faint, REG);
  const double *q = S.q;
  float qd[8];
  tank_quad(Q3[0], Q3[1], false, qd); quad_tank(qd, q[T3L] / CAP[T3L], "3L", qtxt(q[T3L]), nullptr, q[T3L] < 200 && q[T3R] > 600);
  tank_quad(Q2[0], Q2[1], false, qd); quad_tank(qd, q[T2L] / CAP[T2L], "2L", qtxt(q[T2L]), fmt("%3.0f %% of %d", 100 * q[T2L] / CAP[T2L], (int)CAP[T2L]), false);
  tank_quad(Q3[0], Q3[1], true, qd); quad_tank(qd, q[T3R] / CAP[T3R], "3R", qtxt(q[T3R]), nullptr, q[T3R] < 200 && q[T3L] > 600);
  tank_quad(Q2[0], Q2[1], true, qd); quad_tank(qd, q[T2R] / CAP[T2R], "2R", qtxt(q[T2R]), fmt("%3.0f %% of %d", 100 * q[T2R] / CAP[T2R], (int)CAP[T2R]), false);
  tank(T4x, T4y, T4w, T4h, q[T4] / CAP[T4], C.fuel, "TANK 4", qtxt(q[T4]), nullptr);
  tank(T1x, T1y, T1w, T1h, q[T1] / CAP[T1], C.fuel, "TANK 1", nullptr, nullptr, q[T1] < 1500);
  TC(T1x + T1w / 2, T1y + T1h - 32, fmt("%4.0f kg", q[T1]), 12, C.txt, MONO);
  TC(T1x + T1w / 2, T1y + T1h - 44, "feed tank", 9, C.dim, REG);
  float x3o = Q3[0] + 14, x3i = Q3[1] + 7, x2i = XR;
  for (int side = 0; side < 2; side++) {
    bool r = side == 1;
    int g3 = r ? G3R : G3L, g2 = r ? G2R : G2L;
    auto X = [&](float x) { return r ? mx(x) : x; };
    float a[4] = {X(x3o), GY(x3o), X(x3i), GY(x3i)}, b[4] = {X(x3i), GY(x3i), X(x2i), GY(x2i)};
    pipe(a, 2, gal_state(S.any[g3]), C.fuel, 5);
    pipe(b, 2, gal_state(S.any[g3] || S.any[g2]), C.fuel, 5);
  }
  float gy = GY(XR);
  { float a[4] = {XR, gy, T1x, gy}; pipe(a, 2, gal_state(S.any[G3L] || S.any[G2L]), C.fuel, 5); }
  { float a[4] = {mx(XR), gy, T1x + T1w, gy}; pipe(a, 2, gal_state(S.any[G3R] || S.any[G2R]), C.fuel, 5); }
  float vx = (XR + T1x) / 2;
  valve(vx, gy, 7, S.inlet, true, C.green);
  valve(mx(vx), gy, 7, S.inlet, true, C.green);
  T(254, 366, S.porc > 0.5 ? "MU OPEN (tank 1 filling)" : "MU shut (tank 1 full)", 10, S.porc > 0.5 ? C.green : C.dim, BOLD);
  T(254, 353, fmt("standby transfer %3.0f%%", S.trans * 100), 10, S.trans > 0.9 ? C.amber : C.faint, REG);
  float t4x[2] = {T4x + 26, T4x + T4w - 26};
  for (int j = 0; j < 2; j++) {
    int st = S.p[G4][j];
    float a[4] = {t4x[j], T4y + 12, t4x[j], T1y + T1h};
    pipe(a, 2, st == 1 ? 2 : 0, C.fuel, 4);
    pump(t4x[j], T4y + 14, 8, st, nullptr, C.green);
    Src src = P[G4][j].src;
    if (j == 0) TR(t4x[j] - 7, T4y - 14, SRC_NAME[src], 8, S.pow[src] ? C.dim : C.red, MONO);
    else T(t4x[j] + 7, T4y - 14, SRC_NAME[src], 8, S.pow[src] ? C.dim : C.red, MONO);
  }
  static const float X3[3] = {128, 160, 192}, X2[2] = {268, 316};
  wing_pumps(X3, 3, false, G3L); wing_pumps(X2, 2, false, G2L); wing_pumps(X3, 3, true, G3R); wing_pumps(X2, 2, true, G2R);
  bool feed_any = S.any[G1];
  const float ffy = 334;
  for (int j = 0; j < 4; j++) pump(T1x + 12 + j * 18.7f, T1y + 14, 7, S.p[G1][j], nullptr, C.green);
  double tot_ff = S.eff[0] + S.eff[1] + S.eff[2];
  { float a[4] = {X0, T1y, X0, ffy}; pipe(a, 2, feed_any ? (tot_ff > 1 ? 2 : 1) : 0, C.fuel, 6); }
  for (int i = 0; i < 3; i++) {
    float ex = ENGX[i] + 22, vy = 305;
    bool open = S.vlv[i] > 0.5;
    int st_up = feed_any ? ((open && S.eff[i] > 1) ? 2 : 1) : 0;
    int st_dn = (feed_any && open) ? (S.eff[i] > 1 ? 2 : 1) : 0;
    if (i == 1) { float a[4] = {X0, ffy, X0, vy}; pipe(a, 2, st_up, C.fuel, 5); }
    else { float a[6] = {X0, ffy, ex, ffy, ex, vy}; pipe(a, 3, st_up, C.fuel, 5); }
    { float a[4] = {ex, vy, ex, ENGY + 84}; pipe(a, 2, st_dn, C.fuel, 5); }
    valve(ex, vy, 8, open, false, C.green);
    T(ex + 12, vy - 4, open ? "SOV" : "SOV SHUT", 9, open ? C.dim : C.amber, REG);
    bool burn = S.burn[i] > 0.5;
    rrect(ENGX[i], ENGY, 44, 84, 12, burn ? mix(C.green, C.panel, 0.55f) : C.panel2);
    rframe(ENGX[i], ENGY, 44, 84, 12, 1.5f, burn ? C.green : C.edge);
    TC(ex, ENGY + 58, fmt("ENG %d", i + 1), 11, C.txt, BOLD);
    TC(ex, ENGY + 40, fmt("%4.0f", S.eff[i]), 12, C.txt, MONO);
    TC(ex, ENGY + 28, "kg/h", 9, C.dim, REG);
    if (S.cut[i] > 0.5) TC(ex, ENGY + 10, "CUT-OFF", 9, C.amber, BOLD);
  }
  T(X0 + FX + 60, 230, S.apu > 0.5 ? "APU (tail): burning ~200 kg/h from tank 1" : "APU (tail): not running", 10, S.apu > 0.5 ? C.txt : C.faint, REG);
  float ly = 162;
  T(28, ly, "LEGEND", 10, C.dim, BOLD);
  pump(38, ly - 18, 7, 1); T(50, ly - 22, "pump running", 10, C.dim);
  pump(150, ly - 18, 7, 0); T(162, ly - 22, "off", 10, C.dim);
  pump(200, ly - 18, 7, 3); T(212, ly - 22, "failed", 10, C.dim);
  { float a[4] = {270, ly - 18, 320, ly - 18}; pipe(a, 2, 2, C.fuel, 4); } T(328, ly - 22, "flowing", 10, C.dim);
  { float a[4] = {390, ly - 18, 440, ly - 18}; pipe(a, 2, 1, C.fuel, 4); } T(448, ly - 22, "pressurised, no flow", 10, C.dim);
  { float a[4] = {580, ly - 18, 630, ly - 18}; pipe(a, 2, 0, C.fuel, 4); } T(638, ly - 22, "empty / off", 10, C.dim);
  T(28, ly - 44, "pump labels = 115 V supply bus (red = bus dead).  MU = metering unit into tank 1,  SOV = engine shut-off (fire) valve", 10, C.faint);
  para(28, 92, 790,
       "Real Tu-154M: all three engines and the APU draw only from tank 1, the feed tank in the centre section, through its four "
       "boost pumps. The other tanks never feed an engine directly: their transfer pumps push fuel along galleries into tank 1, "
       "which a float-controlled metering unit keeps topped up. The automatic consumption system empties them in a fixed order to "
       "keep the CG in limits (tank 2, then 2 and 3 together, tank 3, the rest of 2, tank 4 last) and the levelling automatics keep "
       "left and right groups balanced. The standby transfer valve bypasses the metering unit if it fails.", 11, C.dim, 15);
}
static const float RX = 844, RW = 424;
static void draw_programme() {
  float x = RX, y = 494, w = RW, h = 256;
  card(x, y, w, h, "CONSUMPTION PROGRAMME", C.fuel, S.turn > 0 ? "automatic" : "not running");
  float yy = y + h - 52;
  double t2 = S.q[T2L] + S.q[T2R];
  bool act[5] = {S.turn == 1 && t2 > 7400, S.turn == 2, S.turn == 3, S.turn == 1 && t2 <= 7400, S.turn == 4};
  static const char *const STEP[5] = {"Tank 2 (L+R) until 7 400 kg remain", "Tanks 2 and 3 together", "Tank 3 (L+R)", "Rest of tank 2", "Tank 4 last"};
  for (int k = 0; k < 5; k++) {
    if (act[k]) rrect(x + 10, yy - 6, w - 20, 21, 4, mix(C.fuel, C.panel, 0.78f));
    circle(x + 24, yy + 4, 8, act[k] ? C.fuel : C.bg2);
    TC(x + 24, yy, fmt("%d", k + 1), 10, act[k] ? C.black : C.dim, BOLD);
    T(x + 40, yy, STEP[k], 12, act[k] ? C.txt : C.dim, act[k] ? BOLD : REG);
    yy -= 24;
  }
  yy -= 6;
  lamp(x + 12, yy - 6, 128, 22, "AUTO CONSUMPTION", S.flow_on > 0.5, C.green, 10);
  lamp(x + 148, yy - 6, 128, 22, S.flow_mode > 0.5 ? "PUMPS: AUTO" : "PUMPS: MANUAL", true, S.flow_mode > 0.5 ? C.green : C.amber, 10);
  lamp(x + 284, yy - 6, 128, 22, "LEVELLING", S.level > 0.5, C.green, 10);
  yy -= 34;
  auto bal = [&](const char *label, double l, double r, double lev, float yb) {
    T(x + 12, yb, label, 11, C.dim);
    double d = l - r;
    bool big = fabs(d) > 700;
    cbar(x + 110, yb - 2, 200, 12, (float)(d / 1500), big ? C.amber : C.fuel);
    TR(x + w - 12, yb, fmt("%+5.0f kg", d), 11, big ? C.amber : C.txt);
    if (lev != 0) T(x + 318, yb + 12, lev < 0 ? "<< from L" : "from R >>", 9, C.green, BOLD);
  };
  bal("Tank 2  L - R", S.q[T2L], S.q[T2R], S.lev2, yy);
  bal("Tank 3  L - R", S.q[T3L], S.q[T3R], S.lev3, yy - 22);
}
static void draw_feed() {
  float x = RX, y = 254, w = RW, h = 228;
  card(x, y, w, h, "ENGINE FEED", C.fuel);
  float cols[3] = {x + 150, x + 240, x + 330};
  for (int i = 0; i < 3; i++) TC(cols[i] + 20, y + h - 46, fmt("ENG %d", i + 1), 11, C.txt, BOLD);
  static const char *const RN[4] = {"Fuel flow kg/h", "Shut-off valve", "Cut-off lever", "Engine pump pressure"};
  float yy = y + h - 66;
  for (int r = 0; r < 4; r++) {
    if (r % 2 == 1) R(x + 6, yy - 4, w - 12, 17, Col{1, 1, 1, 0.025f});
    T(x + 12, yy, RN[r], 11, C.dim);
    for (int i = 0; i < 3; i++) {
      const char *s; Col c;
      if (r == 0) { s = fmt("%5.0f", S.eff[i]); c = C.txt; }
      else if (r == 1) { bool o = S.vlv[i] > 0.5; s = o ? "open" : "SHUT"; c = o ? C.green : C.amber; }
      else if (r == 2) { bool o = S.cut[i] > 0.5; s = o ? "CUT" : "run"; c = o ? C.amber : C.dim; }
      else { bool o = S.press[i] > 0.5; s = o ? "normal" : "LOW"; c = o ? C.green : C.amber; }
      TC(cols[i] + 20, yy, s, 11, c, MONO);
    }
    yy -= 18;
  }
  yy -= 8;
  T(x + 12, yy, "Feed pumps tank 1", 11, C.dim);
  for (int j = 0; j < 4; j++) {
    int st = S.p[G1][j];
    lamp(x + 140 + j * 70, yy - 5, 62, 19, fmt("1-%d %s", j + 1, SRC_NAME[P[G1][j].src]), st == 1, st == 3 ? C.red : C.green, 9);
  }
  yy -= 30;
  kv(x + 12, yy, w - 24, "Total flow (engines + APU)", fmt("%6.0f kg/h", S.ff), C.txt);
  if (S.ff > 50) {
    double e = S.total / S.ff;
    kv(x + 12, yy - 17, w - 24, "Endurance at this flow", fmt("%d h %02d min", (int)floor(e), (int)floor(fmod(e, 1) * 60)), C.txt);
  } else kv(x + 12, yy - 17, w - 24, "Endurance at this flow", "-", C.txt);
  kv(x + 12, yy - 34, w - 24, "Fuel temperature (gauges 1 / 2)", fmt("%+5.1f / %+5.1f C", S.temp1, S.temp2), C.txt);
}
static void draw_fails() {
  float x = RX, y = 12, w = RW, h = 230;
  card(x, y, w, h, "FAILURES", S.nf > 0 ? C.red : C.fuel, fmt("%d failed, %d armed", S.nf, S.na));
  faillist(x + 12, y + h - 48, w / 2 - 22, FLP, 8, 9, 10);
  faillist(x + w / 2 + 6, y + h - 48, w / 2 - 18, FLP + 8, 8, 9, 10);
  T(x + 12, y + 10, "Pump failures count up: 1 = first pump of the group failed, 2 = two pumps ...", 9, C.faint);
}
}  // namespace fuel
void fuel_sample() { fuel::sample(); }
void fuel_render() {
  using namespace fuel;
  R(0, 0, W, H, C.bg);
  header(W, H, "Tu-154M  STUDY  -  FUEL SYSTEM", fmt("total %5.0f kg   flow %5.0f kg/h   GS (DISS) %4.0f km/h%s", S.total, S.ff, S.gs, S.gs_tag ? S.gs_tag : ""));
  draw_synoptic(); draw_programme(); draw_feed(); draw_fails();
}

// ==== HYDRAULIC (study_hydro.lua) ===========================================================================================
namespace hydro {
static int h_p[4], h_bak[3], h_sys[3], h_ep11, h_ep12, h_ep2, h_ep3, h_el2, h_el3, h_cc2, h_cc3, h_boost[3], h_x, h_charge,
    h_sw2, h_sw3, h_swx, h_fill, h_swb[3], h_gear3, h_emerg, h_n2[3], h_b1, h_b3, h_v27L, h_v27R, h_ra[3][3];
static FS FL[15], FEP[10];
static FS *FLP[15];
static Ring HIST[4];
static double last_push = -100;
static bool bound = false;
static struct { double p[4], bak[3], sys[3], n2[3], boost[3], swb[3], ep11, ep12, ep2, ep3, el2, el3, cc2, cc3, xfeed, charge,
                sw2, sw3, swx, fill, gear3, emerg, ra[3][3]; int nf, na; } S;
static const char *const RAX[3] = {"ail", "elev", "rud"};
static void bind() {
  bound = true;
  for (int i = 0; i < 4; i++) h_p[i] = sref("tu154b2/custom/hydro/gs_press_%d", i + 1);
  for (int i = 0; i < 3; i++) {
    h_bak[i] = sref("tu154b2/custom/hydro/gs_bak_qty_%d", i + 1); h_sys[i] = sref("tu154b2/custom/hydro/gs_qty_%d", i + 1);
    h_boost[i] = sref("tu154b2/custom/hydro/booster_%d", i + 1);
    h_swb[i] = sref("tu154b2/custom/switchers/console/buster_on_%d", i + 1);
    h_n2[i] = sref("tu154b2/custom/gauges/engine/rpm_high_%d", i + 1);
    for (int ch = 0; ch < 3; ch++) h_ra[i][ch] = sref("tu154b2/custom/switchers/eng/hydro_ra56_%s_%d", RAX[i], ch + 1);
  }
  h_ep11 = sref("tu154b2/custom/hydro/eng_pump_11"); h_ep12 = sref("tu154b2/custom/hydro/eng_pump_12");
  h_ep2 = sref("tu154b2/custom/hydro/eng_pump_2"); h_ep3 = sref("tu154b2/custom/hydro/eng_pump_3");
  h_el2 = sref("tu154b2/custom/hydro/elec_pump_2_work"); h_el3 = sref("tu154b2/custom/hydro/elec_pump_3_work");
  h_cc2 = sref("tu154b2/custom/hydro/gs_pump_2_cc"); h_cc3 = sref("tu154b2/custom/hydro/gs_pump_3_cc");
  h_x = sref("tu154b2/custom/hydro/connect_2to1"); h_charge = sref("tu154b2/custom/hydro/accum_charge");
  h_sw2 = sref("tu154b2/custom/switchers/hydro/pump_2"); h_sw3 = sref("tu154b2/custom/switchers/hydro/pump_3");
  h_swx = sref("tu154b2/custom/switchers/hydro/connect2to1"); h_fill = sref("tu154b2/custom/buttons/hydro/accum_fill");
  h_gear3 = sref("tu154b2/custom/switchers/gears_ext_3GS"); h_emerg = sref("tu154b2/custom/controll/emerg_gear_ext");
  h_b1 = sref("tu154b2/custom/elec/bus115_1_volt"); h_b3 = sref("tu154b2/custom/elec/bus115_3_volt");
  h_v27L = sref("tu154b2/custom/elec/bus27_volt_left"); h_v27R = sref("tu154b2/custom/elec/bus27_volt_right");
  static const char *const FN[15][2] = {
    {"HS1 leak", "hydro_leak_1"}, {"HS2 leak", "hydro_leak_2"}, {"HS3 leak", "hydro_leak_3"}, {"HS4 (brake acc.) leak", "hydro_leak_4"},
    {"Engine pump 1-1", "hydro_pump_fail_11"}, {"Engine pump 1-2", "hydro_pump_fail_12"}, {"Engine pump HS2", "hydro_pump_fail_2"},
    {"Engine pump HS3", "hydro_pump_fail_3"}, {"Electric pump station 2", "hydro_elec_fail_2"}, {"Electric pump station 3", "hydro_elec_fail_3"},
    {"RA-56 roll (ABSU)", "absu_ra56_roll_fail"}, {"RA-56 pitch (ABSU)", "absu_ra56_pitch_fail"}, {"RA-56 yaw (ABSU)", "absu_ra56_yaw_fail"},
    {"Hydraulic pump 1", "sim/operation/failures/rel_hydpmp"}, {"Hydraulic leak 1", "sim/operation/failures/rel_hydleak"}};
  char b[96];
  for (int k = 0; k < 15; k++) {
    bool simf = k >= 13;
    if (simf) snprintf(b, sizeof b, "%s", FN[k][1]); else snprintf(b, sizeof b, "tu154b2/custom/failures/%s", FN[k][1]);
    fs_bind(FL[k], FN[k][0], b, simf); FLP[k] = &FL[k];
  }
  static const char *const EP[10] = {"hydro_pump_fail_11", "hydro_pump_fail_12", "hydro_pump_fail_2", "hydro_pump_fail_3", "hydro_elec_fail_2",
                                     "hydro_elec_fail_3", "hydro_leak_1", "hydro_leak_2", "hydro_leak_3", "hydro_leak_4"};
  for (int k = 0; k < 10; k++) { snprintf(b, sizeof b, "tu154b2/custom/failures/%s", EP[k]); fs_bind(FEP[k], "", b, false); }
  for (int i = 0; i < 4; i++) rinit(HIST[i], 360);
}
static void sample() {
  if (!bound) bind();
  for (int i = 0; i < 4; i++) S.p[i] = sv(h_p[i]);
  for (int i = 0; i < 3; i++) {
    S.bak[i] = sv(h_bak[i]); S.sys[i] = sv(h_sys[i]); S.n2[i] = sv(h_n2[i]); S.boost[i] = sv(h_boost[i]); S.swb[i] = sv(h_swb[i]);
    for (int ch = 0; ch < 3; ch++) S.ra[i][ch] = sv(h_ra[i][ch]);
  }
  S.ep11 = sv(h_ep11); S.ep12 = sv(h_ep12); S.ep2 = sv(h_ep2); S.ep3 = sv(h_ep3);
  S.el2 = sv(h_el2); S.el3 = sv(h_el3); S.cc2 = sv(h_cc2); S.cc3 = sv(h_cc3);
  S.xfeed = sv(h_x); S.charge = sv(h_charge); S.sw2 = sv(h_sw2); S.sw3 = sv(h_sw3); S.swx = sv(h_swx); S.fill = sv(h_fill);
  S.gear3 = sv(h_gear3); S.emerg = sv(h_emerg);
  for (FS &f : FEP) fstate(f);
  fsample(FL, 15, S.nf, S.na);
  double t = run_time();
  if (t - last_push >= 0.5 || t < last_push) { last_push = t; for (int i = 0; i < 4; i++) rpush(HIST[i], (float)S.p[i]); }
}
static const Col *HSC(int i) { static Col c[4]; c[0] = C.hs1; c[1] = C.hs2; c[2] = C.hs3; c[3] = C.hs4; return &c[i]; }
static const float XC[3] = {200, 456, 712};
static Band BANDS[4];
static Col pcol(double p) { return p >= 180 ? C.green : p >= 100 ? C.amber : C.red; }
static int line_state(double p, bool flow) { if (p >= 100) return flow ? 2 : 1; if (p > 20) return 3; return 0; }
static int pump_st(bool running, bool failed, bool warn = false) { return failed ? 3 : running ? 1 : warn ? 2 : 0; }
static bool ra_any(int ch) { return S.ra[0][ch] + S.ra[1][ch] + S.ra[2][ch] > 0; }
static void draw_synoptic() {
  BANDS[0] = {0, 100, mix(C.red, C.bg2, 0.35f)}; BANDS[1] = {100, 180, mix(C.amber, C.bg2, 0.35f)};
  BANDS[2] = {180, 225, mix(C.green, C.bg2, 0.3f)}; BANDS[3] = {225, 250, mix(C.amber, C.bg2, 0.35f)};
  card(12, 12, 860, 738, "HYDRAULIC SYSTEMS  -  SYNOPTIC", C.hs1, "AMG-10 fluid, nominal 210 kgf/cm2");
  const float yT = 600, yP = 528, yL = 470, yD = 402, yM = 330;
  for (int i = 0; i < 3; i++) {
    float x = XC[i];
    Col col = *HSC(i);
    double p = S.p[i];
    TC(x, 706, fmt("HS %d", i + 1), 15, col, BOLD);
    bool leak = FEP[6 + i].st == 2;
    tank(x - 52, yT, 104, 84, (float)(S.bak[i] / 25), col, nullptr, fmt("%4.1f L", S.bak[i]), fmt("system %4.1f L", S.sys[i]), S.bak[i] < 4 || leak);
    T(x + 58, yT + 70, "reservoir", 9, C.faint);
    if (leak) TC(x, yT - 12, "LEAK", 10, C.red, BOLD);
    struct Pd { const char *a, *b; int st; bool has_d; double d; bool has_cc; double cc; } pm[2];
    if (i == 0) {
      pm[0] = {"ENG 1", "1-1", pump_st(S.n2[0] > 30, FEP[0].st == 2), true, S.ep11, false, 0};
      pm[1] = {"ENG 2", "1-2", pump_st(S.n2[1] > 30, FEP[1].st == 2), true, S.ep12, false, 0};
    } else if (i == 1) {
      pm[0] = {"ENG 2", "EDP", pump_st(S.n2[1] > 30, FEP[2].st == 2), true, S.ep2, false, 0};
      pm[1] = {"ELEC", "NS-2", pump_st(S.el2 > 0.5, FEP[4].st == 2, S.sw2 > 0.5), false, 0, true, S.cc2};
    } else {
      pm[0] = {"ENG 3", "EDP", pump_st(S.n2[2] > 30, FEP[3].st == 2), true, S.ep3, false, 0};
      pm[1] = {"ELEC", "NS-3", pump_st(S.el3 > 0.5, FEP[5].st == 2, S.sw3 > 0.5), false, 0, true, S.cc3};
    }
    bool deliv = false;
    for (int k = 0; k < 2; k++) {
      float px = x + (k == 0 ? -44 : 44), tx = px + (k == 0 ? -34 : 34);
      bool run = pm[k].st == 1;
      bool flowing = run && ((pm[k].has_d && pm[k].d > 0.01) || (pm[k].has_cc && pm[k].cc > 0));
      if (flowing) deliv = true;
      { float a[8] = {x, yT, x, yP + 34, px, yP + 34, px, yP + 14}; pipe(a, 4, S.bak[i] > 0.5 ? (run ? 2 : 1) : 3, mix(col, C.panel, 0.45f), 4); }
      { float a[6] = {px, yP - 14, px, yL, x, yL}; pipe(a, 3, run ? (p >= 100 ? (flowing ? 2 : 1) : 3) : (p >= 100 ? 1 : 0), col, 5); }
      pump(px, yP, 13, pm[k].st, nullptr, col);
      TC(tx, yP + 3, pm[k].a, 10, C.txt, BOLD);
      TC(tx, yP - 10, pm[k].b, 9, C.dim, REG);
      if (pm[k].has_d) TC(tx, yP - 22, fmt("%.2f", pm[k].d), 9, flowing ? col : C.faint, MONO);
      else if (pm[k].has_cc) TC(tx, yP - 22, fmt("%3.0f A", pm[k].cc), 9, pm[k].cc > 1 ? col : C.faint, MONO);
    }
    { float a[4] = {x, yL, x, yD + 50}; pipe(a, 2, line_state(p, deliv), col, 6); }
    dial(x, yD, 46, (float)p, 0, 250, BANDS, 4, nullptr, fmt("%3.0f", p), "kgf/cm2", pcol(p));
    { float a[4] = {x, yD - 50, x, yM}; pipe(a, 2, line_state(p, false), col, 6); }
    struct Cn { const char *l; int act; };   // act: -1 never lit, else 0/1
    Cn L1[7] = {{"Booster channel 1", S.boost[0] > 0.5}, {"Spoilers / speedbrakes", -1}, {"Flaps (with HS2)", -1}, {"Main wheel brakes", -1},
                {"Gear - normal", S.gear3 < 0.5 && S.emerg < 0.5}, {"RA-56 channel 1 (ABSU)", ra_any(0)}, {"Charges HS4 brake acc.", S.charge > 0.5}};
    Cn L2[6] = {{"Booster channel 2", S.boost[1] > 0.5}, {"Flaps (with HS1)", -1}, {"Nosewheel steering", -1}, {"Gear - emergency ext.", S.emerg > 0.5},
                {"RA-56 channel 2 (ABSU)", ra_any(1)}, {"Feeds HS1 (cross-feed)", S.xfeed > 0.5}};
    Cn L3[3] = {{"Booster channel 3", S.boost[2] > 0.5}, {"Gear - from HS3", S.gear3 > 0.5}, {"RA-56 channel 3 (ABSU)", ra_any(2)}};
    const Cn *list = i == 0 ? L1 : i == 1 ? L2 : L3;
    int nl = i == 0 ? 7 : i == 1 ? 6 : 3;
    float by = yM - 6, bw = 200;
    { float a[6] = {x, yM, x - bw / 2 - 8, yM, x - bw / 2 - 8, by - 2 - 22 * (nl - 1)}; pipe(a, 3, line_state(p, false), col, 3); }
    bool pressed = p >= 100;
    for (int k = 0; k < nl; k++) {
      float yy = by - 22 * k - 11;
      bool active = list[k].act > 0;
      WL(x - bw / 2 - 8, yy + 9, x - bw / 2, yy + 9, 2, pressed ? col : C.off);
      rrect(x - bw / 2, yy, bw, 18, 4, pressed ? mix(col, C.panel, active ? 0.5f : 0.82f) : C.bg2);
      rframe(x - bw / 2, yy, bw, 18, 4, 1, pressed ? (active ? col : mix(col, C.edge, 0.6f)) : C.grid);
      T(x - bw / 2 + 8, yy + 5, list[k].l, 10, pressed ? (active ? C.white : C.txt) : C.faint, active ? BOLD : REG);
      if (active) circle(x + bw / 2 - 9, yy + 9, 3.5f, col);
    }
  }
  float xs = (XC[0] + XC[1]) / 2;
  int xst = S.xfeed > 0.5 ? 2 : (S.swx > 0.5 ? 1 : 0);
  { float a[4] = {XC[1] - 44, yL, xs, yL}; pipe(a, 2, xst, C.hs2, 4); }
  { float a[4] = {xs, yL, XC[0] + 44, yL}; pipe(a, 2, xst, C.hs2, 4); }
  valve(xs, yL, 9, S.xfeed > 0.5, true, C.hs2);
  TC(xs, yL + 14, "HS2 > HS1", 9, S.xfeed > 0.5 ? C.hs2 : C.dim, BOLD);
  TC(xs, yL - 24, S.swx > 0.5 ? "switch ON" : "switch off", 9, C.faint, REG);
  float ax = 62, ay = yD;
  bool chg = S.charge > 0.5;
  { float a[4] = {XC[0] - 46, ay, ax + 34, ay}; pipe(a, 2, chg ? 2 : (S.p[3] >= 100 ? 1 : 0), C.hs4, 4); }
  valve((XC[0] - 46 + ax + 34) / 2, ay, 7, chg, true, C.hs4);
  dial(ax, ay, 32, (float)S.p[3], 0, 250, BANDS, 4, nullptr, fmt("%3.0f", S.p[3]), nullptr, pcol(S.p[3]));
  TC(ax, ay + 44, "HS4", 12, C.hs4, BOLD);
  TC(ax, ay - 46, "emergency", 9, C.dim);
  TC(ax, ay - 57, "brakes", 9, C.dim);
  if (chg) TC(ax + 52, ay + 12, "CHARGING", 9, C.hs4, BOLD);
  float ly = 142;
  pump(34, ly, 7, 1, nullptr, C.hs1); T(46, ly - 4, "pump running", 10, C.dim);
  pump(150, ly, 7, 2); T(162, ly - 4, "on, not running (power?)", 10, C.dim);
  pump(318, ly, 7, 3); T(330, ly - 4, "failed", 10, C.dim);
  { float a[4] = {390, ly, 430, ly}; pipe(a, 2, 2, C.hs1, 4); } T(438, ly - 4, "delivering", 10, C.dim);
  { float a[4] = {520, ly, 560, ly}; pipe(a, 2, 1, C.hs1, 4); } T(568, ly - 4, "pressurised", 10, C.dim);
  { float a[4] = {660, ly, 700, ly}; pipe(a, 2, 3, C.hs1, 4); } T(708, ly - 4, "low pressure", 10, C.dim);
  T(28, ly - 22, "Pump numbers = delivery (accumulator units / s); electric pump stations show their current. Lit consumer = in use / selected.", 9, C.faint);
  para(28, 100, 830,
       "Real Tu-154M: three independent hydraulic systems at about 210 kgf/cm2, each with its own reservoir, engine-driven "
       "pump(s) and accumulator; HS2 and HS3 also have electric pump stations for ground work and as a backup. Every control "
       "surface is moved by an irreversible booster with one chamber per system, so any single system can still fly the aircraft; "
       "the ABSU autopilot acts through RA-56 actuators fed by the same three systems. Gear, brakes and flaps have normal and "
       "emergency sources (emergency gear extension from HS2 or from HS3, emergency brakes from the HS4 accumulator).", 11, C.dim, 15);
}
static const float RX = 884, RW = 384;
static void draw_boosters() {
  float x = RX, y = 512, w = RW, h = 238;
  card(x, y, w, h, "BOOSTERS + RA-56 CHANNELS", C.hs2);
  float c0 = x + 112, cw = 86;
  for (int ch = 0; ch < 3; ch++) {
    Col hc = *HSC(ch);
    TC(c0 + (ch + 0.5f) * cw, y + h - 50, fmt("HS %d", ch + 1), 12, hc, BOLD);
    bool on = S.swb[ch] > 0.5;
    lamp(c0 + ch * cw + 6, y + h - 80, cw - 12, 20, on ? "BOOST ON" : "boost off", on && S.p[ch] >= 100, hc, 9);
  }
  static const char *const AXN[3] = {"Ailerons", "Elevator", "Rudder"};
  float yy = y + h - 112;
  for (int a = 0; a < 3; a++) {
    T(x + 14, yy + 6, AXN[a], 12, C.txt, REG);
    for (int ch = 0; ch < 3; ch++) {
      Col hc = *HSC(ch);
      float bx = c0 + ch * cw + 6;
      bool pres = S.p[ch] >= 100, bst = S.boost[ch] > 0.5 && pres;
      rrect(bx, yy, cw - 12, 24, 4, bst ? mix(hc, C.panel, 0.55f) : C.bg2);
      rframe(bx, yy, cw - 12, 24, 4, 1, bst ? hc : C.grid);
      TC(bx + (cw - 12) / 2 - 12, yy + 8, bst ? "BST" : "-", 9, bst ? C.white : C.faint, BOLD);
      bool ra = S.ra[a][ch] > 0.5;
      circle(bx + cw - 30, yy + 12, 5, ra ? (pres ? C.green : C.amber) : C.off);
      T(bx + cw - 23, yy + 8, "RA", 8, ra ? C.txt : C.faint, REG);
    }
    yy -= 32;
  }
  T(x + 14, y + 14, "BST = booster chamber pressurised and switched on;  RA dot = RA-56 channel hydraulic switch", 9, C.faint);
}
static void draw_history() {
  float x = RX, y = 300, w = RW, h = 200;
  card(x, y, w, h, "PRESSURE HISTORY", C.hs1, "last 3 min");
  Series s[4] = {{&HIST[0], C.hs1, "HS1", 0}, {&HIST[1], C.hs2, "HS2", 0}, {&HIST[2], C.hs3, "HS3", 0}, {&HIST[3], C.hs4, "HS4", 1.5f}};
  graph(x + 40, y + 18, w - 54, h - 62, s, 4, 0, 250, "%3.0f");
}
static void draw_fails() {
  float x = RX, y = 12, w = RW, h = 276;
  card(x, y, w, h, "FAILURES", S.nf > 0 ? C.red : C.hs1, fmt("%d failed, %d armed", S.nf, S.na));
  faillist(x + 12, y + h - 48, w - 24, FLP, 15, 15, 10);
}
}  // namespace hydro
void hydro_sample() { hydro::sample(); }
void hydro_render() {
  using namespace hydro;
  R(0, 0, W, H, C.bg);
  header(W, H, "Tu-154M  STUDY  -  HYDRAULIC SYSTEM", fmt("HS1 %3.0f   HS2 %3.0f   HS3 %3.0f   HS4 %3.0f kgf/cm2", S.p[0], S.p[1], S.p[2], S.p[3]));
  draw_synoptic(); draw_boosters(); draw_history(); draw_fails();
}

// ==== ELECTRICAL (study_elec.lua) ===========================================================================================
namespace elec {
static const char *const SRC_NM[5] = {"GEN 1", "GEN 2", "GEN 3", "APU GEN", "GPU"};
static const char *const BUS_NM[3] = {"115 V  BUS 1", "115 V  BUS 2", "115 V  BUS 3"};
struct SrcH { int v, a, f, work, ovl, sw; };
static SrcH SH[5];
static int BH[3][3];
enum { aLv, aLa, aRv, aRa, em1v, em1a, em2v, em2a, b27Lv, b27La, b27Rv, b27Ra, srcL, srcR, tie, vrL, vrR, vu1v, vu1a, vu2v, vu2a,
       vurv, vura, b36Lv, b36La, b36Rv, b36Ra, s36L, s36R, tr1, tr2, pts1, pts2, kitchen, pos, apu_seq, apu_cc, fp1, fp3, fpL, fpR,
       fp27, hp2, hp3, absu, at, ND };
static int HD[ND];
static double D[ND];
struct BatH { int v, a, cc, sw, fail, kz; };
static BatH BT[4];
static FS FSRC[5], FSIM[3], FVU[3], FTR[4], FL[25];
static FS *FLP[25];
static bool bound = false;
struct SrcV { double v, a, f, work, ovl, sw; int st; };
struct BusV { double v, a, f; int from; };
struct BatV { double v, a, cc, sw, fail, kz; };
static struct { SrcV src[5]; BusV bus[3]; BatV bat[4]; bool vu_fail[3], tr_fail[4]; int nf, na; } S;

static void bind() {
  bound = true;
  static const char *const SN[5][6] = {
    {"gen1_volt", "gen1_amp", "gen_1_freq", "gen1_work", "gen1_overload", "gen_1_on"},
    {"gen2_volt", "gen2_amp", "gen_2_freq", "gen2_work", "gen2_overload", "gen_2_on"},
    {"gen3_volt", "gen3_amp", "gen_3_freq", "gen3_work", "gen3_overload", "gen_3_on"},
    {"gen4_volt", "gen4_amp", "gen_4_freq", "gen4_work", "gen4_overload", "apu_gen_on"},
    {"gpu_volt", "gpu_amp", "gpu_freq", "gpu_work", "gpu_overload", "gpu_on"}};
  for (int i = 0; i < 5; i++) {
    const char *E = "tu154b2/custom/elec/%s";
    SH[i] = SrcH{sref(E, SN[i][0]), sref(E, SN[i][1]), sref(E, SN[i][2]), sref(E, SN[i][3]), sref(E, SN[i][4]),
                 sref("tu154b2/custom/switchers/eng/%s", SN[i][5])};
  }
  for (int j = 0; j < 3; j++) {
    BH[j][0] = sref("tu154b2/custom/elec/bus115_%d_volt", j + 1); BH[j][1] = sref("tu154b2/custom/elec/bus115_%d_amp", j + 1);
    BH[j][2] = sref("tu154b2/custom/elec/bus115_%d_freq", j + 1);
  }
  static const char *const DN[ND] = {"avto_L_volt", "avto_L_amp", "avto_R_volt", "avto_R_amp", "bus115_em_1_volt", "bus115_em_1_amp",
    "bus115_em_2_volt", "bus115_em_2_amp", "bus27_volt_left", "bus27_amp_left", "bus27_volt_right", "bus27_amp_right",
    "bus27_source_left", "bus27_source_right", "bus_connected", "vu_res_to_L", "vu_res_to_R", "vu1_volt", "vu1_amp", "vu2_volt",
    "vu2_amp", "vu_res_volt", "vu_res_amp", "bus36_volt_left", "bus36_amp_left", "bus36_volt_right", "bus36_amp_right",
    "bus36_src_L", "bus36_src_R", "bus36_tr1_work", "bus36_tr2_work", "bus36_pts1_work", "bus36_pts2_work", "kitchen_block",
    "pos_block", "apu_start_seq", "apu_start_cc", "fuel_pumps_115_1_cc", "fuel_pumps_115_3_cc", "fuel_pumps_115_aL_cc",
    "fuel_pumps_115_aR_cc", "fuel_pumps_27_cc", "", "", "", ""};
  for (int k = 0; k < ND; k++) HD[k] = DN[k][0] ? sref("tu154b2/custom/elec/%s", DN[k]) : -1;
  HD[hp2] = sref("tu154b2/custom/hydro/gs_pump_2_cc"); HD[hp3] = sref("tu154b2/custom/hydro/gs_pump_3_cc");
  HD[absu] = sref("tu154b2/custom/absu_power_cc"); HD[at] = sref("tu154b2/custom/absu_at_power_cc");
  for (int i = 0; i < 4; i++) {
    int n = i + 1;
    BT[i] = BatH{sref("tu154b2/custom/elec/bat_volt_%d", n), sref("tu154b2/custom/elec/bat_amp_%d", n), sref("tu154b2/custom/elec/bat_cc_%d", n),
                 sref("tu154b2/custom/switchers/eng/bat%d_on", n), sref("tu154b2/custom/failures/bat_%d_fail", n), sref("tu154b2/custom/failures/bat_%d_kz", n)};
  }
  const char *F = "tu154b2/custom/failures/";
  char b[96];
  auto fc = [&](FS &f, const char *name, const char *n) { snprintf(b, sizeof b, "%s%s", F, n); fs_bind(f, name, b, false); };
  fc(FSRC[0], "", "gen_1_regulator_fail"); fc(FSRC[1], "", "gen_2_regulator_fail"); fc(FSRC[2], "", "gen_3_regulator_fail");
  fc(FSRC[3], "", "apu_gen_fail"); fc(FSRC[4], "", "gpu_regulator_fail");
  for (int i = 0; i < 3; i++) { snprintf(b, sizeof b, "sim/operation/failures/rel_genera%d", i); fs_bind(FSIM[i], "", b, true); }
  fc(FVU[0], "", "vu1_fail"); fc(FVU[1], "", "vu2_fail"); fc(FVU[2], "", "vu3_fail");
  fc(FTR[0], "", "tr1_fail"); fc(FTR[1], "", "tr2_fail"); fc(FTR[2], "", "pts250_1_fail"); fc(FTR[3], "", "pts250_2_fail");
  static const char *const FN[25][2] = {
    {"Generator distribution", "gen_dist_fail"}, {"Gen 1 regulator", "gen_1_regulator_fail"}, {"Gen 2 regulator", "gen_2_regulator_fail"},
    {"Gen 3 regulator", "gen_3_regulator_fail"}, {"APU gen regulator", "gen_4_regulator_fail"}, {"APU generator", "apu_gen_fail"},
    {"GPU regulator", "gpu_regulator_fail"}, {"Generator 1 (XP)", "@0"}, {"Generator 2 (XP)", "@1"}, {"Generator 3 (XP)", "@2"},
    {"Rectifier VU1", "vu1_fail"}, {"Rectifier VU2", "vu2_fail"}, {"Reserve rectifier VU3", "vu3_fail"}, {"Transformer TR1", "tr1_fail"},
    {"Transformer TR2", "tr2_fail"}, {"PTS-250 no. 1", "pts250_1_fail"}, {"PTS-250 no. 2", "pts250_2_fail"}, {"Battery 1", "bat_1_fail"},
    {"Battery 2", "bat_2_fail"}, {"Battery 3", "bat_3_fail"}, {"Battery 4", "bat_4_fail"}, {"Battery 1 thermal runaway", "bat_1_kz"},
    {"Battery 2 thermal runaway", "bat_2_kz"}, {"Battery 3 thermal runaway", "bat_3_kz"}, {"Battery 4 thermal runaway", "bat_4_kz"}};
  for (int k = 0; k < 25; k++) {
    if (FN[k][1][0] == '@') { snprintf(b, sizeof b, "sim/operation/failures/rel_genera%c", FN[k][1][1]); fs_bind(FL[k], FN[k][0], b, true); }
    else fc(FL[k], FN[k][0], FN[k][1]);
  }
}
static void sample() {
  if (!bound) bind();
  for (int i = 0; i < 5; i++) {
    SrcV &v = S.src[i];
    v.v = sv(SH[i].v); v.a = sv(SH[i].a); v.f = sv(SH[i].f); v.work = sv(SH[i].work); v.ovl = sv(SH[i].ovl); v.sw = sv(SH[i].sw);
    bool failed = fstate(FSRC[i]) == 2 || (i < 3 && fstate(FSIM[i]) == 2);
    v.st = failed ? 3 : (v.work > 0.5 ? (v.ovl > 0.5 ? 2 : 1) : 0);
  }
  for (int j = 0; j < 3; j++) {
    BusV &v = S.bus[j];
    v.v = sv(BH[j][0]); v.a = sv(BH[j][1]); v.f = sv(BH[j][2]); v.from = -1;
    if (v.v > 100) {
      int order[6] = {j, 0, 1, 2, 3, 4};
      for (int k : order) { const SrcV &s = S.src[k]; if (s.work > 0.5 && fabs(s.f - v.f) < 0.02) { v.from = k; break; } }
    }
  }
  for (int k = 0; k < ND; k++) D[k] = sv(HD[k]);
  for (int i = 0; i < 4; i++) {
    BatV &v = S.bat[i];
    v.v = sv(BT[i].v); v.a = sv(BT[i].a); v.cc = sv(BT[i].cc); v.sw = sv(BT[i].sw); v.fail = sv(BT[i].fail); v.kz = sv(BT[i].kz);
  }
  for (int k = 0; k < 3; k++) S.vu_fail[k] = fstate(FVU[k]) == 2;
  for (int k = 0; k < 4; k++) S.tr_fail[k] = fstate(FTR[k]) == 2;
  fsample(FL, 25, S.nf, S.na);
  for (int k = 0; k < 25; k++) FLP[k] = &FL[k];
}
static Col stcol(int st) { return st == 1 ? C.green : st == 2 ? C.amber : st == 3 ? C.red : C.off; }
static void generator(float x, float y, float r, int st, const char *label, const char *sub) {
  Col c = stcol(st);
  circle(x, y, r + 3, C.casing);
  circle(x, y, r, st == 1 ? mix(C.ac, C.panel, 0.78f) : C.bg2);
  ring(x, y, r, 2.5f, c);
  float pts[34];
  for (int k = 0; k <= 16; k++) { float t = k / 16.f; pts[2 * k] = x - r * 0.55f + t * r * 1.1f; pts[2 * k + 1] = y + sinf(t * 6.2831853f) * r * 0.28f; }
  wpoly(pts, 17, 2, st == 1 ? C.ac : C.dim);
  TC(x, y + r + 8, label, 11, C.txt, BOLD);
  if (sub) T(x + r + 6, y - 4, sub, 9, C.dim, MONO);
}
static void busbar(float x1, float x2, float y, bool on, Col col, const char *label = nullptr, const char *val = nullptr) {
  rrect(x1 - 2, y - 6, x2 - x1 + 4, 12, 4, C.casing);
  rrect(x1, y - 4, x2 - x1, 8, 3, on ? col : C.off);
  if (label) T(x1, y + 9, label, 10, on ? C.txt : C.dim, BOLD);
  if (val) TR(x2, y + 9, val, 10, on ? col : C.faint, MONO);
}
static void unit(float x, float y, float w, float h, const char *name, const char *kind, int st, const char *val = nullptr) {
  Col c = stcol(st);
  rrect(x - w / 2 - 2, y - h / 2 - 2, w + 4, h + 4, 6, C.casing);
  rrect(x - w / 2, y - h / 2, w, h, 5, st == 1 ? mix(c, C.panel, 0.8f) : C.bg2);
  rframe(x - w / 2, y - h / 2, w, h, 5, 1.5f, c);
  TC(x, y + 1, name, 10, st == 1 ? C.white : C.dim, BOLD);
  TC(x, y - 10, kind, 8, C.dim, REG);
  if (val) T(x + 6, y - h / 2 - 12, val, 9, st == 1 ? C.txt : C.faint, MONO);
}
static void battery(float x, float y, const BatV &b, const char *label) {
  int st = (b.fail > 0 || b.kz > 0) ? 3 : (b.sw > 0.5 ? 1 : 0);
  Col c = stcol(st);
  rrect(x - 30, y - 18, 60, 36, 5, st == 1 ? mix(C.dc, C.panel, 0.82f) : C.bg2);
  rframe(x - 30, y - 18, 60, 36, 5, 1.5f, c);
  for (int k = 0; k < 3; k++) { float px = x - 14 + k * 12; R(px, y + 2, 2, 12, c); R(px + 5, y + 5, 2, 6, c); }
  TC(x, y - 12, label, 9, C.txt, BOLD);
  TC(x, y - 32, fmt("%4.1f V", b.v), 9, st == 1 ? C.txt : C.faint, MONO);
  const char *s = b.cc > 0.5 ? fmt("chg %3.0f A", b.cc) : b.a > 0.5 ? fmt("dis %3.0f A", b.a) : "0 A";
  TC(x, y - 43, s, 9, b.a > 0.5 ? C.amber : C.dim, MONO);
  if (b.kz > 0) TC(x, y + 22, "THERMAL", 8, C.red, BOLD);
}
static void wire(const float *p, int n, bool en, double cur, Col col, float w = 3) { pipe(p, n, en ? (cur > 0.5 ? 2 : 1) : 0, col, w); }
#define WIRE(EN, CUR, COL, W, ...) do { float p_[] = {__VA_ARGS__}; wire(p_, (int)(sizeof p_ / sizeof(float)) / 2, EN, CUR, COL, W); } while (0)
static const float SX[5] = {150, 350, 550, 690, 800};
static const float YS = 668, YB = 578, YA = 508, YC = 412, YD = 282, YBAT = 196;
static const float BX[3][2] = {{60, 240}, {270, 430}, {460, 640}};
static void draw_diagram() {
  card(12, 12, 860, 738, "ELECTRICAL SYSTEM  -  ONE-LINE DIAGRAM", C.ac, "115 V 400 Hz  /  36 V 400 Hz  /  27 V DC");
  for (int i = 0; i < 5; i++) generator(SX[i], YS, 22, S.src[i].st, SRC_NM[i], fmt("%3.0f Hz", S.src[i].f));
  for (int j = 0; j < 3; j++) {
    const BusV &b = S.bus[j];
    float bxc = (BX[j][0] + BX[j][1]) / 2;
    if (b.from >= 0) {
      int k = b.from;
      float sx = SX[k], yt = 626 - 7 * k, off = k > j ? 6 : -6;
      if (sx == bxc) WIRE(true, b.a, C.ac, 4, sx, YS - 25, sx, YB + 4);
      else WIRE(true, b.a, C.ac, 4, sx, YS - 25, sx, yt, bxc + off, yt, bxc + off, YB + 4);
    } else WIRE(false, 0, C.ac, 4, bxc, YS - 25, bxc, YB + 4);
  }
  for (int j = 0; j < 3; j++) {
    const BusV &b = S.bus[j];
    bool on = b.v > 100;
    const char *who = b.from >= 0 ? SRC_NM[b.from] : (on ? "?" : "dead");
    busbar(BX[j][0], BX[j][1], YB, on, C.ac, BUS_NM[j], fmt("%3.0fV %3.0fA", b.v, b.a));
    TC((BX[j][0] + BX[j][1]) / 2, YB - 18, fmt("from %s", who), 9, on ? C.ac : C.faint, REG);
  }
  T(700, YB - 18, "LOAD SHEDDING", 10, C.dim, BOLD);
  T(700, YB - 32, D[kitchen] > 0.5 ? "galley: SHED" : "galley: normal", 9, D[kitchen] > 0.5 ? C.amber : C.faint, REG);
  T(700, YB - 45, D[pos] > 0.5 ? "anti-ice: SHED" : "anti-ice: normal", 9, D[pos] > 0.5 ? C.amber : C.faint, REG);
  bool onL = D[aLv] > 100, onR = D[aRv] > 100;
  WIRE(onL, D[aLa], C.ac, 3, 100, YB - 4, 100, YA + 4);
  WIRE(onR, D[aRa], C.ac, 3, 590, YB - 4, 590, YA + 4);
  busbar(60, 140, YA, onL, C.ac);
  busbar(520, 600, YA, onR, C.ac);
  T(112, YA - 16, fmt("AUTO L %3.0fA", D[aLa]), 9, onL ? C.txt : C.dim, BOLD);
  T(520, YA - 16, fmt("AUTO R %3.0fA", D[aRa]), 9, onR ? C.txt : C.dim, BOLD);
  bool b1on = S.bus[0].v > 100, b3on = S.bus[2].v > 100;
  int tr1st = S.tr_fail[0] ? 3 : (D[tr1] > 0.5 ? 1 : 0), tr2st = S.tr_fail[1] ? 3 : (D[tr2] > 0.5 ? 1 : 0);
  WIRE(b1on, D[tr1] > 0.5 ? D[b36La] : 0, C.ac, 3, 205, YB - 4, 205, YC + 16);
  WIRE(b3on, D[tr2] > 0.5 ? D[b36Ra] : 0, C.ac, 3, 500, YB - 4, 500, YC + 16);
  unit(205, YC, 58, 30, "TR1", "115/36 V", tr1st);
  unit(500, YC, 58, 30, "TR2", "115/36 V", tr2st);
  bool on36L = D[b36Lv] > 30, on36R = D[b36Rv] > 30;
  float y36 = YC - 62;
  WIRE(D[tr1] > 0.5, D[b36La], C.v36, 3, 205, YC - 16, 205, y36 + 4);
  WIRE(D[tr2] > 0.5, D[b36Ra], C.v36, 3, 500, YC - 16, 500, y36 + 4);
  busbar(165, 245, y36, on36L, C.v36, "36 V L", fmt("%2.0fV", D[b36Lv]));
  busbar(460, 540, y36, on36R, C.v36, "36 V R", fmt("%2.0fV", D[b36Rv]));
  const char *sL = D[s36L] > 0.5 ? "TR2 (cross)" : "TR1", *sR = D[s36R] > 0.5 ? "TR1 (cross)" : "TR2";
  if (!on36L) sL = "dead"; else if (D[tr1] < 0.5 && D[pts1] > 0.5) sL = "PTS-250";
  if (!on36R) sR = "dead"; else if (D[tr2] < 0.5 && D[pts2] > 0.5) sR = "PTS-250";
  TC(205, y36 - 18, fmt("from %s", sL), 9, on36L ? C.v36 : C.faint);
  TC(500, y36 - 18, fmt("from %s", sR), 9, on36R ? C.v36 : C.faint);
  unit(282, y36, 52, 28, "PTS-1", "27=/36~", S.tr_fail[2] ? 3 : (D[pts1] > 0.5 ? 1 : 0));
  unit(424, y36, 52, 28, "PTS-2", "27=/36~", S.tr_fail[3] ? 3 : (D[pts2] > 0.5 ? 1 : 0));
  WIRE(D[pts1] > 0.5, 0, C.v36, 3, 256, y36, 245, y36);
  WIRE(D[pts2] > 0.5, 0, C.v36, 3, 450, y36, 460, y36);
  int vu1st = S.vu_fail[0] ? 3 : (D[vu1v] > 20 ? 1 : 0), vu2st = S.vu_fail[1] ? 3 : (D[vu2v] > 20 ? 1 : 0), vurst = S.vu_fail[2] ? 3 : (D[vurv] > 20 ? 1 : 0);
  WIRE(onL, D[vu1a], C.ac, 3, 100, YA - 4, 100, YC + 16);
  WIRE(b3on, D[vu2a], C.ac, 3, 625, YB - 4, 625, YC + 16);
  WIRE(b1on, D[vura], C.ac, 2, 236, YB - 4, 236, 540, 352, 540, 352, YC + 16);
  WIRE(b3on, D[vura], C.ac, 2, 464, YB - 4, 464, 540, 352, 540);
  unit(100, YC, 62, 30, "VU1", "rectifier", vu1st, fmt("%4.1fV %3.0fA", D[vu1v], D[vu1a]));
  unit(625, YC, 62, 30, "VU2", "rectifier", vu2st, fmt("%4.1fV %3.0fA", D[vu2v], D[vu2a]));
  unit(352, YC, 62, 30, "VU3", "reserve", vurst, fmt("%4.1fV %3.0fA", D[vurv], D[vura]));
  bool on27L = D[b27Lv] > 13, on27R = D[b27Rv] > 13;
  WIRE(D[vu1v] > 20, I(D[srcL]) == 1 ? D[vu1a] : 0, C.dc, 4, 100, YC - 16, 100, YD + 4);
  WIRE(D[vu2v] > 20, I(D[srcR]) == 1 ? D[vu2a] : 0, C.dc, 4, 625, YC - 16, 625, YD + 4);
  WIRE(D[vurv] > 20 && D[vrL] > 0.5, D[vura], C.dc, 3, 352, YC - 16, 352, 322, 300, 322, 300, YD + 4);
  WIRE(D[vurv] > 20 && D[vrR] > 0.5, D[vura], C.dc, 3, 352, 322, 404, 322, 404, YD + 4);
  busbar(40, 318, YD, on27L, C.dc, "27 V  BUS L", fmt("%4.1fV %3.0fA", D[b27Lv], D[b27La]));
  busbar(386, 664, YD, on27R, C.dc, "27 V  BUS R", fmt("%4.1fV %3.0fA", D[b27Rv], D[b27Ra]));
  bool t = D[tie] > 0.5;
  WIRE(t && (on27L || on27R), 0, C.dc, 3, 318, YD, 386, YD);
  valve(352, YD, 8, t, true, C.dc);
  TC(352, YD - 22, t ? "TIE CLOSED" : "tie open", 8, t ? C.dc : C.faint, BOLD);
  WIRE(on27L && D[pts1] > 0.5, 0, C.dc, 2, 282, YD + 4, 282, y36 - 14);
  WIRE(on27R && D[pts2] > 0.5, 0, C.dc, 2, 424, YD + 4, 424, y36 - 14);
  auto sname = [](double v) { int n = I(v); return n == 0 ? "none" : n == 1 ? "VU" : n == 2 ? "VU3 reserve" : n == 3 ? "batteries" : n == 6 ? "other bus (tie)" : "?"; };
  TC(179, YD - 18, fmt("source: %s", sname(D[srcL])), 9, on27L ? C.dc : C.faint);
  TC(525, YD - 18, fmt("source: %s", sname(D[srcR])), 9, on27R ? C.dc : C.faint);
  static const float BXP[4] = {120, 470, 230, 580};   // battery i (1..4) x: 1 -> 120, 2 -> 470, 3 -> 230, 4 -> 580
  for (int i = 0; i < 4; i++) {
    const BatV &b = S.bat[i];
    float x = BXP[i];
    WIRE(b.sw > 0.5 && b.v > 5, (b.a > 0.5 || b.cc > 0.5) ? 1 : 0, C.dc, 3, x, YD - 4, x, YBAT + 18);
    battery(x, YBAT, b, fmt("BAT %d", i + 1));
  }
  T(700, YC + 40, "EMERGENCY 115 V", 10, C.dim, BOLD);
  kv(700, YC + 24, 150, "bus 1", fmt("%3.0fV %3.0fA", D[em1v], D[em1a]), D[em1v] > 100 ? C.ac : C.faint, 10);
  kv(700, YC + 10, 150, "bus 2", fmt("%3.0fV %3.0fA", D[em2v], D[em2a]), D[em2v] > 100 ? C.ac : C.faint, 10);
  T(700, YC - 20, "APU START", 10, C.dim, BOLD);
  kv(700, YC - 36, 150, "sequence", D[apu_seq] > 0.5 ? "RUNNING" : "idle", D[apu_seq] > 0.5 ? C.amber : C.faint, 10);
  kv(700, YC - 50, 150, "starter current", fmt("%4.0f A", D[apu_cc]), D[apu_cc] > 1 ? C.amber : C.faint, 10);
  float ly = 118;
  { float a[4] = {28, ly, 68, ly}; pipe(a, 2, 2, C.ac, 3); } T(74, ly - 4, "carrying current", 10, C.dim);
  { float a[4] = {190, ly, 230, ly}; pipe(a, 2, 1, C.ac, 3); } T(236, ly - 4, "live, no load", 10, C.dim);
  { float a[4] = {330, ly, 370, ly}; pipe(a, 2, 0, C.ac, 3); } T(376, ly - 4, "dead", 10, C.dim);
  R(440, ly - 3, 18, 6, C.ac); T(462, ly - 4, "115 V AC", 10, C.dim);
  R(530, ly - 3, 18, 6, C.v36); T(552, ly - 4, "36 V AC", 10, C.dim);
  R(612, ly - 3, 18, 6, C.dc); T(634, ly - 4, "27 V DC", 10, C.dim);
  para(28, 94, 830,
       "Real Tu-154M: three engine-driven 40 kVA brushless generators make 115/200 V 400 Hz; each normally runs its own bus "
       "and the network reconfigures automatically when one drops out. The APU generator and ground power can take over on the "
       "ground or in flight (APU). 36 V AC for gyros and instruments comes from transformers, with PTS-250 static inverters "
       "running from DC as standby. 27 V DC comes from rectifier units (VU) with a reserve unit, and four batteries keep the "
       "essential DC loads and the emergency AC inverters alive when every generator is lost.", 11, C.dim, 15);
}
static const float RX = 884, RW = 384;
static void draw_sources() {
  float x = RX, y = 556, w = RW, h = 194;
  card(x, y, w, h, "SOURCES", C.ac, "load vs 40 kVA rating");
  float yy = y + h - 50;
  TR(x + 182, yy + 16, "V", 9, C.dim, REG); TR(x + 230, yy + 16, "A", 9, C.dim, REG); TR(x + 284, yy + 16, "Hz", 9, C.dim, REG);
  for (int i = 0; i < 5; i++) {
    const SrcV &v = S.src[i];
    circle(x + 18, yy + 4, 4.5f, stcol(v.st));
    T(x + 28, yy, SRC_NM[i], 11, v.st > 0 ? C.txt : C.dim, BOLD);
    T(x + 96, yy, v.sw > 0.5 ? "sw on" : "sw off", 9, v.sw > 0.5 ? C.dim : C.faint);
    TR(x + 182, yy, fmt("%3.0f", v.v), 11); TR(x + 230, yy, fmt("%3.0f", v.a), 11); TR(x + 284, yy, fmt("%3.0f", v.f), 11);
    hbar(x + 296, yy, w - 308, 8, (float)(v.a / 116), v.ovl > 0.5 ? C.amber : C.ac);
    yy -= 24;
  }
}
static void draw_consumers() {
  float x = RX, y = 300, w = RW, h = 244;
  card(x, y, w, h, "WHAT THE BUSES FEED  (live)", C.dc);
  struct Cn { const char *bus, *what; int k; };
  static const Cn CN[9] = {{"115-1", "Hydraulic pump station 2", hp2}, {"115-1", "Fuel pumps on bus 1", fp1}, {"115-3", "Hydraulic pump station 3", hp3},
    {"115-3", "Fuel pumps on bus 3", fp3}, {"AUTO L", "Fuel pumps (3x2, 4-1, 1-3)", fpL}, {"AUTO R", "Fuel pumps (2x2, 1-2, 1-4)", fpR},
    {"27 V", "Fuel pumps 27 V (APU feed)", fp27}, {"ABSU", "ABSU power (115 / 36 / 27 V)", absu}, {"ABSU", "Autothrottle", at}};
  float yy = y + h - 48;
  for (int k = 0; k < 9; k++) {
    if (k % 2 == 1) R(x + 6, yy - 4, w - 12, 17, Col{1, 1, 1, 0.025f});
    T(x + 12, yy, CN[k].bus, 10, C.dim, BOLD);
    T(x + 70, yy, CN[k].what, 11, C.txt);
    double a = D[CN[k].k];
    TR(x + w - 12, yy, fmt("%5.1f A", a), 11, a > 0.5 ? C.txt : C.faint);
    yy -= 17;
  }
  yy -= 4;
  para(x + 12, yy, w - 24, "Model loads: bus 1 about 70 A, bus 2 idle until anti-ice (+130 A), bus 3 about 45 A plus galley / lights (+60 A). "
       "The galley and anti-ice are shed when only one generator is left.", 9, C.faint, 12);
}
static int sorted(FS **out, FS *list, int n) {   // failed / armed first
  int m = 0;
  for (int i = 0; i < n; i++) if (list[i].st > 0) out[m++] = &list[i];
  for (int i = 0; i < n; i++) if (list[i].st == 0) out[m++] = &list[i];
  return m;
}
static void draw_fails() {
  float x = RX, y = 12, w = RW, h = 276;
  card(x, y, w, h, "FAILURES", S.nf > 0 ? C.red : C.ac, fmt("%d failed, %d armed", S.nf, S.na));
  FS *l[25];
  int n = sorted(l, FL, 25);
  faillist(x + 10, y + h - 46, w / 2 - 18, l, n < 14 ? n : 14, 14, 9);
  if (n > 14) faillist(x + w / 2 + 4, y + h - 46, w / 2 - 14, l + 14, n - 14, 14, 9);
}
}  // namespace elec
void elec_sample() { elec::sample(); }
void elec_render() {
  using namespace elec;
  R(0, 0, W, H, C.bg);
  header(W, H, "Tu-154M  STUDY  -  ELECTRICAL SYSTEM", fmt("115 V %3.0f/%3.0f/%3.0f   27 V %4.1f/%4.1f   36 V %2.0f/%2.0f",
         S.bus[0].v, S.bus[1].v, S.bus[2].v, D[b27Lv], D[b27Rv], D[b36Lv], D[b36Rv]));
  draw_diagram(); draw_sources(); draw_consumers(); draw_fails();
}

// ==== ABSU (study_absu.lua) =================================================================================================
namespace absu {
enum { rmain, pmain, rsub, psub, stu, toga, cmd_r, cmd_p, cmd_y, rod_r, rod_p, rod_y, fd_r, fd_p, trim, dH, dV, dM, pnp1, l_dr, l_dp,
       l_dy, l_cr, l_cp, l_mr, l_mp, l_mt, l_tri, l_fail, l_atf, uns_cmd, uns_valid, uns_xtk, uns_dtk, uns_on, show_gns, nvu_z, zk,
       nav1_cs, nav1_gs, crs_out, gs_out, ias, ias_tgt, lock, at_cc, absu_cc, phi, theta, vvi_p, vvi_h, crew, psi, yawr, slip, ail,
       elev, rud, yoke_r, yoke_p, yoke_y, etrim, alt, mach, p_s, ND };
static const char *const DN[ND] = {"@roll_main_mode", "@pitch_main_mode", "@roll_sub_mode", "@pitch_sub_mode", "@stu_mode", "@toga_comm",
  "@cmd_roll", "@cmd_pitch", "@cmd_yaw", "@contr_roll", "@contr_pitch", "@contr_yaw", "@absu_roll_ind", "@absu_pitch_ind",
  "@absu_pitch_trimm", "@d_H_integral", "@d_V_integral", "@d_M_integral", "@absu_pnp_mode_1", "@damp_roll_lamp", "@damp_pitch_lamp",
  "@damp_yaw_lamp", "@roll_contr_lamp", "@pitch_contr_lamp", "@man_roll_lamp", "@man_pitch_lamp", "@man_toga_lamp",
  "@triangle_lamp_signal", "@absu_fail_signal", "@at_fail_signal",
  "tu154b2/custom/uns/roll_cmd", "tu154b2/custom/uns/lnav_valid", "tu154b2/custom/uns/xtk_nm", "tu154b2/custom/uns/dtk",
  "tu154b2/custom/uns1_on", "tu154b2/custom/anim/show_gns", "tu154b2/custom/nvu/nvu_res_z", "tu154b2/custom/switchers/ZK_select",
  "tu154b2/custom/radio/nav1_cs", "tu154b2/custom/radio/nav1_gs", "tu154b2/custom/absu_course_out", "tu154b2/custom/absu_gs_out",
  "tu154b2/custom/gauges/speed/ias_left", "tu154b2/custom/gauges/speed/ias_yellow_left", "tu154b2/custom/controlls/throttle_lock",
  "tu154b2/custom/absu_at_power_cc", "tu154b2/custom/absu_power_cc", "sim/flightmodel/position/phi", "sim/flightmodel/position/theta",
  "sim/cockpit2/gauges/indicators/vvi_fpm_pilot", "tu154b2/custom/gauges/vvi_left", "tu154b2/crew/ismaster",
  "sim/flightmodel/position/mag_psi", "sim/flightmodel/position/R", "sim/cockpit2/gauges/indicators/slip_deg",
  "sim/flightmodel/controls/wing3l_ail1def", "sim/flightmodel/controls/hstab1_elv1def", "sim/flightmodel/controls/vstab2_rud1def",
  "sim/cockpit2/controls/yoke_roll_ratio", "sim/cockpit2/controls/yoke_pitch_ratio", "sim/cockpit2/controls/yoke_heading_ratio",
  "sim/cockpit2/controls/elevator_trim", "tu154b2/custom/svs/altitude", "tu154b2/custom/svs/machno", "tu154b2/custom/svs/p_s_smoothed"};
static int HD[ND], h_lev[3], h_lspd[3], h_hp[3];
struct RaH { int sw, fail, spd; };
static RaH RA[3][3];   // axis r/p/y x channel
static FS FL[34];
static FS *FLP[34];
static Ring HB, HU, HF, HI, HT;
static double last_push = -100;
static bool bound = false;
static struct { double d[ND], lev[3], lspd[3], stab_deg, vs, ias_k, tgt_k, dev; bool uns_mode, dev_ok, dev_sat; int ra[3][3]; int nf, na; } S;
#define V(k) S.d[k]
static void bind() {
  bound = true;
  for (int k = 0; k < ND; k++) HD[k] = DN[k][0] == '@' ? sref("tu154b2/custom/absu/%s", DN[k] + 1) : sref("%s", DN[k]);
  for (int i = 0; i < 3; i++) {
    h_lev[i] = sref("tu154b2/custom/controlls/throttle_%d", i + 1); h_lspd[i] = sref("tu154b2/custom/absu/rud_%d_spd", i + 1);
    h_hp[i] = sref("tu154b2/custom/hydro/gs_press_%d", i + 1);
  }
  static const char *const AXN[3] = {"roll", "pitch", "yaw"}, *const SW[3] = {"ail", "elev", "rud"}, *const K[3] = {"r", "p", "y"};
  for (int a = 0; a < 3; a++)
    for (int ch = 0; ch < 3; ch++)
      RA[a][ch] = RaH{sref("tu154b2/custom/switchers/eng/hydro_ra56_%s_%d", SW[a], ch + 1),
                      sref("tu154b2/custom/failures/absu_ra%d_%s_fail", ch + 1, AXN[a]), sref("tu154b2/custom/absu/d_ra%d_%s", ch + 1, K[a])};
  static const char *const FN[34][2] = {
    {"Roll computer", "absu_calc_roll_fail"}, {"Pitch computer", "absu_calc_pitch_fail"}, {"Go-around computer", "absu_calc_toga_fail"},
    {"Roll damper", "absu_damp_roll_fail"}, {"Pitch damper", "absu_damp_pitch_fail"}, {"Yaw damper", "absu_damp_yaw_fail"},
    {"Roll control channel", "absu_contr_roll_fail"}, {"Pitch control channel", "absu_contr_pitch_fail"},
    {"RA-56 roll (all)", "absu_ra56_roll_fail"}, {"RA-56 pitch (all)", "absu_ra56_pitch_fail"}, {"RA-56 yaw (all)", "absu_ra56_yaw_fail"},
    {"RA-56 roll ch 1", "absu_ra1_roll_fail"}, {"RA-56 roll ch 2", "absu_ra2_roll_fail"}, {"RA-56 roll ch 3", "absu_ra3_roll_fail"},
    {"RA-56 pitch ch 1", "absu_ra1_pitch_fail"}, {"RA-56 pitch ch 2", "absu_ra2_pitch_fail"}, {"RA-56 pitch ch 3", "absu_ra3_pitch_fail"},
    {"RA-56 yaw ch 1", "absu_ra1_yaw_fail"}, {"RA-56 yaw ch 2", "absu_ra2_yaw_fail"}, {"RA-56 yaw ch 3", "absu_ra3_yaw_fail"},
    {"Altitude sensor (H)", "absu_alt_fail"}, {"Speed sensor (V)", "absu_speed_fail"}, {"Autothrottle", "absu_at_fail"},
    {"Autothrottle ch 1", "absu_at1_fail"}, {"Autothrottle ch 2", "absu_at2_fail"}, {"A/T blocked", "absu_at_blocked"},
    {"A/T manual only", "absu_man_at"}, {"BDLU", "absu_bdlu_fail"}, {"BAP pitch", "absu_bap_pitch_fail"}, {"BAP roll", "absu_bap_roll_fail"},
    {"BShU pitch", "bshu_tet_fail"}, {"BShU roll", "bshu_gam_fail"}, {"BNS pitch", "bns_tet_fail"}, {"BNS roll", "bns_gam_fail"}};
  char b[96];
  for (int k = 0; k < 34; k++) { snprintf(b, sizeof b, "tu154b2/custom/failures/%s", FN[k][1]); fs_bind(FL[k], FN[k][0], b, false); }
  rinit(HB, 240); rinit(HU, 240); rinit(HF, 240); rinit(HI, 240); rinit(HT, 240);
}
static double ias_kmh(double a) { return a < 9.9 ? NAN : a * 2.5 + 125; }
// pitch V / M / H deviation = time derivative of the published integrals (study_absu.lua dev_update)
static struct { bool has_t, has_d; double t, v, d; } DEV;
static int dev_mode = -1;
static bool has_hstab = false, has_aprev = false;
static double h_stab, alt_prev;
static double alt_int(double p) {
  if (p <= 0) return 0;
  if (p < 22250) return 11000 + 28.96 * 216.65 * std::log(22250 / p);
  return 288 / 0.0065 * (1 - std::pow(p / 101325, 0.0065 * 28.96));
}
static void dev_update(double t) {
  int m = I(V(psub));
  if (m != dev_mode) { dev_mode = m; has_hstab = false; DEV.has_t = DEV.has_d = false; }
  S.dev_ok = false; S.dev_sat = false;
  if (m < 2 || m > 4) { has_aprev = false; return; }
  double In = m == 2 ? V(dV) : m == 3 ? V(dM) : V(dH);
  double a = alt_int(V(p_s)), raw = 0;
  bool has_raw = false;
  if (DEV.has_t && t > DEV.t && t - DEV.t < 2) {
    raw = (In - DEV.v) / (t - DEV.t); has_raw = true;
    DEV.d = DEV.has_d ? DEV.d + (raw - DEV.d) * 0.5 : raw; DEV.has_d = true;
  } else DEV.has_d = false;
  DEV.has_t = true; DEV.t = t; DEV.v = In;
  double lim = m == 2 ? 1000 : m == 3 ? 1 : 2000;
  S.dev_sat = fabs(In) >= lim * 0.999;
  if (m == 4) {
    if (has_raw && raw != 0 && has_aprev && !S.dev_sat) { h_stab = (a + alt_prev) / 2 - raw; has_hstab = true; }
    if (has_hstab) { S.dev = a - h_stab; S.dev_ok = true; }
  } else if (!S.dev_sat && DEV.has_d) { S.dev = DEV.d; S.dev_ok = true; }
  alt_prev = a; has_aprev = true;
}
static void sample() {
  if (!bound) bind();
  for (int k = 0; k < ND; k++) S.d[k] = sv(HD[k]);
  double hp[3];
  for (int i = 0; i < 3; i++) hp[i] = sv(h_hp[i]);
  for (int a = 0; a < 3; a++)
    for (int ch = 0; ch < 3; ch++) {
      double sw = sv(RA[a][ch].sw), fl = sv(RA[a][ch].fail);
      S.ra[a][ch] = fl > 0 ? 3 : sw > 0.5 ? (hp[ch] >= 100 ? 1 : 2) : 0;
    }
  for (int i = 0; i < 3; i++) { S.lev[i] = sv(h_lev[i]); S.lspd[i] = sv(h_lspd[i]); }
  S.uns_mode = V(show_gns) > 3.5 && V(uns_on) > 0.5;
  S.stab_deg = V(etrim) * 5.5;
  fsample(FL, 34, S.nf, S.na);
  S.vs = (V(crew) == 1 ? V(vvi_h) : V(vvi_p)) * 0.00508;
  S.ias_k = ias_kmh(V(ias)); S.tgt_k = ias_kmh(V(ias_tgt));
  double t = run_time();
  dev_update(t);
  if (t - last_push >= 0.5 || t < last_push) {
    last_push = t;
    rpush(HB, (float)V(phi)); rpush(HU, S.uns_mode ? (float)V(uns_cmd) : NAN); rpush(HF, (float)V(fd_r));
    rpush(HI, (float)S.ias_k); rpush(HT, (float)S.tgt_k);
  }
}
static const char *const RMAIN[3] = {"OFF", "STEERING", "STAB"};
static const char *const RSUB[6] = {"STAB", "HDG SEL (ZK)", "NVU / UNS", "AZ-1 (VOR 1)", "AZ-2 (VOR 2)", "APPROACH"};
static const char *const PSUB[6] = {"STAB", "V  (IAS)", "M  (MACH)", "H  (ALT)", "GLIDESLOPE", "GO-AROUND"};
static const char *const ATM[5] = {"OFF", "ON", "READY", "SPEED STAB", "GO-AROUND"};
static const char *sub_name(const char *const *l, double v) { int m = I(v); return m >= 1 && m <= 6 ? l[m - 1] : nullptr; }
static const char *main_name(double v) { int m = I(v); return m >= 0 && m <= 2 ? RMAIN[m] : "?"; }
static const char *at_name(double v) { int m = I(v); return m >= 0 && m <= 4 ? ATM[m] : "?"; }
static void chips(float x, float y, const char *const *l, int n, int active, float w, Col col, int base) {
  for (int k = 0; k < n; k++) lamp(x + k * (w + 6), y, w, 24, l[k], active == k + base, col, 10);
}
static void draw_modes() {
  float x = 12, y = 600, w = 1256, h = 150;
  card(x, y, w, h, "ABSU-154 MODES", C.roll, "main mode | sub mode");
  float yy = y + h - 60;
  struct Rw { const char *n; Col c; double mn, sb; const char *const *l; } rows[2] = {{"ROLL", C.roll, V(rmain), V(rsub), RSUB},
                                                                                      {"PITCH", C.pitch, V(pmain), V(psub), PSUB}};
  for (const Rw &r : rows) {
    T(x + 16, yy + 8, r.n, 12, r.c, BOLD);
    chips(x + 76, yy, RMAIN, 3, I(r.mn), 74, r.c, 0);
    R(x + 320, yy - 2, 1, 28, C.grid);
    chips(x + 332, yy, r.l, 6, I(r.sb), 92, r.c, 1);
    yy -= 34;
  }
  T(x + 16, yy + 8, "A/T", 12, C.yaw, BOLD);
  chips(x + 76, yy, ATM, 5, I(V(stu)), 92, C.yaw, 0);
  if (V(toga) > 0.5) lamp(x + 76 + 5 * 98, yy, 92, 24, "TOGA CMD", true, C.amber, 10);
  float lx = x + 940, ly = y + h - 60;
  struct Lp { const char *t; double v; Col c; } L[12] = {
    {"DAMP ROLL", V(l_dr), C.green}, {"DAMP PITCH", V(l_dp), C.green}, {"DAMP YAW", V(l_dy), C.green},
    {"CONTR ROLL", V(l_cr), C.green}, {"CONTR PITCH", V(l_cp), C.green}, {"TRIANGLE", V(l_tri), C.amber},
    {"MAN ROLL", V(l_mr), C.amber}, {"MAN PITCH", V(l_mp), C.amber}, {"MAN TOGA", V(l_mt), C.amber},
    {"ABSU FAIL", V(l_fail), C.red}, {"A/T FAIL", V(l_atf), C.red},
    {V(trim) > 0.5 ? "TRIM UP" : V(trim) < -0.5 ? "TRIM DN" : "TRIM -", fabs(V(trim)), C.cyan}};
  for (int k = 0; k < 12; k++) lamp(lx + (k % 3) * 102, ly - (k / 3) * 30 + 6, 96, 22, L[k].t, L[k].v > 0.05, L[k].c, 9);
}
static const float BXS[5] = {86, 240, 394, 548, 702}, BW = 132;
static void cbox(int i, float y, float h, const char *title, const char *value, double frac, Col col, const char *sub, bool active) {
  float x = BXS[i];
  rrect(x, y, BW, h, 6, active ? mix(col, C.panel, 0.86f) : C.bg2);
  rframe(x, y, BW, h, 6, 1.2f, active ? mix(col, C.edge, 0.3f) : C.grid);
  T(x + 8, y + h - 15, title ? title : "OFF", 9, active ? col : C.dim, BOLD);
  T(x + 8, y + h - 32, value, 13, active ? C.txt : C.dim, MONO);
  if (sub) T(x + 8, y + 22, sub, 9, C.dim, REG);
  cbar(x + 8, y + 8, BW - 16, 8, std::isfinite(frac) ? (float)frac : 0, col);
}
static void links(float y, int st, Col col) {
  for (int i = 0; i < 4; i++) { float a[4] = {BXS[i] + BW + 2, y, BXS[i + 1] - 2, y}; pipe(a, 2, st, col, 4); }
}
static void ra_dots(float x, float y, int a) {
  for (int ch = 0; ch < 3; ch++) {
    int st = S.ra[a][ch];
    circle(x + ch * 15, y, 5, st == 1 ? C.green : st == 2 ? C.amber : st == 3 ? C.red : C.off);
    TC(x + ch * 15, y - 15, fmt("%d", ch + 1), 8, C.faint, MONO);
  }
}
struct Src3 { const char *v, *sub; double f; };
static Src3 roll_source() {
  int m = I(V(rsub));
  if (m == 0) return {"-", "no roll sub mode", 0};
  if (m == 1) return {fmt("%+5.1f deg", V(phi)), "hold bank / heading", V(phi) / 30};
  if (m == 2) return {fmt("ZK %03.0f", fmod(fmod(V(zk), 360) + 360, 360)), fmt("heading %03.0f", fmod(fmod(V(psi), 360) + 360, 360)), 0};
  if (m == 3) {
    if (S.uns_mode)
      return {fmt("%+5.1f deg", V(uns_cmd)), fmt("UNS-1 %s  XTK %+.2f NM", V(uns_valid) > 0.5 ? "valid" : "INVALID", V(uns_xtk)), V(uns_cmd) / 30};
    return {fmt("Z %+6.2f km", V(nvu_z)), "NVU lateral offset", V(nvu_z) / 5};
  }
  bool out = V(crs_out) > 0.5;
  if (m == 4 || m == 5)
    return {fmt("dev %+5.2f", V(nav1_cs)), fmt("%s%s", m == 4 ? "VOR / course NAV 1" : "VOR / course NAV 2", out ? "  OUT" : ""), V(nav1_cs)};
  return {fmt("loc %+5.2f", V(nav1_cs)), out ? "localizer  OUT OF LIMITS" : "localizer", V(nav1_cs)};
}
static Src3 pitch_source() {
  int m = I(V(psub));
  if (m == 0) return {"-", "no pitch sub mode", 0};
  if (m == 1) return {fmt("%+5.1f deg", V(theta)), "hold pitch", V(theta) / 15};
  double d = S.dev_ok ? S.dev : 0;
  if (m == 2)
    return {S.dev_ok ? fmt("dV %+5.1f km/h", d) : S.dev_sat ? "dV  (int. limit)" : "dV  ...", fmt("integral %+5.0f km/h*s", V(dV)), d / 20};
  if (m == 3)
    return {S.dev_ok ? fmt("dM %+6.3f", d) : S.dev_sat ? "dM  (int. limit)" : "dM  ...", fmt("M %.3f  int %+5.2f", V(mach), V(dM)), d * 20};
  if (m == 4)
    return {S.dev_ok ? fmt("dH %+6.1f m", d) : S.dev_sat ? "dH  (int. limit)" : "dH  >100 m", fmt("H %5.0f m  int %+5.0f", V(alt), V(dH)), d / 50};
  if (m == 5) return {fmt("gs %+5.2f", V(nav1_gs)), V(gs_out) > 0.5 ? "glideslope  OUT" : "glideslope", V(nav1_gs)};
  return {"GA", "go-around pitch", 0};
}
static int chain_state(double cmd, double main) { return fabs(cmd) > 0.002 ? 2 : main > 0.5 ? 1 : 0; }
static void draw_chain() {
  float x = 12, y = 250, w = 840, h = 338;
  card(x, y, w, h, "COMMAND CHAIN  -  guidance > ABSU > RA-56 > surface > aircraft", C.roll);
  static const char *const HEADS[5] = {"SOURCE", "ABSU COMMAND", "RA-56 ACTUATOR", "CONTROL SURFACE", "AIRCRAFT"};
  for (int i = 0; i < 5; i++) TC(BXS[i] + BW / 2, y + h - 44, HEADS[i], 9, C.faint, BOLD);
  float yr = y + h - 124, hb = 72;
  bool ron = V(rmain) > 0.5;
  T(x + 14, yr + hb / 2 - 4, "ROLL", 12, C.roll, BOLD);
  links(yr + hb / 2, chain_state(V(cmd_r), V(rmain)), C.roll);
  Src3 s = roll_source();
  cbox(0, yr, hb, sub_name(RSUB, V(rsub)), s.v, s.f, C.roll, s.sub, ron);
  cbox(1, yr, hb, "cmd_roll", fmt("%+6.3f", V(cmd_r)), V(cmd_r), C.roll, fmt("director bank %+5.1f", V(fd_r)), ron);
  cbox(2, yr, hb, "rod travel", fmt("%+6.3f", V(rod_r)), V(rod_r), C.roll, nullptr, ron);
  ra_dots(BXS[2] + 88, yr + hb - 26, 0);
  cbox(3, yr, hb, "ailerons", fmt("%+5.1f deg", V(ail)), V(ail) / 20, C.roll, fmt("pilot wheel %+4.0f %%", V(yoke_r) * 100), ron);
  cbox(4, yr, hb, "bank", fmt("%+5.1f deg", V(phi)), V(phi) / 30, C.roll, fmt("heading %03.0f", fmod(fmod(V(psi), 360) + 360, 360)), ron);
  float yp = yr - 84;
  bool pon = V(pmain) > 0.5;
  T(x + 14, yp + hb / 2 - 4, "PITCH", 12, C.pitch, BOLD);
  links(yp + hb / 2, chain_state(V(cmd_p), V(pmain)), C.pitch);
  s = pitch_source();
  cbox(0, yp, hb, sub_name(PSUB, V(psub)), s.v, s.f, C.pitch, s.sub, pon);
  cbox(1, yp, hb, "cmd_pitch", fmt("%+6.3f", V(cmd_p)), V(cmd_p), C.pitch, fmt("director pitch %+5.1f", V(fd_p)), pon);
  cbox(2, yp, hb, "rod travel", fmt("%+6.3f", V(rod_p)), V(rod_p), C.pitch,
       V(trim) > 0.5 ? "trim NOSE UP" : V(trim) < -0.5 ? "trim NOSE DN" : "trim idle", pon);
  ra_dots(BXS[2] + 88, yp + hb - 26, 1);
  cbox(3, yp, hb, "elevator", fmt("%+5.1f deg", V(elev)), V(elev) / 20, C.pitch, fmt("stab %+4.1f  wheel %+3.0f%%", S.stab_deg, V(yoke_p) * 100), pon);
  cbox(4, yp, hb, "pitch", fmt("%+5.1f deg", V(theta)), V(theta) / 15, C.pitch, fmt("V/S %+5.1f m/s", S.vs), pon);
  float yy = yp - 84;
  bool yon = fabs(V(cmd_y)) > 0.002 || V(l_dy) > 0.05;
  T(x + 14, yy + hb / 2 - 4, "YAW", 12, C.yaw, BOLD);
  links(yy + hb / 2, chain_state(V(cmd_y), yon ? 1 : 0), C.yaw);
  cbox(0, yy, hb, "YAW DAMPER", fmt("%+5.2f deg/s", V(yawr)), V(yawr) / 5, C.yaw, "yaw rate (damped)", yon);
  cbox(1, yy, hb, "cmd_yaw", fmt("%+6.3f", V(cmd_y)), V(cmd_y), C.yaw, nullptr, yon);
  cbox(2, yy, hb, "rod travel", fmt("%+6.3f", V(rod_y)), V(rod_y), C.yaw, nullptr, yon);
  ra_dots(BXS[2] + 88, yy + hb - 26, 2);
  cbox(3, yy, hb, "rudder", fmt("%+5.1f deg", V(rud)), V(rud) / 25, C.yaw, fmt("pedals %+4.0f %%", V(yoke_y) * 100), yon);
  cbox(4, yy, hb, "slip", fmt("%+5.2f deg", V(slip)), V(slip) / 5, C.yaw, nullptr, yon);
  T(x + 14, y + 22, "RA-56 dots: green = channel on with hydraulic pressure, amber = switched on without pressure, red = failed.", 9, C.faint);
  T(x + 14, y + 10, "Real ABSU-154: triplex (3 computing channels, 3 RA-56 per axis). In this model the RA-56 travel adds to the pilot's input in series.", 9, C.faint);
}
static void draw_adi() {
  float x = 12, y = 12, w = 228, h = 226;
  card(x, y, w, h, "ATTITUDE", C.roll);
  bool fd = V(rmain) > 0.5;
  float tb = (float)V(fd_r);
  adi(x + w / 2, y + 110, 80, (float)V(phi), (float)V(theta), fd ? &tb : nullptr);
  T(x + 12, y + 14, fmt("bank %+5.1f  pitch %+5.1f", V(phi), V(theta)), 10, C.dim, MONO);
  if (fd) TR(x + w - 10, y + h - 20, "magenta = cmd bank", 9, C.hs3, REG);
}
static void range_of(const Ring *a, const Ring *b, float pad, float minspan, float &lo, float &hi) {
  lo = 1e9f; hi = -1e9f;
  const Ring *rs[2] = {a, b};
  for (const Ring *r : rs)
    for (int i = 1; i <= r->n; i++) { float v = rget(*r, i); if (v == v) { lo = fminf(lo, v); hi = fmaxf(hi, v); } }
  if (lo > hi) { lo = -1; hi = 1; return; }
  float mid = (lo + hi) / 2, span = fmaxf(minspan, hi - lo + 2 * pad);
  lo = mid - span / 2; hi = mid + span / 2;
}
static void draw_hist() {
  float x = 252, y = 12, w = 600, h = 226;
  card(x, y, w, h, "HISTORY", C.roll, "last 2 min");
  Series s[3] = {{&HB, C.roll, "bank", 0}, {&HF, C.hs3, "ABSU cmd bank", 1.5f}, {&HU, C.amber, "UNS roll cmd", 1.5f}};
  graph(x + 40, y + 22, 248, h - 70, s, S.uns_mode ? 3 : 2, -35, 35, "%+3.0f");
  T(x + 40, y + h - 44, "roll, deg", 10, C.dim);
  float lo, hi;
  range_of(&HI, &HT, 5, 30, lo, hi);
  Series s2[2] = {{&HI, C.pitch, "IAS", 0}, {&HT, C.yaw, "A/T index", 1.5f}};
  graph(x + 344, y + 22, 244, h - 70, s2, 2, lo, hi, "%3.0f");
  T(x + 344, y + h - 44, "speed, km/h", 10, C.dim);
}
static void draw_at() {
  float x = 864, y = 250, w = 404, h = 338;
  int m = I(V(stu));
  card(x, y, w, h, "AUTOTHROTTLE", C.yaw, at_name(V(stu)));
  float yy = y + h - 62;
  bool hi_ = std::isfinite(S.ias_k), ht = std::isfinite(S.tgt_k);
  T(x + 14, yy + 14, "IAS (CPT)", 10, C.dim);
  T(x + 14, yy - 10, hi_ ? fmt("%3.0f", S.ias_k) : "<150", 28, C.txt, MONO);
  T(x + 92, yy - 10, "km/h", 10, C.dim);
  T(x + 150, yy + 14, "A/T SPEED INDEX", 10, C.dim);
  T(x + 150, yy - 10, ht ? fmt("%3.0f", S.tgt_k) : "<150", 28, m >= 3 ? C.yaw : C.dim, MONO);
  bool hd = hi_ && ht;
  double dif = hd ? S.ias_k - S.tgt_k : 0;
  bool big = hd && fabs(dif) > 10;
  T(x + 276, yy + 14, "IAS - index", 10, C.dim);
  T(x + 276, yy - 6, hd ? fmt("%+5.1f", dif) : "  -", 18, big ? C.amber : C.txt, MONO);
  cbar(x + 14, yy - 30, w - 28, 10, (float)(dif / 20), big ? C.amber : C.yaw);
  TC(x + 14, yy - 44, "-20", 8, C.faint, MONO); TC(x + w - 14, yy - 44, "+20", 8, C.faint, MONO);
  float lx0 = x + 40, lby = y + 46, lh = 150;
  for (int i = 0; i < 3; i++) {
    float lx = lx0 + i * 70;
    vbar(lx, lby, 26, lh, (float)S.lev[i], C.yaw);
    TC(lx + 13, lby - 16, fmt("ENG %d", i + 1), 10, C.txt, BOLD);
    TC(lx + 13, lby + lh + 6, fmt("%.3f", S.lev[i]), 9, C.dim, MONO);
    double sp = S.lspd[i];
    if (fabs(sp) > 1e-4) {
      float ay = lby + lh * fmaxf(0, fminf(1, (float)S.lev[i]));
      arrow(lx + 40, ay, 0, sp > 0 ? 1 : -1, 7, C.yaw);
    }
  }
  float tx = x + 250, ty = lby + lh - 4;
  kv(tx, ty, 140, "throttle lock", V(lock) > 0.5 ? "ON" : "off", V(lock) > 0.5 ? C.amber : C.dim, 10);
  kv(tx, ty - 16, 140, "TOGA command", V(toga) > 0.5 ? "ACTIVE" : "-", V(toga) > 0.5 ? C.amber : C.dim, 10);
  kv(tx, ty - 32, 140, "A/T power", fmt("%4.1f A", V(at_cc)), V(at_cc) > 0.1 ? C.txt : C.faint, 10);
  kv(tx, ty - 48, 140, "ABSU power", fmt("%4.1f A", V(absu_cc)), V(absu_cc) > 0.1 ? C.txt : C.faint, 10);
  para(tx, ty - 72, 144, "The A/T drives all three levers at the speeds shown by the arrows to hold the speed index; "
       "moving a lever against it overrides it.", 9, C.faint, 12);
}
static void draw_fails() {
  float x = 864, y = 12, w = 404, h = 226;
  card(x, y, w, h, "FAILURES", S.nf > 0 ? C.red : C.roll, fmt("%d failed, %d armed", S.nf, S.na));
  int n = 0;
  for (int i = 0; i < 34; i++) if (FL[i].st > 0) FLP[n++] = &FL[i];
  for (int i = 0; i < 34; i++) if (FL[i].st == 0) FLP[n++] = &FL[i];
  const int half = 12;
  faillist(x + 10, y + h - 44, w / 2 - 18, FLP, half, half, 9);
  faillist(x + w / 2 + 4, y + h - 44, w / 2 - 14, FLP + half, half, half, 9);
  if (n > 2 * half) TR(x + w - 10, y + 8, fmt("+%d more (failed ones are listed first)", n - 2 * half), 8, C.faint, REG);
}
#undef V
}  // namespace absu
void absu_sample() { absu::sample(); }
void absu_render() {
  using namespace absu;
  const char *rs = sub_name(RSUB, S.d[rsub]), *ps = sub_name(PSUB, S.d[psub]);
  R(0, 0, W, H, C.bg);
  header(W, H, "Tu-154M  STUDY  -  ABSU-154 AUTOPILOT", fmt("roll %s / %s   pitch %s / %s   A/T %s", main_name(S.d[rmain]), rs ? rs : "off",
         main_name(S.d[pmain]), ps ? ps : "off", at_name(S.d[stu])));
  draw_modes(); draw_chain(); draw_adi(); draw_hist(); draw_at(); draw_fails();
}
}  // namespace sl
}  // namespace efbg
}  // namespace t154
