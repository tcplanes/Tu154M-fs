#pragma once
#include "../../core/t154.h"
#include <cmath>

namespace t154 {
namespace xt {

enum Pos {
  P_ARM406 = 1, P_BTWO, P_CONFIG_I, P_EGPWS, P_IPAD, P_KONTUR, P_RADIO, P_SYSTEMS, P_TCAS, P_UBS, P_VBE_CM,
  P_XSMOOTH_BLINK, P_ZMISC, P_ZMISC2, P_ZMISC3, P_ZSMOOTH_LIGHTS, P_ZWALK, P_ZZGND_TECH,
  P_W_CONFIG, P_W_IPAD_S, P_W_ZWALK
};

struct Script {
  const char *name;
  int pos;
  void (*chunk)();
  void (*aircraft_load)();
  void (*flight_start)();
  void (*after_physics)();
};
void add_script(const Script &s);
#define T154_XT_SCRIPT(VAR, NAME, POS, CHUNK, LOAD, START, AFTER) \
  static struct VAR##_xreg { VAR##_xreg() { ::t154::xt::add_script({NAME, POS, CHUNK, LOAD, START, AFTER}); } } VAR##_xreg_inst;

double sp();
double now();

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

inline D xd(const char *name) { return (D)dyn(name, 'f'); }

typedef void (*XCmd)(int phase, double duration);
void xcmd(C id, XCmd fn);
void xcmd_name(const char *name, XCmd fn);

typedef void (*TimerFn)();
void run_after_time(TimerFn f, double delay);
void run_at_interval(TimerFn f, double interval);
void stop_timer(TimerFn f);
bool is_timer_scheduled(TimerFn f);

int lrand(int m, int n);
double lrand01();

inline double lmod(double a, double b) { return a - std::floor(a / b) * b; }
inline double lround(double x) { return std::floor(x + 0.5); }

}
}
