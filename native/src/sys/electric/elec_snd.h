// Tu-154M native: sound hooks of the electric_system / lights_system ports (stream ELEC -> stream SND).
// xp154 plays these samples inside the system modules (loadSample / playSample / setSampleGain). The native port keeps
// only the logic; everything the sound port needs to reproduce them is exported here. Event counters increase by one
// each time xp154 would call playSample (SND compares with its last seen value); gains that depend on the head position
// (inn_balance / out_balance in xp154) are left to SND, the source positions are listed with each event.
#pragma once
#include <cstdint>

namespace t154 { namespace elec {

struct ElecSound {
  // generators_logic.lua: PPO contactor click (ppo_L/R.wav, pitch 600) when a main generator connects with freq < 385
  uint32_t ppo[3];
  // bus27_logic.lua: VU-6 inverters (0 VU1, 1 VU2, 2 VU res)
  //   start sample (vu6_start_L/R) on vu_start[i]++, run loop (vu6_run_L/R) while vu_work[i] or invert_counter[i] > 0,
  //   gains: fan_volume_ratio * invert_counter (run) / inv_gain (inverters_L/R, inverters_res_L/R) * head balance,
  //   pitch inv_pitch[i]; panels at x -0.9389 / 0.9389 / -0.9389, z -22.2987 / -22.2987 / -22.0206
  uint32_t vu_start[3];
  bool vu_work[3];
  double invert_counter[3];
  double inv_gain[3];
  double inv_pitch[3];
  // gpu_logic.lua: GPU start (work_timer rising, present 1) / run (work_timer == 1) / stop (falling, present 0)
  double gpu_work_timer;
  int gpu_present;
  double gpu_pitch;          // gpu_run_L/R pitch target 1000 + gpu_amp * 0.5
  // electric_panel.lua: rotary selector (plastic_switch), toggle (metal_switch), toggle 2 (VU res test,
  // metal_switch2), guard cap (cap), battery 3/4 contactor connect / disconnect (bat_conn / bat_disc)
  uint32_t panel_rotary, panel_switch, panel_switch2, panel_cap, bat_conn, bat_disc;
  // light_panel.lua: cap / toggle / button / rotary clicks, index = source panel:
  //   0 right panel, 1 left panel, 2 cabin front (0.13, -20.15), 3 cabin mid (0.42, -9.4), 4 centre, 5 landing,
  //   6 overhead, 7 engineer, 8 NVU
  uint32_t light_cap[9], light_switch[9], light_button[9], light_rotary[9];
};
extern ElecSound g_snd;

}  // namespace elec
}  // namespace t154
