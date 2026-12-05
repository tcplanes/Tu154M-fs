// xp154 xtlua/init/scripts/T154.vbe_cm: VBE-SVS altitude digits, metric / feet flight level rounding on mode change,
// altitude mismatch lamps, knob push resets. The vbe/* knob commands are CLICKS (sys/clicks/cmd_xtlua.cpp, shared
// vbe_press_timer in clicks_state.h). xp154 defines mode_reset / self_test / border_draw but after_physics never calls
// them, so they are not ported.
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

double vbe_mode_l_prev, vbe_mode_r_prev;

// self_test_l / self_test_r are locals that stay 0 (only the uncalled self_test() would change them)
const double self_test_l = 0, self_test_r = 0;

void digits(double alt, double mode, D a1000, D a100, double self_test) {
  if (mode == 0) {
    if (alt > 0 && self_test < 1) {
      xs(a1000, std::floor(alt * 0.001));
      xs(a100, std::floor((alt - xg(a1000) * 1000) * 0.2) * 5);
    } else if (self_test < 1) {
      xs(a1000, std::ceil(alt * 0.001));
      xs(a100, std::ceil((alt - xg(a1000) * 1000) * 0.2) * 5);
    } else { xs(a1000, 12); xs(a100, 100); }
  } else {
    if (alt > 0 && self_test < 1) {
      xs(a1000, std::floor((alt / 0.3048) * 0.001));
      xs(a100, std::floor(((alt / 0.3048) - xg(a1000) * 1000) / 10) * 10);
    } else if (self_test < 1) {
      xs(a1000, std::ceil((alt / 0.3048) * 0.001));
      xs(a100, std::ceil(((alt / 0.3048) - xg(a1000) * 1000) / 10) * 10);
    } else { xs(a1000, 12); xs(a100, 100); }
  }
}
void fl_round(double mode, double &prev, D fl) {
  if (prev != mode) {
    if (mode == 0) xs(fl, std::floor(xg(fl) / 100 + 0.5) * 100);
    else xs(fl, std::floor(xg(fl) * 3.28084 / 100 + 0.5) * 100 / 3.28084);
  }
  prev = mode;
}
void altitudes_calc() {
  digits(xg(D_gauges_alt_vbe_alt_left), xg(D_gauges_alt_vbe_mode_left), D_simc_gauges_alt_vbe_cm_l_alt_1000,
         D_simc_gauges_alt_vbe_cm_l_alt_100, self_test_l);
  fl_round(xg(D_gauges_alt_vbe_mode_left), vbe_mode_l_prev, D_gauges_alt_vbe_flightlevel_left);
  // xp154: the right side selects on vbe_mode_r = sim/custom/gauges/alt/vbe_mode_right_new
  digits(xg(D_gauges_alt_vbe_alt_right), xg(D_simc_gauges_alt_vbe_mode_right_new), D_simc_gauges_alt_vbe_cm_r_alt_1000,
         D_simc_gauges_alt_vbe_cm_r_alt_100, self_test_r);
  fl_round(xg(D_gauges_alt_vbe_mode_right), vbe_mode_r_prev, D_gauges_alt_vbe_flightlevel_right);
}

void after() {
  if (!(xg(D_simc_b2_kontur_90th) > 0)) return;
  altitudes_calc();
  const double b27l = xg(D_elec_bus27_volt_left), b27r = xg(D_elec_bus27_volt_right);
  const double onl = xg(D_switchers_ovhd_vbe_1_on), onr = xg(D_switchers_ovhd_vbe_2_on);
  if (b27l * b27r * onl * onr > 0 && xg(D_simc_ssos_alarm) == 0 &&
      std::fabs(xg(D_gauges_alt_vbe_alt_left) - xg(D_gauges_alt_vbe_alt_right)) > 60) {
    xs(D_lights_check_alt_left, 1);
    xs(D_lights_check_alt_right, 1);
  }
  if (b27l > 0 && onl > 0) {
    if (xg(D_simc_gauges_alt_vbe_left_h_push) > 0) xs(D_gauges_alt_vbe_flightlevel_left, 0);
    if (xg(D_simc_gauges_alt_vbe_left_p_push) > 0) xs(D_gauges_alt_vbe_press_left, 1013);
  }
  if (b27r > 0 && onr > 0) {
    if (xg(D_simc_gauges_alt_vbe_right_h_push) > 0) xs(D_gauges_alt_vbe_flightlevel_right, 0);
    if (xg(D_simc_gauges_alt_vbe_right_p_push) > 0) xs(D_gauges_alt_vbe_press_right, 1013);
  }
}
void chunk() { vbe_mode_l_prev = vbe_mode_r_prev = 0; }

}  // namespace
T154_XT_SCRIPT(vbe_cm, "T154.vbe_cm", P_VBE_CM, chunk, nullptr, nullptr, after)
}  // namespace xt
}  // namespace t154
