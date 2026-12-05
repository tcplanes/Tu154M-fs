// Tu-154M native, stream SND (misc): ports of xp154 cockpit_look.lua, cabin_off.lua and avatar_kill.lua.
// In X-Plane these swap texture FILES inside the aircraft folder (beige cockpit set, cabin stand-in textures) and then
// reload the livery; avatar_kill reads CrewSC avatar datarefs. An MSFS package is read only and has no CrewSC, so
// what is ported is the state the model / EFB see:
//  - cockpit_look: tu154b2/custom/cockpit/look is PINNED to the livery, as in the Lua MSFS build (host/lua/host/livery.lua:
//    the beige textures come with the " [PL cockpit]" twin livery, the look cannot change without changing the livery).
//    The toggle command is accepted and ignored; look_switching stays 0. The CORE sets look from the livery (system
//    "livery", order 6, CORE SND-2 answer): this module never writes it.
//  - cabin_off: cabin/off + cabin/hidden (= off once applied), command cabin/off_toggle, cabin/switching 0; the "mark"
//    file that keeps it across loads -> \work\looks.txt (read at 3 s like xp154's first update, written on change only).
//  - avatar_kill: avatar/kill/<look> = 1 (xp154 without CrewSC avatar datarefs: all figures killed; default already 1).
// Desk twin: the work file is used only with T154_SAVE_STATE=1 (reproducible test runs).
#include "../../core/t154.h"
#include "work_file.h"
#include <cstdio>
#include <cstdlib>

namespace t154 {
namespace misc {
namespace looks {
static bool started = false;
static double st_off = -1;
static FILE *open_work(const char *mode) { return open_work_file("looks.txt", mode); }
static void save() {
  FILE *f = open_work("w");
  if (!f) return;
  fprintf(f, "cabin_off=%d\n", (int)get(D_cabin_off));
  fclose(f);
}
static void load() {
  FILE *f = open_work("r");
  if (!f) return;
  int b = 0;
  if (fscanf(f, "cabin_off=%d", &b) == 1) { set(D_cabin_off, b ? 1 : 0); set(D_cabin_hidden, b ? 1 : 0); }
  fclose(f);
}
static void look_toggle(Phase, void *) {}   // pinned to the livery (see above)
static void cabin_toggle(Phase ph, void *) { if (ph == BEGIN) set(D_cabin_off, 1 - get(D_cabin_off)); }

static void init() {
  on_command(C_cockpit_look_toggle, look_toggle);
  on_command(C_cabin_off_toggle, cabin_toggle);
  const char *names[4] = {"moustache-sweater", "beard-sweater", "moustache-shirt", "beard-shirt"};
  char buf[96];
  for (int i = 0; i < 4; i++) {
    snprintf(buf, sizeof buf, "tu154b2/custom/avatar/kill/%s", names[i]);
    set((D)dyn(buf, 'i'), 1);
  }
  set(D_cockpit_look_switching, 0); set(D_cabin_switching, 0);
  started = false;
}
static void update() {
  if (!started) {
    if (run_time() < 3) return;
    started = true;
    load();
    st_off = get(D_cabin_off);
    return;
  }
  double off = get(D_cabin_off);
  if (off != st_off) { set(D_cabin_hidden, off); st_off = off; save(); }
}
}  // namespace looks
}  // namespace misc
}  // namespace t154

static void cockpit_look_init() { t154::misc::looks::init(); }
static void cockpit_look_update() { t154::misc::looks::update(); }
T154_SYSTEM(cockpit_look, 300, cockpit_look_init, cockpit_look_update)
