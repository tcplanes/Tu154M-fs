// Tu-154M native, XTLUA stream: script registry, boot callouts, timers, SIM_PERIOD (see xt.h).
#include "xt.h"

namespace t154 {
namespace xt {

static const int MAXS = 32;
static Script gS[MAXS];
static int gN = 0;
static double gSp = 1.0 / 30, gNow = 0;

void add_script(const Script &s) {
  if (gN >= MAXS) return;
  // keep loader order (pos ascending) whatever the static-init order of the .cpp files
  int i = gN++;
  while (i > 0 && gS[i - 1].pos > s.pos) { gS[i] = gS[i - 1]; i--; }
  gS[i] = s;
}
static uint32_t gRng = 0x9E3779B9u;
static uint32_t rng() { gRng ^= gRng << 13; gRng ^= gRng >> 17; gRng ^= gRng << 5; return gRng; }
double lrand01() { return (rng() >> 8) * (1.0 / 16777216.0); }
int lrand(int m, int n) { return n < m ? m : m + (int)(lrand01() * (n - m + 1)); }
double sp() { return gSp; }
double now() { return gNow; }

// ---- timers (host xtlua_host.lua: due timers run at the start of the XTLua frame) --------------------------------
struct Timer { TimerFn f; bool on; double next, rep; };
static const int MAXT = 64;
static Timer gT[MAXT];
static int gNT = 0;
static Timer *timer(TimerFn f) {
  for (int i = 0; i < gNT; i++) if (gT[i].f == f) return &gT[i];
  if (gNT >= MAXT) return nullptr;
  gT[gNT] = {f, false, 0, -1};
  return &gT[gNT++];
}
void run_after_time(TimerFn f, double delay) { Timer *t = timer(f); if (t) { t->on = true; t->next = gNow + delay; t->rep = -1; } }
void run_at_interval(TimerFn f, double interval) { Timer *t = timer(f); if (t) { t->on = true; t->next = gNow + interval; t->rep = interval; } }
void stop_timer(TimerFn f) { Timer *t = timer(f); if (t) t->on = false; }
bool is_timer_scheduled(TimerFn f) { for (int i = 0; i < gNT; i++) if (gT[i].f == f) return gT[i].on; return false; }

// ---- commands (XTLua create_command handler(phase, duration)) ------------------------------------------------------
struct XCmdRec { XCmd fn; double t0; };
static const int MAXC = 256;   // XTLua commands registered by the ports (about 150)
static XCmdRec gC[MAXC];
static int gNC = 0;
static void xtramp(Phase ph, void *ud) {
  XCmdRec *r = (XCmdRec *)ud;
  if (ph == BEGIN) r->t0 = gNow;
  r->fn((int)ph, gNow - r->t0);
}
static XCmdRec *xrec(XCmd fn) { if (gNC >= MAXC) return nullptr; gC[gNC] = {fn, 0}; return &gC[gNC++]; }
void xcmd(C id, XCmd fn) { if (XCmdRec *r = xrec(fn)) on_command(id, xtramp, r); }
void xcmd_name(const char *name, XCmd fn) { if (XCmdRec *r = xrec(fn)) on_command_name(name, xtramp, r); }

// ---- systems -------------------------------------------------------------------------------------------------------
// xt_frame (500): SIM_PERIOD / sim time, then the due timers. Each script's after_physics runs as its own system at
// 500 + pos (after the timers, in loader order). xt_boot (599): aircraft_load then flight_start of every script, after
// all chunks ran (script inits at 500 + pos).
static void frame_update() {
  double dt = frame_dt();
  if (dt > 0) gSp = dt;
  gNow += dt;
  for (int i = 0; i < gNT; i++) {
    Timer &t = gT[i];
    if (t.on && gNow >= t.next) {
      if (t.rep > 0) {
        t.next += t.rep;
        if (t.next < gNow) t.next = gNow + t.rep;
      } else t.on = false;
      t.f();
    }
  }
}
static void boot_init() {
  for (int i = 0; i < gN; i++) if (gS[i].aircraft_load) gS[i].aircraft_load();
  for (int i = 0; i < gN; i++) if (gS[i].flight_start) gS[i].flight_start();
}
static void noop() {}
T154_SYSTEM(xt_frame, 500, nullptr, frame_update)
T154_SYSTEM(xt_boot, 599, boot_init, noop)

// per-script systems: slot K = the K-th script in loader order (orders 501..)
static void chunk_i(int i) { if (i < gN && gS[i].chunk) gS[i].chunk(); }
static void after_i(int i) { if (i < gN && gS[i].after_physics) gS[i].after_physics(); }
#define XT_SLOT(K) \
  static void ci##K() { chunk_i(K); } static void ai##K() { after_i(K); } \
  T154_SYSTEM(xt_s##K, 501 + K, ci##K, ai##K)
XT_SLOT(0) XT_SLOT(1) XT_SLOT(2) XT_SLOT(3) XT_SLOT(4) XT_SLOT(5) XT_SLOT(6) XT_SLOT(7) XT_SLOT(8) XT_SLOT(9)
XT_SLOT(10) XT_SLOT(11) XT_SLOT(12) XT_SLOT(13) XT_SLOT(14) XT_SLOT(15) XT_SLOT(16) XT_SLOT(17) XT_SLOT(18)
XT_SLOT(19) XT_SLOT(20) XT_SLOT(21)

}  // namespace xt
}  // namespace t154
