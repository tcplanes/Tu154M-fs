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
#include <chrono>
#include <algorithm>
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
static std::vector<std::string> &dynNames() { static std::vector<std::string> v; return v; }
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
  if ((int)id < D_COUNT && kD[id].type == 'i' && v == v) v = std::trunc(v);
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

namespace schook {
void (*pre_pull)() = nullptr;
bool (*input)(int, const char *, int, const char *, double) = nullptr;
void (*cmd)(const char *, int) = nullptr;
bool slave = false;
bool session = false;
static std::vector<Blob> &blobs() { static std::vector<Blob> b; return b; }
void blob_add(const char *name, void *p, int n) { blobs().push_back(Blob{name, p, n}); }
int blob_count() { return (int)blobs().size(); }
const Blob &blob(int i) { return blobs()[i]; }
void (*post_systems)() = nullptr;
bool (*touch)(int, int, float, float, float) = nullptr;
bool (*touch_remote)(int *, int *, float *, float *, float *) = nullptr;
int dyn_count() { return gDynN; }
const char *dyn_name(int j) { return j >= 0 && j < (int)dynNames().size() ? dynNames()[j].c_str() : ""; }
int arr_base() { return D_COUNT + DYN_MAX; }
}

int dyn(const char *name, char) {
  double *p = slot_of(name, -1);
  if (p >= gS && p < gS + D_COUNT) return (int)(p - gS);
  if (p >= gDyn && p < gDyn + DYN_MAX) return D_COUNT + (int)(p - gDyn);
  if (p >= gA && p < gA + DA_TOTAL) return D_COUNT + DYN_MAX + (int)(p - gA);
  return -1;
}

double *slot_of(const char *name, int idx) {
  names_init();
  std::string n(name);
  if (idx < 0) {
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

void state_init() {
  names_init();
  for (int i = 0; i < D_COUNT; i++) gS[i] = kD[i].def;
  for (int i = 0; i < DS_COUNT; i++) gStr[i].clear();
}

static std::vector<System> &systems() { static std::vector<System> v; return v; }
void register_system(const System &s) { systems().push_back(s); }
void sys_init_all() {
  auto &v = systems();
  std::stable_sort(v.begin(), v.end(), [](const System &a, const System &b) { return a.order < b.order; });
  for (auto &s : v) if (s.init) { log_context(s.name); s.init(); }
  log_context(nullptr);
  log("native: %d systems", (int)v.size());
}
static double perf_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static std::vector<double> gSysMs;
static double gPerfT0 = 0, gFrSum = 0, gFrMax = 0; static int gFrN = 0;
void sys_update_all() {
  auto &v = systems();
  if (gSysMs.size() != v.size()) gSysMs.assign(v.size(), 0);
  const double f0 = perf_ms();
  for (size_t i = 0; i < v.size(); i++) {
    auto &s = v[i];
    if (!s.update) continue;
    log_context(s.name);
    const double t0 = perf_ms();
    s.update();
    gSysMs[i] += perf_ms() - t0;
  }
  log_context(nullptr);
  const double f1 = perf_ms(), fr = f1 - f0;
  gFrSum += fr; gFrMax = fr > gFrMax ? fr : gFrMax; gFrN++;
  if (gPerfT0 == 0) gPerfT0 = f1;
  if (f1 - gPerfT0 >= 30000 && gFrN > 0) {
    std::vector<std::pair<double, size_t>> o;
    for (size_t i = 0; i < v.size(); i++) if (gSysMs[i] > 0) o.push_back({gSysMs[i] / gFrN, i});
    std::sort(o.begin(), o.end(), [](const std::pair<double, size_t> &a, const std::pair<double, size_t> &b) { return a.first > b.first; });
    std::string top; char b[64];
    for (size_t k = 0; k < o.size() && k < 6; k++) { snprintf(b, sizeof b, " %s %.2f", v[o[k].second].name, o[k].first); top += b; }
    log("PERF systems %.1f Hz, update avg %.2f max %.1f ms,%s", gFrN / ((f1 - gPerfT0) / 1000), gFrSum / gFrN, gFrMax, top.c_str());
    gPerfT0 = f1; gFrSum = gFrMax = 0; gFrN = 0; gSysMs.assign(v.size(), 0);
  }
}

static double gDt = 0, gRun = 0;
static bool gPaused = false;
bool sim_paused() { return gPaused; }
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
  if (schook::post_systems) schook::post_systems();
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

}
