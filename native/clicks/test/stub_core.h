// Tu-154M native, CLICKS desktop tests: control of the stand-in core (stub_core.cpp).
#pragma once
#include "../../src/core/t154.h"

namespace stub {
void boot();                                          // state defaults + every system's init (order)
void frame(double dt = 0.02);                         // held commands CONTINUE, then systems
void frames(int n, double dt = 0.02);
double val(const char *name, int idx = -1);           // dataref by full tu154 name (static or dyn id / array element)
void put(const char *name, double v, int idx = -1);   // set state directly (preconditions)
// cockpit click on a dataref row (adopt + clamp; nan = no limit)
void click(const char *name, double v, double mn, double mx, int idx = -1);
bool cmd_handled(const char *name);                   // handler registered by C id / on_sim_command
void press(const char *name);                         // cockpit command: BEGIN, then CONTINUE each frame
void release(const char *name);                       // END
void once(const char *name);                          // BEGIN + END in one frame (cmd_mode once)
void sim_put(const char *xp, double v, int idx = -1);
double sim_get(const char *xp, int idx = -1);
int simcmd_count(const char *name, int phase = -1);   // sim commands sent without a native handler
void logs_clear();
void verbose(bool on);
}  // namespace stub
