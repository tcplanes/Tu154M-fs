// Tu-154M native, CLICKS: ids by name, command trampolines (XTLua duration), parts loop, inventory notes.
#include "clicks.h"
#include <cmath>
#include <cstring>
#include <cstdio>

namespace t154 {
namespace clicks {

// ---- ids --------------------------------------------------------------------------------------------------------
// kD / kDA / kC are sorted by name (gen_drefs.js sorts before assigning ids) -> binary search.
template <class T, class F>
static int bsearch_name(const T *tab, int n, const char *name, F nameOf) {
  int lo = 0, hi = n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(nameOf(tab[mid]), name);
    if (c == 0) return mid;
    if (c < 0) lo = mid + 1; else hi = mid - 1;
  }
  // not sorted after all (hand edits): linear fallback
  for (int i = 0; i < n; i++) if (strcmp(nameOf(tab[i]), name) == 0) return i;
  return -1;
}

D dref(const char *name) {
  int i = bsearch_name(kD, (int)D_COUNT, name, [](const DInfo &d) { return d.name; });
  if (i >= 0) return (D)i;
  return (D)dyn(name, 'f');
}
DA darr(const char *name) {
  int i = bsearch_name(kDA, (int)DA_COUNT, name, [](const DAInfo &d) { return d.name; });
  return i >= 0 ? (DA)i : DA_COUNT;
}
// element ids are resolved once per (name, i) and cached
struct ArrEl { const char *name; int i; DA da; D d; };
static ArrEl AE[256];
static int nAE = 0;
static ArrEl *arr_el(const char *name, int i) {
  for (int k = 0; k < nAE; k++) if (AE[k].i == i && (AE[k].name == name || strcmp(AE[k].name, name) == 0)) return &AE[k];
  if (nAE >= 256) return nullptr;
  ArrEl &e = AE[nAE++];
  e.name = name; e.i = i;
  e.da = darr(name);
  e.d = D_COUNT;
  if (e.da == DA_COUNT || i >= (int)kDA[e.da].size) {
    char b[160];
    snprintf(b, sizeof b, "%s[%d]", name, i);
    e.da = DA_COUNT;
    e.d = (D)dyn(b, 'f');
  }
  return &e;
}
void arr_set(const char *name, int i, double v) {
  ArrEl *e = arr_el(name, i);
  if (!e) return;
  if (e->da != DA_COUNT) seta(e->da, i, v); else set(e->d, v);
}
double arr_get(const char *name, int i) {
  ArrEl *e = arr_el(name, i);
  if (!e) return 0;
  return e->da != DA_COUNT ? geta(e->da, i) : get(e->d);
}

C cmd_id(const char *name) {
  int i = bsearch_name(kC, (int)C_COUNT, name, [](const char *s) { return s; });
  return i >= 0 ? (C)i : C_COUNT;
}

// ---- commands ---------------------------------------------------------------------------------------------------
struct Entry {
  const char *name;
  Handler fn;
  void *ud;
  double t0;
};
static const int MAXE = 640;
static Entry E[MAXE];
static int nE = 0;

static void tramp(Phase ph, void *p) {
  Entry *e = (Entry *)p;
  if (ph == BEGIN) e->t0 = run_time();
  e->fn(ph, ph == BEGIN ? 0.0 : run_time() - e->t0, e->ud);
}
static Entry *newEntry(const char *name, Handler fn, void *ud) {
  if (nE >= MAXE) { log("clicks: too many command handlers (%s)", name); return nullptr; }
  Entry *e = &E[nE++];
  e->name = name; e->fn = fn; e->ud = ud; e->t0 = 0;
  return e;
}
void cmd(const char *name, Handler fn, void *ud) {
  Entry *e = newEntry(name, fn, ud);
  if (!e) return;
  C id = cmd_id(name);
  if (id != C_COUNT) on_command(id, tramp, e);
  else on_command_name(name, tramp, e);   // loop-built xp154 commands have no generated id (CORE CLICKS-2)
}
void simcmd(const char *xp_cmd, Handler fn, void *ud) {
  Entry *e = newEntry(xp_cmd, fn, ud);
  if (e) on_sim_command(xp_cmd, tramp, e);
}
void sim_once(const char *xp_cmd) {
  run_sim_command(xp_cmd, BEGIN);
  run_sim_command(xp_cmd, END);
}

static const int MAXPASS = 256;
static const char *PassN[MAXPASS];
static Phase PassP[MAXPASS];
static int nPass = 0;
void sim_pass(const char *xp_cmd, Phase ph) {
  if (nPass < MAXPASS) { PassN[nPass] = xp_cmd; PassP[nPass] = ph; nPass++; }
  run_sim_default(xp_cmd, ph);
}
int pass_log(const char *const **names, const Phase **phases) { *names = PassN; *phases = PassP; return nPass; }
void pass_log_clear() { nPass = 0; }

// ---- notes ------------------------------------------------------------------------------------------------------
static const int MAXN = 4096;
static Note N[MAXN];
static int nN = 0;
void note(const char *what, const char *how, const char *xp154) {
  if (nN < MAXN) N[nN++] = {what, how, xp154};
}
int notes(const Note **out) { *out = N; return nN; }

// ---- parts ------------------------------------------------------------------------------------------------------
static const int MAXP = 64;
static Part P[MAXP];
static int nP = 0;
void add_part(const Part &p) {
  if (nP >= MAXP) return;
  int i = nP++;
  while (i > 0 && P[i - 1].order > p.order) { P[i] = P[i - 1]; i--; }   // stable insert by order
  P[i] = p;
}

static D d_ismaster;
bool participant() { return get(d_ismaster) == 1; }

double lua_floor(double v) { return std::floor(v); }
double clampd(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }

static void sys_init() {
  d_ismaster = dref("tu154b2/crew/ismaster");
  for (int i = 0; i < nP; i++) if (P[i].init) P[i].init();
}
static void sys_update() {
  double dt = frame_dt();
  for (int i = 0; i < nP; i++) if (P[i].update) P[i].update(dt);
}

}  // namespace clicks
}  // namespace t154

// Runs right after CORE's click adopt, before the aircraft systems (PLAN.md: modules/main.lua order; the xp154 panel
// modules that hold this logic run early in main.lua: overhead / electric / ... panels).
T154_SYSTEM(clicks, 5, ::t154::clicks::sys_init, ::t154::clicks::sys_update)
