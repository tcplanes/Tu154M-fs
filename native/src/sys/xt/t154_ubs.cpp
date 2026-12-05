// xp154 xtlua/init/scripts/T154.ubs: KONTUR display "no data" codes (sim/custom/kontur/nodata, nodata_r) every 1.5 s,
// UBS power commands ubs/ovhd_onoff_l / _r (not cockpit rows: registered here).
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

double no_swc, no_rls, no_tcas, no_taws, no_nav_l, no_nav_r;

void ubs_toggle(D pw) {
  xs(pw, xg(pw) > 0 ? 0 : 1);
  xs(D_lights_tech_light_set, xg(D_lights_tech_light_set) > -1 ? -1 : 0);
}
void onoff_l(int phase, double) { if (phase == 0) ubs_toggle(D_simc_ubs_left_power); }
void onoff_r(int phase, double) { if (phase == 0) ubs_toggle(D_simc_ubs_right_power); }

void items() {
  no_nav_l = xg(D_simc_uns1_on) < 1 ? 1 : 0;
  no_nav_r = xg(D_simc_uns2_on) < 1 ? 1 : 0;
  no_swc = (sim("sim/cockpit2/EFIS/EFIS_weather_mode") < 2 && xg(D_simc_kontur_left_wx_test) < 1) ? 1 : 0;
  if (xg(D_simc_kontur_weather_sys) == 1 && xg(D_elec_bus36_volt_left) > 0) { no_rls = 0; xs(D_simc_kontur_weather_lit, 1); }
  else { no_rls = 1; xs(D_simc_kontur_weather_lit, 0); }
  no_tcas = xg(D_tcas_screen_mode) == 100 ? 1 : 0;
  const double tm = xg(D_taws_mode_set);
  if (tm == 0) no_taws = 1;
  else if (tm == 4) no_taws = 1;
  else no_taws = 0;
}

// xp154 kontur_nodata_l / _r: the if chain in source order (last match wins). Each row: value, then the five conditions
// on no_swc, no_rls, no_tcas, no_taws, no_nav (1 = "> 0" / "== 1", 0 = "< 1"); every flag is 0 or 1.
const signed char ROWS[][6] = {
  {15, 1, 1, 1, 1, 1}, {0, 0, 0, 0, 0, 0}, {1, 1, 1, 1, 1, 0}, {2, 1, 0, 1, 1, 0}, {3, 1, 1, 1, 0, 0},
  {4, 0, 1, 1, 1, 0}, {5, 1, 0, 1, 0, 0}, {6, 1, 0, 0, 1, 0}, {7, 1, 1, 0, 0, 0}, {8, 0, 1, 0, 1, 0},
  {9, 0, 1, 1, 0, 0}, {10, 0, 0, 1, 1, 0}, {11, 1, 0, 0, 0, 0}, {12, 0, 1, 0, 0, 0}, {13, 0, 0, 1, 0, 0},
  {14, 0, 0, 0, 1, 0}, {16, 1, 0, 1, 1, 1}, {17, 1, 1, 1, 0, 1}, {18, 0, 1, 1, 1, 1}, {19, 1, 0, 1, 0, 1},
  {20, 1, 0, 0, 1, 1}, {21, 1, 1, 0, 0, 1}, {22, 0, 1, 0, 1, 1}, {23, 0, 1, 1, 0, 1}, {24, 0, 0, 1, 1, 1},
  {25, 1, 0, 0, 0, 1}, {26, 0, 1, 0, 0, 1}, {27, 0, 0, 1, 0, 1}, {28, 0, 0, 0, 1, 1}};
bool is(double v, int want) { return want ? v > 0 : v < 1; }
void nodata(D out, double nav) {
  for (const auto &r : ROWS)
    if (is(no_swc, r[1]) && is(no_rls, r[2]) && is(no_tcas, r[3]) && is(no_taws, r[4]) && is(nav, r[5])) xs(out, r[0]);
}
void nodata_l() { nodata(D_simc_kontur_nodata, no_nav_l); }
void nodata_r() { nodata(D_simc_kontur_nodata_r, no_nav_r); }

void chunk() {
  no_swc = no_rls = no_tcas = no_taws = no_nav_l = no_nav_r = 0;
  xcmd(C_ubs_ovhd_onoff_l, onoff_l);
  xcmd(C_ubs_ovhd_onoff_r, onoff_r);
  run_at_interval(nodata_l, 1.5);
  run_at_interval(nodata_r, 1.5);
}

}  // namespace
T154_XT_SCRIPT(ubs, "T154.ubs", P_UBS, chunk, nullptr, nullptr, items)
}  // namespace xt
}  // namespace t154
