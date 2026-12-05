// Tu-154M native, INST: port of xp154 main_panel/agr.lua (AGR-144 standby attitude indicator).
#include "inst.h"
namespace t154 { namespace inst { namespace agr {
static double ire, rc, rs, roff, ipe, pc, ps, poff, arrest, pr, pp, tc, cold_seen, rs2, ps2, power_timer;
static bool notLoaded;
static const SimRef theta = XP("sim/flightmodel/position/theta"), phi = XP("sim/flightmodel/position/phi"),
  N1 = XPI("sim/flightmodel/engine/ENGN_N2_", 1), N2 = XPI("sim/flightmodel/engine/ENGN_N2_", 0), N3 = XPI("sim/flightmodel/engine/ENGN_N2_", 2);
static double drift(double a, double b) { double r = rnd01(); return (a + (b - a) * r) * (rnd_int(0, 1) * 2 - 1); }
static void toward(double &v, double th, double rate) { if (v > th) v -= rate; else if (v < -th) v += rate; else v = 0; }
void init() {
  ire = rc = rs = roff = ipe = pc = ps = poff = arrest = pr = pp = tc = 0; notLoaded = true;
  cold_seen = G(D_startup_cold_seq); rs2 = rs; ps2 = ps; power_timer = 0;
}
void update() {
  double passed = dt();
  bool power = G(D_elec_bus27_volt_left) > 13 && G(D_elec_bus36_volt_pts250_1) > 30 && G(D_switchers_ovhd_agr_on) == 1 && G(D_failures_agr_fail) == 0;
  if (power && power_timer < 50) { power_timer += passed; if (power_timer > 50) power_timer = 50; }
  else if (!power && power_timer > 0) { power_timer -= passed * 0.3; if (power_timer < 0) power_timer = 0; }
  PB(D_ahz_agr_cc, power);
  tc += passed;
  if (G(D_startup_cold_seq) != cold_seen) {
    cold_seen = G(D_startup_cold_seq);
    ire = drift(5, 25); ipe = drift(4, 20);
    roff = rnd_int(0, 1) * 2 - 1; poff = rnd_int(0, 1) * 2 - 1;
    rc = pc = 0; power_timer = 0;
  }
  if (tc > 0.3 && tc < 0.4 && notLoaded && N1() < 10 && N2() < 10 && N3() < 10) {
    ire = rnd_int(-30, 30); roff = rnd_int(-1, 1); ipe = rnd_int(-30, 30); poff = rnd_int(-1, 1); notLoaded = false;
  } else if (tc > 0.3 && tc < 0.4 && notLoaded) {
    roff = rnd_int(-1, 1); poff = rnd_int(-1, 1); power_timer = 50; notLoaded = false;
  }
  if (power_timer < 20) { pr = phi(); pp = theta(); }
  if (power_timer < 20) {
    if (std::fabs(ire) < 30) ire += passed * roff * 0.1;
    if (std::fabs(ipe) < 30) ipe += passed * poff * 0.1;
  } else {
    toward(ire, 0.1, passed * 0.3); toward(ipe, 0.1, passed * 0.3);
    toward(pr, 0.05, passed * 0.1); toward(pp, 0.05, passed * 0.1);
    toward(rc, 0.05, 0.1 * passed); toward(pc, 0.05, 0.1 * passed);
  }
  if (arrest > 0 && power) {   // xp154: arrest is a local constant 0 (no arrest button on the AGR)
    if (std::fabs(ire) < 0.1) { if (rs > 0.1) rc += 6 * passed; else if (rs < -0.1) rc -= 6 * passed; }
    if (std::fabs(ipe) < 0.1) { if (ps > 0.1) pc += 6 * passed; else if (ps < -0.1) pc -= 6 * passed; }
    if (pr > 0.1) pr -= passed; else if (pr < -0.1) pr += passed;
    if (pp > 0.1) pp -= passed; else if (pp < -0.1) pp += passed;
    if (ire > 0.1) ire -= passed * 6; else if (ire < -0.1) ire += passed * 6;
    if (ipe > 0.1) ipe -= passed * 6; else if (ipe < -0.1) ipe += passed * 6;
  }
  rs = phi() - pr + ire - rc;
  ps = theta() - pp + ipe - pc - G(D_gauges_ahz_pitch_corr_C) * 20;
  ps = clampv(ps, -90, 90);
  double rd = rs - rs2;
  if (rd > 180) rd -= 360; else if (rd < -180) rd += 360;
  rs2 += rd * passed * 8;
  ps2 += (ps - ps2) * passed * 8;
  double flag = b2i(power_timer < 20 || std::fabs(ire) + std::fabs(ipe) + std::fabs(pr) + std::fabs(pp) > 5);
  if (G(D_tu154b2_crew_ismaster) != 1) { P(D_gauges_ahz_pitch_C, ps2); P(D_gauges_ahz_roll_C, rs2); P(D_gauges_ahz_ahz_flag_C, flag); }
}
}}}
