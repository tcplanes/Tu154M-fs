#include <cmath>
#include "efb.h"
#include "../../core/core_int.h"

namespace t154 {
namespace efb {
namespace glink {

enum {
  BOARD, DEBOARD, REFUEL, DEPART, HOSE, FROZEN, BYPASS, PAX_B, PAX_B_TOT, PAX_D, PAX_D_TOT, CARGO_B, CARGO_D,
  T_EXIT1, T_EXIT2, T_SERV1, T_CARGO1, T_CARGO2,
  W_NUMPAX, W_PROG_REFUEL, W_DETECT_REFUEL, W_PARK, N_LV
};
static const char *const kName[N_LV] = {
  "FSDT_GSX_BOARDING_STATE", "FSDT_GSX_DEBOARDING_STATE", "FSDT_GSX_REFUELING_STATE", "FSDT_GSX_DEPARTURE_STATE",
  "FSDT_GSX_FUELHOSE_CONNECTED", "FSDT_VAR_Frozen", "FSDT_GSX_BYPASS_PIN",
  "FSDT_GSX_NUMPASSENGERS_BOARDING", "FSDT_GSX_NUMPASSENGERS_BOARDING_TOTAL",
  "FSDT_GSX_NUMPASSENGERS_DEBOARDING", "FSDT_GSX_NUMPASSENGERS_DEBOARDING_TOTAL",
  "FSDT_GSX_BOARDING_CARGO_PERCENT", "FSDT_GSX_DEBOARDING_CARGO_PERCENT",
  "FSDT_GSX_AIRCRAFT_EXIT_1_TOGGLE", "FSDT_GSX_AIRCRAFT_EXIT_2_TOGGLE", "FSDT_GSX_AIRCRAFT_SERVICE_1_TOGGLE",
  "FSDT_GSX_AIRCRAFT_CARGO_1_TOGGLE", "FSDT_GSX_AIRCRAFT_CARGO_2_TOGGLE",
  "FSDT_GSX_NUMPASSENGERS", "FSDT_GSX_SET_PROGRESS_REFUEL", "FSDT_GSX_SET_DETECT_CUST_REFUEL", "T154M_GND_PARK"};
static int id[N_LV];
static double v[N_LV];
enum { S_REQ = 4, S_RUN = 5, S_DONE = 6 };

static const int kTog[5] = {T_EXIT1, T_EXIT2, T_SERV1, T_CARGO1, T_CARGO2};
static const int kSlider[5] = {4, 5, 6, 2, 3};
static const D kDoor[5] = {D_anim_pax_door_1, D_anim_pax_door_2, D_anim_pax_door_3, D_anim_cargo_1, D_anim_cargo_2};

static double last_board, last_deboard, last_depart, tog_last[5];
static double plan_pax, snap_pax, snap_st[9], acc;
static bool active, ext_power, board_done, refuel_toast;
static int ext_av = -1, ext_unit = -1;

static void init() {
  for (int i = 0; i < N_LV; i++) { id[i] = lvar_id(kName[i]); v[i] = 0; }
  last_board = last_deboard = last_depart = 0;
  for (double &t : tog_last) t = 0;
  plan_pax = snap_pax = 0; acc = 0;
  active = ext_power = board_done = refuel_toast = false;
  ext_av = plat::avar_id("EXTERNAL POWER AVAILABLE");
  ext_unit = plat::unit_id("bool");
}

static double live_pax() {
  double p = 0;
  for (int i = 4; i < 9; i++) p += sim("sim/flightmodel/weight/m_stations", i);
  return std::floor(p / 75 + 0.5);
}

static void boarding(double st) {
  if (st == S_RUN && last_board != S_RUN) {
    plan_pax = lb_planned_pax();
    if (plan_pax > 0) { lb_load_stations(0, 0); log("ground link: boarding %.0f passengers (EFB plan)", plan_pax); }
    else log("ground link: boarding started, no passengers planned in the EFB (stations left as they are)");
  }
  if (st == S_RUN && plan_pax > 0) {
    const double n = std::fmax(v[PAX_B_TOT], v[PAX_B]);
    const double pf = std::fmin(1.0, n / plan_pax), cf = std::fmin(1.0, v[CARGO_B] / 100);
    static double lp = -1, lc = -1;
    if (std::fabs(pf - lp) > 1e-3 || std::fabs(cf - lc) > 1e-3) { lb_load_stations(pf, cf); lp = pf; lc = cf; }
  }
  if (st == S_DONE && last_board != S_DONE) {
    board_done = true;
    if (plan_pax > 0 || lb_planned_pax() > 0) { lb_load_stations(1, 1); log("ground link: boarding complete, planned load aboard"); }
  }
  last_board = st;
}

static void deboarding(double st) {
  if (st == S_RUN && last_deboard != S_RUN) {
    for (int i = 0; i < 9; i++) snap_st[i] = sim("sim/flightmodel/weight/m_stations", i);
    snap_pax = live_pax();
    log("ground link: deboarding %.0f passengers, holds %.0f / %.0f kg", snap_pax, snap_st[0], snap_st[1]);
  }
  if (st == S_RUN) {
    const double left = snap_pax > 0 ? std::fmax(0.0, 1 - std::fmax(v[PAX_D_TOT], v[PAX_D]) / snap_pax) : 0;
    const double cl = std::fmax(0.0, 1 - v[CARGO_D] / 100);
    static double ll = -1, lc = -1;
    if (std::fabs(left - ll) > 1e-3 || std::fabs(cl - lc) > 1e-3) {
      ll = left; lc = cl;
      sim_set("sim/flightmodel/weight/m_stations", std::floor(snap_st[0] * cl + 0.5), 0);
      sim_set("sim/flightmodel/weight/m_stations", std::floor(snap_st[1] * cl + 0.5), 1);
      for (int i = 4; i < 9; i++) sim_set("sim/flightmodel/weight/m_stations", std::floor(snap_st[i] / 75 * left + 0.5) * 75, i);
    }
  }
  if (st == S_DONE && last_deboard != S_DONE) {
    for (int i = 0; i < 9; i++) if (i != 2 && i != 3) sim_set("sim/flightmodel/weight/m_stations", 0, i);
    board_done = false;
    log("ground link: deboarding complete, cabin and holds empty");
  }
  last_deboard = st;
}

static void refuel(double dt) {
  if (v[HOSE] < 0.5 || v[REFUEL] != S_RUN) { refuel_toast = false; acc = 0; return; }
  double tgt[6], cur[6], need = 0;
  const double plan = lb_planned_tanks(tgt);
  for (int i = 0; i < 6; i++) { cur[i] = sim("sim/flightmodel/weight/m_fuel", i); need += std::fmax(0.0, tgt[i] - cur[i]); }
  if (!refuel_toast) {
    refuel_toast = true;
    char m[96];
    if (plan < 100) snprintf(m, sizeof m, "No fuel planned - set the fuel on the EFB Fuel page");
    else snprintf(m, sizeof m, "Refuelling to %.0f kg (EFB fuel plan)", plan);
    toast("Fuel", m, GL_g_fuel);
    log("ground link: hose connected, plan %.0f kg, %.0f kg to load", plan, need);
  }
  if (need < 1) return;
  acc += 35.0 * dt;
  if (acc < 5) return;
  const double step = std::fmin(acc, need);
  acc = 0;
  for (int i = 0; i < 6; i++) {
    const double d = std::fmax(0.0, tgt[i] - cur[i]);
    if (d > 0) sim_set("sim/flightmodel/weight/m_fuel", std::fmin(tgt[i], cur[i] + step * d / need), i);
  }
}

static void doors() {
  for (int k = 0; k < 5; k++) {
    const double t = v[kTog[k]];
    if (t > 0.5 && tog_last[k] <= 0.5) {
      const bool open = get(kDoor[k]) < 0.5;
      door_slider_set(kSlider[k], open ? 1 : 0);
      log("ground link: %s door %d (slider %d) on request", open ? "opening" : "closing", k, kSlider[k]);
    }
    tog_last[k] = t;
  }
}

static void update() {
  const double dt = get(D_time_frame_time);
  for (int i = 0; i < W_NUMPAX; i++) { double x = lvar_get(id[i]); v[i] = x == x ? x : 0; }
  const double park = (get(D_controll_parking_brake) > 0.5 || get(D_anim_gear_blocks) > 0.5) ? 1 : 0;
  if (park != v[W_PARK]) { v[W_PARK] = park; lvar_set(id[W_PARK], park); }

  const bool was = active;
  active = v[BOARD] != 0 || v[DEPART] != 0 || v[REFUEL] != 0 || v[DEBOARD] != 0;
  if (active && !was) log("ground link: ground-services add-on detected (boarding %.0f, departure %.0f)", v[BOARD], v[DEPART]);
  {
    static double t_ext = 0;
    t_ext += dt;
    if (t_ext > 1) { t_ext = 0; ext_power = active && ext_av >= 0 && plat::avar_get(ext_av, ext_unit, 1) > 0.5; }
  }
  if (!active) return;
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  const bool gnd = sim("sim/flightmodel/failures/onground_any") > 0.5;

  static double t_set = 10;
  t_set += dt;
  if (t_set > 5) {
    t_set = 0;
    lvar_set(id[W_PROG_REFUEL], -1);
    lvar_set(id[W_DETECT_REFUEL], 1);
    const double planned = lb_planned_pax(), live = live_pax();
    const double n = board_done ? live : (planned > 0 ? planned : live);
    if (n > 0) lvar_set(id[W_NUMPAX], n);
  }
  if (!gnd) { board_done = board_done || live_pax() > 0; return; }

  doors();
  boarding(v[BOARD]);
  deboarding(v[DEBOARD]);
  refuel(dt);

  const double dep = v[DEPART];
  if ((dep == S_RUN || v[FROZEN] > 0.5 || v[BYPASS] > 0.5) && get(D_anim_gear_blocks) > 0) {
    set(D_anim_gear_blocks, 0);
    log("ground link: chocks removed for the pushback (departure %.0f, frozen %.0f)", dep, v[FROZEN]);
  }
  last_depart = dep;
}

}

bool ground_link_ext_power() { return glink::ext_power; }

}
}

T154_SYSTEM(efb_ground_link, 286, ::t154::efb::glink::init, ::t154::efb::glink::update)
