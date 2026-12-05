// Tu-154M native WASM, stream CLICKS: what every cockpit click changes, ported 1:1 from xp154 (X-Plane, read only).
// Owner: CLICKS session. Codes against src/core/t154.h only. Inventory: native/clicks/clicks.csv, status: native/status/CLICKS.md.
//
// Parts (each a port of the click-related logic of one xp154 module, file names say which):
//   cmd_*.cpp   custom command handlers the cockpit sends (T154C_* L:vars) + the sim/... commands it sends
//   sw_*.cpp    switch logic triggered by clicked datarefs: guards (cap closed -> switch forced), knob wraps,
//               press timers, gang switches; startup positions (init_values.gen.cpp)
// The cockpit -> dataref adopt itself (L:var write, clamp to ckpt_drefs.csv min/max) is CORE's dispatch.
#pragma once
#include "../../core/t154.h"

namespace t154 {
namespace clicks {

// ---- ids by xp154 name (resolved once at init) ---------------------------------------------------------------------
// Full xp154 dataref name ("tu154b2/custom/...", "sim/custom/..."): generated id when the generator knows it, otherwise a
// dyn() id (XTLua deferred_dataref datarefs, request CORE CLICKS-1). Never fails.
D dref(const char *name);
// Array dataref; DA_COUNT when unknown.
DA darr(const char *name);
// Array element by name: the generated slice when it is long enough, else the "name[i]" slot the core gives L:var rows
// past the generated size (gen_drefs sizes arrays created with a non-literal count as 1, request CORE CLICKS-5).
void arr_set(const char *name, int i, double v);
double arr_get(const char *name, int i);
// Command id; C_COUNT when the generator does not know the name (loop-built commands, request CORE CLICKS-1).
C cmd_id(const char *name);

// ---- command handlers -------------------------------------------------------------------------------------------
// XTLua create_command / SASL registerCommandHandler semantics: phase 0 begin, 1 continue (every frame while held),
// 2 end; duration = s since begin (XTLua `duration`).
typedef void (*Handler)(Phase ph, double duration, void *ud);
// Custom command: registered with on_command when the id exists, else by name with on_command_name.
void cmd(const char *name, Handler fn, void *ud = nullptr);
// X-Plane sim/... command the cockpit sends: handler registered with on_sim_command. A handler that does not consume
// the command (xp154 returns 1) forwards it itself with run_sim_command.
void simcmd(const char *xp_cmd, Handler fn, void *ud = nullptr);
// run a sim command as XTLua cmd:once() / SASL commandOnce
void sim_once(const char *xp_cmd);
// xp154 handler returned 1 (SASL pass-through): the X-Plane command runs too -> core run_sim_default (also recorded in
// pass_log for the tests).
void sim_pass(const char *xp_cmd, Phase ph);
int pass_log(const char *const **names, const Phase **phases);   // test: pass-throughs so far
void pass_log_clear();

// ---- inventory notes (test build dumps them into native/clicks/handlers.txt -> clicks.csv) ------------------------
// what: dataref / command name; how: handler kind (guard, wrap, timer, cmd, simcmd, init ...); xp154: file:line
void note(const char *what, const char *how, const char *xp154);
struct Note { const char *what, *how, *xp154; };
int notes(const Note **out);

// ---- parts -------------------------------------------------------------------------------------------------------
struct Part {
  const char *name;
  int order;                  // xp154 module order inside the clicks system (main.lua order); lower first
  void (*init)();
  void (*update)(double dt);  // dt = frame_dt()
};
void add_part(const Part &p);
#define CLICKS_PART(NAME, ORDER, INIT, UPDATE) \
  static struct NAME##_cpart { NAME##_cpart() { ::t154::clicks::add_part({#NAME, ORDER, INIT, UPDATE}); } } NAME##_cpart_inst;

// ---- small helpers (Lua semantics) -------------------------------------------------------------------------------
inline double gd(D id) { return get(id); }
inline bool on(D id) { return get(id) > 0; }
double lua_floor(double v);
double clampd(double v, double a, double b);
// shared cockpit role (tu154b2/crew/ismaster): 0 solo, 1 participant, 2 host
bool participant();

}  // namespace clicks
}  // namespace t154
