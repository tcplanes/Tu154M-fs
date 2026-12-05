// Tu-154M native EFB: Failures & Maintenance logic (efb_fail.lua: scan, repair / inject, MX actions). The catalogue is
// generated from xp154 panels_2d/failures_2d.lua (fail.gen.cpp, native/tools/efb_gen_fail.js). X-Plane failure datarefs
// (sim/operation/failures/*) go through sim handles bound at init; the custom ones are state ids.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "efb.h"

namespace t154 {
namespace efb {

static int H[300];          // per item: state id or sim handle
static bool IS_SIM[300];
static D hrs[4], brk[2], oil[3], fire[7], hyd[3], save_state, fails_enabled;
static const char *const HRS_N[4] = {"tu154b2/custom/failures/apu_runtime", "tu154b2/custom/failures/engine_runtime_1",
                                     "tu154b2/custom/failures/engine_runtime_2", "tu154b2/custom/failures/engine_runtime_3"};
static const char *const BRK_N[2] = {"tu154b2/custom/failures/brake_runtime_left", "tu154b2/custom/failures/brake_runtime_right"};
static const char *const OIL_N[3] = {"tu154b2/custom/failures/engn_oil_qty_1", "tu154b2/custom/failures/engn_oil_qty_2", "tu154b2/custom/failures/engn_oil_qty_3"};
const char *const kFireN[7] = {"tu154b2/custom/fire/ext_used_1", "tu154b2/custom/fire/ext_used_2", "tu154b2/custom/fire/ext_used_3",
                               "tu154b2/custom/fire/eng1_ext_used", "tu154b2/custom/fire/eng2_ext_used", "tu154b2/custom/fire/eng3_ext_used",
                               "tu154b2/custom/fire/apu_ext_used"};
static int rnd(int a, int b) { return a + rand() % (b - a + 1); }

static double fv(int k) { return IS_SIM[k] ? sim((SimH)H[k]) : get((D)H[k]); }
static void fset(int k, double v) { if (IS_SIM[k]) sim_set((SimH)H[k], v); else set((D)H[k], v); }
bool fail_is(int k) { double v = fv(k); return kFail[k].sim ? v == 6 : v > 0; }
void fail_set(int k, bool failed) {
  if (!failed) { fset(k, 0); set(save_state, 1); return; }
  bool six = kFail[k].sim || !strncmp(kFail[k].dr, "sim/operation/failures/", 23);
  fset(k, six ? 6 : 1);
}
int fail_scan(int &ncrit, int cnt[16], int tot[16], bool bad[]) {
  int n = 0; ncrit = 0;
  for (int c = 0; c < 16; c++) cnt[c] = tot[c] = 0;
  for (int k = 0; k < kFailN; k++) {
    bool b = fail_is(k);
    bad[k] = b;
    tot[kFail[k].cat]++;
    if (b) { n++; if (kFail[k].crit) ncrit++; cnt[kFail[k].cat]++; }
  }
  return n;
}
double mx_value(int group, int k) {
  switch (group) {
    case 0: return get(hrs[k]);
    case 1: return get(brk[k]);
    case 2: return get(oil[k]);
    case 3: return get(hyd[k]);
    default: return get(fire[k]);
  }
}
void mx_do(int which) {   // 0 repair all, 1 overhaul, 2 brakes, 3 oil, 4 hydraulics, 5 fire bottles
  switch (which) {
    case 0:
      for (int k = 0; k < kFailN; k++) fset(k, 0);
      for (int k = 0; k < 3; k++) if (kFailHydFull[k] > 0) set(hyd[k], kFailHydFull[k]);
      for (D d : fire) set(d, 0);
      // 05/12 user (repair all left an engine burning; must reset ALL failures): the catalogue misses engine fires,
      // flameouts etc. - every X-Plane failure dataref in use goes back to 0
      log("efb: repair all - %d further failures reset", sim_reset_prefix("sim/operation/failures/"));
      break;
    case 1: for (D d : hrs) set(d, rnd(280, 320) * 3600.0); break;
    case 2: for (D d : brk) set(d, 1); break;
    case 3: for (D d : oil) set(d, rand() / (double)RAND_MAX + 29); break;
    case 4: for (int k = 0; k < 3; k++) if (kFailHydFull[k] > 0) set(hyd[k], kFailHydFull[k]); break;
    default: for (D d : fire) set(d, 0); break;
  }
  set(save_state, 1);
}
int fail_level() { return (int)floor(get(fails_enabled)); }
void fail_set_level(int v) { set(fails_enabled, v); set(save_state, 1); }

static void init() {
  for (int k = 0; k < kFailN && k < 300; k++) {
    IS_SIM[k] = !strncmp(kFail[k].dr, "sim/", 4);
    H[k] = IS_SIM[k] ? (int)sim_h(kFail[k].dr) : dyn(kFail[k].dr, 'f');
  }
  for (int k = 0; k < 4; k++) hrs[k] = dr(HRS_N[k]);
  for (int k = 0; k < 2; k++) brk[k] = dr(BRK_N[k]);
  for (int k = 0; k < 3; k++) { oil[k] = dr(OIL_N[k]); hyd[k] = dr(kFailHyd[k]); }
  for (int k = 0; k < 7; k++) fire[k] = dr(kFireN[k]);
  save_state = dr("tu154b2/custom/save_state");
  fails_enabled = dr("tu154b2/custom/failures/failures_enabled");
}
static void update() {}

}  // namespace efb
}  // namespace t154

T154_SYSTEM(efb_fail, 282, ::t154::efb::init, ::t154::efb::update)
