// SND stream: xp154 defineProperty-style bindings for the src/sys/sounds and src/sys/misc ports.
//   DREF(var, "tu154b2/custom/...")   custom dataref (any name, also "name[i]"), bound by dyn() at init -> D id
//   SREF(var, "sim/...[i]")           X-Plane sim dataref, read through sim() once per frame (cached)
//   G(var) / SET(var, v)              xp154 get / set
// Bindings are registered by static constructors and resolved by bind_all() in the systems' init().
#pragma once
#include "snd_internal.h"
#include <string>

namespace t154 {
namespace snd {

struct DRefB { D id; bool ok; const char *name; DRefB *next; DRefB(const char *n); };
struct SRefB {
  std::string base; int idx; SimH h; bool bound; double v; unsigned stamp; SRefB *next;
  double zero_subst; bool has_subst;   // value used when the sim layer has no source (reads exactly 0)
  SRefB(const char *n);
};
void bind_all();                    // init: resolves every DREF (idempotent)
extern unsigned g_frame;            // bumped once per frame by the "snd_frame" system (order 1)
double sref_get(SRefB &r);
void sref_set(SRefB &r, double v);

inline double G(const DRefB &r) { return get(r.id); }
inline double G(SRefB &r) { return r.stamp == g_frame ? r.v : sref_get(r); }
inline void SET(const DRefB &r, double v) { set(r.id, v); }
inline void SET(SRefB &r, double v) { sref_set(r, v); }

#define DREF(var, name) static ::t154::snd::DRefB var(name)
#define SREF(var, name) static ::t154::snd::SRefB var(name)
#define LOG(...) ::t154::log(__VA_ARGS__)

inline double lua_mod(double a, double b) { return a - std::floor(a / b) * b; }

}  // namespace snd
}  // namespace t154
