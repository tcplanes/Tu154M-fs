// Tu-154M native, stream ENV: helpers shared by the ENV ports (kskv, antiice, fire, msrp, overhead, anim).
#pragma once
#include <cmath>
#include <cstdint>
#include "../../core/t154.h"
#include "anim_util.h"

namespace t154 { namespace env {

using anim::Pt;
using anim::interpolate;
using anim::bool2int;

// X-Plane / SASL write semantics: an int dataref ('i' in drefs.json) stores the value truncated toward zero
// (requests_CORE_ENV.md ENV-1 asks the core to do this in set(); harmless to do it twice).
inline void put(D id, double v) {
  if ((int)id >= 0 && (int)id < D_COUNT && kD[id].type == 'i' && v == v) v = std::trunc(v);
  set(id, v);
}
inline double sign(double x) { return x >= 0 ? 1 : -1; }   // xp154 main.lua sign() (0 -> 1, NaN -> -1)
inline double fmax2(double a, double b) { return a > b ? a : (a < b ? b : (b == b ? a : b)); }
inline double clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Deterministic stand-in for LuaJIT math.random (one stream per xp154 module, seeded from the module name so the desktop
// oracle can replay the same numbers). MINSTD, all arithmetic exact in doubles. Call semantics = LuaJIT:
//   random() -> [0,1); random(m) -> floor(r*m)+1; random(m,n) -> floor(r*(n-m+1))+m (m, n may be non-integers).
// Sequence every call explicitly in C++ (operand evaluation order is unspecified).
struct Rng {
  double s = 1;
  void seed(const char *name) {
    double h = 7;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++) h = std::fmod(h * 31 + *p, 2147483647.0);
    s = h == 0 ? 1 : h;
  }
  double r() { s = std::fmod(s * 48271.0, 2147483647.0); return s / 2147483647.0; }
  double rnd() { return r(); }
  double rnd(double m) { return std::floor(r() * m) + 1; }
  double rnd(double m, double n) { return std::floor(r() * (n - m + 1)) + m; }
};

}}  // namespace t154::env

namespace t154 { namespace env {
// X-Plane int sim datarefs (failures rel_*, ice/*_heat_on*, actuators) store truncated values like the custom ones.
inline void sim_puti(const char *name, double v, int idx = -1) { sim_set(name, v == v ? std::trunc(v) : v, idx); }
}}  // namespace t154::env
