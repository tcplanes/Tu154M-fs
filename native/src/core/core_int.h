// Tu-154M native - core internals (CORE stream). Systems use t154.h only; the desktop twin (TEST stream) implements
// namespace plat with a mock (in-memory L:vars / A:vars / event log).
#pragma once
#include "t154.h"
#include <cmath>

namespace t154 {

// ---- generated tables (native/tools/gen_core.js) ------------------------------------------------------------------
enum LvKind { LV_DREF, LV_CMD_HOLD, LV_CMD_ONCE, LV_SIM, LV_DEVICE };
enum { LV_R = 1, LV_W = 2 };
struct LvRow { int kind; int flags; const char *name; int idx; const char *lvar; double min, max; };
extern const LvRow kLv[];
extern const int kLvN;
struct SimRow {
  const char *name; int n, ib; double c; const char *fn;
  const char *rvar, *runit; double rk, ro;     // read: xp = simvar * rk + ro   ({i} = index + ib)
  const char *wvar, *wunit; double wk, wo;     // write: simvar = xp * wk + wo
  const char *kev; double kk, ko;              // write by K: event value = xp * kk + ko
  int kidx;                                    // >0: indexed K: event "value idx (>K:2:EV)" (KOHLSMAN_SET copilot = 2)
  int lo;                                      // 1 = the native value stays authoritative from its first write on
};
extern const SimRow kSim[];
extern const int kSimN;
struct SimCmd { const char *name, *k; double v; const char *ke; double ve; };
extern const SimCmd kSimCmd[];
extern const int kSimCmdN;
struct LiveryRow { const char *msfs, *name, *xp, *atc; int look; };
extern const LiveryRow kLivery[];
extern const int kLiveryN;

// ---- platform (src/core/msfs.cpp in the wasm; mock in native/test/desk) ---------------------------------------------
namespace plat {
int lvar_id(const char *name);                 // register once, id >= 0
double lvar_get(int id);
void lvar_set(int id, double v);
int avar_id(const char *name);                 // < 0 = unknown SimVar
int unit_id(const char *unit);
double avar_get(int id, int unit, int index);  // index 0 = none
void avar_set(int id, int unit, int index, double v);
void calc(const char *code);                   // calculator code (K: events "(>K:...)")
const char *calc_str(const char *code);        // calculator code returning a string ("" if none); valid until the next call
void logmsg(const char *msg);                  // console + (sim, after boot) \work\native_log.txt, flushed
bool flag(const char *name);                   // \work\native_flags.txt contains the word (wasm bisect switches; false elsewhere)
bool crumbs_on();                              // crash trail active (sim, after boot)
void crumbmsg(const char *msg);                // one ring line of \work\native_crumb.txt, flushed
double camera_state();                        // A:CAMERA STATE (load gate)
void io_init();                                // wasm only (msfs_io.cpp): MSFS key hook + SimConnect traffic
void io_poll();
int evar_id(const char *name);                 // E: environment var (ZULU TIME ...), < 0 = unknown
double evar_get(int id, int unit);
}  // namespace plat

// ---- core modules --------------------------------------------------------------------------------------------------
double *slot_of(const char *name, int idx);    // dataref name (+ index) -> storage; unknown names get a dyn scalar
void state_init();
void lv_init();
void lv_pull();                                // cockpit L:vars -> datarefs, command phases (frame start)
void lv_push();                                // datarefs -> cockpit L:vars, changed values only (frame end)
extern void (*g_cmd_observer)(const char *name, Phase ph);   // TEST-2: sees every dispatch (test only)
void cmd_frame();                              // commands held by code: CONTINUE phase each frame
bool cmd_known(const char *name);
void cmd_run_name(const char *name, Phase ph);
void sim_frame_begin();
typedef double (*SimGet)(int idx);
typedef void (*SimSet)(int idx, double v);
void sim_fn(const char *name, SimGet get, SimSet set = nullptr);   // computed sim datarefs (map "fn"), src/sim
void sim_frame_end();                          // src/sim per-frame work after the systems (gear / engine light-off)
bool sim_paused_held();                        // dt 0 for several ticks (real pause, not a duplicate tick)
bool efb_engine_cranking(int i);                // EFB Ready light-off is holding engine i's starter (sim/fns.cpp)
void start_light_request(int i, bool on, bool starved);   // start panel light-off (sim/fns.cpp, 06/12)
bool sim_paused();                             // the sim delivered dt 0 this frame
// inputs from the platform (MSFS key events / SimConnect traffic; src/core/msfs_io.cpp) to src/sim
void hw_throttle(int eng, double v);           // eng -1 = all; 0..1 hardware lever
void hw_throttle_step(int eng, double d);
void hw_throttle_key(int eng, double v);       // discrete key (SET/CUT/FULL/10..90 %): takes the lever at once
bool hw_throttle_key_take();                   // rud_logic: a discrete throttle key arrived since the last call
void hw_reverse(int v);                        // MSFS reverse keys: -1 toggle, 0 stow, 1 deploy, 2 hold (fns.cpp)
void hw_throttle_cut();                        // THROTTLE_CUT: stow reversers + idle
void hw_brake(int side, double v);              // side -1 both, 0 left, 1 right; 0..1 pedal (watched key events)
void hw_brake_key(int side);                    // keyboard BRAKES* event: full pedal for 0.25 s
void hw_park(int v);                            // PARKING_BRAKES (-1 toggle) / PARKING_BRAKE_SET -> module parking lever
void hw_gear(int req);                         // 1 up, 2 down, 3 toggle (MSFS GEAR_UP / DOWN / TOGGLE)
struct Traffic { double lat, lon, alt_m, vs_fpm; };
void tcas_traffic(const Traffic *t, int n);    // complete set (own aircraft may be included)
void sys_init_all();
void sys_update_all();
void time_frame(double dt);

// whole frame (called by the gauge update once per sim frame after the load gate)
void core_boot();
void core_frame(double dt);

}  // namespace t154
