// Tu-154M native: animated toggle switches and covers (guards). Port of xp154 Custom Module/switch_anim.lua.
//
// The cockpit model animates every switch / cover from swanim/<source dataref> (L:var T154X_swanim_...); the click
// spots and the aircraft logic keep using the real datarefs. Every swanim value follows its source with a realistic
// motion instead of jumping 0 -> 1:
//   toggle switch: pushed against its spring, snaps over centre and bounces on the stop (~80 ms)
//   cover opening: lifted by hand, eased in and out (0.5 s); closing: spring-loaded, accelerates and bounces (0.38 s)
// Guards (coupled covers only, list generated from switch_anim_list.lua): a cover closing over a switch in the wrong
// position pushes it home between PUSH_A and PUSH_B of the cover's travel; a switch clicked under a closed cover waits
// HOLD_UNDER_GUARD (the aircraft logic reverts it).
// Runs LAST in the frame (sees the final switch values of the frame), like main.lua.
#include <cmath>
#include <string>
#include "../../core/t154.h"
#include "swanim_list.gen.h"

namespace t154 { namespace swanim {

static const double SNAP_TIME = 3.0;          // s after load: everything snaps (saved state / situation load)
static const double PUSH_A = 0.20, PUSH_B = 0.70;
static const double HOLD_UNDER_GUARD = 0.25;
static const double T_SWITCH = 0.075;
static const double T_SWITCH_STEP = 0.035;
static const double T_COVER_OPEN = 0.50;
static const double T_COVER_CLOSE = 0.38;
static const double PI = 3.14159265358979323846;  // == Lua math.pi

struct State {
  int src = -1, dst = -1;
  bool has_cur = false;
  double cur = 0, from = 0, to = 0, t = 0, dur = 0, prog = 1, hold = 0;
  bool active = false;
  int push = -1;                                // index of the cover pushing this switch, -1 none
};
static State g_st[kCount];
static double g_elapsed = 0;

static double sw_profile(double p) {
  if (p < 0.45) { double q = p / 0.45; return 0.16 * q * q; }
  if (p < 0.80) { double q = (p - 0.45) / 0.35; return 0.16 + 0.90 * q * q; }
  double r = (p - 0.80) / 0.20;
  return 1 + 0.06 * (1 - r) * std::cos(r * PI * 1.5);
}
static double cover_open(double p) { return p * p * (3 - 2 * p); }
static double cover_close(double p) {
  if (p < 0.82) { double q = p / 0.82; return q * q; }
  double r = (p - 0.82) / 0.18;
  return 1 - 0.05 * std::sin(r * PI) * (1 - 0.5 * r);
}

static void start(int i, double tgt, double dur /* <0: none */) {
  State &e = g_st[i];
  double d = std::fabs(tgt - e.cur);
  e.from = e.cur; e.to = tgt; e.t = 0; e.active = true; e.prog = 0;
  if (dur >= 0) e.dur = dur;
  else if (kEntries[i].cap) e.dur = (tgt > e.cur) ? T_COVER_OPEN : T_COVER_CLOSE;
  else { double m = d < 3 ? d : 3; e.dur = T_SWITCH + T_SWITCH_STEP * (m - 1 > 0 ? m - 1 : 0); }
}

static void init() {
  g_elapsed = 0;
  std::string out;
  for (int i = 0; i < kCount; i++) {
    State &e = g_st[i];
    e = State();
    const Entry &k = kEntries[i];
    e.src = k.src_id >= 0 ? k.src_id : dyn(k.src, k.typ == 'f' || k.typ == 'd' ? 'f' : 'i');
    out = kPrefix; out += k.src;
    e.dst = dyn(out.c_str(), 'f');
    if (e.src < 0 || e.dst < 0) log("switch_anim: no id for %s (src %d dst %d)", k.src, e.src, e.dst);
  }
}

static void update() {
  double dt = frame_dt();
  if (!(dt > 0) || dt > 0.25) dt = 0.02;       // switch_anim.lua's own guard on the frame period
  g_elapsed += dt;
  const bool snap = g_elapsed < SNAP_TIME;

  for (int i = 0; i < kCount; i++) {
    State &e = g_st[i];
    if (e.src < 0) continue;                    // source never appeared: xp154 gives up quietly
    const double tgt = get((D)e.src);
    if (!e.has_cur || snap) {
      if (!e.has_cur || e.cur != tgt) { if (e.dst >= 0) set((D)e.dst, tgt); }
      e.has_cur = true; e.cur = tgt; e.to = tgt; e.active = false; e.prog = 1;
      continue;
    }
    if (tgt != e.to) {
      bool go = true;
      double dur = -1;
      int push = -1;
      const int gc = kEntries[i].guard_cap;
      if (gc >= 0 && g_st[gc].has_cur) {
        const State &c = g_st[gc];
        if (c.to < 0.5 && !c.active && std::fabs(tgt - kEntries[i].guard_safe) > 0.01) {
          e.hold += dt;                         // clicked under a closed cover: wait (the logic reverts it)
          go = e.hold >= HOLD_UNDER_GUARD;
        } else if (c.to < 0.5 && c.active) {
          if (c.prog < PUSH_B) push = gc;       // the closing cover drives the lever
          else dur = 0.05;                      // cover almost down already: quick flip
        }
      }
      if (go) {
        e.hold = 0;
        start(i, tgt, dur);
        e.push = push;
      }
    } else {
      e.hold = 0;
    }
    if (e.active && e.push >= 0) {
      const State &c = g_st[e.push];
      if (c.to >= 0.5) {
        e.push = -1;                            // cover lifted again mid-way: finish as a normal flip
        start(i, e.to, -1);
      } else {
        double q = (c.prog - PUSH_A) / (PUSH_B - PUSH_A);
        q = q < 0 ? 0 : (q > 1 ? 1 : q);
        double v = e.from + (e.to - e.from) * q * q * (3 - 2 * q);
        if (q >= 1 || !c.active) { v = e.to; e.active = false; e.push = -1; }
        e.cur = v;
        set((D)e.dst, v);
      }
    }
    if (e.active && e.push < 0) {
      e.t += dt;
      double p = e.t / e.dur; if (p > 1) p = 1;
      e.prog = p;
      double f;
      if (kEntries[i].cap) f = (e.to > e.from) ? cover_open(p) : cover_close(p);
      else f = sw_profile(p);
      double v = e.from + (e.to - e.from) * f;
      if (p >= 1) { v = e.to; e.active = false; }
      e.cur = v;
      set((D)e.dst, v);
    }
  }
}

}}  // namespace t154::swanim

T154_SYSTEM(switch_anim, 1000, ::t154::swanim::init, ::t154::swanim::update)
