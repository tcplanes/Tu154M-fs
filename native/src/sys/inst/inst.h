// Tu-154M native, stream INST: helpers shared by the main_panel ports (src/sys/inst, src/sys/absu).
// SASL semantics: set() of an INT dataref truncates toward zero, NaN / inf writes are rejected (old value kept),
// get(frame_time) = tu154b2/custom/time/frame_time. xp154 functions.lua helpers 1:1.
#pragma once
#include "../../core/t154.h"
#include <cmath>
#include <cstdint>

namespace t154 {
namespace inst {

inline double G(D id) { return get(id); }
inline void P(D id, double v) {
  if (v != v || v == INFINITY || v == -INFINITY) return;
  if (id < D_COUNT && kD[id].type == 'i') v = v >= 0 ? std::floor(v) : std::ceil(v);
  set(id, v);
}
inline void PB(D id, bool b) { P(id, b ? 1.0 : 0.0); }
inline double GA(DA id, int i) { return geta(id, i); }
inline void PA(DA id, int i, double v) {
  if (v != v || v == INFINITY || v == -INFINITY) return;
  if (kDA[id].type == 'i') v = v >= 0 ? std::floor(v) : std::ceil(v);
  seta(id, i, v);
}
inline double dt() { return get(D_time_frame_time); }

// X-Plane sim/... dataref: name + index, bound once to a core SimH handle on first use, then plain handle access (no
// name lookup in update()). Declare SimRefs only as namespace-scope statics: a temporary copy would bind again.
// Converts from a string literal, so per-instance Ids tables can hold sim datarefs as plain "name" initializers.
struct SimRef {
  const char *n; int i; mutable SimH h;
  constexpr SimRef(const char *name, int idx = -1) : n(name), i(idx), h(-1) {}
  SimH bind() const { if (h < 0) h = sim_h(n, i); return h; }
  double operator()() const { return sim(bind()); }
  void put(double v) const { sim_set(bind(), v); }
};
inline double sim(const SimRef &r) { return r(); }
inline void sim_set(const SimRef &r, double v) { r.put(v); }
#define XP(name) ::t154::inst::SimRef(name, -1)
#define XPI(name, idx) ::t154::inst::SimRef(name, idx)

inline double b2i(bool b) { return b ? 1.0 : 0.0; }
inline double sgn(double x) { return x >= 0 ? 1.0 : -1.0; }   // functions.lua sign()
inline double line(double x, double x1, double y1, double x2, double y2) {
  if (x2 - x1 != 0) return (x - x1) * (y2 - y1) / (x2 - x1) + y1;
  return 0;
}
inline double map(double v, double x1, double x2, double y1, double y2) { return line(v, x1, y1, x2, y2); }
inline double limit(double v, double lo = 0, double hi = 1) { if (v < lo) return lo; if (v > hi) return hi; return v; }
inline double mapLim(double v, double x1, double x2, double y1, double y2) {
  double a = y1, b = y2; if (a > b) { double t = a; a = b; b = t; }
  return limit(map(v, x1, x2, y1, y2), a, b);
}
inline double around(double v, double lo, double hi) { double r = hi - lo; while (v < lo) v += r; while (v > hi) v -= r; return v; }
inline double around(double v, double lo, double hi, double r) { while (v < lo) v += r; while (v > hi) v -= r; return v; }
inline double clampv(double v, double lo, double hi) { if (v > hi) return hi; if (v < lo) return lo; return v; }

// functions.lua interpolate({{x,y},...}, value); tables given as flat pairs x0,y0,x1,y1...
inline double interp(const double *t, int n, double v) {
  double la = 0, lr = 0;
  for (int k = 0; k < n; k++) {
    double x = t[2 * k], y = t[2 * k + 1];
    if (v == x) return y;
    if (v < x) { double d = x - la; if (d == 0) return y; return lr + (v - la) / d * (y - lr); }
    la = x; lr = y;
  }
  return v - la + lr;
}
#define INTERP(tbl, v) ::t154::inst::interp(tbl, (int)(sizeof(tbl) / sizeof(tbl[0]) / 2), v)

// Lua math.random replacement (deterministic xorshift; the xp154 values are random, the ref diff cannot match them)
double rnd01();
inline double rnd_int(double a, double b) { return std::floor(rnd01() * (b - a + 1)) + a; }   // LuaJIT math.random(m, n)

// functions.lua isILS(freq): 108.10..111.95 with an odd tenth
inline bool isILS(double freq) {
  if (10810 > freq || 11195 < freq) return false;
  double q = freq / 100, f = q - std::trunc(q);
  double v = std::floor(f * 10 + 0.001);
  return v - std::floor(v / 2) * 2 == 1;
}

// MSFS port (03/12): X-Plane altitude_ft_pilot / _copilot = indicated altitude for the Kohlsman setting the aircraft
// just wrote. Over MSFS the write lands a frame later, the copilot K:KOHLSMAN_SET loses its index (gen_core.js drops
// the 4th wk field) and the MSFS B key changes it behind the panel's back, so the VBE / SVS altimeters compute it
// from the static pressure (ICAO standard atmosphere, the same formula as the sim's indicated altitude).
inline double ind_alt_ft(double p_static_pa, double p_set_pa) {
  if (!(p_static_pa > 0) || !(p_set_pa > 0)) return 0;
  return 145442.16 * (1 - std::pow(p_static_pa / p_set_pa, 0.190263));
}

// Lua fmod-style % (a - floor(a/b)*b)
inline double lmod(double a, double b) { return a - std::floor(a / b) * b; }

}  // namespace inst
}  // namespace t154
