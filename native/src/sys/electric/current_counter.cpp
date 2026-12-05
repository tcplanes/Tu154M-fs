// Tu-154M native: port of xp154 Custom Module/electric_system/current_counter.lua.
// Sums every consumer current (written by the other systems as *_cc datarefs) into the bus loads:
// bus27 L/R, bus36 L/R + PTS-250 1/2, bus115 1/2/3.
#include "elec_util.h"

namespace t154 { namespace elec { namespace cc {

static double po_start = 0, po_prev = 0;

static void init() { po_start = 0; po_prev = 0; }

static inline double g(D id) { return get(id); }

static void update() {
  if (!master()) return;
  const double passed = dt();
  const double rad_cc = b2i(g(D_radio_radar_cc) > 0);
  const double v27L = g(D_elec_bus27_volt_left), v27R = g(D_elec_bus27_volt_right);
  const double v115_1 = g(D_elec_bus115_1_volt), v115_3 = g(D_elec_bus115_3_volt);
  const double L22 = b2i(v27L > 22), R22 = b2i(v27R > 22);

  // emergency 115 V inverter (PO)
  const double po = g(D_switchers_eng_emerg_inv115) * b2i(v27L > 16) * (1 - g(D_failures_inv115_fail));
  if (po > po_prev) po_start = 100;
  po_prev = po;
  if (po_start > 0) {
    po_start = po_start - passed * 200;
    if (po_start < 0 || po == 0) po_start = 0;
  }
  const double po_load = po * (5 + g(D_simc_gauges_eng_eng1_temp_ctrl) * 1 + g(D_simc_gauges_eng_eng2_temp_ctrl) * 1 +
                               g(D_simc_gauges_eng_eng3_temp_ctrl) * 1 + 10 * g(D_switchers_ovhd_micron_1_on));

  const double fuel27 = g(D_elec_fuel_pumps_27_cc);
  const double km5_1 = g(D_tks_km5_1_cc);
  const double km5_2 = g(D_tks_km5_1_cc);   // xp154 reads km5_1_cc for both
  const double agr = g(D_ahz_agr_cc);
  const double nvu = g(D_nvu_nvu_cc);
  const double ark_L = g(D_radio_ark15_L_cc), ark_R = g(D_radio_ark15_R_cc);
  const double diss = g(D_nvu_diss_cc), rsbn = g(D_radio_rsbn_cc);
  const double absu_at = g(D_absu_at_power_cc), absu_prep = g(D_switchers_console_absu_speed_prepare);
  const double absu = g(D_absu_power_cc);
  const double rv1 = g(D_elec_rv5_left_cc), rv2 = g(D_elec_rv5_right_cc);
  const double taws = g(D_taws_taws_cc);
  const double bgmk1 = g(D_tks_bgmk_1_cc), bgmk2 = g(D_tks_bgmk_2_cc);
  const double ovhd_mode = g(D_switchers_ovhd_transponder_mode), co70 = g(D_simc_co70_pwr), com64 = g(D_simc_co63_pwr);
  const double micron1 = g(D_switchers_ovhd_micron_1_on), micron2 = g(D_switchers_ovhd_micron_2_on);
  const double sd75_1 = g(D_switchers_ovhd_sd75_1_on), sd75_2 = g(D_switchers_ovhd_sd75_2_on);
  const double nav1 = g(D_radio_nav1_pow_cc), nav2 = g(D_radio_nav2_pow_cc);

  // bus 27 V
  double bus27_L = g(D_elec_bat_cc_1) + g(D_elec_bat_cc_3) + g(D_elec_cockpit_light_cc_left) + g(D_elec_ext_light_cc_left) +
                   fuel27 * 140 / 27 / 15 * (2 - b2i(v27R > 18)) + g(D_antiice_ai_27_L_cc) + g(D_control_ctr_27_L_cc) * 1 +
                   g(D_msrp_msrp_27_L_cc) * 50 / 27;
  bus27_L = bus27_L + g(D_svs_power_27cc) * 1 + rv1 * 10 / 27 + taws * 25 / 27 / 1.5 + g(D_radio_vhf1_cc) * 1 + km5_1 * 15 / 27 +
            bgmk1 * 5 / 27 + agr * 10 / 27;
  bus27_L = bus27_L + nvu * 400 / 27 + ark_L * 54 / 27 + diss * 30 / 27 + rsbn * 75 / 27 + absu_at * 1.5 * absu_prep +
            g(D_absu_power_27) * 680 / 27;
  bus27_L = bus27_L + sd75_1 * 100 / 27 * L22 + g(D_switchers_ovhd_tcas_on) * 60 / 27 * L22 +
            g(D_switchers_ovhd_tra_67_on) * 65 / 27 * L22 + g(D_switchers_ovhd_spu_on) * 50 / 27 * L22 + micron1 * 100 / 27 * L22 +
            b2i(ovhd_mode > 1 || co70 > 1) * 100 / 27 * L22 + 230.0 / 27 * L22;
  bus27_L = bus27_L + g(D_simc_kontur_left_power) * 30 / 27 * L22 + g(D_simc_ubs_left_power) * 30 / 27 * L22 + po_load + po_start +
            com64 * 50 / 27 * L22 + rad_cc * 120 / 27;

  double bus27_R = g(D_elec_bat_cc_2) + g(D_elec_bat_cc_4) + g(D_elec_cockpit_light_cc_right) + g(D_elec_ext_light_cc_right) +
                   fuel27 * 140 / 27 / 15 * (2 - b2i(v27L > 18)) + g(D_control_ctr_27_R_cc) * 1 + g(D_msrp_msrp_27_R_cc) * 50 / 27 +
                   g(D_antiice_ai_27_R_cc);
  bus27_R = bus27_R + g(D_elec_auasp_pow27_cc) + rv2 * 10 / 27 + g(D_fire_fire_sys_cc) + g(D_radio_vhf2_cc) * 1 + km5_2 * 15 / 27 +
            bgmk2 * 5 / 27 + g(D_tks_ush_cc) + ark_R * 54 / 27;
  bus27_R = bus27_R + sd75_2 * 100 / 27 * R22 + micron2 * 100 / 27 * R22 + 230.0 / 27 * R22 + g(D_tks_ga_heat_cc) + g(D_tks_tks_cc);
  bus27_R = bus27_R + g(D_simc_kontur_right_power) * 30 / 27 * R22 + g(D_simc_ubs_right_power) * 30 / 27 * R22 +
            sim("sim/cockpit2/radios/actuators/gps_power") * 1 * R22;
  // cabin lights
  bus27_R = bus27_R + 7 * 2 * b2i(g(D_simc_cabin_dezhur_cabin_light1) > 0) * 0.18 +
            10 * 2 * b2i(g(D_simc_cabin_dezhur_cabin_light2) > 0) * 0.18;
  // starter heat
  bus27_R = bus27_R + g(D_engines_heater_current);

  // bus 36 V
  const double bus36_pts_1 = agr * 16 / 36 + rad_cc * 36 / 36 + g(D_bkk_mgv_ctr_power_cc) * 29 / 36 + ark_L * 1;
  const double bus36_pts_2 = km5_1 * 25 / 36 + g(D_tks_ga_1_cc) + bgmk1 * 20 / 36;
  const double pts2 = g(D_elec_bus36_pts2_work);
  const double bus36_L = g(D_bkk_pkp_left_power_cc) * 29 / 36 + g(D_control_ctr_36L_cc) + g(D_svs_power_36cc) * 1 + absu * 800 / 36 +
                         absu_at * absu_prep + nvu * 300 / 36 + ark_R * 1 + nav1 * 25 / 36;
  const double bus36_R = g(D_control_ctr_36R_cc) + g(D_bkk_pkp_right_power_cc) * 29 / 36 + km5_2 * 25 / 36 + g(D_tks_ga_2_cc) +
                         bgmk2 * 20 / 36 + nav2 * 25 / 36 + bus36_pts_2 * (1 - pts2);
  const double srcL = g(D_elec_bus36_source_left), srcR = g(D_elec_bus36_source_right);
  const double load_36_L = bus36_L * (1 - srcL) + bus36_R * srcR;
  const double load_36_R = bus36_L * srcL + bus36_R * (1 - srcR);

  bus27_L = bus27_L + g(D_elec_bus36_pts1_work) * bus36_pts_1 * 2.9;
  bus27_R = bus27_R + pts2 * bus36_pts_2 * 2.9;

  setf(D_elec_bus27_amp_left, bus27_L);
  setf(D_elec_bus27_amp_right, bus27_R);
  setf(D_elec_bus36_amp_left, bus36_L);
  setf(D_elec_bus36_amp_right, bus36_R);
  setf(D_elec_bus36_amp_pts250_1, bus36_pts_1);
  setf(D_elec_bus36_amp_pts250_2, bus36_pts_2 * pts2);

  // bus 115 V
  const double vu3 = g(D_elec_vu_res_amp), vu_res_L = g(D_elec_vu_res_to_L), vu_res_R = g(D_elec_vu_res_to_R);
  const double B1 = b2i(v115_1 > 100), B3 = b2i(v115_3 > 100);
  const double gear_fan = g(D_switchers_eng_gear_fan);
  double bus115_1 = vu3 * 27 / 200 / 1.7 / 0.8 * b2i(v115_1 > 105) * vu_res_L / (1 + vu_res_R) + g(D_elec_fuel_pumps_115_1_cc) +
                    g(D_hydro_gs_pump_2_cc) * 0.78 + g(D_antiice_ai_115_1_cc) + g(D_control_ctr_115_1_cc);
  bus115_1 = bus115_1 + g(D_svs_power_115cc) * 1 + rv1 * 95 / 115 + taws * 0.2 + absu * 123 / 115 + absu * 400 / 200 +
             absu_at * absu_prep + diss * 260 / 115 + nav1 * 180 / 115 + rsbn * 750 / 115;
  bus115_1 = bus115_1 + sd75_1 * 90 / 115 * B1 + micron1 * 250 / 200 * B1 + b2i(ovhd_mode > 1 || co70 > 1) * 50 / 115 * B1;
  bus115_1 = bus115_1 + g(D_switchers_ovhd_uvid_on) * 30 / 115 * B1 + gear_fan * 0.9 * 12 / std::sqrt(3.0) / 0.8 * B1 / 2 +
             com64 * 150 / 115 * B1 + load_36_L * 36 / 115;
  // cabin lights
  bus115_1 = bus115_1 + 23 * 0.3 / 3 * g(D_simc_cabin_cent_light1) + 32 * 0.3 / 3 * g(D_simc_cabin_cent_light2) +
             35 * 0.3 / 3 * g(D_simc_cabin_side_light1) + 29 * 0.3 / 3 * g(D_simc_cabin_side_light2) +
             1 * 0.3 / 3 * g(D_simc_cabin_vest_light1) + 1 * 0.3 / 3 * g(D_simc_cabin_vest_light3) +
             2 * 0.3 / 3 * g(D_simc_cabin_vest_light2) + 2 * 0.3 / 3 * g(D_simc_cabin_kitchen_light1);
  const double bus115_2 = g(D_antiice_ai_115_2_cc);
  double bus115_3 = g(D_elec_vu2_amp) * 27 / 200 / 1.7 / 0.8 + vu3 * 27 / 200 / 1.7 / 0.8 * b2i(v115_3 > 105) * vu_res_R / (1 + vu_res_L) +
                    g(D_elec_fuel_pumps_115_3_cc) + g(D_hydro_gs_pump_3_cc) * 0.78 + g(D_antiice_ai_115_3_cc) + g(D_control_ctr_115_3_cc);
  bus115_3 = bus115_3 + g(D_elec_auasp_pow115_cc) + rv2 * 95 / 115 + nav2 * 180 / 115 + load_36_R * 36 / 115 +
             rad_cc * 230 / 115 * (0.5 + 0.5 * std::fmin(sim("sim/cockpit2/EFIS/EFIS_weather_mode"), 1.0));
  bus115_3 = bus115_3 + sim("sim/cockpit2/switches/beacon_on") * 266 / 200 + sd75_2 * 90 / 115 * B3 + micron2 * 250 / 200 * B3 +
             gear_fan * 0.9 * 12 / std::sqrt(3.0) / 0.8 * B3 / 2 + g(D_switchers_ovhd_vbe_1_on) * (1 - g(D_simc_b2_kontur_70th)) * 30 / 115 * B3;
  // kitchen
  bus115_3 = bus115_3 + (g(D_simc_cabin_lamp7) + g(D_simc_cabin_lamp8) + g(D_simc_cabin_lamp9) + g(D_simc_cabin_lamp10) +
                         g(D_simc_cabin_lamp11) + g(D_simc_cabin_lamp12)) * 2;
  setf(D_elec_bus115_1_amp, bus115_1);
  setf(D_elec_bus115_2_amp, bus115_2);
  setf(D_elec_bus115_3_amp, bus115_3);
}

}  // namespace cc
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_current_counter, 122, ::t154::elec::cc::init, ::t154::elec::cc::update)
