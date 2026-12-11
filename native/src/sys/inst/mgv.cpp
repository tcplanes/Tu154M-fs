#include "inst.h"
namespace t154 { namespace inst { namespace mgv {
static double ire, rc, rs, roff, ipe, pc, ps, poff, pr, pp, tc, cold_seen, spinup;
static bool notLoaded, g_ready, g_inited;
static const SimRef theta = XP("sim/flightmodel/position/theta"), phi = XP("sim/flightmodel/position/phi"),
  N1 = XPI("sim/flightmodel/engine/ENGN_N2_", 1), N2 = XPI("sim/flightmodel/engine/ENGN_N2_", 0), N3 = XPI("sim/flightmodel/engine/ENGN_N2_", 2);
static double drift(double a, double b) { double r = rnd01(); return (a + (b - a) * r) * (rnd_int(0, 1) * 2 - 1); }
static double wrap180(double a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
static void toward(double &v, double th, double rate) { if (v > th) v -= rate; else if (v < -th) v += rate; else v = 0; }
void init() { ire = rc = rs = roff = ipe = pc = ps = poff = pr = pp = tc = spinup = 0; notLoaded = true; g_ready = g_inited = false; cold_seen = G(D_startup_cold_seq); }
void erect() { ire = ipe = pr = pp = rc = pc = 0; }
bool ready() { return g_ready; }
void update() {
  double passed = dt();
  bool fail = G(D_failures_mgv_fail) > 0;
  bool power = G(D_elec_bus36_volt_pts250_1) > 30 && G(D_switchers_ovhd_mgv_contr) == 1 && !fail;
  tc += passed;
  if (G(D_startup_cold_seq) != cold_seen) {
    cold_seen = G(D_startup_cold_seq);
    ire = drift(4, 15); ipe = drift(3, 12);
    roff = rnd_int(0, 1) * 2 - 1; poff = rnd_int(0, 1) * 2 - 1;
    rc = pc = 0; spinup = 0;
  }
  if (tc > 0.3 && tc < 0.4 && notLoaded && N1() < 10 && N2() < 10 && N3() < 10) {
    ire = rnd_int(-15, 15); roff = rnd_int(-1, 1); ipe = rnd_int(-15, 15); poff = rnd_int(-1, 1); notLoaded = false;
  } else if (tc > 0.3 && tc < 0.4 && notLoaded) {
    roff = rnd_int(-1, 1); poff = rnd_int(-1, 1); ire = ipe = pc = rc = pr = pp = 0; notLoaded = false;
  }
  if (!power) { pr = phi(); pp = theta(); if (spinup > 0) spinup -= passed; }
  if (!power) {
    if (std::fabs(ire) < 20) ire += passed * roff * 0.1;
    if (std::fabs(ipe) < 20) ipe += passed * poff * 0.1;
  } else {
    if (spinup < 100) spinup += passed;
    double ready = b2i(spinup >= 100);
    toward(ire, 0.1, passed * 0.05 * ready); toward(ipe, 0.1, passed * 0.05 * ready);
    toward(pr, 0.05, passed * 0.05 * ready); toward(pp, 0.05, passed * 0.05 * ready);
    toward(rc, 0.01, 0.05 * passed * ready); toward(pc, 0.01, 0.05 * passed * ready);
  }
  bool arrest = G(D_buttons_console_absu_arrest) > 0;
  if (arrest && power) {
    if (std::fabs(ire) < 0.1) { if (rs > 0.1) rc += 6 * passed; else if (rs < -0.1) rc -= 6 * passed; }
    if (std::fabs(ipe) < 0.1) { if (ps > 0.1) pc += 6 * passed; else if (ps < -0.1) pc -= 6 * passed; }
    if (pr > 0.1) pr -= passed; else if (pr < -0.1) pr += passed;
    if (pp > 0.1) pp -= passed; else if (pp < -0.1) pp += passed;
    if (ire > 0.1) ire -= passed * 6; else if (ire < -0.1) ire += passed * 6;
    if (ipe > 0.1) ipe -= passed * 6; else if (ipe < -0.1) ipe += passed * 6;
  }
  rs = phi() - pr + ire - rc;
  ps = clampv(theta() - pp + ipe - pc, -90, 90);
  double flag = b2i(!power || arrest || fail);
  if (!power && !fail) g_inited = false;
  if (power && !arrest && spinup >= 100 && std::fabs(wrap180(rs - phi())) < 3 && std::fabs(ps - theta()) < 3) g_inited = true;
  g_ready = g_inited && !arrest;
  if (G(D_tu154b2_crew_ismaster) != 1) {
    P(D_gyro_mgv_contr_roll, rs); P(D_gyro_mgv_contr_pitch, ps); P(D_gyro_mgv_contr_flag, flag); PB(D_bkk_mgv_ctr_power_cc, power);
  }
}
}}}
