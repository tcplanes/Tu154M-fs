// BR-TEST - `t154n bridge-mock "<options>"`: the bridge exe's host loop (BRIDGE.md: pump -> core frame -> flush) on the
// SimLink mock (test/bridge/mock_link.cpp + mock_scen.cpp), inside the desk build. The module still reaches the sim
// through the desk SDK mock (msfs_mock.cpp -> the same store), so this checks the mock's frame model, click replay,
// scenario coroutine and dumps end to end before Tu154M_Systems.exe exists:
//   t154n clicks  -> clicks_lvars_end.tsv / clicks_events.tsv
//   t154n bridge-mock "seq=...;twin=...;out=DIR" -> DIR/bridge_lvars_end.tsv / bridge_events.tsv
//   node native/test/bridge/compare.js --desk <out> --exe DIR    must PASS (same frames, L:vars, events)
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Core.h>
#include <MSFS/MSFS_GaugeContext.h>
#include "../../bridge/simlink.h"
#include "mock.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <vector>

extern "C" bool tu154_panel_gauge_init(FsContext, sGaugeInstallData *);
extern "C" bool tu154_panel_gauge_update(FsContext, float);

int bridge_mock_run(const char *opts) {
  using namespace t154::bridge;
  std::unique_ptr<SimLink> link(make_mock_link(opts));
  if (!link->open("t154n bridge-mock")) { fprintf(stderr, "bridge-mock: open failed\n"); return 2; }
  sGaugeInstallData gi{};
  tu154_panel_gauge_init((FsContext)1, &gi);
  double t0 = -1, t = 0;
  long frames = 0;
  std::vector<double> ms;
  while (!link->quit_requested()) {
    if (!link->pump(&t)) break;
    double dt = t0 < 0 ? 1.0 / 30.0 : t - t0;
    t0 = t;
    auto a = std::chrono::high_resolution_clock::now();
    tu154_panel_gauge_update((FsContext)1, (float)dt);
    ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - a).count());
    link->flush();
    frames++;
  }
  link->close();
  double tot = 0, mx = 0;
  for (double v : ms) { tot += v; if (v > mx) mx = v; }
  printf("BRIDGE-MOCK %ld frames, update ms avg %.3f max %.3f\n", frames, ms.empty() ? 0 : tot / ms.size(), mx);
  return 0;
}
