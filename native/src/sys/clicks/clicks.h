#pragma once
#include "../../core/t154.h"

namespace t154 {
namespace clicks {

D dref(const char *name);
DA darr(const char *name);
void arr_set(const char *name, int i, double v);
double arr_get(const char *name, int i);
C cmd_id(const char *name);

typedef void (*Handler)(Phase ph, double duration, void *ud);
void cmd(const char *name, Handler fn, void *ud = nullptr);
void simcmd(const char *xp_cmd, Handler fn, void *ud = nullptr);
void sim_once(const char *xp_cmd);
void sim_pass(const char *xp_cmd, Phase ph);
int pass_log(const char *const **names, const Phase **phases);
void pass_log_clear();

void note(const char *what, const char *how, const char *xp154);
struct Note { const char *what, *how, *xp154; };
int notes(const Note **out);

struct Part {
  const char *name;
  int order;
  void (*init)();
  void (*update)(double dt);
};
void add_part(const Part &p);
#define CLICKS_PART(NAME, ORDER, INIT, UPDATE) \
  static struct NAME##_cpart { NAME##_cpart() { ::t154::clicks::add_part({#NAME, ORDER, INIT, UPDATE}); } } NAME##_cpart_inst;

inline double gd(D id) { return get(id); }
inline bool on(D id) { return get(id) > 0; }
double lua_floor(double v);
double clampd(double v, double a, double b);
bool participant();

}
}
