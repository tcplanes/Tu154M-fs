// xp154 xtlua/init/scripts/T154.zmisc: ITV clock + its commands, SIV-1, G-meter min/max needles, BUSTERS cap, water
// level, BKK test, KURS-MP self test, SZT lamps, cockpit window slide, emergency trim hold, startup payload, panel flood
// mirrors, SPU-2 audio, generator gauges / lamps, felt altitude (ear effect).
// skv() keeps only its live part (the rest is commented out in xp154); first_misc() is empty. Locals that feed nothing
// (cabin12_temp_delta*, alt_coeff, temp_abs, oat_coeff_apu, apu_warm_up, the *_ice_delta = 0 terms of the rain glass
// writes, which rewrite the same value) are left out. The ITV state is clicks::ItvState (clicks_state.h) so the click
// tests can read it.
#include "xt.h"
#include "../clicks/clicks_state.h"

namespace t154 {
namespace xt {
namespace {

clicks::ItvState &ITV = clicks::itv_state();

double felt_timeout_set, felt_timeout, gen_amp_loc, gen_volt_loc, gen1_fail_to, gen2_fail_to, gen3_fail_to;
double water_level_loc, aircraft_loaded, current_pitch_trim, sw_sound, sw_sound_hear, sw_sound_szt_1, sw_sound_szt_2,
    sw_sound_szt_3, sw_sound_szt_test, bus27, bus27_cc, bus36, test_timer_kmp1, test_timer_kmp2, emerg_trim_actv;
double gforce_maxn_loc, gforce_maxn_loc2, gforce_minn_loc, gforce_minn_loc2, gforce_reset_butt_loc, gen_delta_amp;
double mgv_contr_was, mgv_contr_timeout;

const char *const INS_BRT = "sim/cockpit2/switches/instrument_brightness_ratio";

// zmisc's own smooth_light (tenths, SIM_PERIOD)
double smooth_light(double orig, double nw) {
  if (orig < 0.08 && nw < 0.08) return 0;
  double n = nw * 10;
  const double o = std::floor(orig * 10);
  if (o > n && n < 10) n = std::floor(n + 120 * sp());
  else if (o < 0.08 && n > 0) n = std::floor(n - 120 * sp());
  else if (o < 9 && o > 6) n = o;
  return n * 0.1;
}
// the tech_light_set "switch sound" toggle: -2 unless already -2, then -1
void sw_click() { xs(D_lights_tech_light_set, xg(D_lights_tech_light_set) > -2 ? -2 : -1); }

// ---- commands ----
void itv_h_m(int phase, double) {
  if (phase == 0) {
    if (ITV.itv_1 == 1 && ITV.itv_2 > 3) ITV.itv_corr -= 36000;
    else if (ITV.itv_1 < 2) ITV.itv_corr += 36000;
    else ITV.itv_corr -= 72000;
    ITV.min_while_change = 1;
  } else if (phase == 2) ITV.min_while_change = 0;
}
void itv_h_p(int phase, double) {
  if (phase == 0) {
    if (ITV.itv_1 == 2 && ITV.itv_2 == 3) ITV.itv_corr -= 10800;
    else if (ITV.itv_2 < 9) ITV.itv_corr += 3600;
    else ITV.itv_corr -= 32400;
    ITV.min_while_change = 1;
  } else if (phase == 2) ITV.min_while_change = 0;
}
void itv_m_m(int phase, double) {
  if (phase == 0) ITV.itv_corr += ITV.itv_3 < 5 ? 600 : -3000;
}
void itv_m_p(int phase, double) {
  if (phase == 0) ITV.itv_corr += ITV.itv_4 < 9 ? 60 : -540;
}
void siv1(int phase, double) {
  if (phase == 0) {
    xs(D_simc_misc_siv1, xg(D_simc_misc_siv1) < 1 ? 1 : 0);
    xs(D_lights_tech_light_set, xg(D_lights_tech_light_set) > -1 ? -1 : 0);
  }
  if (phase == 2) {
    if (xg(D_switchers_spu_4_source) > 0) xs(D_switchers_spu_4_source, 0);
    if (xg(D_switchers_eng_hydro_trimm_rud_2_cap) > 0) xs(D_switchers_eng_hydro_trimm_rud_2_cap, 0);
    if (xg(D_switchers_spu_4_mode) > 0) xs(D_switchers_spu_4_mode, 0);
  }
}

// ---- after_physics ----
void skv() {
  if (sim("sim/graphics/view/pilots_head_x") > -1.3 && xg(D_simc_t154cfg_ear_effect) > 0 &&
      xg(D_anim_cockpit_window_left) < 0.1 && xg(D_anim_cockpit_window_right) < 0.1 && xg(D_anim_pax_door_1) < 0.1 &&
      xg(D_anim_pax_door_2) < 0.1 && xg(D_anim_pax_door_3) < 0.1) {
    const double vvi = xg(D_gauges_airbleed_cabin_vvi_new);
    if (vvi > 60 || vvi < -60) {
      if (felt_timeout_set < 1) { felt_timeout = std::fabs(vvi / 8.42) * 0.6; felt_timeout_set = 1; }
      if (felt_timeout > 0) sim_set("sim/cockpit2/oxygen/indicators/pilot_felt_altitude_ft", 155000);
    } else {
      felt_timeout_set = 0;
      felt_timeout = 0;
    }
    if (felt_timeout > 0) felt_timeout = felt_timeout - sim("sim/operation/misc/frame_rate_period");
  }
}

void misc() {
  const double passed = sim("sim/operation/misc/frame_rate_period");
  xs(D_simc_gauges_speed_speed_mid_1000, xg(D_gauges_speed_speed_mid_needle) > 360 ? 1 : 0);
  if (xg(D_switchers_console_buster_on_1) * xg(D_switchers_console_buster_on_2) * xg(D_switchers_console_buster_on_3) < 1) {
    const double bc = xg(D_simc_switchers_console_busters_cap_new);
    if (bc < 0.5) xs(D_simc_switchers_console_busters_cap_new, 0.5);
    else if (bc < 1) xs(D_simc_switchers_console_busters_cap_new, bc + 0.02);
    else if (bc > 1) xs(D_simc_switchers_console_busters_cap_new, 1);
  }
  xs(D_switchers_console_busters_cap, xg(D_simc_switchers_console_busters_cap_new));
  // G-meter
  const D MAXN = D_simc_gauges_misc_gforce_maxn, MINN = D_simc_gauges_misc_gforce_minn, RST = D_simc_buttons_misc_gforce_reset_but;
  xs(MAXN, 1 + gforce_maxn_loc);
  xs(MINN, 1 - gforce_minn_loc);
  const double rb = xg(RST);
  if (rb > 0.5) gforce_reset_butt_loc = rb - 0.5;
  else if (rb < 0) gforce_reset_butt_loc = rb;
  else gforce_reset_butt_loc = 0;
  const double g = xg(D_gauges_misc_gforce_ind);
  if (g > xg(MAXN)) {
    gforce_maxn_loc = g - 1;
    gforce_maxn_loc2 = gforce_maxn_loc;
    if (xg(RST) > 0.5) xs(RST, 0.5);
  }
  if (gforce_maxn_loc > 0.001 && gforce_maxn_loc > gforce_maxn_loc2 - gforce_reset_butt_loc && xg(MAXN) > g)
    gforce_maxn_loc = gforce_maxn_loc2 - gforce_reset_butt_loc;
  if (gforce_maxn_loc < 0) gforce_maxn_loc = 0;
  if (g < xg(MINN)) {
    gforce_minn_loc = 1 - g;
    gforce_minn_loc2 = gforce_minn_loc;
    if (xg(RST) < 0) xs(RST, 0);
  }
  if (gforce_minn_loc > 0.001 && gforce_minn_loc > gforce_minn_loc2 - gforce_reset_butt_loc * -1 && g > xg(MINN))
    gforce_minn_loc = gforce_minn_loc2 - gforce_reset_butt_loc * -1;
  if (gforce_minn_loc < 0) gforce_minn_loc = 0;
  // water
  const D WL = D_misc_water_level;
  if (sim("sim/flightmodel/failures/onground_all") > 0 && xg(D_anim_gear_blocks) > 0 &&
      xg(D_simc_gauges_engine_rpm_high_1_new) < 10 && xg(D_simc_gauges_engine_rpm_high_2_new) < 10 &&
      xg(D_simc_gauges_engine_rpm_high_3_new) < 10) {
    water_level_loc = xg(WL);
  } else if (xg(D_switchers_ovhd_sign_belts) < 1) {
    if (xg(WL) > water_level_loc) xs(WL, water_level_loc);
    else water_level_loc = xg(WL);
  } else xs(WL, water_level_loc);
  // BKK test
  if (std::fabs(xg(D_switchers_ovhd_bkk_contr)) > 0) {
    if (mgv_contr_was < 1) mgv_contr_timeout = mgv_contr_timeout - 0.1;
    else mgv_contr_timeout = 0;
    if (mgv_contr_timeout > 0) xs(D_lights_mgv_control_fail, 0);
  } else {
    mgv_contr_timeout = 0;
    mgv_contr_was = xg(D_lights_mgv_control_fail);
  }
  const double v36l = xg(D_elec_bus36_volt_left);
  bus36 = (v36l > 5 || xg(D_elec_bus36_volt_right) > 5) ? 1 : 0;
  // KURS-MP 1 test
  if (xg(D_switchers_ovhd_curs_np_on_1) > 0 && v36l > 5) {
    if (xg(D_simc_radios_kursmp_test1) > 0) {
      test_timer_kmp1 = test_timer_kmp1 + passed;
      sim_set("sim/cockpit/radios/nav1_dme_dist_m", 0);
    }
    if (test_timer_kmp1 < 60) {
      xs(D_simc_radios_kursmp_test1, 1);
      xs(D_radio_vor_bear_1, 0);
      xs(D_simc_lights_kursmp_test1_lit, sim("sim/graphics/animation/ping_pong_2") > 0 ? 1 : 0);
    } else xs(D_simc_lights_kursmp_test1_lit, 0);
    if (test_timer_kmp1 > 61) xs(D_simc_radios_kursmp_test1, 0);
  } else {
    test_timer_kmp1 = 0;
    xs(D_simc_radios_kursmp_test1, 0);
    xs(D_simc_lights_kursmp_test1_lit, 0);
  }
}

void szt_lamp(D lit, double dir) {   // +-9/s toward 1 / 0
  const double v = xg(lit);
  if (dir < 0) xs(lit, v > 0 ? v - 9 * sp() : 0);
  else xs(lit, v < 1 ? v + 9 * sp() : 1);
}
void szt_sound(D sw, double &flag) {
  if (xg(sw) > 0 && flag > 0) { sw_click(); flag = 0; }
  if (xg(sw) < 1 && flag < 1) { sw_click(); flag = 1; }
}
void window(D pos, D slide) {
  if (xg(pos) > 0.25 && xg(pos) < 0.27 && xg(slide) < 1) xs(pos, 0.25);
  if (xg(pos) > 0.24 && xg(slide) > 0 && xg(pos) < 1) xs(pos, xg(pos) + 0.0085);
  if (xg(pos) == 1) xs(slide, 0);
}

void misc2() {
  const double passed = sim("sim/operation/misc/frame_rate_period");
  const D APL = D_simc_lights_small_apu_gen_on_new;
  if (bus27 > 0) {
    if (xg(D_elec_gen4_work) > 0) xs(APL, smooth_light(xg(D_elec_gen4_work), xg(APL)));
    else if (xg(D_buttons_lamp_test_apu) > 0) xs(APL, smooth_light(xg(D_buttons_lamp_test_apu), xg(APL)));
    xs(D_simc_uns1_on, xg(D_switchers_ovhd_kln_on) > 0 ? 1 : 0);
    if (xg(D_buttons_lamp_test_front) > 0 && xg(D_elec_bus27_volt_right) < 5) xs(D_lights_cockpit_p_low, 0);
  } else {
    xs(D_simc_uns1_on, 0);
    xs(D_lights_cockpit_p_low, 0);
  }
  if (xg(D_buttons_lamp_test_apu) < 1 && xg(D_elec_gen4_work) < 1) xs(APL, smooth_light(xg(D_buttons_lamp_test_apu), xg(APL)));
  // KURS-MP 2 test
  if (xg(D_switchers_ovhd_curs_np_on_2) > 0 && xg(D_elec_bus36_volt_right) > 5) {
    if (xg(D_simc_radios_kursmp_test2) > 0) {
      test_timer_kmp2 = test_timer_kmp2 + passed;
      sim_set("sim/cockpit/radios/nav2_dme_dist_m", 0);
    }
    if (test_timer_kmp2 < 60) {
      xs(D_simc_radios_kursmp_test2, 1);
      xs(D_radio_vor_bear_2, 0);
      xs(D_simc_lights_kursmp_test2_lit, sim("sim/graphics/animation/sin_wave_2") > 0 ? 1 : 0);
    } else xs(D_simc_lights_kursmp_test2_lit, 0);
    if (test_timer_kmp2 > 61) xs(D_simc_radios_kursmp_test2, 0);
  } else {
    test_timer_kmp2 = 0;
    xs(D_simc_radios_kursmp_test2, 0);
    xs(D_simc_lights_kursmp_test2_lit, 0);
  }
  if (sim("sim/cockpit/electrical/cockpit_lights") > 0.3) sim_set("sim/cockpit/electrical/cockpit_lights", 0.3);
  // SZT switch sounds
  szt_sound(D_simc_switchers_eng_szt_1, sw_sound_szt_1);
  szt_sound(D_simc_switchers_eng_szt_2, sw_sound_szt_2);
  szt_sound(D_simc_switchers_eng_szt_3, sw_sound_szt_3);
  const double szt_test = xg(D_simc_switchers_eng_szt_test);
  if (szt_test > 0 && sw_sound_szt_test > 0) { sw_click(); sw_sound_szt_test = 0; }
  if (szt_test < 0 && sw_sound_szt_test > 0) { sw_click(); sw_sound_szt_test = 0; }
  if (szt_test == 0 && sw_sound_szt_test < 1) { sw_click(); sw_sound_szt_test = 1; }
  bus27 = (xg(D_elec_bus27_volt_left) > 5 || xg(D_elec_bus27_volt_right) > 5) ? 1 : 0;
  if (bus27 > 0 && xg(D_simc_misc_siv1) > 0) {
    const double s = xg(D_gauges_alt_radioalt_needle_left) > xg(D_gauges_alt_radioalt_dh_left) ? 1 : 0;
    xs(D_switchers_spu_4_source, 2 * s);
    xs(D_switchers_eng_hydro_trimm_rud_2_cap, s);
    xs(D_switchers_spu_4_mode, 2 * s);
  }
  const D L1 = D_simc_lights_szt_1, L2 = D_simc_lights_szt_2, L3 = D_simc_lights_szt_3;
  if (bus27 > 0) {
    xs(D_fire_fire_sys_cc, bus27_cc);
    xs(D_lights_gns430_lit, xg(D_switchers_ovhd_kln_on) > 0 ? sim(INS_BRT, 16) : 0);
    xs(D_simc_gauges_vsi_vsi_lit_left, xg(D_switchers_ovhd_var_left) > 0 ? xg(D_gauges_vsi_vsi_brt_left) : 0);
    xs(D_simc_gauges_vsi_vsi_lit_right, xg(D_switchers_ovhd_var_right) > 0 ? xg(D_gauges_vsi_vsi_brt_right) : 0);
    if (szt_test == 0) { szt_lamp(L1, -1); szt_lamp(L2, -1); szt_lamp(L3, -1); }
    else {
      if (xg(D_simc_switchers_eng_szt_1) > 0) szt_lamp(L1, 1);
      if (xg(D_simc_switchers_eng_szt_2) > 0) szt_lamp(L2, 1);
      if (xg(D_simc_switchers_eng_szt_3) > 0) szt_lamp(L3, 1);
    }
  } else {
    xs(D_lights_gns430_lit, 0);
    xs(D_simc_gauges_vsi_vsi_lit_left, 0);
    xs(D_simc_gauges_vsi_vsi_lit_right, 0);
    szt_lamp(L1, -1); szt_lamp(L2, -1); szt_lamp(L3, -1);
  }
  // ITV clock
  const D H = D_simc_misc_itv_hour, M = D_simc_misc_itv_min;
  if (xg(D_msrp_msrp_power) > 0) {
    const double t = sim("sim/time/total_running_time_sec");
    if (ITV.itv_start == 0) { ITV.itv_start = t; ITV.itv_corr = 0; }
    ITV.itv_sec_loc = t - ITV.itv_start + ITV.itv_corr;
    if (ITV.min_while_change < 1) xs(M, std::floor(ITV.itv_sec_loc / 60) - xg(H) * 60);
    xs(H, std::floor(ITV.itv_sec_loc / 3600));
    if (ITV.itv_sec_loc > 86399.999) { ITV.itv_start = 0; xs(M, 0); xs(H, 0); }
  } else {
    ITV.itv_start = 0; ITV.itv_sec_loc = 0;
    xs(M, 0); xs(H, 0);
    ITV.itv_corr = 0;
  }
  ITV.itv_1 = std::floor(xg(H) / 10);
  ITV.itv_2 = xg(H) - ITV.itv_1 * 10;
  ITV.itv_3 = std::floor(xg(M) / 10);
  ITV.itv_4 = xg(M) - ITV.itv_3 * 10;
  // emergency trim AZS sound
  const double azs = xg(D_simc_switchers_emerg_trimm_azs);
  if (azs > 0 && sw_sound > 0) { sw_click(); sw_sound = 0; }
  if (azs < 1 && sw_sound < 1) { sw_click(); sw_sound = 1; }
  window(D_anim_cockpit_window_left, D_simc_anim_cockpit_window_left_slide);
  window(D_anim_cockpit_window_right, D_simc_anim_cockpit_window_right_slide);
  // emergency trim hold
  const double et = xg(D_switchers_console_emerg_elev_trimm);
  const D PT = D_trimmers_int_pitch_trim;
  if (azs < 1) {
    if (et == 0) current_pitch_trim = xg(PT);
    if (et != 0) xs(PT, current_pitch_trim);
    if (emerg_trim_actv > 0) emerg_trim_actv = 0;
  } else {
    if (emerg_trim_actv < 1) current_pitch_trim = xg(PT);
    if (et != 0) { if (emerg_trim_actv < 1) emerg_trim_actv = 1; current_pitch_trim = xg(PT); }
    if (emerg_trim_actv > 0 && et == 0) xs(PT, current_pitch_trim);
  }
  if (aircraft_loaded > 0) {
    sim_set(INS_BRT, 1, 19);
    xs(D_payload_crew_num, 4);
    xs(D_payload_cabin_num, 4);
    xs(D_payload_tank_3L, 5405);
    xs(D_payload_tank_3R, 5405);
    xs(D_payload_tank_4, 4000);
    xs(D_switchers_sard_sard_diff_set, 0.59);
    xs(D_switchers_eng_msrp_year_ten, xg(D_switchers_eng_msrp_year_one));
    xs(D_switchers_eng_msrp_year_one, 0);
    if (sim("sim/operation/prefs/startup_running") < 1) {
      xs(D_buttons_console_absu_throt_off_1, 1); xs(D_buttons_console_absu_throt_off_2, 1); xs(D_buttons_console_absu_throt_off_3, 1);
    }
    aircraft_loaded = 0;
  }
  const double ovhd = xg(D_lights_ovhd_panel_int);
  sim_set(INS_BRT, ovhd, 24);
  sim_set(INS_BRT, xg(D_lights_mid_left_panel_int), 28);
  sim_set(INS_BRT, xg(D_lights_ovhd_front_panel_flood), 31);
  sim_set(INS_BRT, xg(D_lights_front_panel_flood), 20);
  xs(D_lights_ark1_all_lit, ovhd * 2);
  xs(D_lights_ark2_all_lit, ovhd * 2);
  // SPU-2
  const double src = xg(D_switchers_spu_1_source);
  if (xg(D_simc_radio_spu2_on) > 0) {
    if (src == 1) { sim_set("sim/cockpit2/radios/actuators/audio_selection_com1", 1); xs(D_simc_radio_hear_spu2, src - 1); }
    else if (src == 0) { sim_set("sim/cockpit2/radios/actuators/audio_selection_com2", 1); xs(D_simc_radio_hear_spu2, src + 1); }
    else { sim_set("sim/cockpit2/radios/actuators/audio_selection_com2", 1); xs(D_simc_radio_hear_spu2, 1); }
    if (sw_sound_hear > 0) { sw_click(); sw_sound_hear = 0; }
  } else {
    if (sw_sound_hear < 1) { sw_click(); sw_sound_hear = 1; }
    xs(D_simc_radio_hear_spu2, src);
  }
  const double rain = xg(D_anim_rain_glass_2);
  xs(D_simc_anim_rain_glass_2_L, rain);
  xs(D_simc_anim_rain_glass_2_C, rain);
  xs(D_simc_anim_rain_glass_2_R, rain);
  xs(D_simc_gauges_eng_apu_rpm_new, xg(D_gauges_eng_apu_rpm));
}

void misc3() {
  const double gv = xg(D_gauges_eng_bus115_volt);
  xs(D_simc_gauges_eng_bus115_volt_new, gv + gen_volt_loc < -120 ? -120 : gv + gen_volt_loc);
  const D AN = D_simc_gauges_eng_bus115_amp_new;
  gen_delta_amp = xg(AN) - gen_amp_loc;
  if (gen_delta_amp > 0.5) xs(AN, xg(AN) - std::fabs(gen_delta_amp) * 7 * sp());
  else if (gen_delta_amp < 0) xs(AN, xg(AN) + std::fabs(gen_delta_amp) * 8 * sp());
  const double sel = xg(D_switchers_eng_bus115_amp_sel), amp = xg(D_gauges_eng_bus115_amp);
  if (sel == 0) gen_amp_loc = amp;
  if (sel == 1) gen_amp_loc = gen1_fail_to > 4 ? -120 : amp;
  if (sel == 2) gen_amp_loc = gen2_fail_to > 4 ? -120 : amp;
  if (sel == 3) gen_amp_loc = gen3_fail_to > 4 ? -120 : amp;
  if (sel == 4) gen_amp_loc = amp;
  xs(D_simc_lights_small_gen_fail_1_new, smooth_light(xg(D_lights_small_gen_fail_1), xg(D_simc_lights_small_gen_fail_1_new)));
  xs(D_simc_lights_small_gen_fail_2_new, smooth_light(xg(D_lights_small_gen_fail_2), xg(D_simc_lights_small_gen_fail_2_new)));
  xs(D_simc_lights_small_gen_fail_3_new, smooth_light(xg(D_lights_small_gen_fail_3), xg(D_simc_lights_small_gen_fail_3_new)));
}

void after_physics() {
  skv();
  misc();
  misc2();
  misc3();
}

void aircraft_load() {
  if (sim("sim/operation/prefs/startup_running") > 0) {
    xs(D_simc_kontur_left_power, 1); xs(D_simc_kontur_right_power, 1);
    xs(D_simc_ubs_left_power, 1); xs(D_simc_ubs_right_power, 1);
    xs(D_simc_uns1_on, 1); xs(D_simc_uns2_on, 1);
    xs(D_simc_tcas2000_mode, 4);
    xs(D_simc_kontur_weather_sys, 1); xs(D_simc_kontur_weather_mode, 1);
    xs(D_simc_switchers_eng_szt_1, 1); xs(D_simc_switchers_eng_szt_2, 1); xs(D_simc_switchers_eng_szt_3, 1);
  } else {
    xs(D_buttons_console_absu_throt_off_1, 1); xs(D_buttons_console_absu_throt_off_2, 1); xs(D_buttons_console_absu_throt_off_3, 1);
  }
  xs(D_gauges_airbleed_cabin_alt_new, (760 - xg(D_simc_gauges_airbleed_qfe_mmhg)) * 0.012);
  xs(D_switchers_sard_sard_diff_set, 0.61);
  xs(D_switchers_eng_msrp_year_ten, xg(D_switchers_eng_msrp_year_one));
  xs(D_switchers_eng_msrp_year_one, 0);
  aircraft_loaded = 1;
}

void chunk() {
  felt_timeout_set = felt_timeout = gen_amp_loc = gen_volt_loc = gen1_fail_to = gen2_fail_to = gen3_fail_to = 0;
  water_level_loc = aircraft_loaded = current_pitch_trim = 0;
  sw_sound = sw_sound_hear = sw_sound_szt_1 = sw_sound_szt_2 = sw_sound_szt_3 = sw_sound_szt_test = 1;
  bus27 = bus27_cc = bus36 = test_timer_kmp1 = test_timer_kmp2 = emerg_trim_actv = 0;
  mgv_contr_was = mgv_contr_timeout = gen_delta_amp = gforce_reset_butt_loc = 0;
  ITV = clicks::ItvState{};
  xs(D_simc_switchers_emerg_trimm_azs, 1);
  const double g1 = lrand01() / 5, g2 = lrand01() / 7;   // math.random(): G-meter needles start a little off 1
  gforce_maxn_loc = gforce_maxn_loc2 = g1;
  gforce_minn_loc = gforce_minn_loc2 = g2;
  xs(D_simc_gauges_misc_gforce_maxn, xg(D_gauges_misc_gforce_max));
  xs(D_simc_gauges_misc_gforce_minn, xg(D_gauges_misc_gforce_min));
  xs(D_gauges_airbleed_cabin_alt_new, (760 - sim("sim/weather/aircraft/barometer_current_pas") / 3386.39 * 25.4) * 0.012);
  xcmd_name("t154/itv_h_m", itv_h_m);
  xcmd_name("t154/itv_h_p", itv_h_p);
  xcmd_name("t154/itv_m_m", itv_m_m);
  xcmd_name("t154/itv_m_p", itv_m_p);
  xcmd_name("t154/siv1", siv1);
}

}  // namespace
T154_XT_SCRIPT(zmisc, "T154.zmisc", P_ZMISC, chunk, aircraft_load, nullptr, after_physics)
}  // namespace xt
}  // namespace t154
