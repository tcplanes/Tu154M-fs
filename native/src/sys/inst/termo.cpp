// Tu-154M native, INST: port of xp154 main_panel/termo.lua (outside air thermometer, power-on needle jitter).
#include "inst.h"
namespace t154 { namespace inst { namespace termo {
static double tme, tme_lk, act, prev;
static const SimRef oat = XP("sim/cockpit2/temperature/outside_air_LE_temp_degc");
void init() { tme = 0; tme_lk = 0; act = -55; prev = 0; }
void update() {
  double v27 = G(D_elec_bus27_volt_right);
  if (v27 - prev > 12) { tme = 0; tme_lk = 0; }
  prev = v27;
  double passed = dt();
  double th = -55;
  if (v27 > 13) th = oat();
  th = clampv(th, -55, 115);
  if (tme < 4) tme = tme + passed * tme_lk;
  if (std::fabs(th - act) < 5) tme_lk = 1;
  double jit = std::cos(10.5 * tme) * std::exp(-4.8 * tme);
  th = th + 10 * jit;
  act = act + (th - act) * passed * 5;
  P(D_gauges_misc_thermo_outside, act);
}
}}}
