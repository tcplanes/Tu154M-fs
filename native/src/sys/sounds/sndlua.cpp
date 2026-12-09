#include "sndlua.h"
#include <cstring>
#include <cstdlib>

namespace t154 {
namespace snd {

static DRefB *gD = nullptr;
static SRefB *gS = nullptr;
unsigned g_frame = 1;

DRefB::DRefB(const char *n) : id((D)0), ok(false), name(n), next(gD) { gD = this; }
SRefB::SRefB(const char *n) : idx(-1), h(0), bound(false), v(0), stamp(0), next(gS) {
  const char *b = std::strchr(n, '[');
  if (b) { base.assign(n, b - n); idx = std::atoi(b + 1); } else base = n;
  zero_subst = 0; has_subst = false;
  if (base == "sim/aircraft/view/acf_peX") { zero_subst = -0.491; has_subst = true; }
  else if (base == "sim/aircraft/view/acf_peY") { zero_subst = 0.427; has_subst = true; }
  else if (base == "sim/aircraft/view/acf_peZ") { zero_subst = -21.761; has_subst = true; }
  gS = this;
}

void bind_all() {
  for (DRefB *r = gD; r; r = r->next) if (!r->ok) { r->id = (D)dyn(r->name, 'f'); r->ok = true; }
  for (SRefB *r = gS; r; r = r->next) { if (!r->bound) { r->h = sim_h(r->base.c_str(), r->idx); r->bound = true; } r->stamp = 0; }
}

double sref_get(SRefB &r) {
  r.v = r.bound ? sim(r.h) : sim(r.base.c_str(), r.idx);
  if (r.has_subst && r.v == 0) r.v = r.zero_subst;
  r.stamp = g_frame;
  return r.v;
}
void sref_set(SRefB &r, double v) { if (r.bound) sim_set(r.h, v); else sim_set(r.base.c_str(), v, r.idx); r.v = v; r.stamp = g_frame; }

static unsigned gRnd = 0x9E3779B9u;
static unsigned rnd() { gRnd ^= gRnd << 13; gRnd ^= gRnd >> 17; gRnd ^= gRnd << 5; return gRnd; }
double lua_random() { return (rnd() >> 8) * (1.0 / 16777216.0); }
int lua_random(int lo, int hi) { if (hi < lo) return lo; return lo + (int)(rnd() % (unsigned)(hi - lo + 1)); }

static void frame_init() { bind_all(); }
static void frame_update() { g_frame++; }

}
}

static void snd_frame_init() { t154::snd::frame_init(); }
static void snd_frame_update() { t154::snd::frame_update(); }
T154_SYSTEM(snd_frame, 1, snd_frame_init, snd_frame_update)
