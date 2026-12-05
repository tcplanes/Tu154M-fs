// Tu-154M native WASM - shared core API (owner: CORE session; other streams code against this header only).
// From-scratch C++ port of xp154 (X-Plane, read only). No Lua, no dataref bridge. See native/PLAN.md.
//
// State: every xp154 dataref has a compile-time id (src/gen/drefs.gen.h, native/tools/gen_drefs.js):
//   t154::D_<name>  scalar (double), t154::DA_<name> array slice, t154::DS_<name> string; t154::C_<name> command.
//   Names: "tu154b2/custom/" prefix dropped, non-alnum -> '_' (e.g. D_switchers_eng_bat1_on).
// Datarefs created by name concatenation in xp154 (74, see drefs.json "dynamic") get ids via dyn() at init.
// X-Plane sim/... datarefs are NOT state ids: read them through sim() (src/sim, MSFS A:vars, contract/sim_dref_map.json).
#pragma once
#include <cstdint>
#include <cstddef>
#include "../gen/drefs.gen.h"

namespace t154 {

// ---- scalar / array / string state ------------------------------------------------------------------------------
double get(D id);
void set(D id, double v);              // int datarefs (createGlobalPropertyi) store the value truncated toward 0 (X-Plane)
double geta(DA id, int i);             // i 0-based; out of range -> 0
void seta(DA id, int i, double v);
const char *gets(DS id);
void sets(DS id, const char *s);
int dyn(const char *name, char type);  // id for ANY dataref name ("name[i]" = array element); same storage as the L:var rows

// ---- time (SASL semantics: xp154 time_logic) ------------------------------------------------------------------------
double frame_dt();                     // this frame's dt (s), clamped like xp154 tu154b2/custom/time/frame_time
double run_time();                     // s since module start
bool sim_paused_held();               // 05/12: dt 0 for several ticks in a row (real pause, not a duplicate exe tick)

// ---- commands (xp154 createCommand / registerCommandHandler; cockpit T154C_* L:vars) ---------------------------------
enum Phase { BEGIN = 0, CONTINUE = 1, END = 2 };
typedef void (*CmdFn)(Phase ph, void *ud);
void on_command(C id, CmdFn fn, void *ud = nullptr);              // several handlers allowed, called in registration order
void on_sim_command(const char *xp_cmd, CmdFn fn, void *ud = nullptr);  // X-Plane sim/... commands the cockpit sends
void run_command(C id, Phase ph);                                 // xp154 commandOnce/Begin/End from code
void run_sim_command(const char *xp_cmd, Phase ph);               // sim/... command: native handlers, else its MSFS K: event
void run_sim_default(const char *xp_cmd, Phase ph);               // X-Plane's own action only (xp154 handler returned 1)
void on_command_name(const char *name, CmdFn fn, void *ud = nullptr);  // command without a C id (built in loops)
void run_command_name(const char *name, Phase ph);
// Click dispatch contract (CLICKS-3, confirmed): dref rows rw w/rw: cockpit L:var -> clamp [min,max] -> state, BEFORE the
// systems of that frame; momentary buttons: 1 on press, -77 (RELEASE_MARK) on release, press kept >= MINH frames;
// hold commands: 1 BEGIN / CONTINUE, -1 or 0 END (-1 cleared); once: count -> N x (BEGIN+END); kind=sim rows
// (L:T154W_*) -> sim_set on change. Write-only rows are published back when code changes their dataref.

// ---- X-Plane sim datarefs over MSFS (src/sim) ----------------------------------------------------------------------
double sim(const char *xp_dref, int idx = -1);                    // read; cached by the name's address (no allocation)
void sim_set(const char *xp_dref, double v, int idx = -1);        // write where MSFS allows (A:var set / K: event)
typedef int SimH;                                                 // handle bound at init: no lookup at all in update()
SimH sim_h(const char *xp_dref, int idx = -1);
double sim(SimH h);
void sim_set(SimH h, double v);
int sim_reset_prefix(const char *prefix);                          // every bound dref under prefix -> 0 (count reset)
const char *sim_str(const char *xp_dref);   // string sim datarefs: acf_livery_path, acf_tailnum ("" if unknown)

// ---- raw L:vars (names that are not datarefs: sound package, toolbar menu, touch) ----------------------------------
int lvar_id(const char *name);             // no "L:" prefix; call at init
double lvar_get(int id);
void lvar_set(int id, double v);

// ---- package files (async MSFS file API in the wasm; stdio in the desk twin) -------------------------------------------
// rel = path below html_ui/Pages/VCockpit/Instruments/TU154M/SASL/ (e.g. "nav/Custom Data/earth_fix.dat", "xp/rsbn.dat").
// done() is called exactly once, from a later frame (or at once in the desk); data = nullptr if missing. The buffer is
// freed after done() returns: copy what you keep. Private nav data: never log contents.
typedef void (*FileDone)(const char *rel, const char *data, size_t len, void *ud);
void read_file(const char *rel, FileDone done, void *ud);

// ---- systems (one per xp154 module, src/sys/...) ----------------------------------------------------------------------
// System order = modules/main.lua position x 10 (ANIM-2): time 10, sc_airdata 20, flap_aero 30, uns_logic 40,
// clicks reaction 5 (right after the adopt), main_panel 90 (components 91..99), overhead 100, animation 110,
// electric 120, lights 130, apu 140, engines 150, fuel 160, hydro 170, kskv 180, start 190, controls 200, fire 210,
// antiice 220, msrp 230, brakes 240, sounds 250, panels_2d 260, flight_card 270, efb 280, engine_study 290,
// cockpit_look 300, ..., xtlua scripts 500..599 (XTLua runs after SASL), switch_anim 1000 (last).
struct System {
  const char *name;
  int order;                           // modules/main.lua order (see PLAN.md); lower runs first
  void (*init)();
  void (*update)();                    // once per gauge frame
};
void register_system(const System &s);
#define T154_SYSTEM(NAME, ORDER, INIT, UPDATE) \
  static struct NAME##_reg { NAME##_reg() { ::t154::register_system({#NAME, ORDER, INIT, UPDATE}); } } NAME##_reg_inst;

// ---- drawing (GFX stream: one static GfxHooks, registered from a static ctor; ctx = FsContext, data = sGaugeDrawData*)
// gauge 0 = tu154_panel, 1 = tu154_efb.
// ctx is the 64-bit FsContext: NEVER pass it through a pointer (wasm32 void* = 32 bit). 05/12: the truncated context
// went into NVGparams.userPtr -> fsRenderCreate / Flush on a context id that is not ours -> sim crash on its threads.
typedef unsigned long long GfxCtx;
struct GfxHooks {
  void (*init)(int gauge, GfxCtx ctx);
  void (*draw)(int gauge, GfxCtx ctx, void *draw_data);
  void (*kill)(int gauge, GfxCtx ctx);
  void (*mouse)(int gauge, GfxCtx ctx, float x, float y, unsigned flags);
};
void gfx_register(const GfxHooks *h);
const GfxHooks *gfx_hooks();

// ---- logging -----------------------------------------------------------------------------------------------------
void log(const char *fmt, ...);
// crash trail (02/12): one short line into a ring of the last 64 steps, written + flushed at once to
// \work\native_crumb.txt in the sim (no-op on the desk). For coarse steps only (gauge callbacks, screens, resources).
void crumb(const char *fmt, ...);

}  // namespace t154
