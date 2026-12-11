#pragma once
#include <cstdint>
#include <cstddef>
#include "../gen/drefs.gen.h"

namespace t154 {

double get(D id);
void set(D id, double v);
double geta(DA id, int i);
void seta(DA id, int i, double v);
const char *gets(DS id);
void sets(DS id, const char *s);
int dyn(const char *name, char type);

inline bool fail_off_edge(double &last, double level) { bool e = last > 0 && level <= 0; last = level; return e; }
inline void set_on_change(double &last, D id, double v) { if (v != last) { last = v; set(id, v); } }

double frame_dt();
double run_time();
bool sim_paused_held();

enum Phase { BEGIN = 0, CONTINUE = 1, END = 2 };
typedef void (*CmdFn)(Phase ph, void *ud);
void on_command(C id, CmdFn fn, void *ud = nullptr);
void on_sim_command(const char *xp_cmd, CmdFn fn, void *ud = nullptr);
void run_command(C id, Phase ph);
void run_sim_command(const char *xp_cmd, Phase ph);
void run_sim_default(const char *xp_cmd, Phase ph);
void on_command_name(const char *name, CmdFn fn, void *ud = nullptr);
void run_command_name(const char *name, Phase ph);

double sim(const char *xp_dref, int idx = -1);
void sim_set(const char *xp_dref, double v, int idx = -1);
void sim_set_force(const char *xp_dref, double v, int idx = -1);
typedef int SimH;
SimH sim_h(const char *xp_dref, int idx = -1);
double sim(SimH h);
void sim_set(SimH h, double v);
int sim_reset_prefix(const char *prefix);
const char *sim_str(const char *xp_dref);

int lvar_id(const char *name);
double lvar_get(int id);
void lvar_set(int id, double v);

typedef void (*FileDone)(const char *rel, const char *data, size_t len, void *ud);
void read_file(const char *rel, FileDone done, void *ud);

struct System {
  const char *name;
  int order;
  void (*init)();
  void (*update)();
};
void register_system(const System &s);
#define T154_SYSTEM(NAME, ORDER, INIT, UPDATE) \
  static struct NAME##_reg { NAME##_reg() { ::t154::register_system({#NAME, ORDER, INIT, UPDATE}); } } NAME##_reg_inst;

typedef unsigned long long GfxCtx;
struct GfxHooks {
  void (*init)(int gauge, GfxCtx ctx);
  void (*draw)(int gauge, GfxCtx ctx, void *draw_data);
  void (*kill)(int gauge, GfxCtx ctx);
  void (*mouse)(int gauge, GfxCtx ctx, float x, float y, unsigned flags);
};
void gfx_register(const GfxHooks *h);
const GfxHooks *gfx_hooks();

void log(const char *fmt, ...);
void crumb(const char *fmt, ...);

}
