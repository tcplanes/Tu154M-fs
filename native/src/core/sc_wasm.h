// Tu-154M native (wasm only, tu154m-fs-native package): the one SimConnect connection of the gauge module.
// msfs_sc.cpp owns the handle and the dispatch loop (hardware keys, pause, TCAS); nav_wasm.cpp gets the facility
// messages through nav_recv() and serves the "nav/..." package paths from the simulator's own navigation database.
#pragma once
#ifdef _MSFS_WASM
#include <MSFS/MSFS_WindowsTypes.h>
#include <SimConnect.h>
#include <string>
#include <vector>

namespace t154 {
namespace wsc {
HANDLE handle();                 // 0 = not open (yet)
double now_ms();                 // monotonic wall clock
bool paused();                   // MSFS Pause_EX1 (any pause flag)
bool calc_intercept(const char *code);   // plat::calc: a watched key event the module sends itself (see msfs_sc.cpp)
// nav (nav_wasm.cpp)
void nav_init();                                          // define facility layouts, start reading the lists
bool nav_recv(const SIMCONNECT_RECV *r, DWORD sz);        // true = consumed
void nav_poll();                                          // every update: list processing + on-demand jobs (time budget)
int nav_resolve(const std::string &rel, std::string *data);     // 0 still fetching, 1 data, 2 none
}  // namespace wsc
}  // namespace t154
#endif
