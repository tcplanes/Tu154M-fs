// Tu-154M systems bridge, stream BR-SC: TCAS traffic -> t154::tcas_traffic (replaces the in-wasm SimConnect client of
// src/core/msfs_io.cpp). plat::io_poll runs once per core frame after boot (msfs.cpp, requests_CORE.md BR-SC-1): about
// once per second it hands the core the complete set of aircraft within 40 nm (own aircraft included, as before),
// at most 20 targets like the wasm path. io_poll also runs api_frame() (sc_api.cpp): host_main does not call it. The SimLink refreshes the list itself (RequestDataOnSimObjectType ~1 Hz).
#include <chrono>
#include <vector>
#include "core_int.h"
#include "simlink.h"
#include "sc_bridge.h"

namespace t154 {
namespace bridge {
namespace {
const double kRadiusM = 74080;   // 40 nm
const int kMax = 20;
double now_s() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}
}  // namespace
// one step (exposed for the offline test): returns the number of targets handed to the core, -1 = not due / no link
int tcas_step(double now) {
  static double last = -10;
  SimLink *l = api_link();
  if (!l || !l->connected() || now - last < 1.0) return -1;
  last = now;
  const std::vector<SimLink::Traffic> &v = l->traffic(kRadiusM);
  Traffic t[kMax];
  int n = 0;
  for (const SimLink::Traffic &x : v) {
    if (n >= kMax) break;
    t[n].lat = x.lat; t[n].lon = x.lon; t[n].alt_m = x.alt_m; t[n].vs_fpm = x.vs_fpm;
    n++;
  }
  tcas_traffic(t, n);
  return n;
}
}  // namespace bridge

namespace plat {
void io_poll() {   // once per core frame after boot: the API's per-frame work (key notes, file / HTTP callbacks) + TCAS
  bridge::api_frame();
  bridge::tcas_step(bridge::now_s());
}
}  // namespace plat
}  // namespace t154
