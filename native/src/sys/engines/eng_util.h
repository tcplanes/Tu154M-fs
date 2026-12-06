// Tu-154M native, stream ENG: helpers shared by the engines / fuel / apu / start ports (xp154 functions.lua globals,
// SASL dataref write semantics, Lua 5.1 math.random). Header only; owner: ENG.
#pragma once
#include "../../core/t154.h"
#include "../../core/core_int.h"
#include <cstdio>
#include <cmath>

namespace t154 { namespace eu {

struct Pt { double x, y; };

// xp154 functions.lua interpolate(tbl, value), 1:1 incl. quirks: below the first key it interpolates from (0, 0);
// a zero span returns the key's value; above the last key it continues with slope 1 (value - lastX + lastY).
inline double interp(const Pt *t, int n, double value) {
  double lastActual = 0, lastReference = 0;
  for (int i = 0; i < n; i++) {
    if (value == t[i].x) return t[i].y;
    if (value < t[i].x) {
      double d = t[i].x - lastActual;
      if (d == 0) return t[i].y;
      return lastReference + (value - lastActual) / d * (t[i].y - lastReference);
    }
    lastActual = t[i].x;
    lastReference = t[i].y;
  }
  return value - lastActual + lastReference;
}
template <int N> inline double interpolate(const Pt (&t)[N], double v) { return interp(t, N, v); }

inline double b2i(bool b) { return b ? 1.0 : 0.0; }
inline double fmax2(double a, double b) { return a > b ? a : b; }   // Lua math.max(a, b)
inline double fmin2(double a, double b) { return a < b ? a : b; }   // Lua math.min(a, b)

// SASL set() on a dataref created as int (createGlobalPropertyi) stores the truncated value; floats store as is.
inline void put(D id, double v) {
  if (id < D_COUNT && kD[id].type == 'i') v = std::trunc(v);
  set(id, v);
}
inline void puta(DA id, int i, double v) {
  if (id < DA_COUNT && kDA[id].type == 'i') v = std::trunc(v);
  seta(id, i, v);
}

// Lua 5.1 math.random over the MSVC CRT rand() (host lua51.exe): one shared generator for the ENG modules.
inline unsigned &rng_state() { static unsigned s = 1; return s; }
inline int crt_rand() { rng_state() = rng_state() * 214013u + 2531011u; return (int)((rng_state() >> 16) & 0x7fff); }
inline double lrandom() { return (double)(crt_rand() % 0x7fff) / (double)0x7fff; }            // math.random()
inline double lrandom(double m) { int u = (int)m; return std::floor(lrandom() * u) + 1; }       // math.random(m)
inline double lrandom(double m, double n) {                                                    // math.random(m, n)
  int l = (int)m, u = (int)n;
  return std::floor(lrandom() * (u - l + 1)) + l;
}

// xp154 commandBegin / commandEnd(findCommand("sim/starters/engage_starter_N")), called every frame by start_logic and
// rt12: only the edges go to the core (it keeps a code-held command in CONTINUE itself), so no K: event spam.
inline bool &starter_held(int i) { static bool h[3]; return h[i]; }
inline void starter_cmd(int i, bool begin) {
  static const char *const kName[3] = {"sim/starters/engage_starter_1", "sim/starters/engage_starter_2",
                                       "sim/starters/engage_starter_3"};
  if (starter_held(i) == begin) return;
  starter_held(i) = begin;
  run_sim_command(kName[i], begin ? BEGIN : END);
  // MSFS (03/12 night): SET_STARTERn_HELD 0 alone left the turbine starter engaged after the start sequence (N2 hung at
  // 16-20 %, no light-off): release it with STARTERn_SET 0 as well, like the EFB light-off helper in fns.cpp.
  if (!begin) { char c[64]; snprintf(c, sizeof c, "0 (>K:STARTER%d_SET)", i + 1); plat::calc(c); }
}

// 05/12 user: loaded cold and dark with engine 1's starter turning. MSFS can load (or put) the aircraft with a starter
// engaged, and starter_cmd only sends edges, so nothing released it. While no start is running here (start panel / air
// start / EFB light-off), any starter MSFS reports engaged is released, at most once a second per engine.
inline void starter_watchdog(int i, double now) {
  static double last[3] = {-9, -9, -9};
  if (starter_held(i) || efb_engine_cranking(i)) return;
  if (sim("sim/flightmodel2/engines/starter_is_running", i) < 0.5) return;
  static int n[3];
  // 05/12 native: something outside the module (hardware / another add-on - see the "starter event" log lines) kept
  // re-engaging engine 2's starter and the 1 s release made it "have a stroke". After 3 releases that did not hold,
  // only every 30 s.
  if (now - last[i] < (n[i] >= 3 ? 30 : 1)) return;
  last[i] = now;
  char c[160]; snprintf(c, sizeof c, "0 (>K:SET_STARTER%d_HELD) 0 (>K:STARTER%d_SET)", i + 1, i + 1); plat::calc(c);
  // 06/12 user (MSFS 2020 native, cold & dark at load: engine 3 starter cranking): the two events left GENERAL ENG STARTER:3
  // at 1 (log at 10 s). Also clear the settable A:var, and from the 2nd try on toggle it once (only ever sent while MSFS
  // still reports the starter engaged, so the toggle can only switch it off).
  snprintf(c, sizeof c, "0 (>A:GENERAL ENG STARTER:%d, Bool)", i + 1); plat::calc(c);
  if (n[i] >= 1) { snprintf(c, sizeof c, "(A:GENERAL ENG STARTER:%d, Bool) if{ 1 (>K:TOGGLE_STARTER%d) }", i + 1, i + 1); plat::calc(c); }
  ++n[i];
  if (n[i] <= 4 || n[i] == 10 || n[i] % 100 == 0) log("start: engine %d starter engaged with no start running - released (%d times)", i + 1, n[i]);
}

}}  // namespace t154::eu
