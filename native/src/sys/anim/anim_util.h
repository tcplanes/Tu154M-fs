#pragma once
namespace t154 { namespace anim {

struct Pt { double x, y; };

template <int N> inline double interpolate(const Pt (&t)[N], double value) {
  double lastActual = 0, lastReference = 0;
  for (int i = 0; i < N; i++) {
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

inline double bool2int(bool b) { return b ? 1 : 0; }

}}
