#pragma once
#include "t154.h"
#include <cmath>

namespace t154 {
inline double adf_bcd32(double khz, bool alt) {
#ifdef T154_MSFS2020
  const bool khz4 = !alt;
#else
  const bool khz4 = alt;
#endif
  long long d = (long long)(khz * (khz4 ? 10000 : 1000) + 0.5), b = 0;
  for (int sh = 0; sh < 32 && d > 0; sh += 4) { b |= (d % 10) << sh; d /= 10; }
  return (double)b;
}

enum LvKind { LV_DREF, LV_CMD_HOLD, LV_CMD_ONCE, LV_SIM, LV_DEVICE };
enum { LV_R = 1, LV_W = 2 };
struct LvRow { int kind; int flags; const char *name; int idx; const char *lvar; double min, max; };
extern const LvRow kLv[];
extern const int kLvN;
struct SimRow {
  const char *name; int n, ib; double c; const char *fn;
  const char *rvar, *runit; double rk, ro;
  const char *wvar, *wunit; double wk, wo;
  const char *kev; double kk, ko;
  int kidx;
  int lo;
};
extern const SimRow kSim[];
extern const int kSimN;
struct SimCmd { const char *name, *k; double v; const char *ke; double ve; };
extern const SimCmd kSimCmd[];
extern const int kSimCmdN;
struct LiveryRow { const char *msfs, *name, *xp, *atc; int look; };
extern const LiveryRow kLivery[];
extern const int kLiveryN;

namespace plat {
int lvar_id(const char *name);
double lvar_get(int id);
void lvar_set(int id, double v);
int avar_id(const char *name);
int unit_id(const char *unit);
double avar_get(int id, int unit, int index);
void avar_set(int id, int unit, int index, double v);
void calc(const char *code);
double calc_num(const char *code);
const char *calc_str(const char *code);
void logmsg(const char *msg);
bool flag(const char *name);
bool crumbs_on();
void crumbmsg(const char *msg);
double camera_state();
void io_init();
void io_poll();
int evar_id(const char *name);
double evar_get(int id, int unit);
}

double *slot_of(const char *name, int idx);
void state_init();
void lv_init();
void lv_pull();
void lv_push();
extern void (*g_cmd_observer)(const char *name, Phase ph);
void cmd_frame();
bool cmd_known(const char *name);
void cmd_run_name(const char *name, Phase ph);
void sim_frame_begin();
typedef double (*SimGet)(int idx);
typedef void (*SimSet)(int idx, double v);
void sim_fn(const char *name, SimGet get, SimSet set = nullptr);
void sim_frame_end();
bool sim_paused_held();
bool efb_engine_cranking(int i);
bool start_panel_cranking(int i);
void start_light_request(int i, bool on, bool starved);
bool sim_paused();
void hw_throttle(int eng, double v);
void hw_throttle_step(int eng, double d);
void hw_throttle_key(int eng, double v);
bool hw_throttle_key_take();
void hw_reverse(int v);
void hw_throttle_cut();
void hw_brake(int side, double v);
void hw_brake_key(int side);
void hw_park(int v);
void hw_gear(int req);
struct Traffic { double lat, lon, alt_m, vs_fpm; };
void tcas_traffic(const Traffic *t, int n);
void sys_init_all();
void sys_update_all();
void time_frame(double dt);

void core_boot();
void core_frame(double dt);

}
