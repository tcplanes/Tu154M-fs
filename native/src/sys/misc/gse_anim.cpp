#include "../../core/t154.h"
#include <cmath>

namespace t154 { bool msfs_pushback_attached(); }

namespace t154 {
namespace misc {
namespace gse_anim {

static double t_run, t_air;

static double step_vehicle(double pos, bool call, double dt, double rate) {
  if (call) {
    if (pos == 500) pos = -50;
    else if (pos >= -50 && pos < 0) pos = std::fmin(pos + dt * rate, 0);
    else if (pos > 0 && pos <= 50) pos = std::fmax(pos - dt * rate, 0);
  } else {
    if (pos < 0 && pos > -50) pos = std::fmax(pos - dt * rate, -50);
    else if (pos >= 0 && pos < 50) pos = std::fmin(pos + dt * rate, 50);
  }
  return pos;
}

static void init() { t_run = 0; t_air = 0; }

static void update() {
  const double dt = get(D_time_frame_time);
  if (dt <= 0) return;
  t_run += dt;
  const double gs = std::fabs(sim("sim/flightmodel/position/groundspeed"));
  const bool on_ground = sim("sim/flightmodel/failures/onground_all") > 0;
  t_air = on_ground ? 0 : t_air + dt;
  const bool airborne = t_air > 2;
  const bool master = get(D_tu154b2_crew_ismaster) != 1;
  if (t_run < 8) return;

  static const D POS[4] = {D_anim_ladder_1, D_anim_ladder_2, D_anim_catering, D_anim_fuel_tanker};
  static const D CALL[4] = {D_anim_ladder_1_call, D_anim_ladder_2_call, D_anim_catering_call, D_anim_fuel_tanker_call};
  double p[4];
  for (int i = 0; i < 4; i++) p[i] = step_vehicle(get(POS[i]), get(CALL[i]) == 1, dt, 2.7);

  double dp = get(D_anim_deice), dp2 = get(D_anim_deice2);
  static double proc = 1, proc_dir = 0;
  const bool dcall = get(D_simc_t154gnd_ai_started) == 1;
  if (dcall) dp = step_vehicle(dp, true, dt, 3.5);
  else if (dp2 == 0 && dp > -50 && dp < 1) {
    dp -= dt * 3.5;
    if (dp < -50 && get(D_simc_t154cfg_hide_mil) > 0) dp = -50;
    if (dp < -45 && get(D_simc_t154cfg_hide_mil) < 1) dp = 500;
  }
  if (dp == 0 && dcall) { if (dp2 < 1) dp2 += dt * 0.2; else if (dp2 > 1) dp2 = proc; }
  else if (!dcall) { dp2 = dp2 > 0 ? dp2 - dt * 0.15 : 0; proc = 1; proc_dir = 0; }
  if (dp2 > 1) {
    proc += proc_dir == 0 ? dt * 0.25 : -dt * 0.25;
    if (proc > 3.4) proc_dir = 1; else if (proc < 2.3) proc_dir = 0;
  }

  if (master && get(D_anim_gear_blocks) > 0 && (gs > 2 || airborne || msfs_pushback_attached())) {
    set(D_anim_gear_blocks, 0);
    log("gse: chocks removed (gs %.1f m/s%s%s)", gs, airborne ? ", airborne" : "", msfs_pushback_attached() ? ", tug" : "");
  }
  if (gs > 1 || get(D_anim_gear_blocks) < 1 || airborne) {
    for (int i = 0; i < 4; i++) { p[i] = 500; if (get(CALL[i]) != 0) set(CALL[i], 0); }
  }
  if ((gs > 0.2 || airborne || get(D_anim_gear_blocks) > 0) && master) { dp = 500; dp2 = 0; }

  for (int i = 0; i < 4; i++) set(POS[i], p[i]);
  set(D_anim_deice, dp);
  set(D_anim_deice2, dp2);
}

}
}
}

static void gse_anim_init() { t154::misc::gse_anim::init(); }
static void gse_anim_update() { t154::misc::gse_anim::update(); }
T154_SYSTEM(gse_anim, 106, gse_anim_init, gse_anim_update)
