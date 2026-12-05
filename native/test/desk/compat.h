// TEST stream - desktop twin: what wasi-libc / clang give the module sources and MSVC does not (force-included by
// build_desk.js into every C++ file): M_PI & co., clock_gettime(CLOCK_MONOTONIC).
#pragma once
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <cmath>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#define CLOCK_REALTIME 0
static inline int clock_gettime(int, struct timespec *ts) { return timespec_get(ts, TIME_UTC) ? 0 : -1; }
#endif

// Module work folder (\work\ in MSFS, writable, persistent). On Windows "\work\x" means <drive>:\work\x and misses, so
// the modules fall back to "work/x" = the repo's work/ folder, shared by every desk run and kept between runs: state
// saved by one run (EFB orient, saved_state.ini, avionics_type.txt) changed the next one and made the click twin differ
// from the wasm gate (which starts with an empty in-memory \work\). With env T154_DESK_WORK=<dir> every "\work\..." and
// "work/..." fopen of the module goes to <dir>/... instead (run_clicks.cmd / run_scenario.cmd: a fresh dir per run).
static inline FILE *t154_desk_fopen(const char *p, const char *m) {
  const char *w = getenv("T154_DESK_WORK");
  if (w && *w && p) {
    const char *rest = !strncmp(p, "\\work\\", 6) ? p + 6 : !strncmp(p, "work/", 5) ? p + 5 : nullptr;
    if (rest) {
      char b[1024];
      snprintf(b, sizeof b, "%s/%s", w, rest);
      for (char *c = b; *c; c++) if (*c == '\\') *c = '/';
      return fopen(b, m);
    }
  }
  return fopen(p, m);
}
namespace std { using ::t154_desk_fopen; }
#define fopen t154_desk_fopen
