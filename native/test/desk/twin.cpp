// TEST stream - desktop twin frame driver (see twin.h).
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Core.h>
#include <MSFS/MSFS_GaugeContext.h>
#include "twin.h"
#include "mock.h"
#include "t154.h"
#include <chrono>

extern "C" bool tu154_panel_gauge_init(FsContext, sGaugeInstallData *);
extern "C" bool tu154_panel_gauge_update(FsContext, float);

namespace desk {

std::string fmt17(double v) {
  char b[40];
  snprintf(b, sizeof b, "%.17g", v);
  return b;
}

void state_names(std::vector<std::string> &names) {
  names.clear();
  for (int i = 0; i < t154::D_COUNT; i++) names.push_back(t154::kD[i].name);
  for (int i = 0; i < t154::DA_COUNT; i++) names.push_back(t154::kDA[i].name);
}
void state_values(std::vector<std::string> &vals) {
  vals.clear();
  for (int i = 0; i < t154::D_COUNT; i++) vals.push_back(fmt17(t154::get((t154::D)i)));
  for (int i = 0; i < t154::DA_COUNT; i++) {
    std::string s = "{";
    for (int k = 0; k < t154::kDA[i].size; k++) { if (k) s += ","; s += fmt17(t154::geta((t154::DA)i, k)); }
    vals.push_back(s + "}");
  }
}

bool Twin::boot(int maxGateFrames, std::string &err) {
  sGaugeInstallData d{};
  tu154_panel_gauge_init((FsContext)1, &d);
  for (int i = 0; i < maxGateFrames; i++) {
    frame();
    if (booted) return true;
  }
  err = "module did not boot within " + std::to_string(maxGateFrames) + " frames (L:T154N_STATE=" + fmt17(lv_get("T154N_STATE")) + ")";
  return false;
}

void Twin::frame() {
  scen_apply(t);
  bool wasBooted = booted;
  auto t0 = std::chrono::high_resolution_clock::now();
  tu154_panel_gauge_update((FsContext)1, (float)dt);
  auto t1 = std::chrono::high_resolution_clock::now();
  g_frame++;
  t += dt;
  if (wasBooted) {
    coreFrames++;
    updMs.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    if (trace) dumpTrace(std::to_string(coreFrames).c_str());
  } else if (lv_get("T154N_STATE") == 2) {
    booted = true;
    if (trace) dumpTrace("boot");
  }
}

void Twin::dumpTrace(const char *tag) {
  static std::vector<std::string> names, vals;
  if (names.empty()) state_names(names);
  state_values(vals);
  if (traceLast.size() != vals.size()) traceLast.assign(vals.size(), "\x01");
  fprintf(trace, "F %s\n", tag);
  for (size_t i = 0; i < vals.size(); i++)
    if (vals[i] != traceLast[i]) { traceLast[i] = vals[i]; fprintf(trace, "%s=%s\n", names[i].c_str(), vals[i].c_str()); }
}

}  // namespace desk
