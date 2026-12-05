// Tu-154M native: port of xp154 Custom Module/electric_system/gpu_logic.lua.
// Ground power unit (Hobart 60 kVA): start / stop timer, voltage regulator, contactor (gpu_on switch), overload trip,
// eject when the aircraft moves. The GPU and refuel sounds go to the sound port (g_snd.gpu_*; the refuel sound
// only needs datarefs: anim/fuel_tanker, t154gnd/rp_*, start_smooth_loading).
#include "elec_util.h"
#include "elec_snd.h"

namespace t154 { namespace elec { namespace gpu {

static double work_timer = 0;
static double gpu_connect_timer = 0;
static double gpu_eject_timer = 0;
static double gpu_pitch = 1000;
static const double gpu_volt_tgt = 120.7;
static double gpu_v = 0;
static double gpu_amp_prev = 0;

static void init() {
  work_timer = 0; gpu_connect_timer = 0; gpu_eject_timer = 0; gpu_pitch = 1000; gpu_v = 0; gpu_amp_prev = 0;
}

static void update() {
  const double passed = dt();
  const double present = get(D_anim_gpu_present);
  if (std::fabs(sim("sim/flightmodel/position/groundspeed")) > 0.1) gpu_eject_timer = gpu_eject_timer + passed;
  else gpu_eject_timer = 0;
  const bool new_tech = get(D_simc_t154cfg_hide_def) == 0;
  const double gpu_amp = get(D_elec_gpu_amp);
  const double gpu_pitch_tgt = 1000 + gpu_amp * 0.5;
  gpu_pitch = passed / (10 + passed) * (gpu_pitch_tgt) + gpu_pitch * 10 / (10 + passed);
  gpu_v = gpu_v + (gpu_amp_prev - gpu_amp) / 25;
  gpu_v = (gpu_v - (gpu_v - gpu_volt_tgt) * passed * 1.2 * (1 + b2i(new_tech)));
  gpu_amp_prev = gpu_amp;

  if (gpu_eject_timer < 1) {
    if (present == 1) {
      work_timer = work_timer + passed * 0.25;   // 3 s start
    } else {
      work_timer = work_timer - passed * 0.1;    // 10 s stop
      setf(D_elec_gpu_overload, 0);
    }
    if (work_timer > 1) {
      work_timer = 1;
      if (get(D_elec_bus27_volt_left) > 13 || get(D_elec_bus27_volt_right) > 13) setf(D_elec_gpu_volt, gpu_v * (1 - get(D_elec_gpu_overload)));
      else setf(D_elec_gpu_volt, 0);
    } else if (work_timer < 0) {
      work_timer = 0;
      setf(D_elec_gpu_volt, 0);
    } else if (work_timer < 0.9) {
      setf(D_elec_gpu_volt, 0);
    }
    setf(D_anim_gpu_work, work_timer);

    if (get(D_switchers_eng_gpu_on) == 1) {
      gpu_connect_timer = gpu_connect_timer + passed;
      if (gpu_connect_timer >= 0.1) {
        setf(D_elec_gpu_work, (work_timer == 1 && get(D_elec_gpu_overload) != 1) ? 1 : 0);
        gpu_connect_timer = 0.1;
      } else {
        setf(D_elec_gpu_work, 0);
      }
    } else {
      setf(D_elec_gpu_work, 0);
      gpu_connect_timer = 0;
    }
    if (gpu_amp > 500) setf(D_elec_gpu_overload, 1);
    else if (get(D_switchers_eng_gpu_on) == 0) setf(D_elec_gpu_overload, 0);
  } else {
    work_timer = 0;
    setf(D_anim_gpu_work, 0);
    setf(D_anim_gpu_present, 0);
    setf(D_elec_gpu_volt, 0);
    setf(D_elec_gpu_overload, 0);
    setf(D_elec_gpu_work, 0);
  }
  g_snd.gpu_work_timer = work_timer;
  g_snd.gpu_present = (int)get(D_anim_gpu_present);
  g_snd.gpu_pitch = gpu_pitch_tgt;
}

}  // namespace gpu
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_gpu, 126, ::t154::elec::gpu::init, ::t154::elec::gpu::update)
