// COORD test probe (exe only, 02/12 night): once a second reads %LOCALAPPDATA%\Tu154M_Systems\logs\probe.txt (one dataref
// per line: a custom name from the dref table, or "sim/..." with an optional [index]) and writes name=value lines to
// probe_out.txt next to it. No file = nothing happens. Writes only what probe_set.txt asks for (below).
#if defined(T154_BRIDGE) && !defined(T154_BRIDGE_MOCK)   // mock runs (perf tests) must not overwrite the live probe files
#include "../../core/t154.h"
#include "../../gen/drefs.gen.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
namespace t154 {
namespace probe {
static double last = -10;
static std::map<std::string, std::string> interned;   // sim() caches by the name address: keep one stable copy per name
static std::string dir() { const char *a = getenv("LOCALAPPDATA"); return std::string(a ? a : ".") + "\\Tu154M_Systems\\logs\\"; }
static void init() { last = -10; }
// 03/12 night (flight tests): probe_set.txt = "name=value" lines for custom drefs from the dref table, applied once and
// the file deleted (test scripts reset failures / failures_enabled without clicking the EFB). Only the tester creates it.
static void apply_sets() {
  std::string p = dir() + "probe_set.txt";
  FILE *f = fopen(p.c_str(), "r");
  if (!f) return;
  char line[256];
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = 0;
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    for (int i = 0; i < D_COUNT; i++)
      if (!strcmp(line, kD[i].name)) { set((D)i, atof(eq + 1)); log("probe: set %s = %s", line, eq + 1); break; }
  }
  fclose(f);
  remove(p.c_str());
}
static void update() {
  double t = run_time();
  if (t - last < 1) return;
  last = t;
  apply_sets();
  FILE *f = fopen((dir() + "probe.txt").c_str(), "r");
  if (!f) return;
  std::vector<std::string> names;
  char line[256];
  while (fgets(line, sizeof line, f)) {
    size_t n = strcspn(line, "\r\n");
    line[n] = 0;
    if (n) names.push_back(line);
  }
  fclose(f);
  FILE *o = fopen((dir() + "probe_out.tmp").c_str(), "w");
  if (!o) return;
  fprintf(o, "t=%.2f\n", t);
  for (auto &nm : names) {
    std::string base = nm;
    int idx = -1;
    size_t b = nm.find('[');
    if (b != std::string::npos) { base = nm.substr(0, b); idx = atoi(nm.c_str() + b + 1); }
    int found = -1;
    for (int i = 0; i < D_COUNT; i++) if (base == kD[i].name) { found = i; break; }
    if (found >= 0) fprintf(o, "%s=%.6g\n", nm.c_str(), get((D)found));
    else if (base.rfind("sim/", 0) == 0) fprintf(o, "%s=%.6g (sim)\n", nm.c_str(), sim(interned.emplace(base, base).first->second.c_str(), idx));   // sim() caches by address
    else fprintf(o, "%s=?\n", nm.c_str());
  }
  fclose(o);
  std::string a = dir() + "probe_out.tmp", z = dir() + "probe_out.txt";
  remove(z.c_str());
  rename(a.c_str(), z.c_str());
}
T154_SYSTEM(test_probe, 2000, init, update)
}  // namespace probe
}  // namespace t154
#endif
