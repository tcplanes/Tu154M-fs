// xp154 xtlua/init/scripts/T154.zzgnd_tech: ground equipment (stairs, ladders, autoladder), engine covers cancel,
// de-icing fluid timers, snow on the fuselage. t154gnd/call_stremyanka (cockpit): CLICKS; call_lestnica /
// call_autolest (EFB / keyboard): here. will_change shared through clicks_state.h (GndState).
#include "xt.h"
#include "../clicks/clicks_state.h"

namespace t154 {
namespace xt {
namespace {

double ai_ice_fixed, ai_fluid_timeout, engine_caps_was;

double passed() { return xg(D_time_frame_time); }

void lestnica_call(int phase, double) {
  double &will_change = clicks::gnd_state().will_change;
  if (phase == 0) {
    if (xg(D_simc_t154_efb_popup_6) > 0) {
      if (xg(D_simc_t154gnd_ladd1_call) < 1) {
        xs(D_anim_ladder_1_call, 0);
        xs(D_simc_t154gnd_stremya1_call, 0);
        xs(D_simc_t154gnd_autoladd_call, 0);
        will_change = 1;
      } else xs(D_simc_t154gnd_ladd1_call, 0);
    }
    if (xg(D_simc_t154_efb_popup_7) > 0) {
      if (xg(D_simc_t154gnd_ladd2_call) < 1) {
        xs(D_anim_ladder_2_call, 0);
        xs(D_simc_t154gnd_stremya2_call, 0);
        xs(D_simc_t154gnd_autoladd_call, 0);
        will_change = 1;
      } else xs(D_simc_t154gnd_ladd2_call, 0);
    }
  } else if (phase == 2) {
    if (xg(D_simc_t154_efb_popup_6) > 0) {
      if ((xg(D_anim_ladder_1_call) + xg(D_simc_t154gnd_stremya1_call)) < 1 && will_change > 0) {
        xs(D_simc_t154gnd_ladd1_call, 1);
        will_change = 0;
      }
    }
    if (xg(D_simc_t154_efb_popup_7) > 0) {
      if ((xg(D_anim_ladder_2_call) + xg(D_simc_t154gnd_stremya2_call) + xg(D_simc_t154gnd_autoladd_call)) < 1 &&
          will_change > 0) {
        xs(D_simc_t154gnd_ladd2_call, 1);
        will_change = 0;
      }
    }
  }
}
void autolestnica_call(int phase, double) {
  double &will_change = clicks::gnd_state().will_change;
  if (phase == 0) {
    if (xg(D_simc_t154_efb_popup_7) > 0) {
      if (xg(D_simc_t154gnd_autoladd_call) < 1) {
        xs(D_anim_ladder_2_call, 0);
        xs(D_simc_t154gnd_stremya2_call, 0);
        xs(D_simc_t154gnd_ladd2_call, 0);
        will_change = 1;
      } else xs(D_simc_t154gnd_autoladd_call, 0);
    }
  } else if (phase == 2) {
    if (xg(D_simc_t154_efb_popup_7) > 0) {
      if ((xg(D_anim_ladder_2_call) + xg(D_simc_t154gnd_stremya2_call) + xg(D_simc_t154gnd_ladd2_call)) < 1 &&
          will_change > 0) {
        xs(D_simc_t154gnd_autoladd_call, 1);
        will_change = 0;
      }
    }
  }
}

void snow_on_fuse() {
  const double gs = sim("sim/flightmodel2/position/groundspeed");
  const double precipt = sim("sim/weather/aircraft/snow_on_aircraft_ratio");
  const double oat = sim("sim/cockpit2/temperature/outside_air_temp_degc");
  const D S = D_simc_t154gnd_snow_fuse;
  const double p = passed();
  if (gs < 4 && xg(D_simc_t154gnd_ai_fluid_timeout_set) < 5) {
    if (precipt > 0 && xg(S) < 1) xs(S, xg(S) + 0.015 * precipt * p);
  } else if (gs > 30) {
    if (xg(S) > 0) xs(S, xg(S) - 0.0004 * gs * p);
  } else if (xg(D_simc_t154gnd_ai_started) > 0 && xg(D_anim_deice2) > 1) {
    const double t = xg(D_simc_t154gnd_ai_fluid_type);
    double k = -1;
    if (t == 0) k = 0.005;
    else if (t == 1) k = 0.002;
    else if (t == 2) k = 0.0025;
    else if (t == 3) k = 0.0018;
    else if (t == 4) k = 0.005;
    if (k > 0 && xg(S) > 0) xs(S, xg(S) - k * p);
  } else if (oat > 1) {
    if (xg(S) > 0) xs(S, xg(S) - 0.0001 * oat * p);
  }
}

void anti_icing() {
  const double precipt = sim("sim/weather/aircraft/snow_on_aircraft_ratio");
  const double snow = xg(D_simc_t154gnd_snow_fuse), mil = xg(D_simc_t154cfg_hide_mil);
  if (xg(D_simc_t154gnd_ai_started) < 1) {
    const double t = xg(D_simc_t154gnd_ai_fluid_type);
    if (t == 0) {
      ai_fluid_timeout = 400 * (1.65 - precipt);
      xs(D_simc_t154gnd_ai_time, (3 + snow * 1.5) * 60 + (200 * (1 - mil)));
      xs(D_simc_t154gnd_ai_to_min, 6); xs(D_simc_t154gnd_ai_to_high, 10);
    } else if (t == 1) {
      ai_fluid_timeout = 1675 * (1.65 - precipt);
      xs(D_simc_t154gnd_ai_time, (3 + snow * 7.5) * 60 + (200 * (1 - mil)));
      xs(D_simc_t154gnd_ai_to_min, 20); xs(D_simc_t154gnd_ai_to_high, 45);
    } else if (t == 2) {
      ai_fluid_timeout = 670 * (1.65 - precipt);
      xs(D_simc_t154gnd_ai_time, (3 + snow * 7.5) * 60 + (200 * (1 - mil)));
      xs(D_simc_t154gnd_ai_to_min, 10); xs(D_simc_t154gnd_ai_to_high, 20);
    } else if (t == 3) {
      ai_fluid_timeout = 2400 * (1.65 - precipt);
      xs(D_simc_t154gnd_ai_time, (3 + snow * 7.5) * 60 + (200 * (1 - mil)));
      xs(D_simc_t154gnd_ai_to_min, 35); xs(D_simc_t154gnd_ai_to_high, 75);
    } else if (t == 4) {
      ai_fluid_timeout = 2400 * (1.65 - precipt);
      xs(D_simc_t154gnd_ai_time, (6 + snow * 2) * 60 + (200 * (1 - mil)));
      xs(D_simc_t154gnd_ai_to_min, 35); xs(D_simc_t154gnd_ai_to_high, 75);
    }
  }
  const double gs = sim("sim/flightmodel2/position/groundspeed");
  const double on_ground = sim("sim/flightmodel/failures/onground_all");
  const double p = passed();
  if (xg(D_anim_gear_blocks) < 1 && gs < 1 && on_ground > 0) {
    if (xg(D_simc_t154gnd_ai_started) > 0) {
      const double ai_time = xg(D_simc_t154gnd_ai_time);
      if (ai_time > 0) {
        xs(D_simc_t154gnd_ai_time, ai_time - 1 * p);
        if (xg(D_simc_t154gnd_ai_time) > 5 && xg(D_simc_t154gnd_ai_fluid_timeout_set) < 50) xs(D_simc_t154gnd_ai_fluid_timeout_set, 50);
      } else if (ai_time <= 0 && xg(D_simc_t154gnd_snow_fuse) >= 0.01) {
        xs(D_simc_t154gnd_ai_time, ai_time + 30);
      } else if (xg(D_simc_t154gnd_snow_fuse) < 0.01) {
        xs(D_simc_t154gnd_ai_fluid_timeout_set, ai_fluid_timeout);
        xs(D_simc_t154gnd_ai_fluid_type_was, xg(D_simc_t154gnd_ai_fluid_type) + 1);
        xs(D_simc_t154gnd_ai_started_h, sim("sim/cockpit2/clock_timer/zulu_time_hours"));
        xs(D_simc_t154gnd_ai_started_m, sim("sim/cockpit2/clock_timer/zulu_time_minutes"));
        xs(D_simc_t154gnd_ai_started, 0);
      }
    }
  } else if (xg(D_simc_t154gnd_ai_started) > 0) {
    xs(D_simc_t154gnd_ai_started, 0);
  } else if (xg(D_simc_t154_efb_page) == 41) {
    xs(D_simc_t154_efb_page, 4);
  }
  if (xg(D_simc_t154gnd_ai_fluid_timeout_set) > 0 && on_ground > 0)
    xs(D_simc_t154gnd_ai_fluid_timeout_set, xg(D_simc_t154gnd_ai_fluid_timeout_set) - 1 * p);
  else if (on_ground < 1) xs(D_simc_t154gnd_ai_fluid_timeout_set, 0);
  if (gs > 100 && xg(D_simc_t154gnd_ai_fluid_type_was) > 0) xs(D_simc_t154gnd_ai_fluid_type_was, 0);
}

// stairs / ladder ramp: toward 20 (or 0) at rate per s
void ramp_up(D id, double rate, double top) { if (xg(id) < top) xs(id, xg(id) + rate * passed()); else xs(id, top); }
void ramp_dn(D id, double rate) { if (xg(id) > 0) xs(id, xg(id) - rate * passed()); else xs(id, 0); }

void ladder(D ladd, D ladd_call, double def_ladd) {
  const double blocks = xg(D_anim_gear_blocks);
  if ((blocks > 0 && def_ladd > 48) || (blocks > 0 && def_ladd < -48)) {
    if (xg(ladd_call) > 0) {
      if (xg(ladd) > 0) xs(ladd, xg(ladd) - 2 * passed()); else xs(ladd, 0);
    } else ramp_up(ladd, 2, 28);
  } else if (blocks < 1) {
    ramp_up(ladd, 3, 28);
    xs(ladd_call, 0);
  } else ramp_up(ladd, 3, 28);
}

void misc_gnd() {
  xs(D_lang_hide_eng_objects, xg(D_lang_hide_rus_objects) > 0 ? 0 : 1);
  xs(D_simc_t154gnd_trap1_lit, xg(D_anim_ladder_1_call) + xg(D_simc_t154gnd_ladd1_call) + xg(D_simc_t154gnd_stremya1_call));
  xs(D_simc_t154gnd_trap2_lit, xg(D_anim_ladder_2_call) + xg(D_simc_t154gnd_ladd2_call) + xg(D_simc_t154gnd_stremya2_call) +
                                   xg(D_simc_t154gnd_autoladd_call));
  if (xg(D_anim_ladder_1_call) > 0) { xs(D_simc_t154gnd_ladd1_call, 0); xs(D_simc_t154gnd_stremya1_call, 0); }
  if (xg(D_anim_ladder_2_call) > 0) {
    xs(D_simc_t154gnd_ladd2_call, 0); xs(D_simc_t154gnd_stremya2_call, 0); xs(D_simc_t154gnd_autoladd_call, 0);
  }
  if (xg(D_simc_t154cfg_hide_autoladder) > 0) { xs(D_simc_t154gnd_autoladd_call, 0); xs(D_simc_t154gnd_autoladd, 0); }
  xs(D_simc_t154cfg_sd_mode, 1 - xg(D_simc_t154cfg_hide_autoladder));
  const double door1 = xg(D_anim_pax_door_1), door2 = xg(D_anim_pax_door_2);
  if (door1 < 0.95) xs(D_simc_t154gnd_stremya1, 0);
  if (door2 < 0.95) { xs(D_simc_t154gnd_stremya2, 0); xs(D_simc_t154gnd_autoladd, 0); }
  const double gs = sim("sim/flightmodel2/position/groundspeed");
  const double def1 = xg(D_anim_ladder_1), def2 = xg(D_anim_ladder_2);

  if (door1 > 0 && gs < 0.35) {
    const bool c = xg(D_simc_t154gnd_stremya1_call) > 0 && door1 > 0.9 && xg(D_simc_t154gnd_ladd1) > 15;
    if ((c && def1 > 25) || (c && def1 < -25)) ramp_up(D_simc_t154gnd_stremya1, 3, 20);
    else ramp_dn(D_simc_t154gnd_stremya1, 3);
  } else {
    ramp_dn(D_simc_t154gnd_stremya1, 15);
    xs(D_simc_t154gnd_stremya1_call, 0);
  }
  ladder(D_simc_t154gnd_ladd1, D_simc_t154gnd_ladd1_call, def1);

  if (door2 > 0 && gs < 0.35) {
    const bool c = xg(D_simc_t154gnd_stremya2_call) > 0 && door2 > 0.9 && xg(D_simc_t154gnd_ladd2) > 15;
    const bool na = xg(D_simc_t154gnd_autoladd) == 0;
    if ((c && def2 > 25 && na) || (c && def2 < -25 && na)) ramp_up(D_simc_t154gnd_stremya2, 3, 20);
    else ramp_dn(D_simc_t154gnd_stremya2, 3);
  } else {
    ramp_dn(D_simc_t154gnd_stremya2, 15);
    xs(D_simc_t154gnd_stremya2_call, 0);
  }
  if (door2 > 0 && gs < 0.35) {
    const bool c = xg(D_simc_t154gnd_autoladd_call) > 0 && door2 > 0.9 && xg(D_simc_t154gnd_stremya2) == 0 &&
                   xg(D_simc_t154gnd_ladd2) > 15;
    if ((c && def2 > 25) || (c && def2 < -25)) ramp_up(D_simc_t154gnd_autoladd, 3, 20);
    else ramp_dn(D_simc_t154gnd_autoladd, 3);
  } else {
    ramp_dn(D_simc_t154gnd_autoladd, 15);
    xs(D_simc_t154gnd_autoladd_call, 0);
  }
  ladder(D_simc_t154gnd_ladd2, D_simc_t154gnd_ladd2_call, def2);
}

void engine_covers() {
  const bool running = sim("sim/flightmodel/engine/ENGN_N2_", 0) > 5 || sim("sim/flightmodel/engine/ENGN_N2_", 1) > 5 ||
                       sim("sim/flightmodel/engine/ENGN_N2_", 2) > 5;
  if (xg(D_anim_engine_caps) > 0 && engine_caps_was == 0 && running) xs(D_anim_engine_caps, 0);
  engine_caps_was = xg(D_anim_engine_caps);
}

void after() {
  engine_covers();
  misc_gnd();
  anti_icing();
  snow_on_fuse();
}
void chunk() {
  ai_ice_fixed = ai_fluid_timeout = 0;
  engine_caps_was = -1;
  clicks::gnd_state().will_change = 0;
  xs(D_simc_t154gnd_ladd1, 28);
  xs(D_simc_t154gnd_ladd2, 28);
  xcmd(C_t154gnd_call_lestnica, lestnica_call);
  xcmd(C_t154gnd_call_autolest, autolestnica_call);
}

}  // namespace
T154_XT_SCRIPT(zzgnd_tech, "T154.zzgnd_tech", P_ZZGND_TECH, chunk, nullptr, nullptr, after)
}  // namespace xt
}  // namespace t154
