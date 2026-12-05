// Tu-154M native: port of xp154 Custom Module/controls/landing_gears.lua (component 6 of `controls`).
// Three-position gear lever -> gear legs moved by HS1 (normal), HS3 (gears_ext_3GS) or the emergency extension (HS2),
// with g-load / airspeed terms, up / down locks, retraction lock on the ground, failures (collapse, wing separation).
// Gear up / down / toggle commands (consumed). The positions are written to sim/aircraft/parts/acf_gear_deploy[0..2]
// (sim map fn gear_deploy) and the sim gear handle datarefs.
// Gear lock / handle sounds through the SND API. sim/time/total_flight_time_sec = core run_time() (its map row is fn run_time).
#include "../../core/t154.h"
#include "../sounds/snd.h"
#include "af_util.h"

namespace t154 { namespace landing_gears {
using namespace af;

static const char *GEAR = "sim/aircraft/parts/acf_gear_deploy";
static const char *H1 = "sim/cockpit/switches/gear_handle_status";
static const char *H2 = "sim/cockpit2/controls/gear_handle_down";

static bool lock1, lock2, lock3;
static int s_lock, s_handle;
static double lever_last;
static bool lock1_last;
static double pos1, pos2, pos3, pos1_last, pos2_last, pos3_last;
static const double GEAR_SPEED_FRONT = 0.039, GEAR_SPEED_LEFT = 0.039, GEAR_SPEED_RIGHT = 0.039;
static const double G_coef_front = 0.08, G_coef_main = 0.08, A_coef_front = 0.000025, A_coef_main = 0.00003;

static void handles(double v) { sim_set(H1, v); sim_set(H2, v); }

static void init() {
  s_lock = snd::load("Custom Sounds/gear_lock.wav");
  s_handle = snd::load("Custom Sounds/geal_lvr_L.wav");
  sim_set(GEAR, 1, 0);
  sim_set(GEAR, 1, 1);
  sim_set(GEAR, 1, 2);
  on_sim_command("sim/flight_controls/landing_gear_up", [](Phase ph, void *) {
    if (ph != BEGIN) return;
    if (get(D_controll_gear_lever) > -1) set(D_controll_gear_lever, get(D_controll_gear_lever) - 1);
    handles(0);
  });
  on_sim_command("sim/flight_controls/landing_gear_down", [](Phase ph, void *) {
    if (ph != BEGIN) return;
    if (get(D_controll_gear_lever) < 1) set(D_controll_gear_lever, get(D_controll_gear_lever) + 1);
    handles(1);
  });
  on_sim_command("sim/flight_controls/landing_gear_toggle", [](Phase ph, void *) {
    if (ph != BEGIN) return;
    double a = get(D_controll_gear_lever);
    if (a != 0) {
      if (a == 1) handles(1);
      else if (a == -1) handles(0);
      a = 0;
    } else {
      if (sim(GEAR, 0) > 0.7) { a = -1; handles(0); }
      else if (sim(GEAR, 0) < 0.3) { a = 1; handles(1); }
    }
    set(D_controll_gear_lever, a);
  });
  lock1 = lock2 = lock3 = true;
  pos1_last = sim(GEAR, 0); pos2_last = sim(GEAR, 1); pos3_last = sim(GEAR, 2);
  pos1 = pos1_last; pos2 = pos2_last; pos3 = pos3_last;
  if (pos1 < 0.5) { pos1 = 0; lock1 = true; }
  if (pos2 < 0.5) { pos2 = 0; lock2 = true; }
  if (pos3 < 0.5) { pos3 = 0; lock3 = true; }
  if (pos1 > 0) pos1 = 1;
  if (pos2 > 0) pos2 = 1;
  if (pos3 > 0) pos3 = 1;
  lock1_last = lock1;
  lever_last = get(D_controll_gear_lever);
}

static double fail6(const char *n) { return b2i(sim(n) < 6); }

static void update() {
  if (run_time() < 5) {
    if (sim("sim/flightmodel/position/y_agl") < 50) pos1 = pos2 = pos3 = 1;
    else pos1 = pos2 = pos3 = 0;
  }
  const bool MASTER = get(D_tu154b2_crew_ismaster) != 1;
  const double passed = get(D_time_frame_time);
  if (!(passed > 0)) return;

  const double main_hydro = mind(get(D_hydro_gs_press_1) / 200, 1);
  const double main_hydro_2 = mind(get(D_hydro_gs_press_2) / 200, 1);
  const double aux_hydro = mind(get(D_hydro_gs_press_3) / 200, 1);
  const double power_L = b2i(get(D_elec_bus27_volt_left) > 13);
  const double power_R = b2i(get(D_elec_bus27_volt_right) > 13);
  const double ias = sim("sim/flightmodel/position/indicated_airspeed");
  const double IAS = ias * ias;
  const bool retract = sim("sim/flightmodel2/gear/tire_vertical_deflection_mtr", 1) < 0.01 || get(D_switchers_gears_retr_lock) != 0;
  const double gs_in_use = get(D_switchers_gears_ext_3GS);
  const double lever = get(D_controll_gear_lever) * b2i(sim("sim/operation/failures/rel_gear_act") != 6);
  const double emerg = get(D_controll_emerg_gear_ext);
  const double dirrection = lever * main_hydro * power_L * (1 - gs_in_use) * 2 + lever * aux_hydro * power_R * gs_in_use * 1.3 +
                            emerg * main_hydro_2 * 1.3;
  if (lever == -1) handles(0);
  else if (lever == 1) handles(1);
  if (lever != lever_last) snd::play(s_handle);
  lever_last = lever;
  const double gear_move = b2i(power_L * (1 - gs_in_use) == 1 || power_R * gs_in_use == 1);
  const double G = sim("sim/flightmodel2/misc/gforce_normal");
  const double PI = 3.14159265358979323846;

  if (!lock1 && retract) {
    pos1 = pos1_last + GEAR_SPEED_FRONT * (dirrection * fail6("sim/operation/failures/rel_lagear1") +
                                           G * (std::cos(PI * pos1_last / 4) + 0.2) * G_coef_front -
                                           IAS * std::sin(PI * pos1_last / 3) * A_coef_front) * passed * gear_move;
    if (pos1 < 0) { pos1 = 0; lock1 = true; }
    else if (pos1 > 1) { pos1 = 1; lock1 = true; }
  }
  // xp154 uses pos1_last (the nose leg) in the main-leg terms too (kept)
  if (!lock2 && retract) {
    pos2 = pos2_last + GEAR_SPEED_LEFT * (dirrection * fail6("sim/operation/failures/rel_lagear2") +
                                          G * (std::cos(PI * pos1_last / 5) + 0.3) * G_coef_main -
                                          IAS * std::sin(PI * pos1_last / 5) * A_coef_main) * passed * gear_move;
    if (pos2 < 0) { pos2 = 0; lock2 = true; }
    else if (pos2 > 1) { pos2 = 1; lock2 = true; }
  }
  if (!lock3 && retract) {
    pos3 = pos3_last + GEAR_SPEED_RIGHT * (dirrection * fail6("sim/operation/failures/rel_lagear3") +
                                           G * (std::cos(PI * pos1_last / 5) + 0.3) * G_coef_main -
                                           IAS * std::sin(PI * pos1_last / 5) * A_coef_main) * passed * gear_move;
    if (pos3 < 0) { pos3 = 0; lock3 = true; }
    else if (pos3 > 1) { pos3 = 1; lock3 = true; }
  }
  pos1 = maxd(0, mind(1, pos1));
  pos2 = maxd(0, mind(1, pos2));
  pos3 = maxd(0, mind(1, pos3));

  lock1 = (dirrection < 1 && pos1 == 0) || (dirrection > -1 && pos1 == 1);
  lock2 = (dirrection < 1 && pos2 == 0) || (dirrection > -1 && pos2 == 1);
  lock3 = (dirrection < 1 && pos3 == 0) || (dirrection > -1 && pos3 == 1);

  if (emerg == 1) {
    if (pos1 < 0.9) lock1 = false;
    if (pos2 < 0.9) lock2 = false;
    if (pos3 < 0.9) lock3 = false;
    if (pos1 > 0.99) { lock1 = true; pos1 = 1; }
    if (pos2 > 0.99) { lock2 = true; pos2 = 1; }
    if (pos3 > 0.99) { lock3 = true; pos3 = 1; }
  }

  // lock sound; the xp154 participant branch (0.3 s debounce) is CrewSC only, never a guest in MSFS
  if (MASTER && lock1_last != lock1) snd::play(s_lock);

  if (sim("sim/operation/failures/rel_collapse1") == 6) pos1 = 0.1;
  if (sim("sim/operation/failures/rel_collapse2") == 6) pos2 = 0.1;
  if (sim("sim/operation/failures/rel_collapse3") == 6) pos3 = 0.1;
  if (sim("sim/operation/failures/rel_wing1L") == 6) pos3 = 0;
  if (sim("sim/operation/failures/rel_wing1R") == 6) pos2 = 0;

  if (MASTER) {
    sim_set(GEAR, pos1, 0);
    sim_set(GEAR, pos2, 1);
    sim_set(GEAR, pos3, 2);
  } else {
    pos1 = sim(GEAR, 0); pos2 = sim(GEAR, 1); pos3 = sim(GEAR, 2);
  }
  pos1_last = pos1; pos2_last = pos2; pos3_last = pos3;
  lock1_last = lock1;
}

}}  // namespace t154::landing_gears

T154_SYSTEM(landing_gears, 206, ::t154::landing_gears::init, ::t154::landing_gears::update)
