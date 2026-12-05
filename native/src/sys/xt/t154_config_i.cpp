// xp154 xtlua/init/scripts/T154.config_i/T154.config_i.lua: creates the t154cfg datarefs / commands (no handlers,
// the worker T154.config handles them) and sets their defaults at load. Commands: nothing to register here.
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

void chunk() {
  xs(D_simc_t154cfg_hide_mil, 1);
  xs(D_simc_t154cfg_hide_civ, 1);
  xs(D_simc_t154cfg_hide_def, 0);
  xs(D_simc_t154cfg_hide_autoladder, 1);
  xs(D_simc_t154cfg_hide_antenna, 1);
  xs(D_simc_t154cfg_sync_baro, 0);
  xs(D_simc_t154cfg_sync_lights, 0);
  xs(D_simc_t154cfg_ear_effect, 0);
  xs(D_simc_t154cfg_slow_vario, 0);
  xs(D_simc_t154cfg_brake_heat, 0);
  xs(D_simc_t154cfg_ppd_icing, 0);
  xs(D_simc_t154cfg_door_icing, 0);
  xs(D_simc_t154cfg_walk_icons, 1);
  xs(D_b2_kontur_on, 0);
  xs(D_simc_b2_kontur_off, 1);
  xs(D_simc_b2_kontur_90th, 1);
  xs(D_simc_b2_kontur_70th, 1);
  xs(D_simc_b2_kontur_pa_off, 1);
}

}  // namespace
T154_XT_SCRIPT(config_i, "T154.config_i", P_CONFIG_I, chunk, nullptr, nullptr, nullptr)
}  // namespace xt
}  // namespace t154
