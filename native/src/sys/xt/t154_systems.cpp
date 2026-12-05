// xp154 xtlua/init/scripts/T154.systems: fuel level automat (tank 2 / 3 balancing + failure), landing light knob
// commands, APU hot start, SP-50 lamps, checklist / ABSU keyboard commands. All its commands are keyboard / joystick
// commands (no cockpit row): registered here by name (t154/absu_* and t154/absu/* share generated ids).
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

double viravn_fail, auto_tank2_start, auto_tank3_start, checklist_num, oat_delta, apu_pause_1, apu_pause_2, apu_pause_3,
    apu_tr_n, apu_tr_n_set, absu_turn_zero, lights, wait, lights_set, bus36, pressed, apu_was_run;

// ---- commands ----
void land_lights_up(int phase, double) {
  const D L = D_lights_landing_mode_set_L, R = D_lights_landing_mode_set_R;
  if (phase == 0 && xg(L) < 1 && xg(R) < 1) { xs(L, xg(L) + 1); xs(R, xg(R) + 1); }
  if (phase == 2) {
    if (xg(L) > 0 && xg(R) > 0) { lights = 1; wait = 1; lights_set = 1; }
    if (xg(L) == 0 && xg(R) == 0) { lights = 0; wait = 1; lights_set = 1; }
  }
}
void land_lights_down(int phase, double) {
  const D L = D_lights_landing_mode_set_L, R = D_lights_landing_mode_set_R;
  if (phase == 0 && xg(L) > -1 && xg(R) > -1) { xs(L, xg(L) - 1); xs(R, xg(R) - 1); }
  if (phase == 2) {
    if (xg(L) < 0 && xg(R) < 0) { lights = 1; wait = 1; lights_set = 1; }
    if (xg(L) == 0 && xg(R) == 0) { lights = 0; wait = 1; lights_set = 1; }
  }
}
void turn_left(int phase, double duration) {
  const D T = D_switchers_console_absu_turn_handle;
  if (phase == 0 && xg(T) > -50) xs(T, xg(T) - 2);
  if (phase == 1 && duration > 0.3) {
    if (xg(T) > -50 && xg(T) < -0.01) xs(T, xg(T) - 2);
    if (xg(T) > 0 && absu_turn_zero < 1) {
      if (xg(T) == 0) absu_turn_zero = 1;
      xs(T, xg(T) - 2);
    }
  }
  if (phase == 2) absu_turn_zero = 0;
}
void turn_right(int phase, double duration) {
  const D T = D_switchers_console_absu_turn_handle;
  if (phase == 0 && xg(T) < 50) xs(T, xg(T) + 2);
  if (phase == 1 && duration > 0.3) {
    if (xg(T) < 50 && xg(T) > 0.01) xs(T, xg(T) + 2);
    if (xg(T) < 0 && absu_turn_zero < 1) {
      if (xg(T) == 0) absu_turn_zero = 1;
      xs(T, xg(T) + 2);
    }
  }
  if (phase == 2) absu_turn_zero = 0;
}
void turn_center(int phase, double) { if (phase == 0) xs(D_switchers_console_absu_turn_handle, 0); }
// press 1 / release 0 buttons (and the two -1 directions)
template <D id, int v> void btn(int phase, double) {
  if (phase == 0) xs(id, v);
  else if (phase == 2) xs(id, 0);
}
void checklist_next(int phase, double) {
  if (phase != 0) return;
  if (checklist_num < 9) checklist_num = checklist_num + 1;
  else checklist_num = 1;
  xs(D_checklist_checklist_selected, checklist_num);
}

// ---- update ----
double m_fuel(int i) { return sim("sim/flightmodel/weight/m_fuel", i); }
void systems() {
  if (xg(D_switchers_fuel_fuel_level) > 0) {
    if (xg(D_lights_small_fuel_level_automat) > 0) {
      if (std::fabs(xg(D_fuel_auto_tank_level_3)) > 0 && auto_tank3_start == 0) auto_tank3_start = xg(D_fuel_auto_tank_level_3);
      if (std::fabs(auto_tank3_start) > 0) {
        if (std::fabs(m_fuel(4) - m_fuel(5)) > lrand(0, 100)) xs(D_fuel_auto_tank_level_3, auto_tank3_start);
        else auto_tank3_start = 0;
        if (auto_tank3_start < 0) {
          xs(D_fuel_pump_tank3_left_work1, 0); xs(D_fuel_pump_tank3_left_work2, 0); xs(D_fuel_pump_tank3_left_work3, 0);
        }
        if (auto_tank3_start > 0) {
          xs(D_fuel_pump_tank3_right_work1, 0); xs(D_fuel_pump_tank3_right_work2, 0); xs(D_fuel_pump_tank3_right_work3, 0);
        }
      }
      if (std::fabs(xg(D_fuel_auto_tank_level_2)) > 0 && auto_tank2_start == 0) auto_tank2_start = xg(D_fuel_auto_tank_level_2);
      if (std::fabs(auto_tank2_start) > 0) {
        if (std::fabs(m_fuel(2) - m_fuel(3)) > lrand(0, 100)) xs(D_fuel_auto_tank_level_2, auto_tank2_start);
        else auto_tank2_start = 0;
        if (auto_tank2_start < 0) { xs(D_fuel_pump_tank2_left_work1, 0); xs(D_fuel_pump_tank2_left_work2, 0); }
        if (auto_tank2_start > 0) { xs(D_fuel_pump_tank2_right_work1, 0); xs(D_fuel_pump_tank2_right_work2, 0); }
      }
    } else {
      auto_tank2_start = 0;
      auto_tank3_start = 0;
    }
    if (std::fabs(m_fuel(4) - m_fuel(5)) > lrand(800, 1000) && viravn_fail < 1) viravn_fail = 1;
    if (std::fabs(m_fuel(2) - m_fuel(3)) > lrand(800, 1000) && viravn_fail < 1) viravn_fail = 1;
    if (viravn_fail > 0 && std::fabs(m_fuel(4) - m_fuel(5)) > 790) {
      if (bus36 > 0) {
        xs(D_lights_small_fuel_tank2_left_fail, 1); xs(D_lights_small_fuel_tank2_right_fail, 1);
        xs(D_lights_small_fuel_tank3_left_fail, 1); xs(D_lights_small_fuel_tank3_right_fail, 1);
      }
      xs(D_failures_fuel_level_fail, 1);
    } else if (viravn_fail > 0 && std::fabs(m_fuel(2) - m_fuel(3)) > 790) {
      xs(D_failures_fuel_level_fail, 1);
    } else if (viravn_fail > 0) {
      viravn_fail = 0;
      xs(D_failures_fuel_level_fail, 0);
    }
  } else {
    if (viravn_fail > 0) { xs(D_failures_fuel_level_fail, 0); viravn_fail = 0; }
    auto_tank2_start = 0;
    auto_tank3_start = 0;
  }
  sim_set("sim/cockpit2/autopilot/gpss_status", 2);
  if (xg(D_buttons_lamp_test_upper_gear) > 0) pressed = 1;
  if (xg(D_buttons_lamp_test_upper_gear) < 1 && pressed > 0) pressed = 0;
  const double passed = sim("sim/operation/misc/frame_rate_period");
  if (wait > 0) wait = wait - passed;
  if (lights == 1 && wait < 0.1 && lights_set > 0) {
    xs(D_lights_landing_ext_set_L, 1);
    xs(D_lights_landing_ext_set_R, 1);
    lights_set = 0;
  }
  if (lights == 0 && wait < 0.1 && lights_set > 0) {
    lights_set = 0;
    xs(D_lights_landing_ext_set_L, 0);
    xs(D_lights_landing_ext_set_R, 0);
  }
  if (xg(D_lights_apu_work_mode) > 0) { apu_tr_n = 0; apu_was_run = 1; }
  if (xg(D_simc_t154cfg_apu_heat_start) > 0) {
    if (xg(D_elec_apu_start_seq) > 0) {
      const double oat = sim("sim/cockpit2/temperature/outside_air_temp_deg");
      if (oat > 25) {
        oat_delta = oat - 25;
        if (apu_tr_n_set < 1) { apu_tr_n = apu_tr_n + 1; apu_tr_n_set = 1; }
      } else oat_delta = 0;
      const double mode = xg(D_switchers_eng_apu_start_mode);
      // Lua `and` short-circuits: the random draws only happen while the earlier terms hold
      if (oat_delta > 0 && apu_pause_1 < lrand(-1, 4) && apu_tr_n < 4 && mode > 0) {
        if (xg(D_eng_apu_n1) > lrand(17, 20)) { apu_pause_1 = apu_pause_1 + passed; xs(D_eng_apu_n1, xg(D_eng_apu_n1) - 0.22); }
      }
      if (oat_delta > lrand(6, 15) && apu_pause_2 < lrand(-1, 4) && apu_tr_n < 3 && mode > 0) {
        if (xg(D_eng_apu_n1) > lrand(21, 27)) { apu_pause_2 = apu_pause_2 + passed; xs(D_eng_apu_n1, xg(D_eng_apu_n1) - 0.22); }
      }
      if (oat_delta > lrand(16, 20) && apu_pause_3 < lrand(-1, 4) && apu_tr_n < 2 && mode > 0) {
        if (xg(D_eng_apu_n1) > lrand(28, 41)) { apu_pause_3 = apu_pause_3 + passed; xs(D_eng_apu_n1, xg(D_eng_apu_n1) - 0.22); }
      }
    } else {
      apu_pause_1 = apu_pause_2 = apu_pause_3 = 0;
      apu_tr_n_set = 0;
    }
  } else {
    apu_tr_n = 0;
    apu_was_run = 0;
    apu_pause_1 = apu_pause_2 = apu_pause_3 = 0;
    apu_tr_n_set = 0;
  }
  if (xg(D_checklist_checklist_selected) > 0) checklist_num = xg(D_checklist_checklist_selected);
  if (xg(D_elec_bus36_volt_left) > 5) bus36 = 1;
  else if (xg(D_elec_bus36_volt_right) > 5) bus36 = 1;
  else bus36 = 0;
  if (bus36 > 0) {
    if (sim("sim/weapons/Prad", 3) < 1) sim_set("sim/weapons/Prad", 1, 3);
    if (xg(D_switchers_ovhd_curs_np_on_1) > 0) {
      const double mhz = sim("sim/cockpit2/radios/actuators/nav1_frequency_Mhz");
      xs(D_lights_small_sp50_c1, (xg(D_radio_nav1_cs_flag) < 1 && mhz < 112) ? 1 : 0);
      xs(D_lights_small_sp50_g1, (xg(D_radio_nav1_gs_flag) < 1 && mhz < 112) ? 1 : 0);
    } else { xs(D_lights_small_sp50_c1, 0); xs(D_lights_small_sp50_g1, 0); }
    if (xg(D_switchers_ovhd_curs_np_on_2) > 0) {
      const double mhz = sim("sim/cockpit2/radios/actuators/nav2_frequency_Mhz");
      xs(D_lights_small_sp50_c2, (xg(D_radio_nav2_cs_flag) < 1 && mhz < 112) ? 1 : 0);
      xs(D_lights_small_sp50_g2, (xg(D_radio_nav2_gs_flag) < 1 && mhz < 112) ? 1 : 0);
    } else { xs(D_lights_small_sp50_c2, 0); xs(D_lights_small_sp50_g2, 0); }
  } else {
    xs(D_lights_small_sp50_c1, 0); xs(D_lights_small_sp50_g1, 0);
    xs(D_lights_small_sp50_c2, 0); xs(D_lights_small_sp50_g2, 0);
  }
}

void chunk() {
  viravn_fail = auto_tank2_start = auto_tank3_start = checklist_num = oat_delta = 0;
  apu_pause_1 = apu_pause_2 = apu_pause_3 = apu_tr_n = apu_tr_n_set = absu_turn_zero = 0;
  lights = wait = lights_set = bus36 = pressed = apu_was_run = 0;
  struct { const char *n; XCmd f; } T[] = {
      {"t154/checklist_next", checklist_next},
      {"t154/absu_roll_left", turn_left}, {"t154/absu_roll_right", turn_right}, {"t154/absu_roll_center", turn_center},
      {"t154/absu_reset", btn<D_buttons_console_absu_reset, 1>}, {"t154/absu_zk", btn<D_buttons_console_absu_zk, 1>},
      {"t154/absu_nvu", btn<D_buttons_console_absu_nvu, 1>},
      {"t154/lights_up", land_lights_up}, {"t154/lights_down", land_lights_down},
      {"t154/absu/roll_left", turn_left}, {"t154/absu/roll_right", turn_right}, {"t154/absu/roll_center", turn_center},
      {"t154/absu/reset", btn<D_buttons_console_absu_reset, 1>}, {"t154/absu/zk", btn<D_buttons_console_absu_zk, 1>},
      {"t154/absu/nvu", btn<D_buttons_console_absu_nvu, 1>},
      {"t154/absu/az1", btn<D_buttons_console_absu_az1, 1>}, {"t154/absu/az2", btn<D_buttons_console_absu_az2, 1>},
      {"t154/absu/gs", btn<D_buttons_console_absu_gs, 1>}, {"t154/absu/app", btn<D_buttons_console_absu_app, 1>},
      {"t154/absu/v", btn<D_buttons_console_absu_stab_v, 1>}, {"t154/absu/m", btn<D_buttons_console_absu_stab_m, 1>},
      {"t154/absu/at", btn<D_buttons_console_absu_stab_speed, 1>}, {"t154/absu/h", btn<D_buttons_console_absu_stab_h, 1>},
      {"t154/absu/kren", btn<D_switchers_console_absu_roll_ch_on, 1>},
      {"t154/absu/tang", btn<D_switchers_console_absu_pitch_ch_on, 1>},
      {"t154/absu/pos", btn<D_switchers_console_absu_landing_on, 1>},
      {"t154/absu/nav", btn<D_switchers_console_absu_nav_on, 1>},
      {"t154/absu/dir", btn<D_switchers_console_absu_needles_on, 1>},
      {"t154/absu/stab", btn<D_buttons_console_absu_stab, 1>}, {"t154/absu/toga", btn<D_absu_toga_comm, 1>},
      {"t154/absu/at_up", btn<D_switchers_console_absu_speed_change, 1>},
      {"t154/absu/at_dn", btn<D_switchers_console_absu_speed_change, -1>},
      {"t154/absu/pitch_up", btn<D_switchers_console_absu_pitch_wheel_dir, 1>},
      {"t154/absu/pitch_dn", btn<D_switchers_console_absu_pitch_wheel_dir, -1>},
  };
  for (auto &t : T) xcmd_name(t.n, t.f);
}

}  // namespace
T154_XT_SCRIPT(systems, "T154.systems", P_SYSTEMS, chunk, nullptr, nullptr, systems)
}  // namespace xt
}  // namespace t154
