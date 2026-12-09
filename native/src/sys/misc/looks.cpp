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
static void look_toggle(Phase, void *) {}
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
}
}
}

static void cockpit_look_init() { t154::misc::looks::init(); }
static void cockpit_look_update() { t154::misc::looks::update(); }
T154_SYSTEM(cockpit_look, 300, cockpit_look_init, cockpit_look_update)
