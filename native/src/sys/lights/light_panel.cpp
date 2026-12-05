// Tu-154M native: port of xp154 Custom Module/lights_system/light_panel.lua.
// xp154: switch / cap / button / rotary click sounds of the light switches (positional samples). The logic left is the
// change detection; each playSample becomes an event counter in elec::g_snd.light_* (index = source panel, see
// elec_snd.h). reset_switchers() (N1 < 5 at 0.3 s) and the landing_light_off_cap guard are in sys/clicks.
#include "../electric/elec_util.h"
#include "../electric/elec_snd.h"
#include <cstdio>

namespace t154 { namespace lights { namespace panel {

using ::t154::elec::g_snd;

enum { P_RIGHT = 0, P_LEFT, P_CAB_FRONT, P_CAB_MID, P_CENTER, P_LAND, P_OVHD, P_ENG, P_NVU };

static double sum(const D *ids, int n) {
  double s = 0;
  for (int i = 0; i < n; i++) s = s + get(ids[i]);
  return s;
}

static D cab_sw[44], push[7];
static double lights_off_last, lights_cap_last, cabin_front_last, cabin_front_but_last, cabin_mid_last, cabin_mid_but_last;
static double sw_center_last, sw_land_last, sw_ovhd_last, sw_fe_last;
static double rot_left_prev, rot_left2_prev, rot_mid_prev, rot_nvu_prev, rot_right_prev, rot_right2_prev;

static void init() {
  char name[64];
  for (int i = 0; i < 44; i++) { snprintf(name, sizeof name, "sim/custom/cabin/sw_%d", i + 1); cab_sw[i] = (D)dyn(name, 'i'); }
  for (int i = 0; i < 7; i++) { snprintf(name, sizeof name, "sim/custom/cabin/push_%d", i + 1); push[i] = (D)dyn(name, 'i'); }
  lights_off_last = get(D_lights_landing_light_off);
  lights_cap_last = get(D_lights_landing_light_off_cap);
  cabin_front_last = sum(cab_sw, 35);
  cabin_front_but_last = sum(push, 5);
  cabin_mid_last = sum(cab_sw + 35, 9);
  cabin_mid_but_last = sum(push + 5, 2);
  sw_center_last = sw_land_last = sw_ovhd_last = sw_fe_last = 0;
  rot_left_prev = rot_left2_prev = rot_mid_prev = rot_nvu_prev = rot_right_prev = rot_right2_prev = 0;
}

static void update() {
  const double lights_off = get(D_lights_landing_light_off);
  const double lights_cap = get(D_lights_landing_light_off_cap);
  const double cabin_front_sw = sum(cab_sw, 35);
  const double cabin_mid_sw = sum(cab_sw + 35, 9);
  const double cabin_front_but = sum(push, 5);
  const double cabin_mid_but = sum(push + 5, 2);
  const double sw_center = get(D_lights_nav_lights_set) + get(D_lights_strobe_set) + get(D_lights_wing_light_left_set) +
                           get(D_lights_wing_light_right_set) + get(D_lights_tail_light_set) + get(D_lights_day_night_set);
  const double sw_land = get(D_lights_landing_ext_set_L) + get(D_lights_landing_ext_set_R) + get(D_lights_landing_mode_set_L) +
                         get(D_lights_landing_mode_set_R) + get(D_lights_light_signal_set);
  const double sw_ovhd = get(D_switchers_ovhd_sign_belts) + get(D_switchers_ovhd_sign_nosmoke) +
                         get(D_switchers_ovhd_sign_exit) + get(D_switchers_ovhd_vent_1);
  const double sw_fe = get(D_lights_cabinl_flood_set) + get(D_lights_azs_panel_flood_set) + get(D_lights_cargo_light_1_set) +
                       get(D_lights_cargo_light_2_set) + get(D_simc_lights_tech_light_set_new) +
                       get(D_lights_gear_nacelle_light_set);

  if (lights_cap != lights_cap_last) { g_snd.light_cap[P_RIGHT]++; g_snd.light_cap[P_LEFT]++; }
  if (lights_off != lights_off_last) g_snd.light_switch[P_RIGHT]++;
  if (cabin_front_sw != cabin_front_last) g_snd.light_switch[P_CAB_FRONT]++;
  if (cabin_front_but != cabin_front_but_last) g_snd.light_button[P_CAB_FRONT]++;
  if (cabin_mid_sw != cabin_mid_last) g_snd.light_switch[P_CAB_MID]++;
  if (cabin_mid_but != cabin_mid_but_last) g_snd.light_button[P_CAB_MID]++;
  if (sw_center_last != sw_center) g_snd.light_switch[P_CENTER]++;
  if (sw_land_last != sw_land) g_snd.light_switch[P_LAND]++;
  if (sw_ovhd_last != sw_ovhd) g_snd.light_switch[P_OVHD]++;
  if (sw_fe_last != sw_fe) g_snd.light_switch[P_ENG]++;
  sw_center_last = sw_center;
  sw_land_last = sw_land;
  sw_ovhd_last = sw_ovhd;
  sw_fe_last = sw_fe;

  const double rot_left = get(D_lights_left_panel_flood_set) + get(D_lights_left_panel_int_set) + get(D_lights_mid_right_panel_int_set);
  const double rot_left2 = get(D_switchers_airbleed_ground_cond_on_cap);
  const double rot_mid = get(D_lights_front_panel_flood_set) + get(D_lights_ovhd_back_panel_flood_set) +
                         get(D_lights_ovhd_front_panel_flood_set) + get(D_lights_mid_panel_flood_set);
  const double rot_nvu = (double)(int)get(D_lights_ovhd_panel_int_set) + (double)(int)get(D_lights_mid_left_panel_int_set);  // globalPropertyi
  const double rot_right = get(D_lights_right_panel_flood_set) + get(D_lights_right_panel_int_set);
  const double rot_right2 = get(D_switchers_airbleed_skv_faster_work_cap);
  if (rot_left_prev != rot_left) g_snd.light_rotary[P_LEFT]++;
  if (rot_left2_prev != rot_left2) g_snd.light_cap[P_LEFT]++;
  if (rot_mid_prev != rot_mid) g_snd.light_rotary[P_CENTER]++;
  if (rot_nvu_prev != rot_nvu) g_snd.light_cap[P_NVU]++;
  if (rot_right_prev != rot_right) g_snd.light_rotary[P_RIGHT]++;
  if (rot_right2_prev != rot_right2) g_snd.light_cap[P_RIGHT]++;
  rot_left_prev = rot_left;
  rot_left2_prev = rot_left2;
  rot_mid_prev = rot_mid;
  rot_nvu_prev = rot_nvu;
  rot_right_prev = rot_right;
  rot_right2_prev = rot_right2;

  lights_off_last = lights_off;
  lights_cap_last = lights_cap;
  cabin_front_last = cabin_front_sw;
  cabin_mid_last = cabin_mid_sw;
  cabin_front_but_last = cabin_front_but;
  cabin_mid_but_last = cabin_mid_but;
}

}  // namespace panel
}  // namespace lights
}  // namespace t154

T154_SYSTEM(lights_panel, 131, ::t154::lights::panel::init, ::t154::lights::panel::update)
