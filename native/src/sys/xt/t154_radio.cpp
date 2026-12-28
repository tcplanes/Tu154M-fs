#include "xt.h"
#include "../../core/core_int.h"
#include <cmath>
#include <cstdio>
#include "../clicks/clicks_state.h"

namespace t154 {
namespace xt {
namespace {

double bus36;

void fast_click_vhf2() { auto &V = clicks::vhf_state(); if (V.vhf2_fast < 1) V.vhf2_fast = V.vhf2_fast + 0.15; }

void vhf2_khz_up(int phase, double) {
  if (phase != 0) return;
  if (xg(D_simc_radios_vhfnew_2_khz) < 975) xs(D_simc_radios_vhfnew_2_khz, xg(D_simc_radios_vhfnew_2_khz) + 25);
  else xs(D_simc_radios_vhfnew_2_khz, 0);
  fast_click_vhf2();
  if (xg(D_simc_radios_vhf2_100mode) > 0) {
    double r = std::ceil(xg(D_simc_radios_vhfnew_2_khz) * 0.01) * 100;
    if (r >= 1000) r = 0;
    xs(D_simc_radios_vhfnew_2_khz, r);
  }
  xs(D_simc_vhf2_right_rot, xg(D_simc_vhf2_right_rot) + 1);
}
void vhf2_khz_dn(int phase, double) {
  if (phase != 0) return;
  if (xg(D_simc_radios_vhfnew_2_khz) > 0) xs(D_simc_radios_vhfnew_2_khz, xg(D_simc_radios_vhfnew_2_khz) - 25);
  else xs(D_simc_radios_vhfnew_2_khz, 975);
  fast_click_vhf2();
  if (xg(D_simc_radios_vhf2_100mode) > 0) xs(D_simc_radios_vhfnew_2_khz, std::floor(xg(D_simc_radios_vhfnew_2_khz) * 0.01) * 100);
  xs(D_simc_vhf2_right_rot, xg(D_simc_vhf2_right_rot) - 1);
}
void vhf3_mhz_up(int phase, double) {
  if (phase != 0) return;
  if (xg(D_simc_radios_vhfnew_3_mhz) < 136) xs(D_simc_radios_vhfnew_3_mhz, xg(D_simc_radios_vhfnew_3_mhz) + 1);
  else xs(D_simc_radios_vhfnew_3_mhz, 118);
  xs(D_simc_vhf3_left_rot, xg(D_simc_vhf3_left_rot) + 1);
}
void vhf3_mhz_dn(int phase, double) {
  if (phase != 0) return;
  if (xg(D_simc_radios_vhfnew_3_mhz) > 118) xs(D_simc_radios_vhfnew_3_mhz, xg(D_simc_radios_vhfnew_3_mhz) - 1);
  else xs(D_simc_radios_vhfnew_3_mhz, 136);
  xs(D_simc_vhf3_left_rot, xg(D_simc_vhf3_left_rot) - 1);
}
void vhf3_khz_up(int phase, double) {
  if (phase != 0) return;
  if (xg(D_simc_radios_vhfnew_3_khz) < 975) xs(D_simc_radios_vhfnew_3_khz, xg(D_simc_radios_vhfnew_3_khz) + 25);
  else xs(D_simc_radios_vhfnew_3_khz, 0);
  xs(D_simc_vhf3_right_rot, xg(D_simc_vhf3_right_rot) + 1);
}
void vhf3_khz_dn(int phase, double) {
  if (phase != 0) return;
  if (xg(D_simc_radios_vhfnew_3_khz) > 0) xs(D_simc_radios_vhfnew_3_khz, xg(D_simc_radios_vhfnew_3_khz) - 25);
  else xs(D_simc_radios_vhfnew_3_khz, 975);
  xs(D_simc_vhf3_right_rot, xg(D_simc_vhf3_right_rot) - 1);
}

const char *const AUDIO[] = {"sim/cockpit2/radios/actuators/audio_volume_dme", "sim/cockpit2/radios/actuators/audio_volume_dme1",
                             "sim/cockpit2/radios/actuators/audio_volume_dme2", "sim/cockpit2/radios/actuators/audio_volume_mark",
                             "sim/cockpit2/radios/actuators/audio_volume_nav1", "sim/cockpit2/radios/actuators/audio_volume_nav2"};
const char *const COM1_VOL = "sim/cockpit2/radios/actuators/audio_volume_com1";
const char *const COM2_VOL = "sim/cockpit2/radios/actuators/audio_volume_com2";

void com_volume_link() {
  static double last[2] = {-1, -1};
  const double v[2] = {xg(D_simc_radios_vhf1_vol), xg(D_simc_radios_vhf2_vol)};
  for (int i = 0; i < 2; i++) {
    const double p = std::floor(std::fmax(0, std::fmin(1, v[i])) * 100 + 0.5);
    if (last[i] >= 0 && p != last[i] && run_time() > 10) {
      char c[64]; std::snprintf(c, sizeof c, "%d (>K:COM%d_VOLUME_SET)", (int)p, i + 1);
      plat::calc(c);
    }
    last[i] = p;
  }
}

void vhf() {
  com_volume_link();
  if (xg(D_simc_radio_spu_source_n) < 1) {
    const double v1 = xg(D_simc_radio_spu_volume1_n), v2 = xg(D_simc_radio_spu_volume2_n);
    const double v = v1 > v2 ? v2 : v1;
    sim_set("sim/cockpit2/radios/actuators/audio_volume_adf1", v * xg(D_radio_ark15_L_signal));
    sim_set("sim/cockpit2/radios/actuators/audio_volume_adf2", v * xg(D_radio_ark15_R_signal));
    for (const char *a : AUDIO) sim_set(a, v);
    sim_set(COM1_VOL, xg(D_simc_radios_vhf1_vol) > v ? v : xg(D_simc_radios_vhf1_vol));
    sim_set(COM2_VOL, xg(D_simc_radios_vhf2_vol) > v ? v : xg(D_simc_radios_vhf2_vol));
  } else {
    sim_set("sim/cockpit2/radios/actuators/audio_volume_adf1", 0);
    sim_set("sim/cockpit2/radios/actuators/audio_volume_adf2", 0);
    sim_set(COM1_VOL, 0);
    sim_set(COM2_VOL, 0);
    for (const char *a : AUDIO) sim_set(a, 0);
  }
  if (xg(D_elec_bus36_volt_left) > 5) bus36 = 1;
  else if (xg(D_elec_bus36_volt_right) > 5) bus36 = 1;
  else bus36 = 0;
  if (xg(D_b2_kontur_on) == 1) {
    if (xg(D_simc_radios_vhf2_3_switch) == 0) {
      sim_set("sim/cockpit2/radios/actuators/com2_frequency_Mhz", xg(D_simc_radios_vhfnew_2_mhz));
      sim_set("sim/cockpit2/radios/actuators/com2_frequency_khz", xg(D_simc_radios_vhfnew_2_khz));
      sim_set(COM2_VOL, xg(D_simc_radios_vhf2new_vol));
    } else if (xg(D_simc_switchers_ovhd_vhf_3_on) > 0) {
      sim_set("sim/cockpit2/radios/actuators/com2_frequency_Mhz", xg(D_simc_radios_vhfnew_3_mhz));
      sim_set("sim/cockpit2/radios/actuators/com2_frequency_khz", xg(D_simc_radios_vhfnew_3_khz));
      sim_set(COM2_VOL, xg(D_simc_radios_vhf3new_vol));
    } else {
      sim_set("sim/cockpit2/radios/actuators/com2_frequency_Mhz", 0);
      sim_set("sim/cockpit2/radios/actuators/com2_frequency_khz", 0);
      sim_set(COM2_VOL, 0);
    }
  }
  if (xg(D_simc_radios_vhfnew_2_mhz) < 118) xs(D_simc_radios_vhfnew_2_mhz, 118);
  if (xg(D_simc_radios_vhfnew_2_khz) > 999) xs(D_simc_radios_vhfnew_2_khz, 0);
  if (xg(D_simc_radios_vhfnew_3_mhz) < 118) xs(D_simc_radios_vhfnew_3_mhz, 118);
  if (xg(D_simc_radios_vhfnew_3_khz) > 999) xs(D_simc_radios_vhfnew_3_khz, 0);

  auto &V = clicks::vhf_state();
  const double passed = sim("sim/operation/misc/frame_rate_period");
  if (V.vhf1_fast > 0) V.vhf1_fast = V.vhf1_fast - passed;
  else xs(D_simc_radios_vhf1_100mode, 0);
  if (V.vhf1_fast > 1 && xg(D_simc_radios_vhf1_100mode) < 1) xs(D_simc_radios_vhf1_100mode, 1);
  if (V.vhf2_fast > 0) V.vhf2_fast = V.vhf2_fast - passed;
  else xs(D_simc_radios_vhf2_100mode, 0);
  if (V.vhf2_fast > 1 && xg(D_simc_radios_vhf2_100mode) < 1) xs(D_simc_radios_vhf2_100mode, 1);

  const double spu1 = xg(D_switchers_spu_1_source);
  const double f = sim("sim/cockpit2/radios/actuators/com1_frequency_hz");
  const double fs = sim("sim/cockpit2/radios/actuators/com1_standby_frequency_hz");
  if (xg(D_elec_bus27_volt_left) > 5 && xg(D_switchers_ovhd_vhf_1_on) > 0) {
    if (spu1 == 0 && f == 121500) xs(D_simc_radios_vhf1_ap_lit, 1);
    else if (spu1 == 1 && fs == 121500) xs(D_simc_radios_vhf1_ap_lit, 1);
    else xs(D_simc_radios_vhf1_ap_lit, 0);
  } else xs(D_simc_radios_vhf1_ap_lit, 0);
  if (xg(D_elec_bus27_volt_right) > 5 && xg(D_switchers_ovhd_vhf_2_on) > 0) {
    if (spu1 == 1 && f == 121500) xs(D_simc_radios_vhf2_ap_lit, 1);
    else if (spu1 == 0 && fs == 121500) xs(D_simc_radios_vhf2_ap_lit, 1);
    else xs(D_simc_radios_vhf2_ap_lit, 0);
  } else xs(D_simc_radios_vhf2_ap_lit, 0);
}

void chunk() {
  bus36 = 0;
  xs(D_simc_radios_vhf1_ps, 1);
  xs(D_simc_radios_vhf2_ps, 1);
  xs(D_simc_radios_vhf2new_vol, 1);
  xs(D_simc_radios_vhf3new_vol, 11);
  xs(D_simc_radios_vhf2new_ps, 1);
  xs(D_simc_radios_vhf3new_ps, 1);
  xs(D_simc_radio_spu_volume1_n, 1);
  xs(D_simc_radio_spu_volume2_n, 1);
  xs(D_simc_radio_spu_net_n, 1);
  xcmd(C_t154_vhf_vhf2_khz_up, vhf2_khz_up);
  xcmd(C_t154_vhf_vhf2_khz_dn, vhf2_khz_dn);
  xcmd(C_t154_vhf_vhf3_mhz_up, vhf3_mhz_up);
  xcmd(C_t154_vhf_vhf3_mhz_dn, vhf3_mhz_dn);
  xcmd(C_t154_vhf_vhf3_khz_up, vhf3_khz_up);
  xcmd(C_t154_vhf_vhf3_khz_dn, vhf3_khz_dn);
}
void load() {
  xs(D_simc_radios_vhf1_vol, 1);
  xs(D_simc_radios_vhf2_vol, 1);
  xs(D_simc_radios_vhf1_ps, 1);
  xs(D_simc_radios_vhf2_ps, 1);
  xs(D_simc_radios_vhfnew_2_mhz, sim("sim/cockpit2/radios/actuators/com1_standby_frequency_Mhz"));
  xs(D_simc_radios_vhfnew_2_khz, sim("sim/cockpit2/radios/actuators/com1_standby_frequency_khz"));
}

}
T154_XT_SCRIPT(radio, "T154.radio", P_RADIO, chunk, load, nullptr, vhf)
}
}
