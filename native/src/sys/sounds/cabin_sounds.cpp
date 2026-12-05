// SND stream: xp154 sounds/cabin_sounds.lua, ported 1:1: RV-5 decision-height tone, ARM-406 ELT test, sirens (long /
// short, SSOS, lavatory smoke), ABSU speaker logic (fail / AUASP / fuel / speed / STU disconnect / mode change), TR-36
// and air conditioning loops, refuel panel clicks, flight attendant call (dlt + custom_slider_on[7]), yoke stop thumps,
// taxi / wind / landing-light noise and the random alarm failures (master only). walk_sound is a "drop" row (nothing in
// MSFS), taxi_noise / wind are native rows: computed for fidelity, they reach no L:var.
// Lua quirks kept: RV_must_play = left or (right and power); get(walk_enable) is always true (a number).
#include "sndlua.h"

namespace t154 {
namespace snd {
namespace cab {
DREF(frame_time, "tu154b2/custom/time/frame_time");
SREF(external_view, "sim/graphics/view/view_is_external");
DREF(rv5_dh_signal_left, "tu154b2/custom/misc/rv5_dh_signal_left"); DREF(rv5_dh_signal_right, "tu154b2/custom/misc/rv5_dh_signal_right");
DREF(roll_main_mode, "tu154b2/custom/absu/roll_main_mode"); DREF(pitch_main_mode, "tu154b2/custom/absu/pitch_main_mode");
DREF(absu_power_27, "tu154b2/custom/absu_power_27"); DREF(stu_mode, "tu154b2/custom/absu/stu_mode");
DREF(absu_fail_signal, "tu154b2/custom/absu/absu_fail_signal"); DREF(at_fail_signal, "tu154b2/custom/absu/at_fail_signal");
DREF(at_blocked, "tu154b2/custom/failures/absu_at_blocked");
DREF(main_gear_flaps, "tu154b2/custom/alarm/main_gear_flaps"); DREF(main_pressure, "tu154b2/custom/alarm/main_pressure");
DREF(speaker_auasp, "tu154b2/custom/alarm/speaker_auasp"); DREF(speaker_fuel, "tu154b2/custom/alarm/speaker_fuel");
DREF(speaker_speed, "tu154b2/custom/alarm/speaker_speed");
DREF(fire_siren, "tu154b2/custom/fire/fire_siren");
DREF(srd_buzzer, "tu154b2/custom/switchers/eng/srd_buzzer"); DREF(fuel_buzzer, "tu154b2/custom/switchers/eng/fuel_buzzer");
DREF(light_open_right, "tu154b2/custom/anim/light_open_right");
SREF(airspeed, "sim/flightmodel/position/indicated_airspeed");
DREF(bus27_volt_L, "tu154b2/custom/elec/bus27_volt_left"); DREF(bus27_volt_R, "tu154b2/custom/elec/bus27_volt_right");
SREF(pilot_X, "sim/aircraft/view/acf_peX"); SREF(pilot_Y, "sim/aircraft/view/acf_peY"); SREF(pilot_Z, "sim/aircraft/view/acf_peZ");
DREF(air_usage_L, "tu154b2/custom/bleed/air_usage_L"); DREF(air_usage_R, "tu154b2/custom/bleed/air_usage_R");
DREF(deflection_mtr_2, "tu154b2/custom/sc/gear_defl_eff_1"); DREF(deflection_mtr_3, "tu154b2/custom/sc/gear_defl_eff_2");
DREF(groundspeed, "tu154b2/custom/sc/gs_eff");
SREF(ground_volume_ratio, "sim/operation/sound/ground_volume_ratio");
SREF(warning_volume_ratio, "sim/operation/sound/warning_volume_ratio");
DREF(yoke_pitch, "tu154b2/custom/controlls/yoke_pitch"); DREF(trimm_pitch, "tu154b2/custom/trimmers/int_pitch_trim");
DREF(main_alarm_fail, "tu154b2/custom/failures/main_alarm_fail"); DREF(speaker_alarm_fail, "tu154b2/custom/failures/speaker_alarm_fail");
DREF(failures_enabled, "tu154b2/custom/failures/failures_enabled");
DREF(ismaster, "tu154b2/crew/ismaster");
DREF(absu_throt_off_1, "tu154b2/custom/buttons/console/absu_throt_off_1");
DREF(absu_throt_off_2, "tu154b2/custom/buttons/console/absu_throt_off_2");
DREF(absu_throt_off_3, "tu154b2/custom/buttons/console/absu_throt_off_3");
DREF(vyzov_bp_ready, "tu154b2/custom/vyzov_bp_ready");
DREF(cockpit_door, "tu154b2/custom/anim/cockpit_door");
SREF(slider_8, "sim/cockpit2/switches/custom_slider_on[7]");
DREF(arm406_test, "sim/custom/arm406_test");
DREF(rp_test_push, "sim/custom/t154gnd/rp_test_push");
DREF(rp_lit_sw, "sim/custom/t154gnd/rp_lit_sw"); DREF(rp_main_sw, "sim/custom/t154gnd/rp_main_sw");
DREF(rp_azs_tank4, "sim/custom/t154gnd/rp_azs_tank4"); DREF(rp_azs_tank1, "sim/custom/t154gnd/rp_azs_tank1");
DREF(rp_azs_tank2L, "sim/custom/t154gnd/rp_azs_tank2L"); DREF(rp_azs_tank3L, "sim/custom/t154gnd/rp_azs_tank3L");
DREF(rp_azs_tank2R, "sim/custom/t154gnd/rp_azs_tank2R"); DREF(rp_azs_tank3R, "sim/custom/t154gnd/rp_azs_tank3R");
DREF(rp_main_mode, "sim/custom/t154gnd/rp_main_mode"); DREF(rp_4t_mode, "sim/custom/t154gnd/rp_4t_mode");
DREF(ssos_alarm, "sim/custom/ssos_alarm"); DREF(lavatory_horn, "sim/custom/cabin/lavatory_horn");
DREF(power_115L, "tu154b2/custom/elec/bus115_1_volt"); DREF(power_115R, "tu154b2/custom/elec/bus115_3_volt");
DREF(tas_sc, "tu154b2/custom/SC/true_airspeed");
DREF(cabin_rt1, "sim/custom/cabin/rt_1"); DREF(cabin_rt2, "sim/custom/cabin/rt_2");
SREF(true_airspeed, "sim/flightmodel/position/true_airspeed");
DREF(walk_spd, "sim/custom/t154_camera/walk_spd"); DREF(walk_loc, "sim/custom/t154_camera/walk");
SREF(vr_outside, "sim/graphics/VR/teleport_on_ground");
SREF(pilot_head, "sim/graphics/view/pilots_head_psi");

static const double yoke_x = -0.50882757, yoke_z = -22.854303, dist_gain = 5;
static int absu_sound, long_speaker, inverters, long_sirena, rv5_tone, arm406_tone, lights_noise, air_cond_noise, taxi_noise,
    walk_sound, lavatory_smoke_sirena, yoke_up_L, yoke_dn_L, yoke_up_R, yoke_dn_R, absu_chg_L, absu_chg_R, dlt_sound,
    dlt_sound1, tr36, switcher_sound, button_sound, plastic_sound, wind_sound;
static double RV_counter, absu_last, stu_last, short_siren_timer, short_speaker_timer, switchers_last, plastic_last,
    buttons_last, door_was_open, yoke_last, fail_counter, check_time;
static bool RV_played;
static int snd_choose;

static void inn_balance(double src_x, double src_z, double x, double z, double cam_hdg, double &L, double &R) {
  double dist = std::sqrt(std::pow(src_x - x, 2) + std::pow(src_z - z, 2));
  if (dist < 1) dist = 1;
  double a = cam_hdg + std::atan2(x - src_x, z - src_z) * 180 / 3.14159265358979323846;
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  double r = a * 3.14159265358979323846 / 180;
  L = std::fmin(1, 0.2 / std::pow(dist, 2) + (1 + std::sin(r)));
  R = std::fmin(1, 0.2 / std::pow(dist, 2) + (1 + std::sin(-r)));
}

static void init() {
  absu_sound = load("Custom Sounds/short_speaker.wav"); long_speaker = load("Custom Sounds/long_speaker.wav");
  inverters = load("Custom Sounds/inverters.wav"); long_sirena = load("Custom Sounds/long_siren.wav");
  rv5_tone = load("Custom Sounds/rv5_tone.wav"); arm406_tone = load("Custom Sounds/new_snds/ARM406.wav");
  lights_noise = load("Custom Sounds/lights_noise.wav"); air_cond_noise = load("Custom Sounds/air_noise.wav");
  taxi_noise = load("Custom Sounds/roll_inn.wav"); walk_sound = load("Custom Sounds/new_snds/WalkSound.wav");
  lavatory_smoke_sirena = load("Custom Sounds/new_snds/smoke_alarm.wav");
  yoke_up_L = load("Custom Sounds/new_snds/yoke_up_L.wav"); yoke_dn_L = load("Custom Sounds/new_snds/yoke_down_L.wav");
  yoke_up_R = load("Custom Sounds/new_snds/yoke_up_R.wav"); yoke_dn_R = load("Custom Sounds/new_snds/yoke_down_R.wav");
  absu_chg_L = load("Custom Sounds/new_snds/absu_mode_chg_L.wav"); absu_chg_R = load("Custom Sounds/new_snds/absu_mode_chg_R.wav");
  dlt_sound = load("Custom Sounds/new_snds/dlt.wav"); dlt_sound1 = load("Custom Sounds/new_snds/dlt1.wav");
  tr36 = load("Custom Sounds/new_snds/tr_run.wav");
  switcher_sound = load("Custom Sounds/metal_switch.wav"); button_sound = load("Custom Sounds/plastic_btn.wav");
  plastic_sound = load("Custom Sounds/plastic_switch.wav"); wind_sound = load("Custom Sounds/wind.wav");
  for (int h : {inverters, air_cond_noise, tr36, wind_sound}) { play(h, true); gain(h, 0); }
  RV_counter = 0; RV_played = true; snd_choose = -10;
  absu_last = G(roll_main_mode) + G(pitch_main_mode); stu_last = G(stu_mode);
  short_siren_timer = short_speaker_timer = 0;
  switchers_last = plastic_last = buttons_last = door_was_open = yoke_last = fail_counter = 0;
  check_time = lua_random(15, 30);
}

static void update() {
  double z_pos = G(pilot_Z) - 0.6142, x_pos = G(pilot_X), plt_hdg = G(pilot_head);
  double power_27 = b2i(G(bus27_volt_L) > 15);
  double passed = G(frame_time), run = b2i(!sim_paused_held());
  double external = (G(external_view) > 0 || std::fabs(x_pos) > 1.6 || G(pilot_Y) < -0.4 || G(vr_outside) == 1) ? 1 : 0;
  bool power = G(bus27_volt_L) > 13 || G(bus27_volt_R) > 13;
  double warn_vl = G(warning_volume_ratio);
  // flight attendant call
  if (G(vyzov_bp_ready) == 1 && external == 0 && door_was_open == 0 && G(groundspeed) > 160) {
    SET(slider_8, 1);
    snd_choose = lua_random(0, 10) > 5 ? dlt_sound : dlt_sound1;
    if (door_was_open == 0 && !playing(snd_choose)) play(snd_choose);
    door_was_open = 1;
  }
  if (door_was_open == 1 && !playing(snd_choose)) { SET(slider_8, 0); door_was_open = 0; snd_choose = -10; }
  // refuel panel / cabin clicks
  double switchers = G(rp_lit_sw) + G(rp_main_sw) + G(rp_azs_tank4) + G(rp_azs_tank1) + G(rp_azs_tank2L) + G(rp_azs_tank3L) +
                     G(rp_azs_tank2R) + G(rp_azs_tank3R);
  if (switchers != switchers_last) play(switcher_sound);
  switchers_last = switchers;
  double plastic = G(cabin_rt1) + G(cabin_rt2) + G(rp_main_mode) + G(rp_4t_mode);
  if (plastic != plastic_last) play(plastic_sound);
  plastic_last = plastic;
  double buttons = G(rp_test_push);
  if (buttons != buttons_last) play(button_sound);
  buttons_last = buttons;
  // RV-5 decision height
  bool RV_must_play = G(rv5_dh_signal_left) == 1 || (G(rv5_dh_signal_right) == 1 && power);
  if (RV_must_play && !RV_played && external == 0) { RV_counter = 7; RV_played = true; }
  if (!RV_must_play) { RV_played = false; RV_counter = 0; }
  RV_counter -= passed;
  if (!playing(rv5_tone) && RV_counter > 0) play(rv5_tone, true);
  if (RV_counter <= 0) stop(rv5_tone);
  gain(rv5_tone, 1000 * warn_vl); gain(arm406_tone, 1000 * warn_vl);
  if (G(arm406_test) > 0 && !playing(arm406_tone)) play(arm406_tone);
  if (G(walk_spd) > 0 && G(walk_loc) > 0) { if (!playing(walk_sound)) play(walk_sound); }
  else stop(walk_sound);
  // sirens
  double srd = G(srd_buzzer), maf = G(main_alarm_fail);
  if ((G(main_gear_flaps) == 1 || G(fire_siren) == 1) && power && srd == 1 && external == 0 && maf == 0) {
    if (!playing(long_sirena)) play(long_sirena, true);
  } else if ((srd == 1 && G(main_pressure) == 1 && power) || (G(ssos_alarm) == 1 && srd == 1 && power && external == 0 && maf == 0)) {
    short_siren_timer += passed;
    if (!playing(long_sirena) && short_siren_timer > 0.2) play(long_sirena, true);
    if (short_siren_timer > 0.4) { short_siren_timer = 0; stop(long_sirena); }
  } else stop(long_sirena);
  if (sim_paused_held() || external == 1) stop(long_sirena);
  if (short_siren_timer > 0.4) short_siren_timer = 0;
  gain(long_sirena, 1000 * warn_vl * power_27);
  if (G(lavatory_horn) * power_27 > 0) { if (!playing(lavatory_smoke_sirena)) play(lavatory_smoke_sirena, true); }
  else stop(lavatory_smoke_sirena);
  // ABSU speaker
  double absu_now = G(roll_main_mode) + G(pitch_main_mode), stu_now = G(stu_mode);
  bool power_absu = G(absu_power_27) > 0;
  double fb = G(fuel_buzzer), saf = G(speaker_alarm_fail), afs = G(absu_fail_signal), atf = G(at_fail_signal);
  bool spk_fs = G(speaker_fuel) == 1 || G(speaker_speed) == 1;
  if (power_absu && external == 0 && fb == 1 && saf == 0 && (afs == 1 || atf == 1 || G(at_blocked) == 1)) {
    if (!playing(absu_sound)) play(absu_sound);
    stop(long_speaker);
  } else if (G(speaker_auasp) == 1 && external == 0 && fb == 1 && saf == 0) {
    if (!playing(long_speaker)) play(long_speaker, true);
    stop(absu_sound);
  } else if (spk_fs && external == 0 && fb == 1 && saf == 0 && power_absu) {
    short_speaker_timer += passed;
    if (!playing(long_speaker) && short_speaker_timer > 0.3) play(long_speaker, true);
    if (short_speaker_timer > 0.6) { short_speaker_timer = 0; stop(long_speaker); }
    stop(absu_sound);
  } else if (stu_last >= 3 && stu_now <= 2 && (G(absu_throt_off_1) + G(absu_throt_off_2) + G(absu_throt_off_3) < 2) && power_absu &&
             external == 0 && fb == 1 && saf == 0) {
    play(absu_sound);
    stop(long_speaker);
  } else stop(long_speaker);
  if (absu_now - absu_last > 0 && playing(absu_sound)) stop(absu_sound);
  if (absu_now - absu_last < 0 && !playing(absu_sound) && afs == 0 && atf == 0 && power_absu && external == 0 && fb == 1 && saf == 0)
    play(absu_sound);
  if (absu_now != absu_last && absu_now >= 3 && external == 0) {
    double gL, gR;
    inn_balance(-0.09365284, -22.834698, x_pos, z_pos, plt_hdg, gL, gR);
    double dist = 1;
    if (z_pos + 22.834698 != 0) dist = std::fmin(1, 1 / std::sqrt(std::pow(z_pos + 22.834698, 2) + std::pow(x_pos + 0.09365284, 2)) / dist_gain);
    gain(absu_chg_L, gL * 1000 * warn_vl * dist); gain(absu_chg_R, gR * 1000 * warn_vl * dist);
    play(absu_chg_L); play(absu_chg_R);
  } else { stop(absu_chg_L); stop(absu_chg_R); }
  if ((!power_absu && !spk_fs) || saf == 1 || fb == 0) stop(absu_sound);
  absu_last = absu_now; stu_last = stu_now;
  gain(long_speaker, 1000 * warn_vl * power_27);
  gain(walk_sound, 1000 * warn_vl);
  // TR-36, cabin wind
  double pZ = G(pilot_Z) - 0.6142;
  double dist = -pZ + 7 + 1.42, dist2 = std::fmin(1, -0.1667 * pZ - 2.5), door = 1;
  if (pZ + 1.42 > -19) door = 0.05 + 0.95 * G(cockpit_door);
  if (G(power_115L) > 100 || G(power_115R) > 100) gain(tr36, 1000 * (1 - external) * std::fmax(dist - 25, 0) * run * door);
  else gain(tr36, 0);
  bool MASTER = G(ismaster) != 1;
  double tas = (MASTER ? G(true_airspeed) : G(tas_sc)) * 3.6;
  gain(wind_sound, (tas - 80) / 0.82 * run * (1 - external) * 0.5 * std::fmax(dist2 * door, 0.5));
  pitch(wind_sound, 600 + tas * 2 / 3);
  gain(lavatory_smoke_sirena, 500 + (200 * std::fmax(4 - std::fabs(8.5 - std::fabs(G(pilot_Z) + 2.0278)), 0)));
  // yoke stop thumps
  double yp = G(yoke_pitch), yoke_spd = passed != 0 ? (yp - yoke_last) / passed : 0;
  bool yoke_ntrl = std::fabs(yp - G(trimm_pitch)) < 0.1;
  if (external == 0 && std::fabs(yoke_spd) > 3.5 && yoke_ntrl) {
    bool up = yoke_spd > 0;
    if ((up && !playing(yoke_up_L)) || (!up && yoke_spd < 0 && !playing(yoke_dn_L))) {
      if (up) { stop(yoke_dn_L); stop(yoke_dn_R); } else { stop(yoke_up_L); stop(yoke_up_R); }
      double g1L, g1R, g2L, g2R, d1 = 1, d2 = 1;
      inn_balance(yoke_x, yoke_z, x_pos, z_pos, plt_hdg, g1L, g1R);
      inn_balance(-yoke_x, yoke_z, x_pos, z_pos, plt_hdg, g2L, g2R);
      double k = std::fabs(yoke_spd) * 40;
      if (z_pos - yoke_z != 0) {
        d1 = std::fmin(1, 1 / std::sqrt(std::pow(z_pos - yoke_z, 2) + std::pow(x_pos - yoke_x, 2)) / dist_gain);
        d2 = std::fmin(1, 1 / std::sqrt(std::pow(z_pos - yoke_z, 2) + std::pow(x_pos + yoke_x, 2)) / dist_gain);
      }
      int hL = up ? yoke_up_L : yoke_dn_L, hR = up ? yoke_up_R : yoke_dn_R;
      gain(hL, std::fmax(g1L * k * d1, g2L * k * d2)); gain(hR, std::fmax(g1R * k * d1, g2R * k * d2));
      play(hL); play(hR);
    }
  }
  yoke_last = yp;
  // air conditioning, taxi rumble, landing light airflow
  gain(air_cond_noise, std::fmin(1500, (G(air_usage_L) + G(air_usage_R)) / 3) * 1.8 * (1 - external) * run);
  pitch(air_cond_noise, 1000);
  double gsp = G(groundspeed);
  double taxi_gain = b2i(std::fmax(G(deflection_mtr_2), G(deflection_mtr_3)) > 0.001) * std::fmax(gsp - 50, 0) * (1 - external);
  if (taxi_gain > 0) { if (!playing(taxi_noise)) play(taxi_noise, true); }
  else stop(taxi_noise);
  gain(taxi_noise, taxi_gain * 10 * G(ground_volume_ratio)); pitch(taxi_noise, 1000 + (gsp - 80) * 3);
  double light_R = G(light_open_right), IAS = G(airspeed) * 1.6;
  if (light_R > 0.1) {
    if (!playing(lights_noise)) play(lights_noise, true);
    gain(lights_noise, std::fmax(IAS - 150, 0) * light_R * (1 - external) * run); pitch(lights_noise, 250 + IAS);
  } else stop(lights_noise);
  // random alarm failures (xp154: master only)
  if (MASTER) {
    double FAIL = G(failures_enabled);
    FAIL = FAIL * 0.05 * std::pow(4.0, FAIL * 0.5);
    if (FAIL > 0) {
      fail_counter += passed;
      if (fail_counter > check_time) {
        fail_counter = 0; check_time = lua_random(15, 30);
        if (G(main_alarm_fail) != 1) SET(main_alarm_fail, b2i(lua_random() < 0.00001 * FAIL * 0.3));
        if (G(speaker_alarm_fail) != 1) SET(speaker_alarm_fail, b2i(lua_random() < 0.00001 * FAIL * 0.3));
      }
    } else { fail_counter = 0; SET(main_alarm_fail, 0); SET(speaker_alarm_fail, 0); }
  }
}
}  // namespace cab

void cabin_init() { cab::init(); }
void cabin_update() { cab::update(); }
}  // namespace snd
}  // namespace t154
