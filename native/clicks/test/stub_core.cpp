// Tu-154M native, CLICKS desktop tests: stand-in for the CORE implementation of src/core/t154.h (test only, never
// shipped). State store with dyn ids served by get/set, command registry by name, sim dataref map, systems loop, and
// the click dispatch of requests_CORE.md CLICKS-3 (adopt + clamp before the systems; hold / once command phases).
#include "stub_core.h"
#include "../../src/sys/clicks/clicks.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace t154 {

static double gS[D_COUNT];
static double gA[DA_TOTAL > 0 ? DA_TOTAL : 1];
static std::string gStr[DS_COUNT > 0 ? DS_COUNT : 1];
static std::vector<double> gDyn;
static std::unordered_map<std::string, int> gByName;   // name -> D id (static or dyn)

double get(D id) {
  if (id < D_COUNT) return gS[id];
  size_t i = (size_t)id - D_COUNT;
  return i < gDyn.size() ? gDyn[i] : 0.0;
}
void set(D id, double v) {
  if (id < D_COUNT) { gS[id] = v; return; }
  size_t i = (size_t)id - D_COUNT;
  if (i < gDyn.size()) gDyn[i] = v;
}
double geta(DA id, int i) { return (id < DA_COUNT && i >= 0 && i < kDA[id].size) ? gA[kDA[id].off + i] : 0.0; }
void seta(DA id, int i, double v) { if (id < DA_COUNT && i >= 0 && i < kDA[id].size) gA[kDA[id].off + i] = v; }
const char *gets(DS id) { return id < DS_COUNT ? gStr[id].c_str() : ""; }
void sets(DS id, const char *s) { if (id < DS_COUNT) gStr[id] = s ? s : ""; }
int dyn(const char *name, char) {
  auto it = gByName.find(name);
  if (it != gByName.end()) return it->second;
  gDyn.push_back(0);
  int id = D_COUNT + (int)gDyn.size() - 1;
  gByName.emplace(name, id);
  return id;
}

static double gDt = 0, gRun = 0;
double frame_dt() { return gDt; }
double run_time() { return gRun; }

// ---- commands -----------------------------------------------------------------------------------------------------
struct Rec { std::vector<std::pair<CmdFn, void *>> fns; };
static std::map<std::string, Rec> &cmds() { static std::map<std::string, Rec> m; return m; }
void on_command(C id, CmdFn fn, void *ud) { if (id < C_COUNT) cmds()[kC[id]].fns.push_back({fn, ud}); }
void on_sim_command(const char *xp, CmdFn fn, void *ud) { cmds()[xp].fns.push_back({fn, ud}); }
static std::vector<std::pair<std::string, int>> gSimCmdLog;
static void run_name(const char *name, Phase ph, bool fromCode) {
  auto it = cmds().find(name);
  if (it != cmds().end() && !it->second.fns.empty()) {
    for (auto &f : it->second.fns) f.first(ph, f.second);
    return;
  }
  if (!strncmp(name, "sim/", 4) || fromCode) gSimCmdLog.push_back({name, (int)ph});
}
void run_command(C id, Phase ph) { if (id < C_COUNT) run_name(kC[id], ph, false); }
void run_sim_command(const char *xp, Phase ph) { run_name(xp, ph, true); }
void on_command_name(const char *name, CmdFn fn, void *ud) { cmds()[name].fns.push_back({fn, ud}); }
void run_command_name(const char *name, Phase ph) { run_name(name, ph, false); }
void run_sim_default(const char *xp, Phase ph) { gSimCmdLog.push_back({xp, (int)ph}); }   // the sim's own action only

// ---- sim datarefs ---------------------------------------------------------------------------------------------------
static std::map<std::string, double> gSim;
static std::vector<std::pair<std::string, double>> gSimSetLog;
static std::string skey(const char *n, int idx) { return idx < 0 ? std::string(n) : std::string(n) + "[" + std::to_string(idx) + "]"; }
double sim(const char *xp, int idx) { auto it = gSim.find(skey(xp, idx)); return it == gSim.end() ? 0.0 : it->second; }
void sim_set(const char *xp, double v, int idx) { gSim[skey(xp, idx)] = v; gSimSetLog.push_back({skey(xp, idx), v}); }

// ---- systems --------------------------------------------------------------------------------------------------------
static std::vector<System> &systems() { static std::vector<System> v; return v; }
void register_system(const System &s) { systems().push_back(s); }

static bool gQuiet = true;
void log(const char *fmt, ...) {
  if (gQuiet) return;
  va_list a;
  va_start(a, fmt);
  vfprintf(stderr, fmt, a);
  va_end(a);
  fputc('\n', stderr);
}

}  // namespace t154

// ================================================ test API ===========================================================
namespace stub {
using namespace t154;

struct Held { std::string name; };
static std::vector<std::string> gHeld;

void boot() {
  for (int i = 0; i < D_COUNT; i++) { gS[i] = kD[i].def; gByName.emplace(kD[i].name, i); }
  for (int i = 0; i < DA_TOTAL; i++) gA[i] = 0;
  auto &v = systems();
  std::stable_sort(v.begin(), v.end(), [](const System &a, const System &b) { return a.order < b.order; });
  for (auto &s : v) if (s.init) s.init();
}
void frame(double dt) {
  if (!(dt > 0)) dt = 0;
  if (dt > 0.1) dt = 0.1;
  gDt = dt;
  gRun += dt;
  set(D_time_frame_time, dt);
  for (auto &h : gHeld) run_name(h.c_str(), CONTINUE, false);   // held cockpit commands: CONTINUE every frame
  for (auto &s : systems()) if (s.update) s.update();
}
void frames(int n, double dt) { for (int i = 0; i < n; i++) frame(dt); }

double *slot(const char *name, int idx) {
  static double sink;
  if (idx >= 0) {
    for (int i = 0; i < DA_COUNT; i++)
      if (!strcmp(kDA[i].name, name)) return idx < kDA[i].size ? &gA[kDA[i].off + idx] : &sink;
    std::string n = std::string(name) + "[" + std::to_string(idx) + "]";
    int id = dyn(n.c_str(), 'f');
    return id < D_COUNT ? &gS[id] : &gDyn[id - D_COUNT];
  }
  int id = dyn(name, 'f');
  return id < D_COUNT ? &gS[id] : &gDyn[id - D_COUNT];
}
double val(const char *name, int idx) { return *slot(name, idx); }
void put(const char *name, double v, int idx) { *slot(name, idx) = v; }
// cockpit click on a dataref row: adopt clamped to the row's min / max (CLICKS-3), takes effect in the next frame's systems
void click(const char *name, double v, double mn, double mx, int idx) {
  if (mn == mn && v < mn) v = mn;
  if (mx == mx && v > mx) v = mx;
  *slot(name, idx) = v;
}
bool cmd_handled(const char *name) {
  auto it = cmds().find(name);
  return it != cmds().end() && !it->second.fns.empty();
}
void press(const char *name) {
  run_name(name, BEGIN, false);
  gHeld.push_back(name);
}
void release(const char *name) {
  for (size_t i = 0; i < gHeld.size(); i++) if (gHeld[i] == name) { gHeld.erase(gHeld.begin() + i); break; }
  run_name(name, END, false);
}
void once(const char *name) { run_name(name, BEGIN, false); run_name(name, END, false); }
void sim_put(const char *xp, double v, int idx) { gSim[skey(xp, idx)] = v; }
double sim_get(const char *xp, int idx) { return sim(xp, idx); }
int simcmd_count(const char *name, int phase) {
  int n = 0;
  for (auto &e : gSimCmdLog) if (e.first == name && (phase < 0 || e.second == phase)) n++;
  return n;
}
void logs_clear() { gSimCmdLog.clear(); gSimSetLog.clear(); }
void verbose(bool on) { gQuiet = !on; }

}  // namespace stub
