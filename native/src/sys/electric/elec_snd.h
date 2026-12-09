#pragma once
#include <cstdint>

namespace t154 { namespace elec {

struct ElecSound {
  uint32_t ppo[3];
  uint32_t vu_start[3];
  bool vu_work[3];
  double invert_counter[3];
  double inv_gain[3];
  double inv_pitch[3];
  double gpu_work_timer;
  int gpu_present;
  double gpu_pitch;
  uint32_t panel_rotary, panel_switch, panel_switch2, panel_cap, bat_conn, bat_disc;
  uint32_t light_cap[9], light_switch[9], light_button[9], light_rotary[9];
};
extern ElecSound g_snd;

}
}
