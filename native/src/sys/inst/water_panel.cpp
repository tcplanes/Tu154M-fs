// Tu-154M native, INST: port of xp154 main_panel/water_panel.lua. Potable water level (drains in flight with the
// compressors, refills on the ground), level lamps, tail temperature / heater lamps, water pressure gauge.
// xp154 runs math.random() for the initial level at module load; that is done in init().
#include "inst.h"
#include <algorithm>
namespace t154 { namespace inst { namespace water_panel {

static const SimRef dep1 = XPI("sim/flightmodel2/gear/deploy_ratio", 0), dep2 = XPI("sim/flightmodel2/gear/deploy_ratio", 1),
                    dep3 = XPI("sim/flightmodel2/gear/deploy_ratio", 2), groundspeed = XP("sim/flightmodel/position/groundspeed");
static double water_level, press_act;

void init() {
  water_level = rnd01();
  P(D_misc_water_level, water_level);
  press_act = 0;
}
static void lamps() {
  const double v27L = G(D_elec_bus27_volt_left), v27R = G(D_elec_bus27_volt_right);
  const double lamps_brt = std::max((std::max(v27R, v27L) - 10) / 18.5, 0.0);
  const double test_btn = G(D_buttons_lamp_test_eng_up_1) * std::max((v27R - 10) / 18.5, 0.0);
  const double test_btn_2 = G(D_buttons_lamp_test_eng_up_2) * std::max((v27R - 10) / 18.5, 0.0);
  const bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  water_level = G(D_misc_water_level);
  const double c1 = G(D_switchers_eng_water_compressor_1), c2 = G(D_switchers_eng_water_compressor_2);
  if (dep1() < 0.1 && dep2() < 0.1 && dep3() < 0.1) water_level = water_level - dt() * (c1 + c2) / (8 * 3600);
  else if (groundspeed() < 0.1) water_level = water_level + dt() / (0.1 * 3600);
  if (water_level < 0) water_level = 0;
  else if (water_level > 1) water_level = 1;
  if (MASTER) P(D_misc_water_level, water_level);
  const bool meter = G(D_switchers_eng_water_meter) == 1;
  const double w = water_level;
  P(D_lights_water_level_1, std::max({b2i(w >= 0.9 && meter) * lamps_brt, test_btn, test_btn_2}));
  P(D_lights_water_level_12, std::max({b2i(w < 0.9 && w >= 0.5 && meter) * lamps_brt, test_btn, test_btn_2}));
  P(D_lights_water_level_14, std::max({b2i(w < 0.5 && w >= 0.25 && meter) * lamps_brt, test_btn, test_btn_2}));
  P(D_lights_water_level_0, std::max({b2i(w < 0.25 && w >= 0 && meter) * lamps_brt, test_btn, test_btn_2}));
  P(D_lights_small_tail_temp_high,
    std::max(b2i(G(D_buttons_eng_tail_temp_signal_control_1) + G(D_buttons_eng_tail_temp_signal_control_2) > 0) *
             G(D_switchers_eng_tail_temp_signal) * lamps_brt, test_btn));
  P(D_lights_small_lavatory_heat, std::max(b2i(G(D_switchers_eng_lavatory_heat) < 0) * lamps_brt, test_btn));
  P(D_lights_small_galley_heat, std::max(b2i(G(D_switchers_eng_galley_heat) < 0) * lamps_brt, test_btn));
}
void update() {
  lamps();
  const double passed = dt();
  const bool power = (G(D_elec_bus27_volt_right) + G(D_elec_bus27_volt_left)) / 2 > 13;
  double press = 0;
  if (power) press = (G(D_switchers_eng_water_compressor_1) + G(D_switchers_eng_water_compressor_2)) * b2i(water_level > 0.1) * 70;
  press_act = press_act + (press - press_act) * passed;
  P(D_gauges_eng_water_pressure, press_act);
}
}}}
