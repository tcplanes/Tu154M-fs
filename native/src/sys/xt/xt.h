// Tu-154M native, XTLUA stream: shared runtime for the C++ ports of xp154 plugins/xtlua scripts (T154.*).
// One .cpp per xp154 script. XTLua semantics kept:
//  - dataref writes through XTLuaSetNumber truncate on int datarefs (SASL createGlobalPropertyi) -> xs()
//  - SIM_PERIOD = this frame's dt (the last dt > 0 while paused) -> sp()
//  - callbacks: script chunks at boot (in loader order), then aircraft_load for all, then flight_start for all;
//    per frame: due timers first (all scripts), then after_physics of every script in loader order
//    (init/scripts folder order, then the worker scripts in plugins/xtlua/scripts).
//  - run_after_time / run_at_interval / stop_timer / is_timer_scheduled on sim time.
#pragma once
#include "../../core/t154.h"
#include <cmath>

namespace t154 {
namespace xt {

// loader positions (host xtlua_host.lua INIT_SCRIPTS then WORKER_SCRIPTS); system order = 500 + position
enum Pos {
  P_ARM406 = 1, P_BTWO, P_CONFIG_I, P_EGPWS, P_IPAD, P_KONTUR, P_RADIO, P_SYSTEMS, P_TCAS, P_UBS, P_VBE_CM,
  P_XSMOOTH_BLINK, P_ZMISC, P_ZMISC2, P_ZMISC3, P_ZSMOOTH_LIGHTS, P_ZWALK, P_ZZGND_TECH,
  P_W_CONFIG, P_W_IPAD_S, P_W_ZWALK
};

struct Script {
  const char *name;
  int pos;
  void (*chunk)();          // script body at load (locals, dataref defaults)
  void (*aircraft_load)();
  void (*flight_start)();
  void (*after_physics)();
};
void add_script(const Script &s);
#define T154_XT_SCRIPT(VAR, NAME, POS, CHUNK, LOAD, START, AFTER) \
  static struct VAR##_xreg { VAR##_xreg() { ::t154::xt::add_script({NAME, POS, CHUNK, LOAD, START, AFTER}); } } VAR##_xreg_inst;

// SIM_PERIOD
double sp();
// sim time (s), as XTLua timers see it
double now();

// XTLuaSetNumber: int datarefs truncate toward zero
inline void xs(D id, double v) {
  if ((int)id < (int)D_COUNT && kD[id].type == 'i') v = v >= 0 ? std::floor(v) : std::ceil(v);
  set(id, v);
}
inline double xg(D id) { return get(id); }
inline void xsa(DA id, int i, double v) {
  if (kDA[id].type == 'i') v = v >= 0 ? std::floor(v) : std::ceil(v);
  seta(id, i, v);
}
inline double xga(DA id, int i) { return geta(id, i); }

// id of a dataref without a compile-time id (e.g. tu154b2/crew/*); resolve in the chunk, never in after_physics
inline D xd(const char *name) { return (D)dyn(name, 'f'); }

// command handler with the XTLua signature (phase 0 begin / 1 continue / 2 end, duration s since begin)
typedef void (*XCmd)(int phase, double duration);
void xcmd(C id, XCmd fn);                 // custom command with a generated id
void xcmd_name(const char *name, XCmd fn);   // custom command without a generated id

// Lua truthiness helpers are not needed for numbers (every number is true in Lua): keep `if x then` as `if (true)`.

// timers (XTLua run_after_time / run_at_interval / stop_timer / is_timer_scheduled); key = the function
typedef void (*TimerFn)();
void run_after_time(TimerFn f, double delay);
void run_at_interval(TimerFn f, double interval);
void stop_timer(TimerFn f);
bool is_timer_scheduled(TimerFn f);

// Lua math.random(m, n) (integer in [m, n]) / math.random() ([0, 1)): own generator, so the sequence differs from
// X-Plane's C rand(); every use is a failure / jitter draw (documented in status/XTLUA.md)
int lrand(int m, int n);
double lrand01();

// Lua math helpers used by the scripts
inline double lmod(double a, double b) { return a - std::floor(a / b) * b; }   // Lua a % b
inline double lround(double x) { return std::floor(x + 0.5); }

}  // namespace xt
}  // namespace t154
