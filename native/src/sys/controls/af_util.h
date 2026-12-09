#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace t154 { namespace af {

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

inline double b2i(bool b) { return b ? 1.0 : 0.0; }
inline double maxd(double a, double b) { return a > b ? a : b; }
inline double mind(double a, double b) { return a < b ? a : b; }

struct Rng {
  uint64_t s = 0x9E3779B97F4A7C15ull;
  double next() {
    s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
    return (double)((s * 2685821657736338717ull) >> 11) * (1.0 / 9007199254740992.0);
  }
  int range(int a, int b) { return a + (int)(next() * (b - a + 1)); }
};
inline Rng &rng() { static Rng r; return r; }

inline double fail_k(double f) { return f * 0.05 * std::pow(4.0, f * 0.5); }

inline void inn_balance(double src_x, double src_z, double x, double z, double cam_hdg, double &ch_L, double &ch_R) {
  const double R2D = 57.29577951308232, D2R = 0.017453292519943295;
  double dist = std::sqrt((src_x - x) * (src_x - x) + (src_z - z) * (src_z - z));
  if (dist < 1) dist = 1;
  double a = cam_hdg + std::atan2(x - src_x, z - src_z) * R2D;
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  ch_L = 0.2 / (dist * dist) + (1 + std::sin(a * D2R));
  ch_R = 0.2 / (dist * dist) + (1 + std::sin(-a * D2R));
  if (ch_L > 1) ch_L = 1;
  if (ch_R > 1) ch_R = 1;
}

void pan_play(int hL, int hR, double src_x, double src_z, double mult = 1000);
void pan_gain(int hL, int hR, double src_x, double src_z, double mult = 1000);
bool view_external();

}}
