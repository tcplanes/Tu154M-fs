#include "../../core/t154.h"
#include <cmath>

namespace t154 {
namespace misc {
namespace radio_msfs {

static const char *COM_F[2] = {"sim/cockpit2/radios/actuators/com1_frequency_hz_833",
                               "sim/cockpit2/radios/actuators/com2_frequency_hz_833"};
static const char *NAV_F[2] = {"sim/cockpit2/radios/actuators/nav1_frequency_hz", "sim/cockpit2/radios/actuators/nav2_frequency_hz"};

struct Cmd { const char *name; unsigned char kind, unit; signed char dir; };
static const Cmd CMDS[] = {
  {"sim/radios/actv_com1_fine_up_833", 0, 0, 1},    {"sim/radios/actv_com1_fine_down_833", 0, 0, -1},
  {"sim/radios/actv_com1_fine_up", 0, 0, 1},        {"sim/radios/actv_com1_fine_down", 0, 0, -1},
  {"sim/radios/actv_com1_coarse_up_833", 1, 0, 1},  {"sim/radios/actv_com1_coarse_down_833", 1, 0, -1},
  {"sim/radios/actv_com1_coarse_up", 1, 0, 1},      {"sim/radios/actv_com1_coarse_down", 1, 0, -1},
  {"sim/radios/actv_com2_fine_up_833", 0, 1, 1},    {"sim/radios/actv_com2_fine_down_833", 0, 1, -1},
  {"sim/radios/actv_com2_fine_up", 0, 1, 1},        {"sim/radios/actv_com2_fine_down", 0, 1, -1},
  {"sim/radios/actv_com2_coarse_up_833", 1, 1, 1},  {"sim/radios/actv_com2_coarse_down_833", 1, 1, -1},
  {"sim/radios/actv_com2_coarse_up", 1, 1, 1},      {"sim/radios/actv_com2_coarse_down", 1, 1, -1},
  {"sim/radios/actv_nav1_fine_up", 2, 0, 1},        {"sim/radios/actv_nav1_fine_down", 2, 0, -1},
  {"sim/radios/actv_nav1_coarse_up", 3, 0, 1},      {"sim/radios/actv_nav1_coarse_down", 3, 0, -1},
  {"sim/radios/actv_nav2_fine_up", 2, 1, 1},        {"sim/radios/actv_nav2_fine_down", 2, 1, -1},
  {"sim/radios/actv_nav2_coarse_up", 3, 1, 1},      {"sim/radios/actv_nav2_coarse_down", 3, 1, -1},
};

static double wrap(double v, double lo, double hi) {
  double n = hi - lo + 1;
  while (v > hi) v -= n;
  while (v < lo) v += n;
  return v;
}

static const double NAME_OFF[4] = {0, 5, 10, 15}, REAL_OFF[4] = {0, 0, 25.0 / 3, 50.0 / 3};
static double last_name[2] = {0, 0};
double com_real(double name_khz) {
  double base = std::floor(name_khz / 25 + 1e-9) * 25, o = name_khz - base;
  int k = o < 2.5 ? 0 : o < 7.5 ? 1 : o < 12.5 ? 2 : 3;
  return base + REAL_OFF[k];
}
double com_name(double real_khz, double hint_name) {
  double base = std::floor(real_khz / 25 + 0.002) * 25, o = real_khz - base;
  for (int k = 0; k < 4; k++) if (std::fabs(o - NAME_OFF[k]) < 0.05) return base + NAME_OFF[k];
  if (hint_name > 0 && std::fabs(com_real(hint_name) - real_khz) < 0.5) return hint_name;
  for (int k = 0; k < 4; k++) if (std::fabs(o - NAME_OFF[k]) < 1e-3 && k < 2) return base + NAME_OFF[k];
  if (std::fabs(o - REAL_OFF[2]) < 1) return base + 10;
  if (std::fabs(o - REAL_OFF[3]) < 1) return base + 15;
  for (int k = 0; k < 4; k++) if (std::fabs(o - NAME_OFF[k]) < 1e-3) return base + NAME_OFF[k];
  return base;
}
double com_name_unit(int unit, double real_khz) { return com_name(real_khz, last_name[unit ? 1 : 0]); }
void com_tuned(int unit, double name_khz) { last_name[unit ? 1 : 0] = name_khz; }

double com_step(double khz, int kind, int dir) {
  double mhz = std::floor(khz / 1000 + 1e-9), frac = khz - mhz * 1000;
  if (kind == 0) {
    double b = std::floor(frac / 25 + 1e-9), o = frac - b * 25;
    int k = o < 2.5 ? 0 : o < 7.5 ? 1 : o < 12.5 ? 2 : 3;
    int ch = (int)wrap(b * 4 + k + dir, 0, 159);
    frac = std::floor(ch / 4.0) * 25 + NAME_OFF[ch % 4];
  } else {
    mhz = wrap(mhz + dir, 118, 136);
  }
  if (mhz < 118 || mhz > 136) mhz = mhz < 118 ? 118 : 136;
  return mhz * 1000 + frac;
}
double nav_step(double f10k, int kind, int dir) {
  double mhz = std::floor(f10k / 100 + 1e-9), frac = f10k - mhz * 100;
  if (kind == 2) frac = wrap(std::floor(frac / 5 + 1e-9) + dir, 0, 19) * 5;
  else mhz = wrap(mhz + dir, 108, 117);
  if (mhz < 108 || mhz > 117) mhz = mhz < 108 ? 108 : 117;
  return mhz * 100 + frac;
}

struct Pending { double v = 0, t = -10; };
static Pending pend[4];
static double cur(const char *name, Pending &p, int com_unit = -1) {
  double v = sim(name);
  if (com_unit >= 0) v = com_name_unit(com_unit, v);
  if (run_time() - p.t < 0.6 && std::fabs(v - p.v) > 1e-6) v = p.v;
  return v;
}
static void put(const char *name, Pending &p, double v) { sim_set_force(name, v); p.v = v; p.t = run_time(); }

static void on_cmd(Phase ph, void *ud) {
  if (ph != BEGIN) return;
  const Cmd &c = *(const Cmd *)ud;
  if (c.kind < 2) {
    Pending &p = pend[c.unit];
    double k = cur(COM_F[c.unit], p, c.unit);
    if (k < 118000 || k > 136999) k = 118000;
    double n = com_step(k, c.kind, c.dir);
    last_name[c.unit] = n;
    sim_set_force(COM_F[c.unit], n); p.v = n; p.t = run_time();
  } else {
    Pending &p = pend[2 + c.unit];
    double f = cur(NAV_F[c.unit], p);
    if (f < 10800 || f > 11795) f = 10800;
    put(NAV_F[c.unit], p, nav_step(f, c.kind, c.dir));
  }
}

static SimH h_sp[2];
static double sp_t[2] = {-10, -10}, sp_v[2] = {2, 2};
static SimH h_av_new, h_av_old, h_sel1, h_sel2, h_panel, h_rx1, h_rx2, h_tx;

static void init() {
  for (const Cmd &c : CMDS) on_sim_command(c.name, on_cmd, (void *)&c);
  h_av_new = sim_h("sim/cockpit2/switches/avionics_power_on");
  h_av_old = sim_h("sim/cockpit/electrical/avionics_on");
  h_sel1 = sim_h("sim/cockpit2/radios/actuators/audio_selection_com1");
  h_sel2 = sim_h("sim/cockpit2/radios/actuators/audio_selection_com2");
  h_panel = sim_h("sim/cockpit/switches/audio_panel_out");
  h_rx1 = sim_h("msfs/com1_receive");
  h_rx2 = sim_h("msfs/com2_receive");
  h_tx = sim_h("msfs/pilot_transmitter");
  h_sp[0] = sim_h("msfs/com1_spacing");
  h_sp[1] = sim_h("msfs/com2_spacing");
}

static void update() {
  sim_set(h_av_old, sim(h_av_new) > 0.5 ? 1 : 0);
  for (int i = 0; i < 2; i++)
    if (run_time() > 5 && sim(h_sp[i]) < 0.5 && run_time() - sp_t[i] > 3) {
      sp_v[i] = sp_v[i] == 1 ? 2 : 1; sim_set(h_sp[i], sp_v[i]); sp_t[i] = run_time();
    }
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  sim_set(h_rx1, sim(h_sel1) > 0.5 ? 1 : 0);
  sim_set(h_rx2, sim(h_sel2) > 0.5 ? 1 : 0);
  double p = sim(h_panel);
  if (p == 6) sim_set(h_tx, 0);
  else if (p == 7) sim_set(h_tx, 1);
}

}
}
}

static void radio_msfs_init() { t154::misc::radio_msfs::init(); }
static void radio_msfs_update() { t154::misc::radio_msfs::update(); }
T154_SYSTEM(radio_msfs, 990, radio_msfs_init, radio_msfs_update)
