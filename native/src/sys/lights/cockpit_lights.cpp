#include "../electric/elec_util.h"
#include "../../core/core_int.h"
#include <cmath>
#include <cstdio>

namespace t154 { namespace lights { namespace cockpit {

using namespace ::t154::elec;

static const double bright_tbl[][2] = {{-5000, 0}, {0, 0}, {0.1, 0.6}, {0.5, 0.85}, {1, 1}, {10000, 1000}};

static const char *const kW[12] = {"sim/weapons/vx", "sim/weapons/vy", "sim/weapons/vz", "sim/weapons/x",
                                   "sim/weapons/y",  "sim/weapons/z",  "sim/weapons/L",  "sim/weapons/N",
                                   "sim/weapons/M",  "sim/weapons/Prad", "sim/weapons/V_msc", "sim/weapons/Qrad"};
static const double kWv[12][9] = {
  {1, 0.7, 0.2, 0, 0.6, 0, 0, -90, 20},    {1, 0.7, 0.2, 0, 0.6, 0, 0, -90, 20},  {1, 0.7, 0.2, 0, 0.6, 0, 0, -50, 0.5},
  {1, 0.7, 0.2, 1, 0.9, 0, 0, -50, 1},     {1, 0.7, 0.2, 0, 0.5, 0, 0, -160, 20}, {1, 0.7, 0.2, 0, 0.4, 0, 0, 0, -1},
  {1, 0.7, 0.2, 0, 2, 0, 30, -90, 15},     {1, 0.7, 0.2, 0, 1.4, 0, 30, -30, 20}, {1, 0.7, 0.2, 0, 1.0, 0, 0, -90, 10},
  {1, 0.7, 0.5, 1, 30, 1, 0.1, 0, 1},      {6, 3.15, 1.05, 0, 0.25, 0, 0, -0.5, 0.2}, {1, 0.7, 0.35, 0, 15, 1, 0.1, 0, 1}};
enum { W_VX, W_VY, W_VZ, W_X, W_Y, W_Z, W_L, W_N, W_M, W_PRAD, W_VMSC, W_QRAD };

enum { P_LEFT = 30, P_RIGHT, P_CENTER, P_OVHD, P_ENG, P_KM, P_DOME, P_FRONT, P_INT_L, P_INT_R, P_INT_M, P_ADI_L, P_ADI_R, P_N = 13 };
static double gPotSent[P_N];
static double gCircT = -100;
static void pot(int idx, double ratio) {
  double pct = std::floor(std::fmax(0.0, std::fmin(1.0, ratio)) * 100 + 0.5);
  double &last = gPotSent[idx - P_LEFT];
  if (last == pct) return;
  last = pct;
  char c[96]; snprintf(c, sizeof c, "%.0f %d (>K:2:LIGHT_POTENTIOMETER_SET)", pct, idx);
  plat::calc(c);
}
static void msfs_lights(double run_t, double left, double right, double center, double ovhd, double eng, double km, double dome,
                        double front) {
  if (run_t - gCircT > 5) for (double &p : gPotSent) p = -1;
  pot(P_LEFT, left); pot(P_RIGHT, right); pot(P_CENTER, center); pot(P_OVHD, ovhd);
  pot(P_ENG, eng); pot(P_KM, km); pot(P_DOME, dome); pot(P_FRONT, front);
  pot(P_INT_L, get(D_lights_left_panel_int)); pot(P_INT_R, get(D_lights_right_panel_int)); pot(P_INT_M, get(D_lights_mid_right_panel_int));
  const double v36 = std::fmax(0.0, std::fmin(1.0, get(D_elec_bus36_volt_left) / 36));
  pot(P_ADI_L, std::fmax(0.0, std::fmin(1.0, get(D_switchers_airbleed_ground_cond_on_cap) * 0.1)) * std::sqrt(v36));
  pot(P_ADI_R, std::fmax(0.0, std::fmin(1.0, get(D_switchers_airbleed_ground_cond_on_cap) * 0.1)) * std::sqrt(v36));
  if (run_t - gCircT > 5) {
    gCircT = run_t;
    plat::calc("1 1 (>K:2:PANEL_LIGHTS_SET)");
    plat::calc("1 1 (>K:2:PEDESTRAL_LIGHTS_SET)");
    plat::calc("1 1 (>K:2:GLARESHIELD_LIGHTS_SET)");
    plat::calc("1 1 (>K:2:CABIN_LIGHTS_SET)");
  }
}

static double toilet_timer_before = 90;
static double toilet_use_timer = 60;

static void init() {
  for (int i = 0; i < 12; i++)
    for (int j = 0; j < 9; j++) simsetf(kW[i], kWv[i][j], j);
  toilet_timer_before = 90;
  toilet_use_timer = 60;
  for (double &p : gPotSent) p = -1;
  gCircT = -100;
}

static void update() {
  const double passed = dt();
  const double light_coef_27 = (get(D_elec_bus27_volt_left) + get(D_elec_bus27_volt_right)) / (29 * 2);
  const double light_coef_115 = (get(D_elec_bus115_1_volt) + get(D_elec_bus115_3_volt)) / (117 * 2);

  const double pedestal_int = get(D_lights_mid_left_panel_int_set) * light_coef_115;
  setf(D_lights_mid_left_panel_int, pedestal_int * 0.1);
  const double nvu_int = get(D_lights_mid_left_panel_int_set) * light_coef_115 * get(D_switchers_console_nvu_power_on);
  setf(D_lights_nvu_panel_int, nvu_int * 0.1);
  setf(D_lights_left_panel_int, get(D_lights_left_panel_int_set) * light_coef_115 * 0.1);
  setf(D_lights_right_panel_int, get(D_lights_right_panel_int_set) * light_coef_115 * 0.1);
  setf(D_lights_mid_right_panel_int, get(D_lights_mid_right_panel_int_set) * light_coef_115 * 0.1);
  setf(D_lights_ovhd_panel_int, get(D_lights_ovhd_panel_int_set) * light_coef_115 * 0.1);

  const double left_flood = get(D_lights_left_panel_flood_set) * light_coef_27;
  simsetf(kW[W_VX], left_flood * 1.5, 3);
  setf(D_lights_left_panel_flood, left_flood);
  const double right_flood = get(D_lights_right_panel_flood_set) * light_coef_27;
  simsetf(kW[W_VY], right_flood * 1.5, 3);
  setf(D_lights_right_panel_flood, right_flood);
  const double front_flood = get(D_lights_front_panel_flood_set) * light_coef_27;
  simsetf(kW[W_VZ], front_flood * 1.5, 3);
  setf(D_lights_front_panel_flood, front_flood);
  const double pedestal_flood = get(D_lights_mid_panel_flood_set) * light_coef_27;
  simsetf(kW[W_X], pedestal_flood * 1.5, 3);
  setf(D_lights_mid_panel_flood, pedestal_flood);
  const double ovhd_fr_flood = get(D_lights_ovhd_front_panel_flood_set) * light_coef_27;
  simsetf(kW[W_Y], ovhd_fr_flood * 1.5, 3);
  setf(D_lights_ovhd_front_panel_flood, ovhd_fr_flood);
  const double ovhd_bk_flood = get(D_lights_ovhd_back_panel_flood_set) * light_coef_27;
  simsetf(kW[W_Z], ovhd_bk_flood * 1.5, 3);
  setf(D_lights_ovhd_back_panel_flood, ovhd_bk_flood);
  const double eng_flood = get(D_lights_eng_panel_flood_set) * light_coef_27;
  simsetf(kW[W_L], eng_flood * 1.5, 3);
  simsetf(kW[W_N], eng_flood * 1.5, 3);
  setf(D_lights_eng_panel_flood, eng_flood);
  const double km_flood = get(D_lights_km_panel_flood_set) * light_coef_27;
  simsetf(kW[W_VMSC], km_flood * 0.5, 3);
  setf(D_lights_km_panel_flood, km_flood);
  const double azs_flood = get(D_lights_azs_panel_flood_set) * light_coef_27;
  setf(D_lights_azs_panel_flood, azs_flood);

  const double non_HDR = 1 - sim("sim/graphics/settings/HDR_on");
  const double cockpit_flood = get(D_lights_cabinl_flood_set) * light_coef_27;
  simsetf("sim/cockpit2/switches/panel_brightness_ratio", interp(bright_tbl, cockpit_flood) * 0.8, 0);
  simsetf("sim/cockpit2/switches/panel_brightness_ratio", interp(bright_tbl, eng_flood) * non_HDR, 1);
  simsetf("sim/cockpit2/switches/panel_brightness_ratio", interp(bright_tbl, pedestal_flood) * non_HDR, 2);
  setf(D_lights_cabin_2d_light, 0);
  simsetf(kW[W_PRAD], light_coef_27, 3);
  simsetf(kW[W_QRAD], light_coef_27 / 8, 3);

  setf(D_lights_exit_lamp, get(D_switchers_ovhd_sign_exit) * light_coef_27);
  setf(D_lights_fasten_seatbelts_lamp, get(D_switchers_ovhd_sign_belts) * light_coef_27);
  setf(D_lights_nosmoking_lamp, get(D_switchers_ovhd_sign_nosmoke) * light_coef_27);
  toilet_timer_before = toilet_timer_before - passed;
  if (toilet_timer_before < 0) {
    setf(D_lights_toilet_busy_lamp, light_coef_27);
    toilet_use_timer = toilet_use_timer - passed;
    if (toilet_use_timer < 0) {
      toilet_use_timer = rnd_int(60, 300);
      toilet_timer_before = rnd_int(120, 600);
      setf(D_lights_toilet_busy_lamp, 0);
    }
  }
  setf(D_lights_seats_leters_lamp, light_coef_27);

  double current_27 = left_flood + right_flood + front_flood + pedestal_flood * 0.7;
  current_27 = current_27 + ovhd_fr_flood * 0.7 + ovhd_bk_flood * 0.7 + eng_flood + azs_flood * 1.5 + cockpit_flood * 0.5;
  setf(D_elec_cockpit_light_cc_left, current_27 * get(D_elec_bus27_volt_left) / 58);
  setf(D_elec_cockpit_light_cc_right, current_27 * get(D_elec_bus27_volt_right) / 58);

  static double run_t; run_t += passed;
  msfs_lights(run_t, left_flood, right_flood, pedestal_flood, ovhd_bk_flood, eng_flood, km_flood, cockpit_flood,
              front_flood);
}

}
}
}

T154_SYSTEM(lights_cockpit, 132, ::t154::lights::cockpit::init, ::t154::lights::cockpit::update)
