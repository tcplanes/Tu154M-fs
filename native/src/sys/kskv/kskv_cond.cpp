// Tu-154M native, stream ENV: port of xp154 Custom Module/kskv/kskv_cond.lua (component 3 of kskv).
// Air conditioning: hot air temperature from the engines / APU, left / right packs (turbo cooler TX + air-air
// radiator VVR with their regulator flaps, ART automatic pulses or manual), cold air mix, door heat, cockpit and two
// cabin zones (tube + zone thermal model with doors / windows / passengers), ARD tail temperature; the VVR switch held
// > 5 s at "cold" sets all modes (xp154 cockpit shortcut).
// xp154 quirks kept: `airflow_L + airflow_L > 100` in the ARD heat, right VVR regulator checks cold_tube1_t, and
// random(0.3, 0.6) at load (LuaJIT: 0.3 or 1.3, clamped to 0.4 on the first frame).
#include <cmath>
#include "../../core/t154.h"
#include "../anim/env_util.h"

namespace t154 { namespace kskv_cond {
using namespace env;

static const Pt eng_temp_tbl[] = {{-100000, 0.0}, {0, 0}, {55, 270}, {95, 320}, {10000000, 320}};
static const double art1_pause = 12, art2_pause = 40;
static const double c_amb = 0.000075, c_tube = 2.5000e-07, c_tube_cpt = 4.0000e-07, c_cab = 0.0005, c_cpt_door = 0.001,
                    c_pen = 0.4, c_door = 1, c_ejt = 0.01, c_win = 10, c_pax = 0.00002, c_ard_heat = 0.0003,
                    c_dt = 0.05, c_psd = 1.5;

static Rng rng;
static double hot_air_T, cold_air_T, cold_tube_vvr_reg_L, cold_tube_vvr_reg_R, cold_tube_th_reg_L, cold_tube_th_reg_R,
    cold_tube_act_L, cold_tube_act_R, door_heat_T, door_heat_reg, cockpit_T, cockpit_tube_temp, cockpit_reg, cabin_1_T,
    cabin_1_tube_temp, cabin_1_reg, cabin_2_T, cabin_2_tube_temp, cabin_2_reg, art_vvr_L_pulse, art_th_L_pulse,
    art_vvr_R_pulse, art_th_R_pulse, art_cab_1_pulse, art_cab_2_pulse, art_cab_3_pulse, temp_ard, start_timer,
    vvr_hold_timer, cabin_hold_timer;

static const char *const TERMO = "sim/weather/temperature_ambient_c";

static void init() {
  rng.seed("kskv_cond");
  const double t = sim(TERMO);
  hot_air_T = cold_air_T = t;
  cold_tube_vvr_reg_L = rng.rnd() / 2; cold_tube_vvr_reg_R = cold_tube_vvr_reg_L;
  cold_tube_th_reg_L = rng.rnd() / 2; cold_tube_th_reg_R = cold_tube_th_reg_L;
  cold_tube_act_L = cold_tube_act_R = t;
  door_heat_T = t; door_heat_reg = 0;
  cockpit_T = cockpit_tube_temp = t; cockpit_reg = rng.rnd(0.3, 0.6);
  cabin_1_T = cabin_1_tube_temp = t; cabin_1_reg = rng.rnd(0.3, 0.6);
  cabin_2_T = cabin_2_tube_temp = t; cabin_2_reg = rng.rnd(0.3, 0.6);
  art_vvr_L_pulse = art_th_L_pulse = art_vvr_R_pulse = art_th_R_pulse = 0;
  art_cab_1_pulse = art_cab_2_pulse = art_cab_3_pulse = 0;
  temp_ard = t;
  start_timer = vvr_hold_timer = cabin_hold_timer = 0;
}

static double lmin(double a, double b) { return b < a ? b : a; }   // Lua math.min / max (2 numbers)
static double lmax(double a, double b) { return b > a ? b : a; }
static double clamp(double v, double hi) { return v > hi ? hi : (v < 0 ? 0 : v); }   // "if > hi elseif < 0"

static void pulse(double &p, double lo, double pause, double passed) {
  if (p >= lo && p < pause) p = p + passed; else p = -2.5;
}

static void update() {
  const double passed = get(D_time_frame_time);
  if (start_timer < 30) start_timer = start_timer + passed;
  const bool power_L = get(D_elec_bus27_volt_left) > 13;
  const bool power_R = get(D_elec_bus27_volt_right) > 13;
  const bool power_AC = get(D_elec_bus115_3_volt) > 105;
  const double airflow_L = get(D_bleed_air_usage_L), airflow_R = get(D_bleed_air_usage_R);
  const double termo_out = sim(TERMO);
  const double termo_torm = sim("sim/cockpit2/temperature/outside_air_LE_temp_degc");
  const double IAS = lmax(sim("sim/flightmodel/position/indicated_airspeed") * 1.852, 0);
  const double eng_vlv_1 = get(D_switchers_airbleed_eng_valve_1), eng_vlv_2 = get(D_switchers_airbleed_eng_valve_2),
               eng_vlv_3 = get(D_switchers_airbleed_eng_valve_3), eng_vlv_4 = get(D_eng_apu_air_doors);
  const double eng_T_1 = interpolate(eng_temp_tbl, get(D_gauges_engine_rpm_high_1) * eng_vlv_1);
  const double eng_T_2 = interpolate(eng_temp_tbl, get(D_gauges_engine_rpm_high_2) * eng_vlv_2);
  const double eng_T_3 = interpolate(eng_temp_tbl, get(D_gauges_engine_rpm_high_3) * eng_vlv_3);
  double engines_air_T = termo_out;
  const double door1 = get(D_anim_pax_door_1), door2 = get(D_anim_pax_door_2), door3 = get(D_anim_pax_door_3);
  const double door_cpt = get(D_anim_cockpit_door);
  double win1 = get(D_anim_cockpit_window_left), win2 = get(D_anim_cockpit_window_right);
  const double pax_cab1 = get(D_payload_zone_1) + get(D_payload_zone_2);
  const double pax_cab2 = get(D_payload_zone_4) + get(D_payload_zone_5) + get(D_payload_zone_6);
  const bool compressed = door1 + door2 + door3 + win1 + win2 + get(D_switchers_airbleed_emerg_decompress) == 0;
  double ard_heat = termo_out;
  if (hot_air_T > 90 && get(D_switchers_eng_tail_temp_heat) > 0) ard_heat = 100;
  else if (compressed && (airflow_L + airflow_L > 100)) ard_heat = (cabin_1_T + cabin_2_T) * (airflow_L + airflow_R) / 1200;
  temp_ard = temp_ard + (termo_out - temp_ard + ard_heat - temp_ard) * passed * c_ard_heat;
  if (eng_vlv_1 + eng_vlv_2 + eng_vlv_3 + eng_vlv_4 > 0 && (airflow_L + airflow_R) > 200)
    engines_air_T = termo_torm * 1.2 + (eng_T_1 + eng_T_2 + eng_T_3 + get(D_eng_apu_n1) * eng_vlv_4 * 2.3) /
                                           (eng_vlv_1 + eng_vlv_2 + eng_vlv_3 + eng_vlv_4);
  if (win1 > 0 && win1 < 1) win1 = 0.05;
  if (win2 > 0 && win2 < 1) win2 = 0.05;
  hot_air_T = hot_air_T + (engines_air_T - hot_air_T) * ((airflow_L + airflow_R) * 0.0001 + 1) * passed * 0.5;
  const double c_vvr1 = 0.007353 * engines_air_T - 0.1471;
  hot_air_T = hot_air_T + (termo_torm - hot_air_T) * passed *
                              (1.5 + IAS * 0.001 - (airflow_L + airflow_R) * 4.1665e-04) * 0.23 * c_vvr1;

  const double tth_L_mode = get(D_switchers_airbleed_left_sys_mode_set);
  const double tth_R_mode = get(D_switchers_airbleed_right_sys_mode_set);
  const double vvr_L_mode = tth_L_mode, vvr_R_mode = tth_R_mode;
  const double vvr_L_sw = get(D_simc_b2_vvr_1);
  const double art_mode = bool2int(power_AC);
  const double tth_L_temp_set = get(D_switchers_airbleed_left_sys_temp_set);
  const double tth_R_temp_set = get(D_switchers_airbleed_right_sys_temp_set);
  const double cover = get(D_anim_sensors_caps);
  const bool vr = sim("sim/graphics/VR/enabled") == 0;

  // ---- left pack
  pulse(art_th_L_pulse, -1.25, art1_pause, passed);
  pulse(art_vvr_L_pulse, -1.1, art1_pause, passed);
  if (power_L) {
    if (tth_L_mode == 1 && art_mode == 1 && art_th_L_pulse < 0) {
      if (art_th_L_pulse == -2.5) art_th_L_pulse = -1.25;
      if (cold_tube_act_L > tth_L_temp_set + 1 && cold_tube_vvr_reg_L < 0.01)
        cold_tube_th_reg_L = cold_tube_th_reg_L - passed * 0.02;
      else if (cold_tube_act_L < tth_L_temp_set - 1)
        cold_tube_th_reg_L = cold_tube_th_reg_L + passed * 0.02 * bool2int(get(D_bleed_cold_tube1_t) < 57);
    } else if (tth_L_mode == 2) cold_tube_th_reg_L = cold_tube_th_reg_L - passed * 0.02;
    else if (tth_L_mode == 3) cold_tube_th_reg_L = cold_tube_th_reg_L + passed * 0.02;
    if (vvr_L_mode == 1 && art_mode == 1 && art_vvr_L_pulse < 0) {
      if (art_vvr_L_pulse == -2.5) art_vvr_L_pulse = -1.1;
      if (cold_tube_act_L < tth_L_temp_set - 1 && cold_tube_th_reg_L > 0.99)
        cold_tube_vvr_reg_L = cold_tube_vvr_reg_L + passed * 0.02 * bool2int(get(D_bleed_cold_tube1_t) < 56);
      else if (cold_tube_act_L > tth_L_temp_set + 1) cold_tube_vvr_reg_L = cold_tube_vvr_reg_L - passed * 0.02;
    } else if (vvr_L_mode == 2) cold_tube_vvr_reg_L = cold_tube_vvr_reg_L - passed * 0.02;
    else if (vvr_L_mode == 3) cold_tube_vvr_reg_L = cold_tube_vvr_reg_L + passed * 0.02;
    if (vvr_L_sw == 2) {
      vvr_hold_timer = vvr_hold_timer + passed;
    } else {
      if (vvr_hold_timer > 5 && vvr_L_sw != 2) {   // released after a long hold
        put(D_switchers_airbleed_left_sys_mode_set, 0);
        put(D_switchers_airbleed_right_sys_mode_set, 0);
        put(D_simc_b2_vvr_2, 0);
        if (vr) {
          put(D_switchers_airbleed_cockpit_mode_set, 0);
          put(D_switchers_airbleed_cabin1_mode_set, 0);
          put(D_switchers_airbleed_cabin2_mode_set, 0);
        }
      }
      vvr_hold_timer = 0;
    }
  }
  cold_tube_th_reg_L = clamp(cold_tube_th_reg_L, 1);
  cold_tube_vvr_reg_L = clamp(cold_tube_vvr_reg_L, 1);
  double c_vvr = 0.35 * lmin((-1.636e-06 * std::pow(airflow_L, 2) + 0.001973 * airflow_L + 0.4055), 1);
  const double tx_left_fail = get(D_failures_tth_left_fail);
  double vent = lmax(lmax(lmin((cold_tube_th_reg_L + cold_tube_vvr_reg_L - cold_tube_th_reg_L * cold_tube_vvr_reg_L) + 1 -
                                   0.001667 * airflow_L + tx_left_fail, 1) - IAS / 250, 0), cover);
  double c_vvr2 = 1.5 * std::pow(vent, 2) + 1;
  const double cold_tube_L_vvr =
      hot_air_T * c_vvr * c_vvr2 * (1 - cold_tube_vvr_reg_L) + hot_air_T * cold_tube_vvr_reg_L;
  double c_tx = (-0.00333 * termo_torm + 1) * (1 - cold_tube_vvr_reg_L) * lmin(airflow_L / 50, 1) * (1 - tx_left_fail);
  const double cold_tube_L_tx = (cold_tube_L_vvr - 50 * c_tx) * (1 - cold_tube_th_reg_L) + cold_tube_L_vvr * cold_tube_th_reg_L;
  if (airflow_L > 20)
    cold_tube_act_L = cold_tube_act_L - (cold_tube_act_L - cold_tube_L_tx) * passed * c_dt * 10 * lmax(airflow_L / 600, 0.1);
  else cold_tube_act_L = cold_tube_act_L - (cold_tube_act_L - termo_torm) * passed * 0.01;

  // ---- right pack
  pulse(art_th_R_pulse, -1.3, art1_pause, passed);
  pulse(art_vvr_R_pulse, -1.35, art1_pause, passed);
  if (power_R) {
    if (tth_R_mode == 1 && art_mode == 1 && art_th_R_pulse < 0) {
      if (art_th_R_pulse == -2.5) art_th_R_pulse = -1.3;
      if (cold_tube_act_R > tth_R_temp_set + 1 && cold_tube_vvr_reg_R < 0.01)
        cold_tube_th_reg_R = cold_tube_th_reg_R - passed * 0.02;
      else if (cold_tube_act_R < tth_R_temp_set - 1)
        cold_tube_th_reg_R = cold_tube_th_reg_R + passed * 0.02 * bool2int(get(D_bleed_cold_tube2_t) < 57);
    } else if (tth_R_mode == 2) cold_tube_th_reg_R = cold_tube_th_reg_R - passed * 0.02;
    else if (tth_R_mode == 3) cold_tube_th_reg_R = cold_tube_th_reg_R + passed * 0.02;
    if (vvr_R_mode == 1 && art_mode == 1 && art_vvr_R_pulse < 0) {
      if (art_vvr_R_pulse == -2.5) art_vvr_R_pulse = -1.35;
      if (cold_tube_act_R < tth_R_temp_set - 1 && cold_tube_th_reg_R > 0.99)
        cold_tube_vvr_reg_R = cold_tube_vvr_reg_R + passed * 0.02 * bool2int(get(D_bleed_cold_tube1_t) < 56);
      else if (cold_tube_act_R > tth_R_temp_set + 1) cold_tube_vvr_reg_R = cold_tube_vvr_reg_R - passed * 0.02;
    } else if (vvr_R_mode == 2) cold_tube_vvr_reg_R = cold_tube_vvr_reg_R - passed * 0.02;
    else if (vvr_R_mode == 3) cold_tube_vvr_reg_R = cold_tube_vvr_reg_R + passed * 0.02;
    if (vvr_hold_timer > 5) {   // VVR switch held at "cold": everything to cold
      put(D_switchers_airbleed_left_sys_mode_set, 2);
      put(D_switchers_airbleed_right_sys_mode_set, 2);
      put(D_simc_b2_vvr_2, 2);
      if (vr) {
        put(D_switchers_airbleed_cockpit_mode_set, 2);
        put(D_switchers_airbleed_cabin1_mode_set, 2);
        put(D_switchers_airbleed_cabin2_mode_set, 2);
      }
    }
    if (cabin_hold_timer > 5) put(D_switchers_airbleed_cabin2_mode_set, 2);
  }
  cold_tube_th_reg_R = clamp(cold_tube_th_reg_R, 1);
  cold_tube_vvr_reg_R = clamp(cold_tube_vvr_reg_R, 1);
  const double tx_right_fail = get(D_failures_tth_right_fail);
  c_vvr = 0.35 * lmin((-1.636e-06 * std::pow(airflow_R, 2) + 0.001973 * airflow_R + 0.4055), 1);
  vent = lmax(lmax(lmin((cold_tube_th_reg_R + cold_tube_vvr_reg_R - cold_tube_th_reg_R * cold_tube_vvr_reg_R) + 1 -
                            0.001667 * airflow_R + tx_right_fail, 1) - IAS / 250, 0), cover);
  c_vvr2 = 1.5 * std::pow(vent, 2) + 1;
  const double cold_tube_R_vvr =
      hot_air_T * c_vvr * c_vvr2 * (1 - cold_tube_vvr_reg_R) + hot_air_T * cold_tube_vvr_reg_R;
  c_tx = (-0.00333 * termo_torm + 1) * (1 - cold_tube_vvr_reg_R) * lmin(airflow_R / 50, 1) * (1 - tx_right_fail);
  const double cold_tube_R_tx = (cold_tube_R_vvr - 50 * c_tx) * (1 - cold_tube_th_reg_R) + cold_tube_R_vvr * cold_tube_th_reg_R;
  if (airflow_R > 20)
    cold_tube_act_R = cold_tube_act_R - (cold_tube_act_R - cold_tube_R_tx) * passed * c_dt * 10 * lmax(airflow_R / 600, 0.1);
  else cold_tube_act_R = cold_tube_act_R - (cold_tube_act_R - termo_torm) * passed * 0.01;

  // ---- cold air mix, door heat
  cold_air_T = cold_air_T + (termo_out - cold_air_T) * passed * 0.01;
  if (airflow_L + airflow_R > 0)
    cold_air_T = cold_air_T + ((cold_tube_act_L * airflow_L + cold_tube_act_R * airflow_R) / (airflow_L + airflow_R) -
                               cold_air_T) * passed * lmin(airflow_L + airflow_R, 1000) * 0.01;
  const double termo_tech = cabin_1_T * 3 / 4 + termo_out / 4;
  door_heat_T = door_heat_T + (termo_tech - door_heat_T) * passed * 0.01;
  const double door_ht_sw = get(D_switchers_eng_door_heat);
  const double door_heat_T_need = cold_air_T * (1 - door_heat_reg) + hot_air_T * door_heat_reg;
  if (door_ht_sw == 1)
    door_heat_T = door_heat_T + (door_heat_T_need - door_heat_T) * passed * lmin(airflow_L + airflow_R, 1000) * 0.003;
  if ((door_heat_T > 55 + 5 && power_R) || door_ht_sw == 0) door_heat_reg = door_heat_reg - passed * 0.1;
  else if (door_heat_T < 55 - 5 && power_R && door_ht_sw == 1) door_heat_reg = door_heat_reg + passed * 0.1;
  door_heat_reg = clamp(door_heat_reg, 1);

  // ---- cockpit
  const double flow = lmin(airflow_L + airflow_R, 1000);
  cockpit_tube_temp = cockpit_tube_temp + (termo_tech - cockpit_tube_temp) * passed * 0.01;
  const double cockpit_tube_need = cold_air_T * (1 - cockpit_reg) + hot_air_T * cockpit_reg;
  cockpit_tube_temp = cockpit_tube_temp + (cockpit_tube_need - cockpit_tube_temp) * passed * flow * 0.01;
  const double ejct = bool2int(airflow_L + airflow_R > 100);
  const double pen = (c_pen - ejct * c_ejt);
  const double door_penalty = ((1 - pen * door1) + (1 - pen * door2) + (1 - pen * door3)) / 3;
  const double door_penalty2 = ((1 - pen * 0) + (1 - pen * door2) + (1 - pen * door3)) / 3;
  const double cop_win_diff = 1 + c_win * win1 / (1 + 5 * ejct) + c_win * win2 / (1 + 5 * ejct);
  const double cab1_door_diff = 1 + c_door * door1 + c_door * door2 + c_door * door3;
  const double cab2_door_diff = 1 + c_door * door2 + c_door * door3;
  cockpit_T = cockpit_T + (termo_out - cockpit_T) * passed * c_psd * c_amb * (1 + c_door / 2 * door1 * door_cpt) * cop_win_diff +
              (cockpit_tube_temp - cockpit_T) * passed * c_psd * flow * c_tube_cpt +
              (cabin_1_T - cockpit_T) * c_cpt_door * door_cpt * passed * c_psd;
  const double cockpit_mode = get(D_switchers_airbleed_cockpit_mode_set);
  const double cockpit_T_set = get(D_switchers_airbleed_cockpit_temp_set);
  pulse(art_cab_1_pulse, -1.3, art2_pause, passed);
  if (power_L && power_R) {
    if (cockpit_mode == 1 && art_mode == 1 && art_cab_1_pulse < 0) {
      if (art_cab_1_pulse == -2.5) art_cab_1_pulse = -1.3;
      if (cockpit_T > cockpit_T_set + 1.5) cockpit_reg = cockpit_reg - passed * 0.008;
      else if (cockpit_T < cockpit_T_set - 1.5)
        cockpit_reg = cockpit_reg + passed * 0.008 * bool2int(get(D_bleed_cockpit_tube_t) < 57);
    } else if (cockpit_mode == 2) cockpit_reg = cockpit_reg - passed * 0.008;
    else if (cockpit_mode == 3) cockpit_reg = cockpit_reg + passed * 0.008;
  }
  cockpit_reg = clamp(cockpit_reg, 0.4);

  // ---- cabin 1
  cabin_1_tube_temp = cabin_1_tube_temp + (termo_tech - cabin_1_tube_temp) * passed * 0.01;
  const double cabin_1_tube_need = cold_air_T * (1 - cabin_1_reg) + hot_air_T * cabin_1_reg;
  cabin_1_tube_temp = cabin_1_tube_temp + (cabin_1_tube_need - cabin_1_tube_temp) * passed * flow * 0.01;
  cabin_1_T = cabin_1_T + (termo_out - cabin_1_T) * passed * c_psd * c_amb * cab1_door_diff +
              (cabin_1_tube_temp - cabin_1_T) * passed * c_psd * flow * c_tube * door_penalty +
              (cockpit_T - cabin_1_T) * c_cab * door_cpt * passed * c_psd + (cabin_2_T - cabin_1_T) * c_cab * passed * c_psd +
              pax_cab1 * c_pax * passed * c_psd;
  const double cabin_1_mode = get(D_switchers_airbleed_cabin1_mode_set);
  const double cabin_1_T_set = get(D_switchers_airbleed_cabin1_temp_set);
  if (cabin_1_mode == 2) {
    cabin_hold_timer = cabin_hold_timer + passed;
  } else {
    if (cabin_hold_timer > 5 && cabin_1_mode != 2) put(D_switchers_airbleed_cabin2_mode_set, 0);
    cabin_hold_timer = 0;
  }
  pulse(art_cab_2_pulse, -1.7, art2_pause, passed);
  if (power_L && power_R) {
    if (cabin_1_mode == 1 && art_mode == 1 && art_cab_2_pulse < 0) {
      if (art_cab_2_pulse == -2.5) art_cab_2_pulse = -1.7;
      if (cabin_1_T > cabin_1_T_set + 1.5) cabin_1_reg = cabin_1_reg - passed * 0.008;
      else if (cabin_1_T < cabin_1_T_set - 1.5)
        cabin_1_reg = cabin_1_reg + passed * 0.008 * bool2int(get(D_bleed_cabin1_tube_t) < 57);
    } else if (cabin_1_mode == 2) cabin_1_reg = cabin_1_reg - passed * 0.008;
    else if (cabin_1_mode == 3) cabin_1_reg = cabin_1_reg + passed * 0.008;
  }
  cabin_1_reg = clamp(cabin_1_reg, 0.4);

  // ---- cabin 2
  cabin_2_tube_temp = cabin_2_tube_temp + (termo_out - cabin_2_tube_temp) * passed * 0.01;
  const double cabin_2_tube_need = cold_air_T * (1 - cabin_2_reg) + hot_air_T * cabin_2_reg;
  cabin_2_tube_temp = cabin_2_tube_temp + (cabin_2_tube_need - cabin_2_tube_temp) * passed * flow * 0.01;
  cabin_2_T = cabin_2_T + (termo_out - cabin_2_T) * passed * c_psd * c_amb * cab2_door_diff +
              (cabin_2_tube_temp - cabin_2_T) * passed * c_psd * flow * c_tube +
              (cabin_1_T - cabin_2_T) * c_cab * door_penalty2 * passed * c_psd + pax_cab2 * c_pax * passed * c_psd;
  const double cabin_2_mode = get(D_switchers_airbleed_cabin2_mode_set);
  const double cabin_2_T_set = get(D_switchers_airbleed_cabin2_temp_set);
  pulse(art_cab_3_pulse, -1.4, art2_pause, passed);
  if (power_L && power_R) {
    if (cabin_2_mode == 1 && art_mode == 1 && art_cab_3_pulse < 0) {
      if (art_cab_3_pulse == -2.5) art_cab_3_pulse = -1.4;
      if (cabin_2_T > cabin_2_T_set + 1.5) cabin_2_reg = cabin_2_reg - passed * 0.008;
      else if (cabin_2_T < cabin_2_T_set - 1)
        cabin_2_reg = cabin_2_reg + passed * 0.008 * bool2int(get(D_bleed_cabin2_tube_t) < 58);
    } else if (cabin_2_mode == 2) cabin_2_reg = cabin_2_reg - passed * 0.008;
    else if (cabin_2_mode == 3) cabin_2_reg = cabin_2_reg + passed * 0.008;
  }
  cabin_2_reg = clamp(cabin_2_reg, 0.4);

  // ---- first 10 s: situation start (engines running -> conditioned, else ambient)
  if (start_timer < 10) {
    if (get(D_gauges_engine_rpm_high_1) > 10) {
      cold_tube_act_L = cold_tube_act_R = 20;
      cockpit_tube_temp = 20; cockpit_T = 25;
      cabin_1_tube_temp = 20; cabin_1_T = 25;
      cabin_2_tube_temp = 20; cabin_2_T = 25;
      temp_ard = 25;
      cockpit_reg = cabin_1_reg = cabin_2_reg = 0;
      cold_tube_vvr_reg_L = cold_tube_vvr_reg_R = cold_tube_th_reg_L = cold_tube_th_reg_R = 0;
    } else {
      hot_air_T = termo_out;
      cold_tube_act_L = cold_tube_act_R = termo_out;
      door_heat_T = termo_out;
      cockpit_tube_temp = cockpit_T = termo_out;
      cabin_1_tube_temp = cabin_1_T = termo_out;
      cabin_2_tube_temp = cabin_2_T = termo_out;
      temp_ard = termo_out;
      put(D_anim_gear_blocks, 1);
    }
  }
  if (get(D_tu154b2_crew_ismaster) == 1) return;
  put(D_bleed_hot_tube_t, hot_air_T);
  put(D_bleed_cold_tube1_t, cold_tube_act_L);
  put(D_bleed_cold_tube2_t, cold_tube_act_R);
  put(D_bleed_door_heat_tube_t, door_heat_T);
  put(D_bleed_cockpit_tube_t, cockpit_tube_temp);
  put(D_bleed_cockpit_temp, cockpit_T);
  put(D_bleed_cabin1_tube_t, cabin_1_tube_temp);
  put(D_bleed_cabin_1_temp, cabin_1_T);
  put(D_bleed_cabin2_tube_t, cabin_2_tube_temp);
  put(D_bleed_cabin_2_temp, cabin_2_T);
  put(D_kskv_ard_temp, temp_ard);
}

}}  // namespace t154::kskv_cond

T154_SYSTEM(kskv_cond, 183, ::t154::kskv_cond::init, ::t154::kskv_cond::update)
