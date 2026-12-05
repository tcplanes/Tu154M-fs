// Tu-154M native: helpers shared by the electric_system / lights_system ports (stream ELEC).
// xp154 semantics reproduced here:
//  - functions.lua interpolate() (table pairs, first key 0 guard, extrapolation past the last key)
//  - SASL set() on the desktop reference: NaN / inf are never stored (the old value stays), INT datarefs truncate
//    toward zero (host/lua/host/sasl_host.lua setDataRef).
//  - Lua math.random() / math.random(m, n): own deterministic generator (the session-random values in xp154:
//    battery capacity, GPU frequency target, needle phase jitter, toilet lamp, random failures).
#pragma once
#include <cmath>
#include <cstdint>
#include "../../core/t154.h"

namespace t154 { namespace elec {

inline double b2i(bool b) { return b ? 1.0 : 0.0; }   // Lua numbers are doubles (no integer division)
inline double sgn(double x) { return x >= 0 ? 1 : -1; }   // functions.lua sign()

// functions.lua interpolate(tbl, value); tbl = {{x, y}, ...} sorted by x
template <int N> inline double interp(const double (&t)[N][2], double v) {
  double la = 0, lr = 0;
  for (int i = 0; i < N; i++) {
    if (v == t[i][0]) return t[i][1];
    if (v < t[i][0]) {
      const double d = t[i][0] - la;
      if (d == 0) return t[i][1];
      return lr + (v - la) / d * (t[i][1] - lr);
    }
    la = t[i][0];
    lr = t[i][1];
  }
  return v - la + lr;
}

// SASL set(): finite values only (reference harness rejects NaN / inf and keeps the old value)
inline void setf(D id, double v) {
  if (!std::isfinite(v)) return;
  set(id, v);
}
// SASL set() on an INT dataref: truncation toward zero
inline void seti(D id, double v) {
  if (!std::isfinite(v)) return;
  set(id, v >= 0 ? std::floor(v) : std::ceil(v));
}
inline void simsetf(const char *name, double v, int idx = -1) {
  if (!std::isfinite(v)) return;
  sim_set(name, v, idx);
}

// shared cockpit role: xp154 "MASTER = get(ismaster) ~= 1"
inline bool master() { return get(D_tu154b2_crew_ismaster) != 1; }
inline double dt() { return get(D_time_frame_time); }

// deterministic replacement for Lua math.random (xorshift64*)
double rnd();                      // [0, 1)
int rnd_int(int lo, int hi);       // math.random(lo, hi), inclusive

}  // namespace elec
}  // namespace t154
