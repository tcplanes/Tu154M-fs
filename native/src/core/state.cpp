// Tu-154M native - dataref state store, systems registry, time base, frame loop (CORE stream).
#include "core_int.h"
#include "logx.h"
#include "sc_hooks.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <cmath>

namespace t154 {

static double gS[D_COUNT];
static double gA[DA_TOTAL > 0 ? DA_TOTAL : 1];
static std::string *strs() { static std::string a[DS_COUNT > 0 ? DS_COUNT : 1]; return a; }
#define gStr strs()
static const int DYN_MAX = 8192;
static double gDyn[DYN_MAX];
static int gDynN = 0;
static std::vector<std::string> &dynNames() { static std::vector<std::string> v; return v; }   // shared cockpit: slot j -> name
// Name tables are built on first use: stream modules register commands / bind names from STATIC constructors, which may
// run before this file's globals are constructed (static init order; 02/12 the core hung inside __wasm_call_ctors).
static std::unordered_map<std::string, double *> &byName() { static std::unordered_map<std::string, double *> m; return m; }
static std::unordered_map<std::string, int> &arrByName() { static std::unordered_map<std::string, int> m; return m; }
static void names_init() {
  static bool done = false;
  if (done) return;
  done = true;
  auto &m = byName();
  m.reserve(D_COUNT * 2 + 512);
  for (int i = 0; i < D_COUNT; i++) { gS[i] = kD[i].def; m.emplace(kD[i].name, &gS[i]); }
  for (int i = 0; i < DA_COUNT; i++) arrByName().emplace(kDA[i].name, i);
}
#define gByName byName()
#define gArrByName arrByName()

// Id space (ANIM-1): [0, D_COUNT) compile-time scalars, [D_COUNT, D_COUNT + DYN_MAX) dyn scalars (name-built / unknown
// names), [D_COUNT + DYN_MAX, ... + DA_TOTAL) array elements ("name[i]" via dyn()). get/set serve all three, so a value
// bound by name is the same storage the cockpit L:var rows (slot_of) use.
static double *id_ptr(int id) {
  if (id < 0) return nullptr;
  if (id < D_COUNT) return &gS[id];
  int j = id - D_COUNT;
  if (j < gDynN) return &gDyn[j];
  j -= DYN_MAX;
  if (j >= 0 && j < DA_TOTAL) return &gA[j];
  return nullptr;
}
double get(D id) { double *p = id_ptr((int)id); return p ? *p : 0.0; }
void set(D id, double v) {
  double *p = id_ptr((int)id);
  if (!p) return;
  if ((int)id < D_COUNT && kD[id].type == 'i' && v == v) v = std::trunc(v);   // ENV-1: X-Plane int dataref
  *p = v;
}
double geta(DA id, int i) { return (id < DA_COUNT && i >= 0 && i < kDA[id].size) ? gA[kDA[id].off + i] : 0.0; }
void seta(DA id, int i, double v) {
  if (id < DA_COUNT && i >= 0 && i < kDA[id].size) gA[kDA[id].off + i] = (kDA[id].type == 'i' && v == v) ? std::trunc(v) : v;
}
int lvar_id(const char *name) { return plat::lvar_id(name); }
double lvar_get(int id) { return plat::lvar_get(id); }
void lvar_set(int id, double v) { plat::lvar_set(id, v); }
const char *gets(DS id) { return id < DS_COUNT ? gStr[id].c_str() : ""; }
void sets(DS id, const char *s) { if (id < DS_COUNT) gStr[id] = s ? s : ""; }

static double *dyn_slot(const std::string &name) {
  auto it = gByName.find(name);
  if (it != gByName.end()) return it->second;
  if (gDynN >= DYN_MAX) { static double sink; return &sink; }
  double *p = &gDyn[gDynN++];
  *p = 0;
  gByName.emplace(name, p);
  dynNames().push_back(name);
  return p;
}

// ---- shared cockpit seams (sc_hooks.h, bridge/share_link.cpp) -------------------------------------------------------
namespace schook {
void (*pre_pull)() = nullptr;
bool (*input)(int, const char *, int, const char *, double) = nullptr;
void (*cmd)(const char *, int) = nullptr;
bool slave = false;
bool session = false;
static std::vector<Blob> &blobs() { static std::vector<Blob> b; return b; }   // function-local: safe at static init
void blob_add(const char *name, void *p, int n) { blobs().push_back(Blob{name, p, n}); }
int blob_count() { return (int)blobs().size(); }
const Blob &blob(int i) { return blobs()[i]; }
void (*post_systems)() = nullptr;
bool (*touch)(int, int, float, float, float) = nullptr;
bool (*touch_remote)(int *, int *, float *, float *, float *) = nullptr;
int dyn_count() { return gDynN; }
const char *dyn_name(int j) { return j >= 0 && j < (int)dynNames().size() ? dynNames()[j].c_str() : ""; }
int arr_base() { return D_COUNT + DYN_MAX; }
}  // namespace schook

int dyn(const char *name, char) {   // id for any dataref name ("name[i]" = array element), see the id space above
  double *p = slot_of(name, -1);
  if (p >= gS && p < gS + D_COUNT) return (int)(p - gS);
  if (p >= gDyn && p < gDyn + DYN_MAX) return D_COUNT + (int)(p - gDyn);
  if (p >= gA && p < gA + DA_TOTAL) return D_COUNT + DYN_MAX + (int)(p - gA);
  return -1;
}

double *slot_of(const char *name, int idx) {
  names_init();
  std::string n(name);
  if (idx < 0) {   // "name[3]"
    size_t b = n.rfind('[');
    if (b != std::string::npos && n.back() == ']') { idx = atoi(n.c_str() + b + 1); n.resize(b); }
  }
  auto a = gArrByName.find(n);
  if (a != gArrByName.end()) {
    const DAInfo &d = kDA[a->second];
    int i = idx < 0 ? 0 : idx;
    if (i < d.size) return &gA[d.off + i];
    return dyn_slot(n + "[" + std::to_string(i) + "]");
  }
  if (idx >= 0) {
    auto s = gByName.find(n + "[" + std::to_string(idx) + "]");
    if (s != gByName.end()) return s->second;
    if (idx == 0) { auto s0 = gByName.find(n); if (s0 != gByName.end()) return s0->second; }
    return dyn_slot(n + "[" + std::to_string(idx) + "]");
  }
  return dyn_slot(n);
}

void state_init() {   // boot: names (if not built yet) + every scalar back to its xp154 default
  names_init();
  for (int i = 0; i < D_COUNT; i++) gS[i] = kD[i].def;
  for (int i = 0; i < DS_COUNT; i++) gStr[i].clear();
}

// ---- systems -----------------------------------------------------------------------------------------------------
static std::vector<System> &systems() { static std::vector<System> v; return v; }
void register_system(const System &s) { systems().push_back(s); }
void sys_init_all() {
  auto &v = systems();
  std::stable_sort(v.begin(), v.end(), [](const System &a, const System &b) { return a.order < b.order; });
  for (auto &s : v) if (s.init) { log_context(s.name); s.init(); }
  log_context(nullptr);
  log("native: %d systems", (int)v.size());
}
void sys_update_all() { for (auto &s : systems()) if (s.update) { log_context(s.name); s.update(); } log_context(nullptr); }

// ---- time (xp154 time_logic: frame time never negative, at most 0.1 s) ------------------------------------------------
static double gDt = 0, gRun = 0;
static bool gPaused = false;
bool sim_paused() { return gPaused; }
// 05/12: the exe sometimes ticks twice on one sim frame (dt 0). Sounds gated on dt != 0 then dropped every loop for one
// tick and restarted it = the in-flight "air puff". Held pause = dt 0 for 6 ticks in a row (a real pause).
static int gZeroN = 0;
bool sim_paused_held() { return gZeroN >= 6; }
double frame_dt() { return gDt; }
double run_time() { return gRun; }
void time_frame(double dt) {
  if (!(dt > 0)) dt = 0;
  gPaused = dt == 0;
  gZeroN = gPaused ? gZeroN + 1 : 0;
  if (dt > 0.1) dt = 0.1;
  gDt = dt;
  gRun += dt;
  set(D_time_frame_time, dt);
}

// ---- frame -------------------------------------------------------------------------------------------------------
void core_boot() {
  state_init();
  lv_init();
  sys_init_all();
}
void core_frame(double dt) {
  time_frame(dt);
  sim_frame_begin();
  lv_pull();
  cmd_frame();
  sys_update_all();
  if (schook::post_systems) schook::post_systems();   // shared cockpit (sc_hooks.h)
  sim_frame_end();
  lv_push();
}

static const GfxHooks *gGfx = nullptr;
void gfx_register(const GfxHooks *h) { gGfx = h; }
const GfxHooks *gfx_hooks() { return gGfx; }

void log(const char *fmt, ...) {
  char b[512];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  plat::logmsg(b);
}
void crumb(const char *fmt, ...) {
  if (!plat::crumbs_on()) return;
  char b[160];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  plat::crumbmsg(b);
}

}  // namespace t154
