// Tu-154M native EFB: logic of the system study pages (xp154 Custom Module/engine_study: engine_study.lua + study_lib.lua).
// xp154 shows five SASL popups (Tu-154 > Study > Engine / Fuel / Hydraulic / Electrical / ABSU), display only. MSFS has no
// SASL windows: per the CORE GFX-6 decision (02/12) they are pages of the laptop EFB "System study" app
// (gfx/efb/apps_study*.cpp). This file keeps what is not drawing:
//   - name -> value reads bound once (sref / sv), the xp154 STUDY.H / G "silent, read only" access;
//   - the always-on 2 Hz thrust / lever history of the engine page (180 s);
//   - the RTE regime classifier (D-30KU-154 manual table, engine_study.lua);
//   - the tu154b2/custom/study/<page>_toggle commands (they open / close the app on that page).
// Nothing here writes a dataref of another system.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include "efb.h"

namespace t154 {
namespace efb {

// ---- reads by name ------------------------------------------------------------------------------------------------------
struct SR { const char *name; int kind; int id; };   // kind 0 unbound, 1 state (dyn), 2 sim handle, -1 unusable
static SR REFS[1024];
static int NREF = 0;
static char POOL[64 * 1024];
static int POOLN = 0;

static const char *intern(const char *s, int n) {
  if (POOLN + n + 1 > (int)sizeof POOL) return nullptr;
  char *p = POOL + POOLN;
  memcpy(p, s, n); p[n] = 0;
  POOLN += n + 1;
  return p;
}
int sref(const char *f, ...) {
  char b[160];
  va_list ap; va_start(ap, f); int n = vsnprintf(b, sizeof b, f, ap); va_end(ap);
  if (n <= 0 || n >= (int)sizeof b) return -1;
  for (int i = 0; i < NREF; i++) if (!strcmp(REFS[i].name, b)) return i;
  if (NREF >= 1024) return -1;
  const char *p = intern(b, n);
  if (!p) return -1;
  REFS[NREF] = SR{p, 0, -1};
  return NREF++;
}
static void bind(SR &r) {
  r.kind = -1;
  if (!strncmp(r.name, "sim/", 4)) {
    const char *br = strchr(r.name, '[');
    int idx = -1;
    const char *base = r.name;
    if (br) {
      idx = atoi(br + 1);
      base = intern(r.name, (int)(br - r.name));   // sim() caches by the name's address: keep it in the pool
      if (!base) return;
    }
    r.id = sim_h(base, idx);
    r.kind = r.id >= 0 ? 2 : -1;
  } else {
    r.id = dyn(r.name, 'f');
    r.kind = r.id >= 0 ? 1 : -1;
  }
}
double sv(int h, double def) {
  if (h < 0 || h >= NREF) return def;
  SR &r = REFS[h];
  if (r.kind == 0) bind(r);
  double v;
  if (r.kind == 1) v = get((D)r.id);
  else if (r.kind == 2) v = sim((SimH)r.id);
  else return def;
  return std::isfinite(v) ? v : def;
}

// ---- RTE ratings (engine_study.lua; sources there: RTE 59-00-800RE 072.00.00 s5.9.1.1 / 5.9.1.2) --------------------------
const StudyRte STUDY_RTE[7] = {
  {"Takeoff", {94.0, 96.0}, {95.5, 97.5}, {85.5, 88.0}, {93.0, 96.0}, 10500, 3200, 595, 585},
  {"Nominal", {92.5, 94.5}, {93.0, 95.0}, {82.0, 85.0}, {88.0, 90.5}, 9500, 2920, 585, 540},
  {"0.9 nominal", {91.0, 92.8}, {91.5, 93.5}, {78.5, 81.5}, {85.5, 88.0}, 8550, 2750, 545, 510},
  {"0.7 nominal", {87.5, 90.0}, {87.5, 90.0}, {71.0, 74.0}, {79.5, 82.5}, 6650, 2290, 505, 470},
  {"0.6 nominal", {85.0, 88.0}, {85.5, 88.0}, {67.0, 70.0}, {76.0, 79.0}, 5700, 1970, 485, 440},
  {"0.42 nom (fl. idle)", {81.0, 83.5}, {81.0, 83.5}, {57.5, 60.5}, {68.0, 70.5}, 4000, 1250, 445, 380},
  {"Idle (MG)", {59.5, 61.5}, {78.0, 78.0}, {30.0, 30.0}, {63.0, 63.0}, 940, 875, 465, 365},
};
static double lerp(double a, double b, double s) { return a + (b - a) * s; }
static void base_name(const char *n, char *out, int cap) {   // name without a " (...)" suffix (Lua gsub(" %(.*%)", ""))
  snprintf(out, cap, "%s", n);
  char *p = strstr(out, " (");
  if (p) *p = 0;
}
int study_regime(double n2, double burning, double s, char *name, int cap) {
  if (burning < 0.5) { snprintf(name, cap, "not running"); return 0; }
  int best = 0; double bd = 1e9;
  for (int r = 0; r < 7; r++) {
    const StudyRte &t = STUDY_RTE[r];
    double lo = lerp(t.n2g[0], t.n2a[0], s) - 0.5, hi = lerp(t.n2g[1], t.n2a[1], s) + 0.5;
    if (n2 >= lo && n2 <= hi) { double d = fabs(n2 - (lo + hi) / 2); if (d < bd) { best = r + 1; bd = d; } }
  }
  if (best) { snprintf(name, cap, "%s", STUDY_RTE[best - 1].name); return best; }
  if (n2 > lerp(STUDY_RTE[0].n2g[1], STUDY_RTE[0].n2a[1], s) + 0.5) { snprintf(name, cap, "above takeoff"); return -1; }
  if (n2 < lerp(STUDY_RTE[6].n2g[0], STUDY_RTE[6].n2a[0], s) - 0.5) { snprintf(name, cap, "below idle"); return -2; }
  for (int r = 6; r >= 1; r--) {
    const StudyRte &up = STUDY_RTE[r - 1];
    if (n2 < lerp(up.n2g[0], up.n2a[0], s) - 0.5) {
      char a[32], b[32];
      base_name(STUDY_RTE[r].name, a, sizeof a); base_name(up.name, b, sizeof b);
      snprintf(name, cap, "%s .. %s", a, b);
      return -3;
    }
  }
  snprintf(name, cap, "between");
  return -3;
}

// ---- history + commands ----------------------------------------------------------------------------------------------------
StudyHist STUDY_HIST;
int STUDY_REQ = 0;
static int h_thr[3], h_lev[3];
static double last_hist = -100;
static const char *const TOGGLE[STUDY_N] = {"tu154b2/custom/study/engine_toggle", "tu154b2/custom/study/fuel_toggle",
                                            "tu154b2/custom/study/hydro_toggle", "tu154b2/custom/study/elec_toggle",
                                            "tu154b2/custom/study/absu_toggle"};

static void init() {
  memset(&STUDY_HIST, 0, sizeof STUDY_HIST);
  for (int i = 0; i < 3; i++) {
    h_thr[i] = sref("sim/flightmodel/engine/POINT_thrust[%d]", i);
    h_lev[i] = sref("tu154b2/custom/controlls/throttle_%d", i + 1);
  }
  for (int k = 0; k < STUDY_N; k++)
    on_command_name(TOGGLE[k], [](Phase ph, void *ud) { if (ph == BEGIN) { STUDY_REQ = (int)(intptr_t)ud; dirty(); } },
                    (void *)(intptr_t)(k + 1));
}
static void update() {
  double t = run_time();
  if (t - last_hist >= 0.5 || t < last_hist) {
    last_hist = t;
    StudyHist &H = STUDY_HIST;
    H.head = H.head % 360 + 1;
    if (H.n < 360) H.n++;
    int k = H.head - 1;
    H.t[k] = t;
    for (int i = 0; i < 3; i++) { H.thr[i][k] = sv(h_thr[i]); H.lev[i][k] = sv(h_lev[i]); }
  }
}
T154_SYSTEM(efb_study, 290, init, update)

}  // namespace efb
}  // namespace t154
