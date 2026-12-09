#pragma once
#include <cmath>
#include <cstdint>
#include "../../core/t154.h"

namespace t154 { namespace elec {

inline double b2i(bool b) { return b ? 1.0 : 0.0; }
inline double sgn(double x) { return x >= 0 ? 1 : -1; }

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

inline void setf(D id, double v) {
  if (!std::isfinite(v)) return;
  set(id, v);
}
inline void seti(D id, double v) {
  if (!std::isfinite(v)) return;
  set(id, v >= 0 ? std::floor(v) : std::ceil(v));
}
inline void simsetf(const char *name, double v, int idx = -1) {
  if (!std::isfinite(v)) return;
  sim_set(name, v, idx);
}

inline bool master() { return get(D_tu154b2_crew_ismaster) != 1; }
inline double dt() { return get(D_time_frame_time); }

double rnd();
int rnd_int(int lo, int hi);

}
}
