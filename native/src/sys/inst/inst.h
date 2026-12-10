#pragma once
#include "../../core/t154.h"
#include <cmath>
#include <cstdint>

namespace t154 {
double alt_scatter_pref();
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
inline double sgn(double x) { return x >= 0 ? 1.0 : -1.0; }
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

double rnd01();
inline double rnd_int(double a, double b) { return std::floor(rnd01() * (b - a + 1)) + a; }

inline bool isILS(double freq) {
  if (10810 > freq || 11195 < freq) return false;
  double q = freq / 100, f = q - std::trunc(q);
  double v = std::floor(f * 10 + 0.001);
  return v - std::floor(v / 2) * 2 == 1;
}

inline double ind_alt_ft(double p_static_pa, double p_set_pa) {
  if (!(p_static_pa > 0) || !(p_set_pa > 0)) return 0;
  return 145442.16 * (1 - std::pow(p_static_pa / p_set_pa, 0.190263));
}

inline double std_alt_m(double p_pa) {
  if (!(p_pa > 0)) return 0;
  if (p_pa >= 22632.06) return 44330.77 * (1 - std::pow(p_pa / 101325, 0.190263));
  return 11000 + 6341.62 * std::log(22632.06 / p_pa);
}
inline double alt_err_k() { return G(D_simc_t154cfg_ppd_icing) == 1 ? alt_scatter_pref() : 0; }
inline double alt_mix(double exact, double with_err) { return exact + alt_err_k() * (with_err - exact); }

inline double lmod(double a, double b) { return a - std::floor(a / b) * b; }

}
}
