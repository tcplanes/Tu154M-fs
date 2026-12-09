#pragma once
#include "snd.h"
#include "../../core/t154.h"
#include <cmath>
#include <cstdio>

namespace t154 {
namespace snd {
struct Stats { int plays = 0, unknown = 0, voices = 0; };
void frame();
int lvar_slot(const char *name);
void bump_lvar(int slot);
const Stats &stats();

inline double b2i(bool b) { return b ? 1.0 : 0.0; }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double interpolate(const double (*t)[2], int n, double value) {
  double lastA = 0, lastR = 0;
  for (int i = 0; i < n; i++) {
    if (value == t[i][0]) return t[i][1];
    if (value < t[i][0]) {
      double d = t[i][0] - lastA;
      if (d == 0) return t[i][1];
      return lastR + (value - lastA) / d * (t[i][1] - lastR);
    }
    lastA = t[i][0]; lastR = t[i][1];
  }
  return value - lastA + lastR;
}
#define SND_INTERP(T, v) ::t154::snd::interpolate(T, (int)(sizeof(T) / sizeof(T[0])), v)
inline double line(double x, double x1, double y1, double x2, double y2) {
  return (x2 - x1 != 0) ? (x - x1) * (y2 - y1) / (x2 - x1) + y1 : 0;
}
double lua_random();
int lua_random(int lo, int hi);

struct LR { int L = 0, R = 0; };
inline LR loadLR(const char *base) {
  char b[256];
  LR r;
  snprintf(b, sizeof b, "%s_L.wav", base); r.L = load(b);
  snprintf(b, sizeof b, "%s_R.wav", base); r.R = load(b);
  return r;
}
inline void playLR(const LR &s, double gL = -1, double gR = -1) {
  if (gL >= 0) gain(s.L, gL);
  if (gR >= 0) gain(s.R, gR);
  play(s.L, false); play(s.R, false);
}
}
}
