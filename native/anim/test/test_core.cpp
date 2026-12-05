// Tu-154M native, stream ANIM: TEST-ONLY stand-in for the core API (native/src/core/t154.h) so the anim systems run on
// the desktop against scripted scenarios. Not shipped; the real core is the CORE stream's.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <algorithm>
#include "../../src/core/t154.h"
#include "test_core.h"

namespace t154 {
static std::vector<double> S;
static std::vector<std::string> dynNames;
static std::map<std::string, int> dynIds;
static std::map<std::string, double> simv;
static double g_dt = 0, g_run = 0;
static std::vector<System> &systems() { static std::vector<System> v; return v; }
std::vector<std::string> g_written;              // names written by code, in first-write order
static std::map<std::string, bool> g_isWritten;

static void ensure() { if (S.empty()) { S.resize(D_COUNT); for (int i = 0; i < D_COUNT; i++) S[i] = kD[i].def; } }
static void mark(const std::string &n) { if (!g_isWritten[n]) { g_isWritten[n] = true; g_written.push_back(n); } }
std::string id_name(int id) { return id < D_COUNT ? kD[id].name : dynNames[id - D_COUNT]; }

double get(D id) { ensure(); return (size_t)id < S.size() ? S[id] : 0; }
void set(D id, double v) { ensure(); if ((size_t)id < S.size()) { S[id] = v; mark(id_name(id)); } }
double geta(DA, int) { return 0; }
void seta(DA, int, double) {}
const char *gets(DS) { return ""; }
void sets(DS, const char *) {}
int dyn(const char *name, char) {
  ensure();
  for (int i = 0; i < D_COUNT; i++) if (!strcmp(kD[i].name, name)) return i;
  auto it = dynIds.find(name);
  if (it != dynIds.end()) return it->second;
  int id = (int)S.size();
  S.push_back(0); dynNames.push_back(name); dynIds[name] = id;
  return id;
}
double frame_dt() { return g_dt; }
double run_time() { return g_run; }
void on_command(C, CmdFn, void *) {}
static std::map<std::string, std::vector<std::pair<CmdFn, void *>>> simCmds;
void on_sim_command(const char *n, CmdFn fn, void *ud) { simCmds[n].push_back({fn, ud}); }
void run_sim_default(const char *, Phase) {}
void on_command_name(const char *, CmdFn, void *) {}
void run_command_name(const char *, Phase) {}
void tc_command(const std::string &n, int ph) { for (auto &h : simCmds[n]) h.first((Phase)ph, h.second); }
void run_command(C, Phase) {}
void run_sim_command(const char *, Phase) {}
static std::string simkey(const char *n, int idx) { return idx < 0 ? std::string(n) : std::string(n) + "[" + std::to_string(idx) + "]"; }
double sim(const char *n, int idx) { auto it = simv.find(simkey(n, idx)); return it == simv.end() ? 0 : it->second; }
void sim_set(const char *n, double v, int idx) { std::string k = simkey(n, idx); simv[k] = v; mark(k); }
void register_system(const System &s) { systems().push_back(s); }
void log(const char *fmt, ...) { va_list a; va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a); fputc('\n', stderr); }

// ---- harness side
// sim/... (X-Plane) dataref unless it is a state id; sim/custom/... switch sources are state (bound through dyn)
static bool is_sim(const std::string &n) {
  if (n.find('[') != std::string::npos) return true;
  if (n.rfind("sim/", 0) != 0 || n.rfind("sim/custom/", 0) == 0) return false;
  for (int i = 0; i < D_COUNT; i++) if (n == kD[i].name) return false;
  return true;
}
void tc_set(const std::string &name, double v) {
  ensure();
  if (is_sim(name)) simv[name] = v; else S[dyn(name.c_str(), 'f')] = v;
}
double tc_get(const std::string &name) {
  ensure();
  auto it = simv.find(name);
  if (it != simv.end()) return it->second;
  return S[dyn(name.c_str(), 'f')];
}
void tc_init(const std::vector<std::string> &only) {
  ensure();
  if (!only.empty()) {
    std::vector<System> keep;
    for (auto &s : systems()) if (std::find(only.begin(), only.end(), s.name) != only.end()) keep.push_back(s);
    systems() = keep;
  }
  std::stable_sort(systems().begin(), systems().end(), [](const System &a, const System &b) { return a.order < b.order; });
  for (auto &s : systems()) if (s.init) s.init();
}
void tc_frame(double dt) {
  g_dt = dt; g_run += dt;
  S[D_time_frame_time] = dt;
  simv["sim/operation/misc/frame_rate_period"] = dt;
  for (auto &s : systems()) s.update();
}
}  // namespace t154
