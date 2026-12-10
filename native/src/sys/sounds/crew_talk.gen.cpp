#include "callouts.h"
#include "crew.h"
namespace t154 { namespace snd { namespace crew {
struct VVars { double on_ground = 0, vvi_now = 0, ias_now = 0, ias_grow = 0, ias_last = 0, flaps_diff = 0, flaps_last_L = 0, flaps_last_R = 0, stab_diff = 0, stab_last = 0, trim_diff = 0, trim_last = 0, slats_diff = 0, slats_last = 0, ail_chk = 0, elev_chk = 0, ready_to_taxi_said = 0, check_brk_said = 0, brk_chk_ok_said = 0, eup_chk_said = 0, engine_TO_said = 0, v_rise_said = 0, v_160_said = 0, v_200_said = 0, v_220_said = 0, v_240_said = 0, v1_said = 0, vr_said = 0, v2_said = 0, set_gear_up_said = 0, gear_up_said = 0, set_gear_ntr_said = 0, gear_ntr_said = 0, alt50_said = 0, lights_off_said = 0, v_330_said = 0, v_360_said = 0, press1013_said = 0, tks_set_counter = 0, gear_down_cpt_said = 0, gear_down_cop_said = 0, gear_down_fact_cop_said = 0, set_gear_ntr_2_said = 0, gear_ntr_2_said = 0, extend_lites_said = 0, lites_full_said = 0, rating_said = 0, decision_said = 0, call_10_said = 0, call_5_said = 0, call_3_said = 0, call_2_said = 0, call_1_said = 0, spoilers_said = 0, set_reverse_said = 0, reverse_off_said = 0, remove_flaps_said = 0, on_brakes_said = 0, apu_start_said = 0, eng_start_check_said = 0, gnd_eng_start_check_ok_said = 0, gnd_doors_open_said = 0, gnd_covers_said = 0, gnd_blocks_said = 0, away_from_eng_said = 0, starting_eng1_said = 0, starting_eng2_said = 0, starting_eng3_said = 0, engines_go_said = 0, generators_on_said = 0, turn63on_said = 0, valves_closed_said = 0, ap_on_said = 0, at_on_said = 0, reverse_on_said = 0, flaps_count = 0, flaps_ext_said = 0, flaps_retr_said = 0, slats_ext_said = 0, slats_retr_said = 0, slats_out_said = 0, trim_count = 0, stab_move_said = 0, stab_count = 0, stab_moved = 0, flaps_0_said = 0, flaps_15_said = 0, flaps_28_said = 0, flaps_36_said = 0, flaps_45_said = 0, stab_0_said = 0, stab_15_said = 0, stab_30_said = 0, stab_55_said = 0, apu_start = 0, eng_panel_open = 0, engines_not_started = 0, eng_start_ready = 0, away_from_eng = 0, engines_started = 0, eng_TO_mode = 0, taxi_count = 0, eup_last = 0, course_last = 0, course_diff = 0, eup_diff = 0, v1_spd = 0, vr_spd = 0, v2_spd = 0, gear_deployed = 0, gear_retracted = 0, gear_down_counter = 0; };
VVars VV;
void init_vvars() { VV = VVars(); VV.flaps_count = 10; VV.trim_count = 5; VV.flaps_0_said = 1; }

DREF(reset_crew, "tu154b2/custom/sound/reset_crew");
DREF(deflection_mtr_1, "tu154b2/custom/sc/gear_defl_eff_0");
DREF(deflection_mtr_2, "tu154b2/custom/sc/gear_defl_eff_1");
DREF(deflection_mtr_3, "tu154b2/custom/sc/gear_defl_eff_2");
SREF(gear1_deploy, "sim/aircraft/parts/acf_gear_deploy[0]");
SREF(gear2_deploy, "sim/aircraft/parts/acf_gear_deploy[1]");
SREF(gear3_deploy, "sim/aircraft/parts/acf_gear_deploy[2]");
SREF(groundspeed, "sim/flightmodel/position/groundspeed");
DREF(nosewheel_turn_sel, "tu154b2/custom/switchers/nosewheel_turn_sel");
DREF(parking_brake, "tu154b2/custom/controll/parking_brake");
SREF(l_brake_add, "sim/flightmodel/controls/l_brake_add");
SREF(r_brake_add, "sim/flightmodel/controls/r_brake_add");
DREF(emer_brake, "tu154b2/custom/controlls/brake_emerg");
DREF(turn_rate_ind, "tu154b2/custom/gauges/misc/turn_rate_ind");
DREF(big_course_needle, "tu154b2/custom/gauges/compas/big_course_needle");
DREF(stab_man_cap, "tu154b2/custom/controll/stab_man_cap");
DREF(stab_ind, "tu154b2/custom/gauges/misc/stab_ind");
DREF(flap_left_ind, "tu154b2/custom/gauges/misc/flap_left_ind");
DREF(flap_right_ind, "tu154b2/custom/gauges/misc/flap_right_ind");
DREF(slat_man, "tu154b2/custom/switchers/slat_man");
SREF(slats, "sim/flightmodel2/controls/slat1_deploy_ratio");
DREF(gear_lever, "tu154b2/custom/controll/gear_lever");
DREF(int_pitch_trim, "tu154b2/custom/trimmers/int_pitch_trim");
DREF(spoilers_inn_left, "tu154b2/custom/lights/spoilers_inn_left");
DREF(spoilers_inn_right, "tu154b2/custom/lights/spoilers_inn_right");
DREF(spoilers_lever, "tu154b2/custom/controlls/spoilers_lever");
DREF(bat1_on, "tu154b2/custom/switchers/eng/bat1_on");
DREF(bat2_on, "tu154b2/custom/switchers/eng/bat2_on");
DREF(bat3_on, "tu154b2/custom/switchers/eng/bat3_on");
DREF(bat4_on, "tu154b2/custom/switchers/eng/bat4_on");
DREF(apu_main_switch, "tu154b2/custom/switchers/eng/apu_main_switch");
DREF(apu_start_mode, "tu154b2/custom/switchers/eng/apu_start_mode");
DREF(apu_n1, "tu154b2/custom/eng/apu_n1");
DREF(apu_fuel_p, "tu154b2/custom/eng/apu_fuel_p");
DREF(apu_doors, "tu154b2/custom/anim/apu_doors");
DREF(starter_pressure, "tu154b2/custom/start/starter_pressure");
DREF(starter_cap, "tu154b2/custom/switchers/eng/starter_cap");
DREF(starter_switch, "tu154b2/custom/switchers/eng/starter_switch");
DREF(starter_eng_select, "tu154b2/custom/switchers/eng/starter_eng_select");
DREF(starter_mode, "tu154b2/custom/switchers/eng/starter_mode");
DREF(starter_start, "tu154b2/custom/buttons/eng/starter_start");
DREF(apd_working_1, "tu154b2/custom/start/apd_working_1");
DREF(apd_working_2, "tu154b2/custom/start/apd_working_2");
DREF(apd_working_3, "tu154b2/custom/start/apd_working_3");
SREF(eng_rpm1, "sim/flightmodel/engine/ENGN_N2_[0]");
SREF(eng_rpm2, "sim/flightmodel/engine/ENGN_N2_[1]");
SREF(eng_rpm3, "sim/flightmodel/engine/ENGN_N2_[2]");
DREF(engine_caps, "tu154b2/custom/anim/engine_caps");
DREF(gear_blocks, "tu154b2/custom/anim/gear_blocks");
DREF(sensors_caps, "tu154b2/custom/anim/sensors_caps");
SREF(slider_3, "sim/cockpit2/switches/custom_slider_on[2]");
SREF(slider_4, "sim/cockpit2/switches/custom_slider_on[3]");
SREF(slider_5, "sim/cockpit2/switches/custom_slider_on[4]");
SREF(slider_6, "sim/cockpit2/switches/custom_slider_on[5]");
SREF(slider_7, "sim/cockpit2/switches/custom_slider_on[6]");
SREF(sim_gen1_on, "sim/cockpit/electrical/generator_on[0]");
SREF(sim_gen2_on, "sim/cockpit/electrical/generator_on[1]");
SREF(sim_gen3_on, "sim/cockpit/electrical/generator_on[2]");
DREF(rpm_high_1, "tu154b2/custom/gauges/engine/rpm_high_1");
DREF(rpm_high_2, "tu154b2/custom/gauges/engine/rpm_high_2");
DREF(rpm_high_3, "tu154b2/custom/gauges/engine/rpm_high_3");
DREF(revers_flap_L, "tu154b2/custom/sc/rev_eff_0");
DREF(revers_flap_R, "tu154b2/custom/sc/rev_eff_2");
DREF(v1_15, "tu154b2/custom/speeds/v1_15");
DREF(vr_15, "tu154b2/custom/speeds/vr_15");
DREF(v2_15, "tu154b2/custom/speeds/v2_15");
DREF(v1_28, "tu154b2/custom/speeds/v1_28");
DREF(vr_28, "tu154b2/custom/speeds/vr_28");
DREF(v2_28, "tu154b2/custom/speeds/v2_28");
DREF(ias_left, "tu154b2/custom/gauges/speed/ias_left");
DREF(ias_right, "tu154b2/custom/gauges/speed/ias_right");
SREF(ias_L, "sim/cockpit2/gauges/indicators/airspeed_kts_pilot");
SREF(ias_R, "sim/cockpit2/gauges/indicators/airspeed_kts_copilot");
SREF(vvi_L, "sim/cockpit2/gauges/indicators/vvi_fpm_pilot");
SREF(vvi_R, "sim/cockpit2/gauges/indicators/vvi_fpm_copilot");
SREF(VVI, "sim/flightmodel/position/local_vy");
SREF(IAS, "sim/flightmodel/position/indicated_airspeed");
DREF(rv5_alt, "tu154b2/custom/misc/rv5_alt_left");
DREF(pressure_L, "tu154b2/custom/gauges/alt/vbe_press_left");
DREF(pressure_R, "tu154b2/custom/gauges/alt/vbe_press_right");
DREF(alt_mtr, "tu154b2/custom/gauges/alt/vbe_alt_left");
DREF(dh_set, "tu154b2/custom/gauges/alt/radioalt_dh_left");
DREF(rv_test_btn, "tu154b2/custom/gauges/alt/radioalt_button_left");
DREF(rv_angle, "tu154b2/custom/gauges/alt/radioalt_needle_left");
DREF(rv_lamp, "tu154b2/custom/lights/small/rv5_left_dh");
DREF(roll_main_mode, "tu154b2/custom/absu/roll_main_mode");
DREF(pitch_main_mode, "tu154b2/custom/absu/pitch_main_mode");
DREF(stu_mode, "tu154b2/custom/absu/stu_mode");
DREF(landing_ext_set_L, "tu154b2/custom/lights/landing_ext_set_L");
DREF(landing_ext_set_R, "tu154b2/custom/lights/landing_ext_set_R");
DREF(landing_mode_set_L, "tu154b2/custom/lights/landing_mode_set_L");
DREF(landing_mode_set_R, "tu154b2/custom/lights/landing_mode_set_R");
DREF(tks_course_set, "tu154b2/custom/switchers/ovhd/tks_course_set");
SREF(ail_L, "sim/flightmodel/controls/wing3l_ail1def");
SREF(ail_R, "sim/flightmodel/controls/wing3r_ail1def");
SREF(elevator_L, "sim/flightmodel/controls/hstab1_elv1def");
SREF(elevator_R, "sim/flightmodel/controls/hstab2_elv1def");
DREF(frame_time, "tu154b2/custom/time/frame_time");
DREF(side, "tu154b2/custom/checklist/side");
DREF(fishka_1, "tu154b2/custom/checklist/fishka_1");
DREF(fishka_2, "tu154b2/custom/checklist/fishka_2");
DREF(fishka_3, "tu154b2/custom/checklist/fishka_3");
DREF(fishka_4, "tu154b2/custom/checklist/fishka_4");
DREF(fishka_5, "tu154b2/custom/checklist/fishka_5");
DREF(fishka_6, "tu154b2/custom/checklist/fishka_6");
DREF(fishka_7, "tu154b2/custom/checklist/fishka_7");
DREF(fishka_8, "tu154b2/custom/checklist/fishka_8");
DREF(fishka_9, "tu154b2/custom/checklist/fishka_9");
DREF(fishka_10, "tu154b2/custom/checklist/fishka_10");
DREF(fishka_11, "tu154b2/custom/checklist/fishka_11");
DREF(fishka_12, "tu154b2/custom/checklist/fishka_12");
DREF(fishka_13, "tu154b2/custom/checklist/fishka_13");
DREF(fishka_14, "tu154b2/custom/checklist/fishka_14");
DREF(fishka_15, "tu154b2/custom/checklist/fishka_15");
DREF(fishka_16, "tu154b2/custom/checklist/fishka_16");
DREF(fishka_17, "tu154b2/custom/checklist/fishka_17");
DREF(fishka_18, "tu154b2/custom/checklist/fishka_18");
DREF(fishka_19, "tu154b2/custom/checklist/fishka_19");
DREF(fishka_20, "tu154b2/custom/checklist/fishka_20");
DREF(checklist_selected, "tu154b2/custom/checklist/checklist_selected");
DREF(bus27_volt_left, "tu154b2/custom/elec/bus27_volt_left");
DREF(bus27_volt_right, "tu154b2/custom/elec/bus27_volt_right");
DREF(mars_on, "tu154b2/custom/switchers/ovhd/mars_on");
DREF(door1, "tu154b2/custom/lights/left_front_pax_door");
DREF(door2, "tu154b2/custom/lights/left_mid_pax_door");
DREF(door3, "tu154b2/custom/lights/right_mid_pax_door");
DREF(door4, "tu154b2/custom/lights/cargo_front_door");
DREF(door5, "tu154b2/custom/lights/cargo_back_door");
DREF(msrp_27_L_cc, "tu154b2/custom/msrp/msrp_27_L_cc");
DREF(msrp_27_R_cc, "tu154b2/custom/msrp/msrp_27_R_cc");
DREF(rv_flag, "tu154b2/custom/gauges/alt/radioalt_flag_left");
DREF(pump_tank2_left, "tu154b2/custom/switchers/fuel/pump_tank2_left");
DREF(pump_tank2_right, "tu154b2/custom/switchers/fuel/pump_tank2_right");
DREF(pump_tank3_left, "tu154b2/custom/switchers/fuel/pump_tank3_left");
DREF(pump_tank3_right, "tu154b2/custom/switchers/fuel/pump_tank3_right");
DREF(pump_tank4, "tu154b2/custom/switchers/fuel/pump_tank4");
DREF(pump_tank1_1, "tu154b2/custom/switchers/fuel/pump_tank1_1");
DREF(pump_tank1_2, "tu154b2/custom/switchers/fuel/pump_tank1_2");
DREF(pump_tank1_3, "tu154b2/custom/switchers/fuel/pump_tank1_3");
DREF(pump_tank1_4, "tu154b2/custom/switchers/fuel/pump_tank1_4");
DREF(gs_press_1, "tu154b2/custom/hydro/gs_press_1");
DREF(gs_press_2, "tu154b2/custom/hydro/gs_press_2");
DREF(gs_press_3, "tu154b2/custom/hydro/gs_press_3");
DREF(gs_press_4, "tu154b2/custom/hydro/gs_press_4");
DREF(gear_brake_press_L, "tu154b2/custom/gauges/console/gear_brake_press_L");
DREF(gear_brake_press_R, "tu154b2/custom/gauges/console/gear_brake_press_R");
DREF(trimm_zero_course, "tu154b2/custom/lights/trimm_zero_course");
DREF(trimm_zero_roll, "tu154b2/custom/lights/trimm_zero_roll");
DREF(trimm_zero_pitch, "tu154b2/custom/lights/trimm_zero_pitch");
DREF(cg_pos_actual, "tu154b2/custom/misc/cg_pos_actual");
DREF(weight_actual, "tu154b2/custom/misc/weight_actual");
DREF(stab_setting, "tu154b2/custom/controll/stab_setting");
DREF(gen_1_on, "tu154b2/custom/switchers/eng/gen_1_on");
DREF(gen_2_on, "tu154b2/custom/switchers/eng/gen_2_on");
DREF(gen_3_on, "tu154b2/custom/switchers/eng/gen_3_on");
DREF(gen_fail_1, "tu154b2/custom/lights/small/gen_fail_1");
DREF(gen_fail_2, "tu154b2/custom/lights/small/gen_fail_2");
DREF(gen_fail_3, "tu154b2/custom/lights/small/gen_fail_3");
DREF(left_bus_use_bat, "tu154b2/custom/lights/small/left_bus_use_bat");
DREF(right_bus_use_bat, "tu154b2/custom/lights/small/right_bus_use_bat");
DREF(sard_cabin_press_set, "tu154b2/custom/switchers/sard/sard_cabin_press_set");
DREF(skv_bleed_fail_1, "tu154b2/custom/lights/small/skv_bleed_fail_1");
DREF(skv_bleed_fail_2, "tu154b2/custom/lights/small/skv_bleed_fail_2");
DREF(skv_bleed_fail_3, "tu154b2/custom/lights/small/skv_bleed_fail_3");
DREF(skv_bleed_closed_1, "tu154b2/custom/lights/small/skv_bleed_closed_1");
DREF(skv_bleed_closed_2, "tu154b2/custom/lights/small/skv_bleed_closed_2");
DREF(skv_bleed_closed_3, "tu154b2/custom/lights/small/skv_bleed_closed_3");
DREF(nvu_on_lit, "tu154b2/custom/lights/small/nvu_on");
DREF(nav1_pow_cc, "tu154b2/custom/radio/nav1_pow_cc");
DREF(nav2_pow_cc, "tu154b2/custom/radio/nav2_pow_cc");
DREF(ark15_L_cc, "tu154b2/custom/radio/ark15_L_cc");
DREF(ark15_R_cc, "tu154b2/custom/radio/ark15_R_cc");
SREF(xpdr_mode, "sim/cockpit/radios/transponder_mode");
DREF(buster_on_1, "tu154b2/custom/switchers/console/buster_on_1");
DREF(buster_on_2, "tu154b2/custom/switchers/console/buster_on_2");
DREF(buster_on_3, "tu154b2/custom/switchers/console/buster_on_3");
DREF(busters_cap, "tu154b2/custom/switchers/console/busters_cap");
DREF(contr_force_set, "tu154b2/custom/controll/contr_force_set");
DREF(mgv_contr_fail, "tu154b2/custom/bkk/mgv_contr_fail");
DREF(pkp_fail_left, "tu154b2/custom/bkk/pkp_fail_left");
DREF(pkp_fail_right, "tu154b2/custom/bkk/pkp_fail_right");
DREF(pitch_corr_hdl_1, "tu154b2/custom/gauges/ahz/pitch_corr_L");
DREF(pitch_corr_hdl_2, "tu154b2/custom/gauges/ahz/pitch_corr_R");
DREF(course_ga_1, "tu154b2/custom/tks/course_ga_1");
DREF(course_ga_2, "tu154b2/custom/tks/course_ga_2");
DREF(course_bgmk_1, "tu154b2/custom/tks/course_bgmk_1");
DREF(course_bgmk_2, "tu154b2/custom/tks/course_bgmk_2");
DREF(absu_work, "tu154b2/custom/lights/absu_work");
DREF(absu_roll_mode, "tu154b2/custom/gauges/console/absu_roll_mode");
DREF(absu_pitch_mode, "tu154b2/custom/gauges/console/absu_pitch_mode");
DREF(window_heat_1, "tu154b2/custom/switchers/ovhd/window_heat_1");
DREF(window_heat_2, "tu154b2/custom/switchers/ovhd/window_heat_2");
DREF(window_heat_3, "tu154b2/custom/switchers/ovhd/window_heat_3");
DREF(antiice_slats, "tu154b2/custom/switchers/eng/antiice_slats");
DREF(antiice_eng_1, "tu154b2/custom/switchers/eng/antiice_eng_1");
DREF(antiice_eng_2, "tu154b2/custom/switchers/eng/antiice_eng_2");
DREF(antiice_eng_3, "tu154b2/custom/switchers/eng/antiice_eng_3");
DREF(antiice_wing, "tu154b2/custom/switchers/eng/antiice_wing");
DREF(vbe_pressure, "tu154b2/custom/gauges/alt/vbe_press_left");
DREF(vbe_on_1, "tu154b2/custom/switchers/ovhd/vbe_1_on");
DREF(vbe_on_2, "tu154b2/custom/switchers/ovhd/vbe_2_on");
DREF(kontur_90th, "sim/custom/b2/kontur_90th");
DREF(rv_flag_1, "tu154b2/custom/gauges/alt/radioalt_flag_left");
DREF(rv_flag_2, "tu154b2/custom/gauges/alt/radioalt_flag_right");
DREF(elevator_ind, "tu154b2/custom/gauges/misc/elevator_ind");
DREF(slats_extended, "tu154b2/custom/lights/slats_extended");
DREF(to_rudder, "tu154b2/custom/lights/to_rudder");
DREF(to_elevator, "tu154b2/custom/lights/to_elevator");
DREF(spoilers_mid_left, "tu154b2/custom/lights/spoilers_mid_left");
DREF(spoilers_mid_right, "tu154b2/custom/lights/spoilers_mid_right");
DREF(cockpit_window_left, "tu154b2/custom/anim/cockpit_window_left");
DREF(cockpit_window_right, "tu154b2/custom/anim/cockpit_window_right");
DREF(apu_rpm, "tu154b2/custom/gauges/eng/apu_rpm");
DREF(fuel_level, "tu154b2/custom/switchers/fuel/fuel_level");
DREF(fuel_flow_mode, "tu154b2/custom/switchers/fuel/fuel_flow_mode");
DREF(fuel_flow_on, "tu154b2/custom/switchers/fuel/fuel_flow_on");
DREF(pitot_heat_1, "tu154b2/custom/switchers/ovhd/pitot_heat_1");
DREF(pitot_heat_2, "tu154b2/custom/switchers/ovhd/pitot_heat_2");
DREF(pitot_heat_3, "tu154b2/custom/switchers/ovhd/pitot_heat_3");
DREF(to_ready, "tu154b2/custom/checklist/to_ready");
DREF(course_mk_1, "tu154b2/custom/tks/course_mk_1");
DREF(course_mk_2, "tu154b2/custom/tks/course_mk_2");
DREF(radioalt_dh_left, "tu154b2/custom/gauges/alt/radioalt_dh_left");
DREF(fuel_meter_summ, "tu154b2/custom/gauges/fuel/fuel_meter_summ");
DREF(pressure, "tu154b2/custom/gauges/alt/vbe_press_left");
SREF(frequency, "sim/cockpit2/radios/actuators/nav1_frequency_hz");
DREF(nav_pow_cc, "tu154b2/custom/radio/nav1_pow_cc");
DREF(obs, "tu154b2/custom/gauges/compas/pkp_obs_set_L");
DREF(ark15_cc_1, "tu154b2/custom/radio/ark15_L_cc");
DREF(ark15_cc_2, "tu154b2/custom/radio/ark15_R_cc");
DREF(absu_landing_on, "tu154b2/custom/switchers/console/absu_landing_on");
DREF(absu_speed_prepare, "tu154b2/custom/switchers/console/absu_speed_prepare");
DREF(at_1_lamp, "tu154b2/custom/lights/small/at_1");
DREF(at_2_lamp, "tu154b2/custom/lights/small/at_2");
DREF(joy_pitch, "tu154b2/custom/SC/yoke_pitch_ratio");
DREF(gears_green_left, "tu154b2/custom/lights/gears_green_left");
DREF(gears_green_front, "tu154b2/custom/lights/gears_green_front");
DREF(gears_green_right, "tu154b2/custom/lights/gears_green_right");

namespace voice_talk {
static double flight_status = 0.0;
static double flight_status_last = 10.0;
static double brake_chk_summ = 0.0;
static double reset_timer = 0.0;
double regular_talk() {
  VV.on_ground = G(deflection_mtr_1) + G(deflection_mtr_2) + G(deflection_mtr_3) > 0.1;
  VV.vvi_now = (G(vvi_L) + G(vvi_R)) * 0.00508 / 2.0;
  VV.ias_now = (G(ias_L) + G(ias_R)) * 1.852 / 2.0;
  VV.ias_grow = VV.ias_now > VV.ias_last;
  VV.ias_last = VV.ias_now;
  VV.flaps_diff = G(flap_left_ind) - VV.flaps_last_L + G(flap_right_ind) - VV.flaps_last_R;
  VV.flaps_last_L = G(flap_left_ind);
  VV.flaps_last_R = G(flap_right_ind);
  VV.stab_diff = G(stab_ind) - VV.stab_last;
  VV.stab_last = G(stab_ind);
  VV.trim_diff = std::fabs(G(int_pitch_trim) - VV.trim_last);
  VV.trim_last = G(int_pitch_trim);
  VV.slats_diff = G(slats) - VV.slats_last;
  VV.slats_last = G(slats);
  if (std::fabs(G(ail_L) - G(ail_R)) > 20.0) {
    VV.ail_chk = 1.0;
  }
  if (std::fabs(G(elevator_L) + G(elevator_R)) > 20.0) {
    VV.elev_chk = 1.0;
  }
  if (VV.on_ground && flight_status != 9.0 && G(rpm_high_1) < 10.0 && G(rpm_high_2) < 10.0 && G(rpm_high_3) < 10.0 && G(parking_brake) == 1.0) {
    flight_status = 0.0;
    VV.ready_to_taxi_said = 0.0;
    VV.check_brk_said = 0.0;
    VV.brk_chk_ok_said = 0.0;
    VV.eup_chk_said = 0.0;
    VV.engine_TO_said = 0.0;
    VV.ail_chk = 0.0;
    VV.elev_chk = 0.0;
  }
  if (flight_status == 0.0 && VV.on_ground && G(rpm_high_1) > 40.0 && G(rpm_high_2) > 40.0 && G(rpm_high_3) > 40.0 && G(rpm_high_1) < 90.0 && G(rpm_high_2) < 90.0 && G(rpm_high_3) < 90.0 && G(revers_flap_L) < 0.1 && G(revers_flap_R) < 0.1 && G(parking_brake) == 0.0 && G(l_brake_add) < 0.05 && G(r_brake_add) < 0.05) {
    flight_status = 1.0;
    VV.engine_TO_said = 0.0;
    VV.v_rise_said = 0.0;
    VV.v_160_said = 0.0;
    VV.v_200_said = 0.0;
    VV.v_220_said = 0.0;
    VV.v_240_said = 0.0;
    VV.v1_said = 0.0;
    VV.vr_said = 0.0;
    VV.v2_said = 0.0;
    VV.set_gear_up_said = 0.0;
    VV.gear_up_said = 0.0;
    VV.set_gear_ntr_said = 0.0;
    VV.gear_ntr_said = 0.0;
    VV.alt50_said = 0.0;
    VV.lights_off_said = 0.0;
    VV.v_330_said = 0.0;
    VV.v_360_said = 0.0;
  }
  if (VV.on_ground && (G(rpm_high_1) > 90.0 || G(rpm_high_2) > 90.0 || G(rpm_high_3) > 90.0) && G(parking_brake) == 0.0 && G(l_brake_add) < 0.05 && G(r_brake_add) < 0.05 && G(revers_flap_L) < 0.1 && G(revers_flap_R) < 0.1) {
    flight_status = 2.0;
    VV.press1013_said = 0.0;
  }
  if ((flight_status == 2.0 || flight_status == 6.0 || flight_status == 7.0) && (G(rpm_high_1) > 90.0 || G(rpm_high_2) > 90.0 || G(rpm_high_3) > 90.0) && !(VV.on_ground) && G(VVI) > 4.0 && G(rv5_alt) > 150.0) {
    flight_status = 3.0;
    VV.tks_set_counter = 0.0;
    VV.gear_down_cpt_said = 0.0;
    VV.gear_down_cop_said = 0.0;
    VV.gear_down_fact_cop_said = 0.0;
    VV.set_gear_ntr_2_said = 0.0;
    VV.gear_ntr_2_said = 0.0;
    VV.extend_lites_said = 0.0;
    VV.lites_full_said = 0.0;
    VV.rating_said = 0.0;
    VV.decision_said = 0.0;
  }
  if (!(VV.on_ground) && G(rv5_alt) > 550.0 && G(IAS) > 430.0 / 1.852 && G(VVI) < 4.0 && G(VVI) > -4.0) {
    flight_status = 4.0;
    VV.call_10_said = 0.0;
    VV.call_5_said = 0.0;
    VV.call_3_said = 0.0;
    VV.call_2_said = 0.0;
    VV.call_1_said = 0.0;
    VV.rating_said = 0.0;
    VV.decision_said = 0.0;
  }
  if ((flight_status == 3.0 || flight_status == 4.0) && !(VV.on_ground) && G(VVI) < -4.0) {
    flight_status = 5.0;
  }
  if (!(VV.on_ground) && G(rv5_alt) < 400.0 && G(VVI) < -3.0) {
    flight_status = 6.0;
    VV.spoilers_said = 0.0;
    VV.set_reverse_said = 0.0;
    VV.reverse_off_said = 0.0;
    VV.remove_flaps_said = 0.0;
  }
  if (flight_status == 6.0 && !(VV.on_ground) && G(rv5_alt) < 150.0 && G(VVI) > 3.0 && (G(rpm_high_1) > 90.0 || G(rpm_high_2) > 90.0 || G(rpm_high_3) > 90.0)) {
    flight_status = 7.0;
    VV.press1013_said = 0.0;
    VV.v_rise_said = 0.0;
    VV.v_160_said = 0.0;
    VV.v_200_said = 0.0;
    VV.v_220_said = 0.0;
    VV.v_240_said = 0.0;
    VV.set_gear_up_said = 0.0;
    VV.gear_up_said = 0.0;
    VV.set_gear_ntr_said = 0.0;
    VV.gear_ntr_said = 0.0;
    VV.alt50_said = 0.0;
    VV.lights_off_said = 0.0;
    VV.v_330_said = 0.0;
    VV.v_360_said = 0.0;
  }
  if ((flight_status == 6.0 || flight_status == 2.0) && VV.on_ground && G(groundspeed) > 5.0 / 3.6 && G(groundspeed) < 350.0 / 3.6 && (G(rpm_high_1) > 40.0 || G(rpm_high_2) > 40.0 || G(rpm_high_3) > 40.0) && G(rpm_high_1) < 70.0 && G(rpm_high_2) < 70.0 && G(rpm_high_3) < 70.0) {
    flight_status = 8.0;
    VV.on_brakes_said = 0.0;
  }
  if (flight_status == 8.0 && VV.on_ground && (G(rpm_high_1) > 40.0 || G(rpm_high_2) > 40.0 || G(rpm_high_3) > 40.0) && G(rpm_high_1) < 90.0 && G(rpm_high_2) < 90.0 && G(rpm_high_3) < 90.0 && G(parking_brake) == 1.0) {
    flight_status = 9.0;
    VV.press1013_said = 0.0;
  }
  if (G(reset_crew) == 1.0 || (flight_status == 9.0 && VV.on_ground && G(rpm_high_1) < 5.0 && G(rpm_high_2) < 5.0 && G(rpm_high_3) < 5.0 && G(parking_brake) == 1.0 && G(apu_n1) < 5.0)) {
    LOG("FLIGHT RESET");
    flight_status = 0.0;
    VV.apu_start_said = 0.0;
    VV.eng_start_check_said = 0.0;
    VV.gnd_eng_start_check_ok_said = 0.0;
    VV.gnd_doors_open_said = 0.0;
    VV.gnd_covers_said = 0.0;
    VV.gnd_blocks_said = 0.0;
    VV.away_from_eng_said = 0.0;
    VV.starting_eng1_said = 0.0;
    VV.starting_eng2_said = 0.0;
    VV.starting_eng3_said = 0.0;
    VV.engines_go_said = 0.0;
    VV.generators_on_said = 0.0;
    VV.ail_chk = 0.0;
    VV.elev_chk = 0.0;
  }
  if (flight_status == 0.0 && flight_status_last != flight_status) {
    LOG("PREPARE");
  } else if (flight_status == 1.0 && flight_status_last != flight_status) {
    LOG("TAXI BEFORE TAKEOFF");
  } else if (flight_status == 2.0 && flight_status_last != flight_status) {
    LOG("TAKEOFF");
  } else if (flight_status == 3.0 && flight_status_last != flight_status) {
    LOG("CLIMB");
  } else if (flight_status == 4.0 && flight_status_last != flight_status) {
    LOG("FLIGHT");
  } else if (flight_status == 5.0 && flight_status_last != flight_status) {
    LOG("DESCEND");
  } else if (flight_status == 6.0 && flight_status_last != flight_status) {
    LOG("APPROACH");
  } else if (flight_status == 7.0 && flight_status_last != flight_status) {
    LOG("TOGA");
  } else if (flight_status == 8.0 && flight_status_last != flight_status) {
    LOG("TAXI AFTER LANDING");
  } else if (flight_status == 9.0 && flight_status_last != flight_status) {
    LOG("ON RAMP AFTER LANDING");
  }
  flight_status_last = flight_status;
  if ((flight_status == 1.0 || flight_status == 8.0) && !(VV.turn63on_said) && G(nosewheel_turn_sel) == 1.0 && VV.on_ground) {
    VV.turn63on_said = 1.0;
    double num = find_empty();
    put(num, PH(ENG, "turn_63_on"), 2.0);
  }
  if (G(nosewheel_turn_sel) == 0.0) {
    VV.turn63on_said = 0.0;
  }
  if (!(VV.valves_closed_said) && G(rpm_high_1) >= 77.0 && G(rpm_high_2) >= 79.3 && G(rpm_high_3) >= 78.2 && (flight_status == 1.0 || flight_status == 2.0)) {
    VV.valves_closed_said = 1.0;
    double num = find_empty();
    put(num, PH(ENG, "valves_closed"), 3.0);
  }
  if (G(rpm_high_1) < 65.0 && G(rpm_high_2) < 65.0 && G(rpm_high_3) < 65.0 && VV.on_ground) {
    VV.valves_closed_said = 0.0;
  }
  if (!(VV.ap_on_said) && G(roll_main_mode) == 2.0 && G(pitch_main_mode) == 2.0) {
    VV.ap_on_said = 1.0;
    double num = find_empty();
    put(num, PH(CPT, "ap_enable"), 2.0);
  }
  if (G(roll_main_mode) < 2.0 && G(pitch_main_mode) < 2.0) {
    VV.ap_on_said = 0.0;
  }
  if (!(VV.at_on_said) && G(stu_mode) > 2.0 && !(VV.on_ground)) {
    VV.at_on_said = 1.0;
    double num = find_empty();
    put(num, PH(ENG, "at_on"), 2.0);
  } else if (G(stu_mode) < 3.0) {
    VV.at_on_said = 0.0;
  }
  if (!(VV.reverse_on_said) && G(revers_flap_L) > 0.5 && G(revers_flap_R) > 0.5) {
    VV.reverse_on_said = 1.0;
    double num = find_empty();
    put(num, PH(ENG, "reverse_on"), 2.0);
  } else if (G(revers_flap_L) < 0.1 && G(revers_flap_R) < 0.1) {
    VV.reverse_on_said = 0.0;
  }
  VV.flaps_count = VV.flaps_count + passed_time;
  if (std::fabs(VV.flaps_diff) > 0.02) {
    VV.flaps_count = 0.0;
  }
  if (!(VV.flaps_ext_said) && VV.flaps_diff > 0.02 && std::fabs(VV.flaps_last_L - VV.flaps_last_R) < 1.0) {
    VV.flaps_ext_said = 1.0;
    VV.flaps_retr_said = 0.0;
    double num = find_empty();
    put(num, PH(NAV, "flaps_extending"), 2.0);
  }
  if (!(VV.flaps_retr_said) && VV.flaps_diff < -0.02 && std::fabs(VV.flaps_last_L - VV.flaps_last_R) < 1.0 && flight_status != 8.0) {
    VV.flaps_retr_said = 1.0;
    VV.flaps_ext_said = 0.0;
    double num = find_empty();
    put(num, PH(NAV, "flaps_retracting"), 2.0);
  }
  if (VV.flaps_count > 2.0) {
    VV.flaps_ext_said = 0.0;
    VV.flaps_retr_said = 0.0;
  }
  if (!(VV.slats_ext_said) && VV.slats_diff > 0.0001 && (VV.flaps_ext_said || G(slat_man) == 1.0)) {
    VV.slats_ext_said = 1.0;
    VV.slats_retr_said = 0.0;
    double num = find_empty();
    put(num, PH(NAV, "slats_extending"), 2.0);
  }
  if (!(VV.slats_retr_said) && VV.slats_diff < -0.0001 && (VV.flaps_retr_said || G(slat_man) == -1.0) && flight_status != 8.0) {
    VV.slats_retr_said = 1.0;
    VV.slats_ext_said = 0.0;
    VV.slats_out_said = 0.0;
    double num = find_empty();
    put(num, PH(NAV, "slats_retracting"), 2.0);
  }
  if (VV.trim_diff != 0.0 || G(stab_man_cap) == 1.0) {
    VV.trim_count = 0.0;
  }
  VV.trim_count = VV.trim_count + passed_time;
  if (!(VV.stab_move_said) && std::fabs(VV.stab_diff) > 0.001 && VV.trim_count > 2.0 && (VV.flaps_ext_said || VV.flaps_retr_said) && VV.stab_count > 1.0 && flight_status != 8.0) {
    VV.stab_move_said = 1.0;
    VV.stab_moved = 1.0;
    VV.stab_count = 0.0;
    double num = find_empty();
    put(num, PH(NAV, "stab_move"), 2.0);
  }
  if (VV.trim_diff == 0.0 && VV.stab_diff == 0.0) {
    VV.stab_count = VV.stab_count + passed_time;
  }
  if (VV.flaps_count > 1.0) {
    if (!(VV.flaps_0_said) && VV.flaps_last_L < 2.0 && VV.stab_last < 0.2 && VV.slats_last < 0.001) {
      VV.flaps_0_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "flaps_0"), 3.0);
    } else if (!(VV.flaps_15_said) && VV.flaps_last_L > 13.0 && VV.flaps_last_L < 17.0) {
      VV.flaps_15_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "flaps_15"), 2.0);
    } else if (!(VV.flaps_28_said) && VV.flaps_last_L > 26.0 && VV.flaps_last_L < 30.0) {
      VV.flaps_28_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "flaps_28"), 2.0);
    } else if (!(VV.flaps_36_said) && VV.flaps_last_L > 34.0 && VV.flaps_last_L < 38.0) {
      VV.flaps_36_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "flaps_36"), 2.0);
    } else if (!(VV.flaps_45_said) && VV.flaps_last_L > 43.0) {
      VV.flaps_45_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "flaps_45"), 2.0);
    }
    if (!(VV.stab_0_said) && VV.stab_moved && VV.stab_last < 0.2 && !(VV.flaps_0_said) && VV.stab_diff == 0.0) {
      VV.stab_0_said = 1.0;
      VV.stab_15_said = 1.0;
      VV.stab_30_said = 1.0;
      VV.stab_55_said = 1.0;
      VV.stab_moved = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "stab_0"), 2.0);
    } else if (!(VV.stab_15_said) && VV.stab_moved && VV.stab_last > 1.3 && VV.stab_last < 1.7 && VV.stab_diff == 0.0) {
      VV.stab_0_said = 1.0;
      VV.stab_15_said = 1.0;
      VV.stab_30_said = 1.0;
      VV.stab_55_said = 1.0;
      VV.stab_moved = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "stab_15"), 2.0);
    } else if (!(VV.stab_30_said) && VV.stab_moved && VV.stab_last > 2.8 && VV.stab_last < 3.2 && VV.stab_diff == 0.0) {
      VV.stab_0_said = 1.0;
      VV.stab_15_said = 1.0;
      VV.stab_30_said = 1.0;
      VV.stab_55_said = 1.0;
      VV.stab_moved = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "stab_30"), 2.0);
    } else if (!(VV.stab_55_said) && VV.stab_moved && VV.stab_last > 5.3 && VV.stab_diff == 0.0) {
      VV.stab_0_said = 1.0;
      VV.stab_15_said = 1.0;
      VV.stab_30_said = 1.0;
      VV.stab_55_said = 1.0;
      VV.stab_moved = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "stab_55"), 2.0);
    }
    if (!(VV.slats_out_said) && VV.slats_last > 0.9 && VV.slats_diff == 0.0) {
      VV.slats_out_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "slats_retracted"), 2.0);
    }
    if (VV.stab_count > 1.0) {
      VV.stab_move_said = 0.0;
    }
  } else {
    VV.flaps_0_said = 0.0;
    VV.flaps_15_said = 0.0;
    VV.flaps_28_said = 0.0;
    VV.flaps_36_said = 0.0;
    VV.flaps_45_said = 0.0;
    VV.stab_0_said = 0.0;
    VV.stab_15_said = 0.0;
    VV.stab_30_said = 0.0;
    VV.stab_55_said = 0.0;
  }
  if (flight_status == 0.0) {
    VV.apu_start = G(apu_main_switch) == 1.0 && G(apu_start_mode) == 1.0 && G(apu_n1) < 10.0 && G(apu_fuel_p) > 0.8 && G(apu_doors) > 0.9;
    if (VV.apu_start && !(VV.apu_start_said)) {
      VV.apu_start_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "start_apu"), 2.0);
      put(num + 1.0, PH(GND, "apu_start_ready"), 3.0);
    }
    VV.eng_panel_open = G(starter_cap) == 1.0 && G(starter_switch) == 1.0 && G(starter_mode) == 1.0;
    VV.engines_not_started = G(eng_rpm1) < 5.0 && G(eng_rpm2) < 5.0 && G(eng_rpm3) < 5.0;
    if (!(VV.eng_start_check_said) && VV.eng_panel_open && VV.engines_not_started) {
      VV.eng_start_check_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "check_before_start"), 2.0);
    }
    VV.eng_start_ready = G(engine_caps) + G(gear_blocks) + G(sensors_caps) + G(slider_3) + G(slider_4) + G(slider_5) + G(slider_6) + G(slider_7) == 0.0;
    if (VV.eng_start_check_said && !(VV.gnd_eng_start_check_ok_said) && VV.eng_start_ready) {
      VV.gnd_eng_start_check_ok_said = 1.0;
      VV.gnd_doors_open_said = 1.0;
      VV.gnd_covers_said = 1.0;
      VV.gnd_blocks_said = 1.0;
      double num = find_empty();
      put(num, PH(GND, "eng_start_ready"), 5.0);
    }
    if (VV.eng_start_check_said && !(VV.gnd_doors_open_said) && G(slider_3) + G(slider_4) + G(slider_5) + G(slider_6) + G(slider_7) != 0.0) {
      VV.gnd_doors_open_said = 1.0;
      double num = find_empty();
      put(num, PH(GND, "doors_open"), 3.0);
    }
    if (VV.eng_start_check_said && !(VV.gnd_covers_said) && G(engine_caps) + G(sensors_caps) != 0.0) {
      VV.gnd_covers_said = 1.0;
      double num = find_empty();
      put(num, PH(GND, "covers_not_removed"), 3.0);
    }
    if (VV.eng_start_check_said && !(VV.gnd_blocks_said) && G(gear_blocks) != 0.0) {
      VV.gnd_blocks_said = 1.0;
      double num = find_empty();
      put(num, PH(GND, "blocks_not_removed"), 3.0);
    }
    VV.away_from_eng = G(apd_working_1) == 1.0 || G(apd_working_2) == 1.0 || G(apd_working_3) == 1.0;
    if (VV.away_from_eng && !(VV.away_from_eng_said)) {
      VV.away_from_eng_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "clear_engines"), 1.0);
    }
    if (G(apd_working_1) == 1.0 && !(VV.starting_eng1_said)) {
      VV.starting_eng1_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "start_1"), 3.0);
      put(num + 1.0, PH(GND, "start_1"), 1.0);
    }
    if (G(apd_working_2) == 1.0 && !(VV.starting_eng2_said)) {
      VV.starting_eng2_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "start_2"), 3.0);
      put(num + 1.0, PH(GND, "start_2"), 1.0);
    }
    if (G(apd_working_3) == 1.0 && !(VV.starting_eng3_said)) {
      VV.starting_eng3_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "start_3"), 3.0);
      put(num + 1.0, PH(GND, "start_3"), 1.0);
    }
    VV.engines_started = G(eng_rpm1) > 60.0 && G(eng_rpm2) > 60.0 && G(eng_rpm3) > 60.0;
    if (VV.engines_started && !(VV.engines_go_said)) {
      VV.engines_go_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "engines_run"), 2.0);
      put(num + 1.0, PH(GND, "engines_run"), 2.0);
    }
    if (!(VV.generators_on_said) && G(sim_gen1_on) + G(sim_gen2_on) + G(sim_gen3_on) == 3.0) {
      VV.generators_on_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "generators_on"), 3.0);
      put(num + 1.0, PH(CPT, "turn_on_users"), 2.0);
      put(num + 2.0, PH(CPT, "engies_go_goodbye"), 5.0);
      put(num + 3.0, PH(GND, "good_bye"), 2.0);
      find_remove(PH(ENG, "engines_run"));
      find_remove(PH(GND, "engines_run"));
    }
  } else if (flight_status == 1.0) {
    if (G(parking_brake) == 0.0 && !(VV.ready_to_taxi_said) && !(VV.eng_TO_mode)) {
      VV.ready_to_taxi_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "ready_to_taxi"), 3.0);
      put(num + 1.0, PH(CPT, "attention_start_taxi"), 5.0);
    }
    if (VV.ready_to_taxi_said) {
      VV.taxi_count = VV.taxi_count + passed_time;
    }
    if (VV.eng_TO_mode || !(VV.on_ground)) {
      VV.taxi_count = 0.0;
    }
    if (VV.taxi_count > 5.0 && !(VV.check_brk_said) && VV.ready_to_taxi_said) {
      VV.check_brk_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "check_brakes"), 3.0);
    }
    if (!(VV.brk_chk_ok_said)) {
      brake_chk_summ = brake_chk_summ + (G(l_brake_add) + G(r_brake_add) + G(emer_brake)) * passed_time;
    } else {
      brake_chk_summ = 0.0;
    }
    if (brake_chk_summ > 1.9 && !(VV.brk_chk_ok_said) && VV.check_brk_said) {
      VV.brk_chk_ok_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "brakes_check"), 2.0);
    }
    if (VV.taxi_count < 1.0) {
      VV.eup_last = G(turn_rate_ind);
      VV.course_last = G(big_course_needle);
    } else {
      VV.course_diff = G(big_course_needle) - VV.course_last;
      if (VV.course_diff > 180.0) {
        VV.course_diff = VV.course_diff - 360.0;
      } else if (VV.course_diff < -180.0) {
        VV.course_diff = VV.course_diff + 360.0;
      }
      VV.eup_diff = G(turn_rate_ind) - VV.eup_last;
    }
    if (!(VV.eup_chk_said) && VV.taxi_count > 10.0 && ((VV.course_diff > 20.0 && VV.eup_diff > 5.0) || (VV.course_diff < -20.0 && VV.eup_diff < -5.0))) {
      VV.eup_chk_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "tks_eup"), 3.0);
    }
    VV.eng_TO_mode = G(rpm_high_1) > 90.0 && G(rpm_high_2) > 90.0 && G(rpm_high_3) > 90.0;
    if (!(VV.engine_TO_said) && VV.eng_TO_mode) {
      VV.engine_TO_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "takeoff_mode"), 3.0);
      put(num + 1.0, PH(ENG, "takeoff_mode"), 3.0);
    }
  } else if (flight_status == 2.0) {
    if (!(VV.engine_TO_said)) {
      VV.engine_TO_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "takeoff_mode"), 3.0);
      put(num + 1.0, PH(ENG, "takeoff_mode"), 3.0);
    }
    VV.v1_spd = G(v1_15);
    VV.vr_spd = G(vr_15);
    VV.v2_spd = G(v2_15);
    if (VV.flaps_last_L < 30.0 && VV.flaps_last_L > 26.0 && VV.flaps_last_R < 30.0 && VV.flaps_last_R > 26.0) {
      VV.v1_spd = G(v1_28);
      VV.vr_spd = G(vr_28);
      VV.v2_spd = G(v2_28);
    }
    if (VV.ias_grow && G(rpm_high_1) > 90.0 && G(rpm_high_2) > 90.0 && G(rpm_high_3) > 90.0) {
      if (!(VV.v1_said) && VV.ias_now > VV.v1_spd - 5.0 && VV.on_ground) {
        VV.v1_said = 1.0;
        double num = find_empty();
        put(num, PH(NAV, "v1"), 1.0);
        VV.v_rise_said = 1.0;
        VV.v_160_said = 1.0;
        VV.v_200_said = 1.0;
        VV.v_220_said = 1.0;
        VV.v_240_said = 1.0;
        find_remove(PH(NAV, "spd_240"));
        find_remove(PH(NAV, "spd_220"));
        find_remove(PH(NAV, "spd_200"));
        find_remove(PH(NAV, "spd_160"));
        find_remove(PH(NAV, "spd_alive"));
      } else if (!(VV.vr_said) && VV.ias_now > VV.vr_spd && VV.on_ground) {
        VV.vr_said = 1.0;
        double num = find_empty();
        put(num, PH(NAV, "rotate"), 1.0);
      } else if (!(VV.v2_said) && VV.ias_now > VV.v2_spd && VV.vvi_now > 1.0) {
        VV.v2_said = 1.0;
        double num = find_empty();
        put(num, PH(NAV, "pos_rate"), 2.0);
        put(num + 1.0, PH(CPT, "gear_up"), 2.0);
      }
      if (!(VV.v_240_said) && VV.ias_now > 235.0 && !(VV.v1_said) && VV.on_ground) {
        VV.v_240_said = 1.0;
        VV.v_220_said = 1.0;
        VV.v_200_said = 1.0;
        VV.v_rise_said = 1.0;
        double num = find_empty();
        put(num, PH(NAV, "spd_240"), 1.0);
      } else if (!(VV.v_220_said) && VV.ias_now > 215.0 && !(VV.v1_said) && VV.on_ground) {
        VV.v_220_said = 1.0;
        VV.v_200_said = 1.0;
        VV.v_rise_said = 1.0;
        double num = find_empty();
        put(num, PH(NAV, "spd_220"), 1.0);
      } else if (!(VV.v_200_said) && VV.ias_now > 195.0 && !(VV.v1_said) && VV.on_ground) {
        VV.v_200_said = 1.0;
        VV.v_rise_said = 1.0;
        double num = find_empty();
        put(num, PH(NAV, "spd_200"), 1.0);
      } else if (!(VV.v_rise_said) && VV.ias_now > 130.0 && VV.on_ground) {
        VV.v_rise_said = 1.0;
        double num = find_empty();
        put(num, PH(NAV, "spd_alive"), 2.0);
      }
    }
    if (!(VV.set_gear_up_said) && G(gear_lever) == -1.0) {
      VV.set_gear_up_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "gear_up"), 2.0);
    }
    if (!(VV.gear_up_said) && G(gear1_deploy) + G(gear2_deploy) + G(gear3_deploy) == 0.0 && G(gear_lever) == -1.0) {
      VV.gear_up_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "gears_up"), 2.0);
    }
    if (!(VV.set_gear_ntr_said) && VV.gear_up_said && VV.flaps_0_said) {
      VV.set_gear_ntr_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "gear_neutr"), 2.0);
    }
    if (!(VV.gear_ntr_said) && VV.set_gear_ntr_said && G(gear_lever) == 0.0) {
      VV.gear_ntr_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "gear_lever_neutr"), 3.0);
    }
    if (!(VV.alt50_said) && G(rv5_alt) > 45.0 && !(VV.on_ground) && VV.v2_said) {
      VV.alt50_said = 1.0;
      double num = find_empty();
      if (G(rv5_alt) < 65.0) {
        put(num, PH(NAV, "alt_50"), 2.0);
      }
      if (G(landing_ext_set_L) + G(landing_ext_set_R) == 2.0 && G(landing_mode_set_L) == 1.0 && G(landing_mode_set_R) == 1.0) {
        num = find_empty();
        put(num, PH(CPT, "lights_off"), 3.0);
      }
    }
    if (!(VV.lights_off_said) && G(landing_ext_set_L) + G(landing_ext_set_R) == 0.0 && G(landing_mode_set_L) == 0.0 && G(landing_mode_set_R) == 0.0 && VV.alt50_said) {
      VV.lights_off_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "lights_off"), 2.0);
    }
    if (!(VV.v_360_said) && VV.ias_now > 355.0 && VV.ias_grow) {
      VV.v_360_said = 1.0;
      VV.v_330_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "spd_360"), 2.0);
      if (VV.flaps_last_L > 10.0) {
        put(num + 1.0, PH(CPT, "flaps_0"), 1.0);
      }
    } else if (!(VV.v_330_said) && VV.ias_now > 325.0 && VV.ias_grow) {
      VV.v_330_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "spd_330"), 2.0);
      if (VV.flaps_last_L > 16.0) {
        put(num + 1.0, PH(CPT, "flaps_15"), 2.0);
      }
    }
  } else if (flight_status == 3.0) {
    if (!(VV.set_gear_up_said) && G(gear_lever) == -1.0) {
      VV.set_gear_up_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "gear_up"), 2.0);
    }
    if (!(VV.gear_up_said) && G(gear1_deploy) + G(gear2_deploy) + G(gear3_deploy) == 0.0 && G(gear_lever) == -1.0) {
      VV.gear_up_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "gears_up"), 2.0);
    }
    if (!(VV.set_gear_ntr_said) && VV.gear_up_said && VV.flaps_0_said) {
      VV.set_gear_ntr_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "gear_neutr"), 2.0);
    }
    if (!(VV.gear_ntr_said) && VV.set_gear_ntr_said && G(gear_lever) == 0.0) {
      VV.gear_ntr_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "gear_lever_neutr"), 3.0);
    }
    if (!(VV.v_360_said) && VV.ias_now > 355.0 && VV.ias_grow) {
      VV.v_360_said = 1.0;
      VV.v_330_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "spd_360"), 2.0);
      if (VV.flaps_last_L > 10.0) {
        put(num + 1.0, PH(CPT, "flaps_0"), 1.0);
      }
    } else if (!(VV.v_330_said) && VV.ias_now > 325.0 && VV.ias_grow) {
      VV.v_330_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "spd_330"), 2.0);
      if (VV.flaps_last_L > 16.0) {
        put(num + 1.0, PH(CPT, "flaps_15"), 2.0);
      }
    }
    if (!(VV.press1013_said) && G(rv5_alt) > 600.0 && G(pressure_L) == 1013.0 && G(pressure_R) == 1013.0) {
      VV.press1013_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "pressure_1013"), 2.0);
    }
  } else if (flight_status == 4.0) {
    if (!(VV.press1013_said) && G(rv5_alt) > 600.0 && G(pressure_L) == 1013.0 && G(pressure_R) == 1013.0) {
      VV.press1013_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "pressure_1013"), 2.0);
    }
    if (G(tks_course_set) != 0.0 && VV.tks_set_counter > 600.0) {
      VV.tks_set_counter = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "set_ort_course"), 2.0);
    }
    if (G(tks_course_set) == 0.0) {
      VV.tks_set_counter = VV.tks_set_counter + passed_time;
    }
  } else if (flight_status == 5.0 || flight_status == 6.0) {
    if (G(tks_course_set) != 0.0 && VV.tks_set_counter > 600.0) {
      VV.tks_set_counter = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "set_ort_course"), 2.0);
    }
    if (G(tks_course_set) == 0.0) {
      VV.tks_set_counter = VV.tks_set_counter + passed_time;
    }
    VV.gear_deployed = G(gear1_deploy) == 1.0 && G(gear2_deploy) == 1.0 && G(gear3_deploy) == 1.0;
    VV.gear_retracted = G(gear1_deploy) < 0.1 && G(gear2_deploy) < 0.1 && G(gear3_deploy) < 0.1;
    if (!(VV.gear_down_cpt_said) && VV.gear_retracted && G(rv5_alt) < 500.0 && VV.ias_now < 450.0) {
      VV.gear_down_cpt_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "gear_down"), 1.0);
    }
    if (!(VV.gear_down_cop_said) && VV.gear_down_cpt_said && G(gear_lever) == 1.0) {
      VV.gear_down_cop_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "down_gear"), 1.0);
    }
    if (!(VV.gear_down_fact_cop_said) && VV.gear_deployed && VV.gear_down_cop_said) {
      VV.gear_down_fact_cop_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "gear_down"), 1.0);
    }
    if (VV.gear_deployed && VV.gear_down_fact_cop_said) {
      VV.gear_down_counter = VV.gear_down_counter + passed_time;
    } else {
      VV.gear_down_counter = 0.0;
    }
    if (!(VV.set_gear_ntr_2_said) && VV.gear_down_counter > 15.0) {
      VV.set_gear_ntr_2_said = 1.0;
      double num = find_empty();
      put(num, PH(ENG, "gear_neutr"), 2.0);
    }
    if (!(VV.gear_ntr_2_said) && VV.set_gear_ntr_2_said && G(gear_lever) == 0.0) {
      VV.gear_ntr_2_said = 1.0;
      double num = find_empty();
      put(num, PH(COP, "gear_lever_neutr"), 2.0);
      put(num + 1.0, PH(ENG, "gear_down"), 2.0);
    }
    if (!(VV.extend_lites_said) && VV.gear_down_cpt_said && VV.flaps_last_L > 27.0 && G(landing_ext_set_L) + G(landing_ext_set_R) == 0.0 && VV.ias_now < 300.0) {
      VV.extend_lites_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "lights_out"), 2.0);
    }
    if (!(VV.lites_full_said) && VV.extend_lites_said && VV.flaps_last_L > 27.0 && G(rv5_alt) < 200.0) {
      VV.lites_full_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "lights_landing"), 2.0);
    }
    callouts::heights(G(rv5_alt), VV.vvi_now, VV.on_ground != 0.0);
    if (!(VV.rating_said) && !(VV.on_ground) && VV.vvi_now < 0.0 && (G(rv_angle) - G(dh_set) < 40.0 || G(rv5_alt) < 60.0) && G(rv5_alt) < 300.0) {
      VV.rating_said = 1.0;
      add_important(Phr{(double)(PH(NAV, "score")), (double)(1.0)});
    }
    if (!(VV.decision_said) && !(VV.on_ground) && VV.vvi_now < 0.0 && G(rv_lamp) > 0.0 && G(rv_test_btn) != 1.0 && G(rv5_alt) < 300.0) {
      VV.decision_said = 1.0;
      add_important(Phr{(double)(PH(NAV, "minimums")), (double)(1.0)});
    }
  } else if (flight_status == 7.0) {
    flight_status = 2.0;
  } else if (flight_status == 8.0) {
    if (!(VV.spoilers_said) && G(spoilers_lever) > 0.5 && G(spoilers_inn_left) > 0.5 && G(spoilers_inn_right) > 0.5) {
      VV.spoilers_said = 1.0;
      double num = find_empty();
      put(num, PH(NAV, "spoilers_out"), 2.0);
    } else if (G(spoilers_lever) < 0.1 && G(spoilers_inn_left) < 0.1 && G(spoilers_inn_right) < 0.1) {
      VV.spoilers_said = 0.0;
    }
    if (!(VV.set_reverse_said) && !(VV.reverse_off_said) && G(revers_flap_L) < 0.1 && G(revers_flap_R) < 0.1) {
      VV.set_reverse_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "reverse"), 2.0);
    }
    if (!(VV.reverse_off_said) && G(revers_flap_L) > 0.8 && G(revers_flap_R) > 0.8 && VV.ias_now < 160.0) {
      VV.reverse_off_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "reverse_off"), 2.0);
    }
    if (!(VV.remove_flaps_said) && G(groundspeed) < 10.0) {
      VV.remove_flaps_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "remove_flaps_lights"), 3.0);
    }
  } else if (flight_status == 9.0) {
    if (!(VV.on_brakes_said) && G(groundspeed) < 1.0 && G(parking_brake) == 1.0) {
      VV.on_brakes_said = 1.0;
      double num = find_empty();
      put(num, PH(CPT, "parking_brakes"), 3.0);
    }
  }
  reset_timer = reset_timer + passed_time;
  if (G(reset_crew) == 1.0) {
    reset_timer = 0.0;
  }
  return 0;
}
}

namespace chk_before_start {
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_1() {
  if (!(checklist_started) && G(checklist_selected) == 1.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "befor_eng_run"), 2.0);
    speak_timer = 2.0;
  }
  if (G(checklist_selected) != 1.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_1) == 0.0) {
      stage = 2.0;
      stage_status = 0.0;
    }
    if (stage == 2.0 && G(fishka_2) == 0.0) {
      stage = 3.0;
      stage_status = 0.0;
    }
    if (stage == 3.0 && G(fishka_3) == 0.0) {
      stage = 4.0;
      stage_status = 0.0;
    }
    if (stage == 4.0 && G(fishka_4) == 0.0) {
      stage = 5.0;
      stage_status = 0.0;
    }
    if (stage == 5.0 && G(fishka_5) == 0.0) {
      stage = 6.0;
      stage_status = 0.0;
    }
    if (stage == 6.0 && G(fishka_6) == 0.0) {
      stage = 7.0;
      stage_status = 0.0;
    }
    if (stage == 7.0 && G(fishka_7) == 0.0) {
      stage = 8.0;
      stage_status = 0.0;
    }
    if (stage == 8.0 && G(fishka_8) == 0.0) {
      stage = 9.0;
      stage_status = 0.0;
    }
    if (stage == 9.0 && G(fishka_9) == 0.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "recorder"), 1.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(mars_on) != 1.0 && G(bus27_volt_left) < 13.0 && G(bus27_volt_right) < 13.0) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(mars_on) == 1.0 && (G(bus27_volt_left) > 13.0 || G(bus27_volt_right) > 13.0)) {
      double num = find_empty();
      put(num, PH(COP, "turned_on"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_1, 0.0);
  }
  if (stage == 2.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "plugs_keys_rod"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0)) {
      double num = find_empty();
      put(num, PH(ENG, "on_board"), 1.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 2.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_2, 0.0);
  }
  if (stage == 3.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "doors"), 1.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(door1) + G(door2) + G(door3) + G(door4) + G(door5) > 0.0) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(door1) + G(door2) + G(door3) + G(door4) + G(door5) == 0.0) {
      double num = find_empty();
      put(num, PH(ENG, "closed_tablo_off"), 3.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 3.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_3, 0.0);
  }
  if (stage == 4.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "msrp_ssos_rv1"), 3.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && (G(msrp_27_L_cc) + G(msrp_27_R_cc) == 0.0 || G(rv_flag) == 1.0)) {
      double num = find_empty();
      put(num, PHF(NAV, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(msrp_27_L_cc) + G(msrp_27_R_cc) > 0.0 && G(rv_flag) == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "switch_on_date"), 3.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 4.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_4, 0.0);
  }
  if (stage == 5.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "fuel_pumps"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(pump_tank1_1) + G(pump_tank1_2) + G(pump_tank1_3) + G(pump_tank1_4) < 4.0 || G(pump_tank2_left) + G(pump_tank2_right) + G(pump_tank3_left) + G(pump_tank3_right) < 4.0)) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(pump_tank1_1) + G(pump_tank1_2) + G(pump_tank1_3) + G(pump_tank1_4) == 4.0 && G(pump_tank2_left) + G(pump_tank2_right) + G(pump_tank3_left) + G(pump_tank3_right) == 4.0) {
      double num = find_empty();
      put(num, PH(ENG, "pumps_on"), 3.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 5.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_5, 0.0);
  }
  if (stage == 6.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "pressure_hydraulic_systems"), 4.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(gs_press_1) < 145.0 || G(gs_press_2) < 145.0 || G(gs_press_3) < 145.0)) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(gs_press_1) >= 150.0 && G(gs_press_2) >= 150.0 && G(gs_press_3) >= 150.0) {
      double num = find_empty();
      put(num, PH(ENG, "210"), 2.0);
      speak_timer = 2.0;
      stage_status = 3.0;
    }
    if (stage_status == 3.0 && (G(gear_brake_press_L) < 100.0 || G(gear_brake_press_R) < 100.0)) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 4.0;
    }
    if ((stage_status == 3.0 || stage_status == 4.0) && G(gear_brake_press_L) >= 100.0 && G(gear_brake_press_R) >= 100.0) {
      double num = find_empty();
      put(num, PH(COP, "120"), 2.0);
      speak_timer = 2.0;
      stage_status = 5.0;
    }
    if (stage_status == 5.0 && G(gs_press_4) < 180.0) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 6.0;
    }
    if ((stage_status == 5.0 || stage_status == 6.0) && G(gs_press_4) >= 180.0) {
      double num = find_empty();
      if (G(gs_press_4) >= 200.0) {
        put(num, PH(ENG, "210"), 2.0);
      } else {
        put(num, PH(ENG, "180"), 2.0);
      }
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 6.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_6, 0.0);
  }
  if (stage == 7.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "trim"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(trimm_zero_course) < 0.2 || G(trimm_zero_roll) < 0.2 || G(trimm_zero_pitch) < 0.2)) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(trimm_zero_course) > 0.2 && G(trimm_zero_roll) > 0.2 && G(trimm_zero_pitch) > 0.2) {
      double num = find_empty();
      put(num, PH(CPT, "neutral"), 2.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 7.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_7, 0.0);
  }
  if (stage == 8.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "takeoff_data"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0) {
      double num = find_empty();
      put(num, PH(COP, "weight"), 1.0);
      cop_say_num(std::floor(G(weight_actual) / 1000.0 + 0.5), 3.0, lang);
      put(num + 4.0, PH(COP, "cg_pos"), 1.0);
      cop_say_num(std::floor(G(cg_pos_actual) + 0.5), 2.0, lang);
      put(num + 7.0, PH(NAV, "V1"), 1.0);
      nav_say_num(std::floor(G(v1_15) + 0.5), 3.0, lang);
      put(num + 11.0, PH(NAV, "Vr"), 1.0);
      nav_say_num(std::floor(G(vr_15) + 0.5), 3.0, lang);
      put(num + 15.0, PH(NAV, "V2"), 1.0);
      nav_say_num(std::floor(G(v2_15) + 0.5), 3.0, lang);
      speak_timer = 13.0;
      stage_status = 10.0;
    }
  }
  if (stage == 8.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_8, 0.0);
  }
  if (stage == 9.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "stabilizer"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0)) {
      double num = find_empty();
      if (G(stab_setting) == 0.0) {
        put(num, PH(CPT, "stab_set_b"), 2.0);
      } else if (G(stab_setting) == 1.0) {
        put(num, PH(CPT, "stab_set_m"), 2.0);
      } else {
        put(num, PH(CPT, "stab_set_f"), 2.0);
      }
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 9.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_9, 0.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

namespace chk_before_taxi {
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_2() {
  if (!(checklist_started) && G(checklist_selected) == 2.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "before_taxiing"), 2.0);
    speak_timer = 2.0;
  }
  if (G(checklist_selected) != 2.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_11) == 0.0) {
      stage = 2.0;
      stage_status = 0.0;
    }
    if (stage == 2.0 && G(fishka_12) == 0.0) {
      stage = 3.0;
      stage_status = 0.0;
    }
    if (stage == 3.0 && G(fishka_13) == 0.0) {
      stage = 4.0;
      stage_status = 0.0;
    }
    if (stage == 4.0 && G(fishka_14) == 0.0) {
      stage = 5.0;
      stage_status = 0.0;
    }
    if (stage == 5.0 && G(fishka_15) == 0.0) {
      stage = 6.0;
      stage_status = 0.0;
    }
    if (stage == 6.0 && G(fishka_16) == 0.0) {
      stage = 7.0;
      stage_status = 0.0;
    }
    if (stage == 7.0 && G(fishka_17) == 0.0) {
      stage = 8.0;
      stage_status = 0.0;
    }
    if (stage == 8.0 && G(fishka_18) == 0.0) {
      stage = 9.0;
      stage_status = 0.0;
    }
    if (stage == 9.0 && G(fishka_19) == 0.0) {
      stage = 10.0;
      stage_status = 0.0;
    }
    if (stage == 10.0 && G(fishka_20) == 0.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "elektro_system"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(gen_1_on) + G(gen_2_on) + G(gen_3_on) != 3.0 || G(bat1_on) + G(bat2_on) + G(bat3_on) + G(bat4_on) != 4.0 || G(gen_fail_1) + G(gen_fail_2) + G(gen_fail_3) > 0.0 || G(left_bus_use_bat) + G(right_bus_use_bat) > 0.0)) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(gen_1_on) + G(gen_2_on) + G(gen_3_on) == 3.0 && G(bat1_on) + G(bat2_on) + G(bat3_on) + G(bat4_on) == 4.0 && G(gen_fail_1) + G(gen_fail_2) + G(gen_fail_3) == 0.0 && G(left_bus_use_bat) + G(right_bus_use_bat) == 0.0) {
      double num = find_empty();
      put(num, PH(ENG, "chk_on"), 2.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_11, 0.0);
  }
  if (stage == 2.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "SRD"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && (std::fabs(G(sard_cabin_press_set) - 650.0) > 10.0 || G(skv_bleed_fail_1) + G(skv_bleed_fail_2) + G(skv_bleed_fail_3) + G(skv_bleed_closed_1) + G(skv_bleed_closed_2) + G(skv_bleed_closed_3) > 0.0)) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && std::fabs(G(sard_cabin_press_set) - 650.0) <= 10.0 && G(skv_bleed_fail_1) + G(skv_bleed_fail_2) + G(skv_bleed_fail_3) + G(skv_bleed_closed_1) + G(skv_bleed_closed_2) + G(skv_bleed_closed_3) == 0.0) {
      double num = find_empty();
      put(num, PH(ENG, "press_650_set"), 3.0);
      speak_timer = 4.0;
      stage_status = 10.0;
    }
  }
  if (stage == 2.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_12, 0.0);
  }
  if (stage == 3.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "navigation_complex"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && G(nvu_on_lit) == 0.0) {
      double num = find_empty();
      put(num, PHF(NAV, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(nvu_on_lit) > 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "switch_on"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 3.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_13, 0.0);
  }
  if (stage == 4.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "course_mp_ark"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && G(nvu_on_lit) == 0.0 && (G(nav1_pow_cc) == 0.0 || G(nav2_pow_cc) == 0.0 || G(ark15_L_cc) == 0.0 || G(ark15_R_cc) == 0.0)) {
      double num = find_empty();
      put(num, PHF(NAV, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(nav1_pow_cc) > 0.0 && G(nav2_pow_cc) > 0.0 && G(ark15_L_cc) > 0.0 && G(ark15_R_cc) > 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "switch_on_1"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 4.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_14, 0.0);
  }
  if (stage == 5.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "UVD"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && G(xpdr_mode) == 0.0) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(xpdr_mode) > 0.0) {
      double num = find_empty();
      put(num, PH(CPT, "turned_on"), 2.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 5.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_15, 0.0);
  }
  if (stage == 6.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "booster"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && (G(busters_cap) == 1.0 || G(contr_force_set) != 0.0)) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(busters_cap) == 0.0 && G(contr_force_set) == 0.0) {
      double num = find_empty();
      put(num, PH(CPT, "turned_on_cap_closed_auto"), 3.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 6.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_16, 0.0);
  }
  if (stage == 7.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "air_horizons"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && (G(mgv_contr_fail) == 1.0 || G(pkp_fail_left) == 1.0 || G(pkp_fail_right) == 1.0 || std::fabs(G(pitch_corr_hdl_1)) > 0.1 || std::fabs(G(pitch_corr_hdl_2)) > 0.1)) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(mgv_contr_fail) == 0.0 && G(pkp_fail_left) == 0.0 && G(pkp_fail_right) == 0.0 && std::fabs(G(pitch_corr_hdl_1)) < 0.1 && std::fabs(G(pitch_corr_hdl_2)) < 0.1) {
      double num = find_empty();
      put(num, PH(CPT, "check_lines_fit"), 2.0);
      put(num + 1.0, PH(COP, "chk_lines_up"), 2.0);
      speak_timer = 5.0;
      stage_status = 10.0;
    }
  }
  if (stage == 7.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_17, 0.0);
  }
  if (stage == 8.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "TKS"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && (std::fabs(G(course_ga_1) - G(course_ga_2)) >= 0.5 || std::fabs(G(course_bgmk_1) - G(course_bgmk_2)) >= 0.5)) {
      double num = find_empty();
      put(num, PHF(NAV, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && std::fabs(G(course_ga_1) - G(course_ga_2)) < 0.5 && std::fabs(G(course_bgmk_1) - G(course_bgmk_2)) < 0.5) {
      double num = find_empty();
      put(num, PH(NAV, "switch_on_agreed"), 3.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 8.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_18, 0.0);
  }
  if (stage == 9.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "ABSU"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && (G(absu_work) == 0.0 || G(absu_roll_mode) != 1.0 || G(absu_pitch_mode) != 1.0)) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(absu_work) == 1.0 && G(absu_roll_mode) == 1.0 && G(absu_pitch_mode) == 1.0) {
      double num = find_empty();
      put(num, PH(ENG, "absu_ok"), 3.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 9.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_19, 0.0);
  }
  if (stage == 10.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "deicing"), 2.0);
      stage_status = 1.0;
      speak_timer = 3.0;
    }
    if (stage_status == 1.0 && (G(window_heat_1) + G(window_heat_2) + G(window_heat_3) > -3.0)) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(window_heat_1) + G(window_heat_2) + G(window_heat_3) == -3.0) {
      double num = find_empty();
      put(num, PH(COP, "turned_on_2"), 1.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 10.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_20, 0.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

namespace chk_on_taxi {
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_3() {
  if (!(checklist_started) && G(checklist_selected) == 3.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "on_taxiing"), 2.0);
    speak_timer = 2.0;
  }
  if (G(checklist_selected) != 3.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_1) == 1.0) {
      stage = 2.0;
      stage_status = 0.0;
    }
    if (stage == 2.0 && G(fishka_2) == 1.0) {
      stage = 3.0;
      stage_status = 0.0;
    }
    if (stage == 3.0 && G(fishka_3) == 1.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "brake"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && !(VV.check_brk_said)) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && VV.check_brk_said) {
      double num = find_empty();
      put(num, PH(COP, "checked"), 2.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_1, 1.0);
  }
  if (stage == 2.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "deicing"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0)) {
      double num = find_empty();
      if (G(antiice_slats) + G(antiice_eng_1) + G(antiice_eng_2) + G(antiice_eng_3) + G(antiice_wing) > 0.0) {
        put(num, PH(ENG, "turned_on_2"), 2.0);
      } else {
        put(num, PH(ENG, "turned_off_2"), 2.0);
      }
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 2.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_2, 1.0);
  }
  if (stage == 3.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "EUP"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && !(VV.eup_chk_said)) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && VV.eup_chk_said) {
      double num = find_empty();
      put(num, PH(COP, "turned_on_chk"), 2.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 3.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_3, 1.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

namespace chk_before_lineup {
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_4() {
  if (!(checklist_started) && G(checklist_selected) == 4.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "before_lineup"), 2.0);
    speak_timer = 2.0;
  }
  if (G(checklist_selected) != 4.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_4) == 1.0) {
      stage = 2.0;
      stage_status = 0.0;
    }
    if (stage == 2.0 && G(fishka_5) == 1.0) {
      stage = 3.0;
      stage_status = 0.0;
    }
    if (stage == 3.0 && G(fishka_6) == 1.0) {
      stage = 4.0;
      stage_status = 0.0;
    }
    if (stage == 4.0 && G(fishka_7) == 1.0) {
      stage = 5.0;
      stage_status = 0.0;
    }
    if (stage == 5.0 && G(fishka_8) == 1.0) {
      stage = 6.0;
      stage_status = 0.0;
    }
    if (stage == 6.0 && G(fishka_9) == 1.0) {
      stage = 7.0;
      stage_status = 0.0;
    }
    if (stage == 7.0 && G(fishka_10) == 1.0) {
      stage = 8.0;
      stage_status = 0.0;
    }
    if (stage == 8.0 && G(fishka_11) == 1.0) {
      stage = 9.0;
      stage_status = 0.0;
    }
    if (stage == 9.0 && G(fishka_12) == 1.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "altimeters"), 1.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (G(kontur_90th) < 1.0) {
      if (stage_status == 1.0 && G(vbe_on_1) * (1.0 - G(rv_flag_1)) * (1.0 - G(rv_flag_2)) == 0.0) {
        double num = find_empty();
        put(num, PHF(COP, 5), 1.0);
        speak_timer = 1.0;
        stage_status = 2.0;
      }
      if ((stage_status == 1.0 || stage_status == 2.0) && G(vbe_on_1) * (1.0 - G(rv_flag_1)) * (1.0 - G(rv_flag_2)) == 1.0) {
        double num = find_empty();
        put(num, PH(COP, "pressure"), 1.0);
        cop_say_num(G(vbe_pressure), 4.0, lang);
        put(num + 5.0, PH(COP, "rv_on"), 2.0);
        speak_timer = 5.0;
        stage_status = 10.0;
      }
    } else {
      if (stage_status == 1.0 && G(vbe_on_1) * G(vbe_on_2) * (1.0 - G(rv_flag_1)) * (1.0 - G(rv_flag_2)) == 0.0) {
        double num = find_empty();
        put(num, PHF(COP, 5), 1.0);
        speak_timer = 1.0;
        stage_status = 2.0;
      }
      if ((stage_status == 1.0 || stage_status == 2.0) && G(vbe_on_1) * G(vbe_on_2) * (1.0 - G(rv_flag_1)) * (1.0 - G(rv_flag_2)) == 1.0) {
        double num = find_empty();
        put(num, PH(COP, "pressure"), 1.0);
        cop_say_num(G(vbe_pressure), 4.0, lang);
        put(num + 5.0, PH(COP, "rv_on"), 2.0);
        speak_timer = 5.0;
        stage_status = 10.0;
      }
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_4, 1.0);
  }
  if (stage == 2.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "flaps"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(flap_left_ind) < 13.0 || G(flap_right_ind) < 13.0 || G(flap_left_ind) > 30.0 || G(flap_right_ind) > 30.0 || G(slats_extended) == 0.0)) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(flap_left_ind) > 13.0 && G(flap_right_ind) > 13.0 && G(flap_left_ind) < 30.0 && G(flap_right_ind) < 30.0 && G(slats_extended) > 0.1) {
      double num = find_empty();
      put(num, PH(COP, "ext_tablo_lit"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 2.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_5, 1.0);
  }
  if (stage == 3.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "stabilizer"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(stab_ind) > 3.1) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(stab_ind) < 3.1) {
      double num = find_empty();
      if (G(stab_ind) < 0.1) {
        put(num, PH(COP, "stab_0"), 2.0);
      } else if (G(stab_ind) > 2.5) {
        put(num, PH(COP, "stab_3"), 2.0);
      } else {
        put(num, PH(COP, "stab_15"), 2.0);
      }
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 3.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_6, 1.0);
  }
  if (stage == 4.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "RV_RN"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(to_rudder) * G(to_elevator) == 0.0) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(to_rudder) + G(to_elevator) > 0.2) {
      double num = find_empty();
      put(num, PH(COP, "off_tablo_lit"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 4.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_7, 1.0);
  }
  if (stage == 5.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "speed_br"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(spoilers_mid_left) + G(spoilers_mid_right) + G(spoilers_inn_left) + G(spoilers_inn_right) > 0.1) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(spoilers_mid_left) + G(spoilers_mid_right) + G(spoilers_inn_left) + G(spoilers_inn_right) < 0.1) {
      double num = find_empty();
      put(num, PH(CPT, "removed_lights_off"), 3.0);
      speak_timer = 4.0;
      stage_status = 10.0;
    }
  }
  if (stage == 5.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_8, 1.0);
  }
  if (stage == 6.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "air_horizons"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(mgv_contr_fail) == 1.0 || G(pkp_fail_left) == 1.0 || G(pkp_fail_right) == 1.0 || std::fabs(G(pitch_corr_hdl_1)) > 0.1 || std::fabs(G(pitch_corr_hdl_2)) > 0.1)) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(mgv_contr_fail) == 0.0 && G(pkp_fail_left) == 0.0 && G(pkp_fail_right) == 0.0 && std::fabs(G(pitch_corr_hdl_1)) < 0.1 && std::fabs(G(pitch_corr_hdl_2)) < 0.1) {
      double num = find_empty();
      put(num, PH(COP, "chk_lines_up"), 2.0);
      put(num + 1.0, PH(CPT, "check_lines_fit"), 2.0);
      speak_timer = 5.0;
      stage_status = 10.0;
    }
  }
  if (stage == 6.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_9, 1.0);
  }
  if (stage == 7.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "vents"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(cockpit_window_left) + G(cockpit_window_right) > 0.0) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(cockpit_window_left) + G(cockpit_window_right) == 0.0) {
      double num = find_empty();
      put(num, PH(COP, "closed"), 2.0);
      put(num + 1.0, PH(CPT, "closed"), 2.0);
      speak_timer = 5.0;
      stage_status = 10.0;
    }
  }
  if (stage == 7.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_10, 1.0);
  }
  if (stage == 8.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "rudders_ailerons"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (!(VV.ail_chk) || !(VV.elev_chk))) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && VV.ail_chk && VV.elev_chk) {
      double num = find_empty();
      put(num, PH(CPT, "check_free"), 2.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 8.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_11, 1.0);
  }
  if (stage == 9.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "VSU_fuel_sis"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(fuel_level) * G(fuel_flow_mode) * G(fuel_flow_on) == 0.0) {
      double num = find_empty();
      put(num, PHF(ENG, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(fuel_level) * G(fuel_flow_mode) * G(fuel_flow_on) == 1.0) {
      double num = find_empty();
      if (G(apu_rpm) < 90.0) {
        put(num, PH(ENG, "off"), 1.0);
      } else {
        put(num, PH(ENG, "on"), 1.0);
      }
      put(num + 1.0, PH(ENG, "auto"), 1.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 9.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_12, 1.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

namespace chk_before_takeoff {
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_5() {
  if (!(checklist_started) && G(checklist_selected) == 5.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "takeoff_start"), 2.0);
    speak_timer = 1.0;
  }
  if (G(checklist_selected) != 5.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_13) == 1.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "ready_takeoff"), 2.0);
      put(num + 1.0, PH(ENG, "ready"), 1.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (std::fabs(G(course_ga_1) - G(course_ga_2)) > 0.5 || std::fabs(G(course_bgmk_1) - G(course_bgmk_2)) > 0.5)) {
      double num = find_empty();
      put(num, PHF(NAV, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && std::fabs(G(course_ga_1) - G(course_ga_2)) < 0.5 && std::fabs(G(course_bgmk_1) - G(course_bgmk_2)) < 0.5) {
      double num = find_empty();
      put(num, PH(NAV, "TKS_ready"), 2.0);
      double crs = std::floor(G(course_ga_1) + 0.5);
      while (crs <= 0.0) {
        crs = crs + 360.0;
      }
      while (crs > 360.0) {
        crs = crs - 360.0;
      }
      nav_say_num(crs, 3.0, lang);
      put(num + 4.0, PH(NAV, "ready"), 2.0);
      speak_timer = 6.0;
      stage_status = 3.0;
    }
    if (stage_status == 1.0 && G(pitot_heat_1) + G(pitot_heat_2) + G(pitot_heat_3) < 3.0) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 4.0;
    }
    if ((stage_status == 3.0 || stage_status == 4.0) && G(pitot_heat_1) + G(pitot_heat_2) + G(pitot_heat_3) == 3.0) {
      double num = find_empty();
      put(num, PH(COP, "ready"), 2.0);
      speak_timer = 3.0;
      stage_status = 5.0;
    }
    if (stage_status == 1.0 && G(to_ready) == 1.0) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 6.0;
    }
    if ((stage_status == 5.0 || stage_status == 6.0) && G(to_ready) == 0.0) {
      double num = find_empty();
      put(num, PH(CPT, "ready_to_takeoff"), 5.0);
      speak_timer = 6.0;
      stage_status = 10.0;
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_13, 1.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

namespace chk_before_descend {
static const double angle2alt[][2] = {{-100000, 0}, {0, 0}, {30, 20}, {80, 50}, {160, 100}, {314, 700}, {340, 800}, {8000000, 1000}};
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_6() {
  if (!(checklist_started) && G(checklist_selected) == 6.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "TOD"), 2.0);
    speak_timer = 2.0;
  }
  if (G(checklist_selected) != 6.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_8) == 0.0) {
      stage = 2.0;
      stage_status = 0.0;
    }
    if (stage == 2.0 && G(fishka_9) == 0.0) {
      stage = 3.0;
      stage_status = 0.0;
    }
    if (stage == 3.0 && G(fishka_10) == 0.0) {
      stage = 4.0;
      stage_status = 0.0;
    }
    if (stage == 4.0 && G(fishka_11) == 0.0) {
      stage = 5.0;
      stage_status = 0.0;
    }
    if (stage == 5.0 && G(fishka_12) == 0.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "plan"), 1.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0)) {
      double num = find_empty();
      put(num, PH(CPT, "read"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_8, 0.0);
  }
  if (stage == 2.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "landing_date"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0)) {
      double num = find_empty();
      put(num, PH(COP, "weight"), 1.0);
      cop_say_num(std::floor(G(weight_actual) / 1000.0 + 0.5), 3.0, lang);
      put(num + 4.0, PH(COP, "cg_pos"), 1.0);
      cop_say_num(std::floor(G(cg_pos_actual) + 0.5), 2.0, lang);
      speak_timer = 5.0;
      stage_status = 10.0;
    }
  }
  if (stage == 2.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_9, 0.0);
  }
  if (stage == 3.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "TKS"), 1.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(mars_on) != 1.0 && (std::fabs(G(course_mk_1) - G(course_ga_1)) > 3.0 || std::fabs(G(course_mk_2) - G(course_ga_2)) > 3.0)) {
      double num = find_empty();
      put(num, PHF(NAV, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && std::fabs(G(course_mk_1) - G(course_ga_1)) < 3.0 && std::fabs(G(course_mk_2) - G(course_ga_2)) < 3.0) {
      double num = find_empty();
      put(num, PH(NAV, "TKS_aligned"), 5.0);
      speak_timer = 6.0;
      stage_status = 10.0;
    }
  }
  if (stage == 3.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_10, 0.0);
  }
  if (stage == 4.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "RV"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    double DH = SND_INTERP(angle2alt, G(radioalt_dh_left));
    if (stage_status == 1.0 && G(mars_on) != 1.0 && DH < 400.0) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && DH >= 400.0) {
      double num = find_empty();
      put(num, PH(COP, "rv_setting"), 1.0);
      cop_say_num(std::floor(DH / 10.0 + 0.5) * 10.0, 3.0, lang);
      speak_timer = 4.0;
      stage_status = 10.0;
    }
  }
  if (stage == 4.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_11, 0.0);
  }
  if (stage == 5.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "fuel_quantity"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    double DH = SND_INTERP(angle2alt, G(radioalt_dh_left));
    if ((stage_status == 1.0 || stage_status == 2.0)) {
      eng_say_num(std::floor(G(fuel_meter_summ) * 0.001 + 0.5), 2.0, lang);
      double num = find_empty();
      put(num, PH(ENG, "tonns"), 1.0);
      speak_timer = 4.0;
      stage_status = 10.0;
    }
  }
  if (stage == 5.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_12, 0.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

namespace chk_after_press_set {
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_7() {
  if (!(checklist_started) && G(checklist_selected) == 7.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "pressure_of_the_airfield"), 3.0);
    speak_timer = 3.0;
  }
  if (G(checklist_selected) != 7.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_15) == 0.0) {
      stage = 2.0;
      stage_status = 0.0;
    }
    if (stage == 2.0 && G(fishka_16) == 0.0) {
      stage = 3.0;
      stage_status = 0.0;
    }
    if (stage == 3.0 && G(fishka_17) == 0.0) {
      stage = 4.0;
      stage_status = 0.0;
    }
    if (stage == 4.0 && G(fishka_18) == 0.0) {
      stage = 5.0;
      stage_status = 0.0;
    }
    if (stage == 5.0 && G(fishka_19) == 0.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "altimeters"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0)) {
      double num = find_empty();
      put(num, PH(CPT, "pressure_set_to"), 1.5);
      capt_say_num(G(pressure), 4.0, lang);
      speak_timer = 5.0;
      stage_status = 10.0;
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_15, 0.0);
  }
  if (stage == 2.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "course_mp"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(nav_pow_cc) == 0.0) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(nav_pow_cc) != 0.0) {
      double num = find_empty();
      put(num, PH(CPT, "turned_on2"), 1.0);
      capt_say_num(G(frequency), 5.0, lang);
      speak_timer = 5.0;
      stage_status = 10.0;
    }
  }
  if (stage == 2.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_16, 0.0);
  }
  if (stage == 3.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "course_PNP"), 3.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(nav_pow_cc) != 0.0) {
      double crs = std::floor(G(obs) + 0.5);
      if (crs == 0.0) {
        crs = 360.0;
      }
      capt_say_num(crs, 3.0, lang);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 3.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_17, 0.0);
  }
  if (stage == 4.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "ARK"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(ark15_cc_1) * G(ark15_cc_2) == 0.0) {
      double num = find_empty();
      put(num, PHF(NAV, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(ark15_cc_1) != 0.0 && G(ark15_cc_2) != 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "switch_on_1"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 4.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_18, 0.0);
  }
  if (stage == 5.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "PN-5_PN-6"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(absu_landing_on) * G(absu_speed_prepare) * G(at_1_lamp) * G(at_2_lamp) == 0.0) {
      double num = find_empty();
      put(num, PHF(NAV, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(absu_landing_on) * G(absu_speed_prepare) * G(at_1_lamp) * G(at_2_lamp) != 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "prepared"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 5.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_19, 0.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

namespace chk_before_base {
static const double angle2alt[][2] = {{-100000, 0}, {0, 0}, {30, 20}, {80, 50}, {160, 100}, {314, 700}, {340, 800}, {8000000, 1000}};
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_8() {
  if (!(checklist_started) && G(checklist_selected) == 8.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "before_3_turn"), 3.0);
    speak_timer = 3.0;
  }
  if (G(checklist_selected) != 8.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_1) == 1.0) {
      stage = 2.0;
      stage_status = 0.0;
    }
    if (stage == 2.0 && G(fishka_2) == 1.0) {
      stage = 3.0;
      stage_status = 0.0;
    }
    if (stage == 3.0 && G(fishka_3) == 1.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "speed_br"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(spoilers_mid_left) > 0.0 || G(spoilers_mid_right) > 0.0)) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(spoilers_mid_left) == 0.0 && G(spoilers_mid_right) == 0.0) {
      double num = find_empty();
      put(num, PH(CPT, "retracted"), 2.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_1, 1.0);
  }
  if (stage == 2.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "stabilizer"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0)) {
      double num = find_empty();
      if (G(stab_setting) == 0.0) {
        put(num, PH(CPT, "stab_set_b"), 2.0);
      } else if (G(stab_setting) == 1.0) {
        put(num, PH(CPT, "stab_set_m"), 2.0);
      } else {
        put(num, PH(CPT, "stab_set_f"), 2.0);
      }
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 2.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_2, 1.0);
  }
  if (stage == 3.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "RV"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    double DH = SND_INTERP(angle2alt, G(radioalt_dh_left));
    if (stage_status == 1.0 && (DH < 10.0 || DH > 400.0)) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && DH < 400.0 && DH > 10.0) {
      double num = find_empty();
      put(num, PH(CPT, "turned_on2"), 1.0);
      capt_say_num(std::floor(DH / 10.0 + 0.5) * 10.0, 3.0, lang);
      put(num + 4.0, PH(CPT, "meters"), 1.0);
      speak_timer = 5.0;
      stage_status = 10.0;
    }
  }
  if (stage == 3.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_3, 1.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

namespace chk_before_land {
static double checklist_started = 0.0;
static double stage = 0.0;
static double stage_status = 0.0;
static double speak_timer = 0.0;
double checklist_9() {
  if (!(checklist_started) && G(checklist_selected) == 9.0) {
    checklist_started = 1.0;
    stage = 1.0;
    double num = find_empty();
    put(num, PH(NAV, "befor_DPRM"), 3.0);
    speak_timer = 3.0;
  }
  if (G(checklist_selected) != 9.0) {
    checklist_started = 0.0;
    stage = 0.0;
    stage_status = 0.0;
  }
  if (checklist_started) {
    if (stage == 1.0 && G(fishka_10) == 1.0) {
      stage = 2.0;
      stage_status = 0.0;
    }
    if (stage == 2.0 && G(fishka_11) == 1.0) {
      stage = 3.0;
      stage_status = 0.0;
    }
    if (stage == 3.0 && G(fishka_12) == 1.0) {
      stage = 4.0;
      stage_status = 0.0;
    }
    if (stage == 4.0 && G(fishka_13) == 1.0) {
      stage = 5.0;
      stage_status = 0.0;
    }
    if (stage == 5.0 && G(fishka_14) == 1.0) {
      stage = 100.0;
      stage_status = 0.0;
      double num = find_empty();
      put(num, PH(NAV, "checklist_completed"), 2.0);
    }
  }
  if (stage == 1.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "flaps"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(flap_left_ind) < 26.0 || G(flap_right_ind) < 26.0 || G(slats_extended) == 0.0)) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(flap_left_ind) > 26.0 && G(flap_right_ind) > 26.0 && G(slats_extended) > 0.1) {
      double num = find_empty();
      put(num, PH(COP, "ext_flaps_"), 1.5);
      cop_say_num(std::floor(G(flap_left_ind) + 0.5), 2.0, lang);
      speak_timer = 4.0;
      stage_status = 10.0;
    }
  }
  if (stage == 1.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_10, 1.0);
  }
  if (stage == 2.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "stabilizer_RV"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (std::fabs(G(joy_pitch)) > 0.1 || G(elevator_ind) > 6.0 || G(elevator_ind) < -2.0)) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && std::fabs(G(joy_pitch)) <= 0.1 && G(elevator_ind) < 6.0 && G(elevator_ind) > -2.0) {
      double num = find_empty();
      put(num, PH(COP, "synced"), 2.0);
      speak_timer = 2.0;
      stage_status = 10.0;
    }
  }
  if (stage == 2.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_11, 1.0);
  }
  if (stage == 3.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "gear"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && (G(gears_green_left) * G(gears_green_front) * G(gears_green_right) == 0.0 || G(gear_lever) != 0.0)) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(gears_green_left) * G(gears_green_front) * G(gears_green_right) != 0.0 && G(gear_lever) == 0.0) {
      double num = find_empty();
      put(num, PH(COP, "ext_green_neutr"), 3.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 3.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_12, 1.0);
  }
  if (stage == 4.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "RV_RN"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(to_rudder) * G(to_elevator) == 0.0) {
      double num = find_empty();
      put(num, PHF(COP, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(to_rudder) + G(to_elevator) > 0.2) {
      double num = find_empty();
      put(num, PH(COP, "off_tablo_lit"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 4.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_13, 1.0);
  }
  if (stage == 5.0 && speak_timer == 0.0) {
    if (stage_status == 0.0) {
      double num = find_empty();
      put(num, PH(NAV, "landing_lights"), 2.0);
      stage_status = 1.0;
      speak_timer = 2.0;
    }
    if (stage_status == 1.0 && G(landing_ext_set_L) * G(landing_ext_set_R) == 0.0) {
      double num = find_empty();
      put(num, PHF(CPT, 5), 1.0);
      speak_timer = 1.0;
      stage_status = 2.0;
    }
    if ((stage_status == 1.0 || stage_status == 2.0) && G(landing_ext_set_L) * G(landing_ext_set_R) == 1.0) {
      double num = find_empty();
      put(num, PH(CPT, "extended"), 2.0);
      speak_timer = 3.0;
      stage_status = 10.0;
    }
  }
  if (stage == 5.0 && stage_status == 10.0 && speak_timer < 0.1) {
    SET(fishka_14, 1.0);
  }
  speak_timer = speak_timer - passed_time;
  if (speak_timer < 0.2 && find_empty() > 1.0) {
    speak_timer = q_time(1.0);
  } else if (speak_timer < 0.2) {
    speak_timer = 0.0;
  }
  if (checklist_started) {
    if (stage == 100.0) {
      checklist_started = 0.0;
      SET(checklist_selected, 0.0);
      stage = 0.0;
      stage_status = 0.0;
    }
  }
  return 0;
}
}

double regular_talk() { return voice_talk::regular_talk(); }
double checklist_1() { return chk_before_start::checklist_1(); }
double checklist_2() { return chk_before_taxi::checklist_2(); }
double checklist_3() { return chk_on_taxi::checklist_3(); }
double checklist_4() { return chk_before_lineup::checklist_4(); }
double checklist_5() { return chk_before_takeoff::checklist_5(); }
double checklist_6() { return chk_before_descend::checklist_6(); }
double checklist_7() { return chk_after_press_set::checklist_7(); }
double checklist_8() { return chk_before_base::checklist_8(); }
double checklist_9() { return chk_before_land::checklist_9(); }
} } }
