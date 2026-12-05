// TEST stream - t154n.exe: desktop twin of the native Tu-154M module (native/src/**) over a mock MSFS.
//   t154n boot   [--frames N] [--dt S] [--scen F] [--trace F] [--log]       boot + N frames, timing, L:var count
//   t154n clicks [--filter S] [--first I] [--count N] [--trace F] [--dt S] [--scen F] [--log]
//                [--csv F] [--spots F] [--out DIR]                        click test (native/test/out/clicks_report.csv)
//   t154n scen <scenario.lua> [--trace F] [--marks F] [--results F] [--shots DIR] [--dt S] [--world F]   scenario (world.cpp)
//   t154n render [scenario.lua] [--shots DIR]        PNGs of the panel / EFB gauges (default scen/render.lua; SC.shot)
//   t154n bridge-mock "<mock options>"               the bridge exe's host loop on the SimLink mock (test/bridge), desk SDK
// Run from the repo root (paths are repo-relative). Exit 0 = pass.
#include "clicks.h"
#include "scen.h"
#include "mock.h"
#include "twin.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace desk;
int bridge_mock_run(const char *opts);

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: t154n boot|clicks|scen [options]  (see desk_main.cpp)\n"); return 2; }
  std::string mode = argv[1];
  if (mode == "bridge-mock") return bridge_mock_run(argc > 2 ? argv[2] : "");   // bridge_host.cpp (BR-TEST)
  ClickOpts co;
  int frames = 3000;
  std::string scen, trace, outdir = "native/test/out";
  if (const char *tg = getenv("NATIVE_TAG"); tg && *tg) outdir += std::string("_") + tg;   // per-stream out dir
  bool log = false;
  ScenOpts so;
  int argi = 2;
  if (mode == "scen") { if (argc < 3) { fprintf(stderr, "usage: t154n scen <scenario.lua> [options]\n"); return 2; } so.file = argv[2]; argi = 3; }
  if (mode == "render") {   // t154n render [scenario.lua] [--shots DIR]: default native/test/scen/render.lua (panel.png + efb.png)
    so.file = "native/test/scen/render.lua";
    if (argc >= 3 && argv[2][0] != '-') { so.file = argv[2]; argi = 3; }
    mode = "scen";
  }
  for (int i = argi; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--frames") frames = atoi(next().c_str());
    else if (a == "--dt") co.dt = atof(next().c_str());
    else if (a == "--scen") scen = next();
    else if (a == "--trace") trace = next();
    else if (a == "--log") log = true;
    else if (a == "--filter") co.filter = next();
    else if (a == "--first") co.first = atoi(next().c_str());
    else if (a == "--count") co.count = atoi(next().c_str());
    else if (a == "--csv") co.csv = next();
    else if (a == "--spots") co.spots = next();
    else if (a == "--out") outdir = next();
    else if (a == "--hold") co.hold = atoi(next().c_str());
    else if (a == "--settle") co.settle = atoi(next().c_str());
    else if (a == "--marks") so.marks = next();
    else if (a == "--results") so.results = next();
    else if (a == "--world") so.world = next();
    else if (a == "--shots") so.shots = next();
    else { fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
  }
  set_log_echo(log);
  av_defaults();
  if (!scen.empty()) {
    std::string err;
    if (!scen_load(scen, err)) { fprintf(stderr, "%s\n", err.c_str()); return 2; }
  }
  if (mode == "boot") {
    Twin tw;
    tw.dt = co.dt;
    FILE *tf = trace.empty() ? nullptr : fopen(trace.c_str(), "wb");
    tw.trace = tf;
    std::string err;
    if (!tw.boot(600, err)) { printf("BOOT FAIL: %s\n", err.c_str()); return 1; }
    long gate = g_frame;
    tw.frames(frames);
    if (tf) fclose(tf);
    std::vector<double> s = tw.updMs;
    std::sort(s.begin(), s.end());
    double tot = 0;
    for (double v : s) tot += v;
    printf("BOOT PASS: gate %ld frames, %ld core frames, update ms avg %.3f p95 %.3f max %.3f, %d L:vars, %d A:vars, %d events\n",
           gate, tw.coreFrames, s.empty() ? 0 : tot / s.size(), s.empty() ? 0 : s[(size_t)(s.size() * 0.95)],
           s.empty() ? 0 : s.back(), lv_count(), (int)avar_names_used().size(), (int)events().size());
    return 0;
  }
  if (mode == "scen") {
    so.trace = trace;
    so.dt = co.dt;
    return run_scen(so);
  }
  if (mode == "clicks") {
    co.report = outdir + "/clicks_report.csv";
    co.seq = outdir + "/clicks_seq.tsv";
    co.summary = outdir + "/clicks_summary.txt";
    co.trace = trace;
    return run_clicks(co);
  }
  fprintf(stderr, "unknown mode %s\n", mode.c_str());
  return 2;
}
