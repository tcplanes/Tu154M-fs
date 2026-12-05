// SND stream: xp154 sounds/FE_top_sounds.lua, left_panel_sounds.lua, right_panel_sounds.lua, door_sounds.lua,
// touchdown.lua. Sample triggers 1:1; gains computed as in xp154 and stored (WaveData plays at recorded level).
#include "sndlua.h"

namespace t154 {
namespace snd {

SREF(pilot_Z, "sim/aircraft/view/acf_peZ");
SREF(pilot_X, "sim/aircraft/view/acf_peX");
SREF(pilot_Y, "sim/aircraft/view/acf_peY");
SREF(pilot_head, "sim/graphics/view/pilots_head_psi");
SREF(view_external, "sim/graphics/view/view_is_external");
DREF(frame_time_p, "tu154b2/custom/time/frame_time");

static inline double rad(double d) { return d * 3.14159265358979323846 / 180; }
static inline double deg(double r) { return r * 180 / 3.14159265358979323846; }

// panel version (FE_top / left / right panel sounds)
static void inn_balance(double src_x, double src_z, double x, double z, double cam_hdg, double &L, double &R) {
  double dist = std::sqrt(std::pow(src_x - x, 2) + std::pow(src_z - z, 2));
  if (dist < 1) dist = 1;
  double a = cam_hdg + deg(std::atan2(x - src_x, z - src_z));
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  L = 0.2 / std::pow(dist, 2) + (1 + std::sin(rad(a)));
  R = 0.2 / std::pow(dist, 2) + (1 + std::sin(rad(-a)));
  if (L > 1) L = 1;
  if (R > 1) R = 1;
}
// door version (door_sounds.lua)
static void inn_balance_door(double src_x, double src_z, double x, double z, double cam_hdg, double &L, double &R) {
  double dist = std::sqrt(std::pow(src_x - x, 2) + std::pow(src_z - z, 2));
  if (dist < 1) dist = 1;
  double a = cam_hdg + deg(std::atan2(x - src_x, z - src_z));
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  L = (1 + std::sin(rad(a))) / std::pow(dist, 2);
  R = (1 + std::sin(rad(-a))) / std::pow(dist, 2);
  if (L > 1) L = 1;
  if (R > 1) R = 1;
}
// the repeated xp154 block: gains by head position, then play the L/R pair
static void play_at(const LR &s, double px, double pz, double mult, double dist_gain = 5) {
  double z_pos = G(pilot_Z) - 0.6142, x_pos = G(pilot_X), hdg = G(pilot_head);
  double gL, gR;
  inn_balance(px, pz, x_pos, z_pos, hdg, gL, gR);
  gL *= mult; gR *= mult;
  double dist = 1;
  if (z_pos - pz != 0) dist = std::fmin(1, 1 / std::sqrt(std::pow(z_pos - pz, 2) + std::pow(x_pos - px, 2)) / dist_gain);
  playLR(s, gL * dist, gR * dist);
}

// sum of bound values (xp154 "changes" sums)

// =====================================================================================================================
// FE_top_sounds.lua
namespace fe {
DREF(rt_1, "sim/custom/b2/rt12_1_dis"); DREF(rt_2, "sim/custom/b2/rt12_2_dis"); DREF(rt_3, "sim/custom/b2/rt12_3_dis");
DREF(rt_cap_1, "sim/custom/b2/rt12_1_dis_cap"); DREF(rt_cap_2, "sim/custom/b2/rt12_2_dis_cap"); DREF(rt_cap_3, "sim/custom/b2/rt12_3_dis_cap");
DREF(ard, "tu154b2/custom/switchers/eng/tail_temp_heat");
DREF(ssos_1, "sim/custom/ssos_test_btn1"); DREF(ssos_2, "sim/custom/ssos_test_btn2"); DREF(ssos_3, "sim/custom/ssos_test_btn3");
DREF(rt_test_1, "sim/custom/b2/stp_test_1"); DREF(rt_test_2, "sim/custom/b2/stp_test_2"); DREF(rt_test_3, "sim/custom/b2/stp_test_3");
DREF(stp_test_1, "sim/custom/b2/stp_test_4"); DREF(stp_test_2, "sim/custom/b2/stp_test_5"); DREF(stp_test_3, "sim/custom/b2/stp_test_6");
DREF(test_cover, "sim/custom/b2/stp_test_cap");
DREF(gear_fan, "tu154b2/custom/switchers/eng/gear_fan");
DREF(gear_test, "tu154b2/custom/buttons/lamp_test_upper_gear");
DREF(sbros_1, "sim/custom/b2/sbros_push"); DREF(sbros_2, "sim/custom/b2/sbros_stop");
DREF(temp_1, "tu154b2/custom/buttons/eng/tail_temp_signal_control_1");
DREF(temp_2, "tu154b2/custom/buttons/eng/tail_temp_signal_control_2");
DREF(srd_buzz, "tu154b2/custom/buttons/eng/srd_buzzer_test");
DREF(fuel_buzz, "tu154b2/custom/switchers/eng/fuel_buzzer");
DREF(fuel_cap, "tu154b2/custom/switchers/eng/fuel_buzzer_cap");
DREF(lamp, "sim/custom/eng_light_angle_btn");
DREF(lamp_2, "sim/custom/eng_light_angle2");

static LR switcher, switcher2, cap, button, lamp_s, skrip, thr_click;
static const double panel_x = 0.5363198, panel_z = -20.964985, panel2_x = 0.52685744, panel2_z = -21.232027;

// 2026-10-29 engineer-panel controls without a click sound: each watched on its own, first frame records only
static const char *const kSw[] = {
  "tu154b2/custom/switchers/eng/wing_light", "tu154b2/custom/switchers/eng/water_meter",
  "tu154b2/custom/switchers/eng/water_compressor_1", "tu154b2/custom/switchers/eng/water_compressor_2",
  "tu154b2/custom/switchers/eng/galley_heat", "tu154b2/custom/switchers/eng/lavatory_heat",
  "tu154b2/custom/switchers/eng/gauges_on_1", "tu154b2/custom/switchers/eng/gauges_on_2", "tu154b2/custom/switchers/eng/gauges_on_3",
  "tu154b2/custom/switchers/eng/vibro_sel_1", "tu154b2/custom/switchers/eng/vibro_sel_2", "tu154b2/custom/switchers/eng/vibro_sel_3",
  "tu154b2/custom/switchers/spu_2_power", "tu154b2/custom/switchers/airbleed/ground_cond_on",
  "tu154b2/custom/switchers/airbleed/skv_faster_work", "tu154b2/custom/switchers/airbleed/air_valve_both"};
static const char *const kCap[] = {
  "tu154b2/custom/switchers/eng/hydro_trimm_rud_1_cap", "tu154b2/custom/switchers/eng/srd_buzzer_cap",
  "tu154b2/custom/switchers/airbleed/ground_cond_on_cap_eng", "tu154b2/custom/switchers/airbleed/skv_faster_work_cap_eng",
  "sim/custom/misc/itv_cap"};
static const char *const kBut[] = {
  "tu154b2/custom/gauges/eng/oil_qty_1_h", "tu154b2/custom/gauges/eng/oil_qty_1_p",
  "tu154b2/custom/gauges/eng/oil_qty_2_h", "tu154b2/custom/gauges/eng/oil_qty_2_p",
  "tu154b2/custom/gauges/eng/oil_qty_3_h", "tu154b2/custom/gauges/eng/oil_qty_3_p",
  "tu154b2/custom/buttons/eng/control_ut",
  "tu154b2/custom/buttons/eng/cold_eng_1", "tu154b2/custom/buttons/eng/cold_eng_2",
  "tu154b2/custom/buttons/eng/cold_eng_3", "tu154b2/custom/buttons/eng/cold_apu",
  "tu154b2/custom/buttons/eng/smoke_test",
  "tu154b2/custom/buttons/fuel/fuel_meter_summ_zero", "tu154b2/custom/buttons/fuel/fuel_meter_summ_max",
  "tu154b2/custom/buttons/fuel/fuel_meter_tank2_zero", "tu154b2/custom/buttons/fuel/fuel_meter_tank2_max",
  "tu154b2/custom/buttons/fuel/fuel_meter_tank3_zero", "tu154b2/custom/buttons/fuel/fuel_meter_tank3_max",
  "tu154b2/custom/buttons/fuel/fuel_meter_tank4_zero", "tu154b2/custom/buttons/fuel/fuel_meter_tank4_max",
  "tu154b2/custom/buttons/lamp_test_eng_up_1", "tu154b2/custom/buttons/lamp_test_eng_up_2",
  "tu154b2/custom/gauges/acs3/left_knob_press", "tu154b2/custom/gauges/acs3/right_knob_press"};
struct Watch { D id; double last; bool has; };
static Watch wSw[sizeof kSw / sizeof *kSw], wCap[sizeof kCap / sizeof *kCap], wBut[sizeof kBut / sizeof *kBut];
template <int N> static void make_watch(Watch (&w)[N], const char *const (&names)[N]) {
  for (int i = 0; i < N; i++) { w[i].id = (D)dyn(names[i], 'f'); w[i].has = false; w[i].last = 0; }
}
template <int N> static bool changed(Watch (&w)[N]) {
  bool any = false;
  for (auto &c : w) { double v = get(c.id); if (c.has && v != c.last) any = true; c.last = v; c.has = true; }
  return any;
}
static bool itv_button_pressed = false;
static void itv_hnd(Phase ph, void *) { if (ph == BEGIN) itv_button_pressed = true; }

// throttle lever stop click (2026-10-29)
static const double thr_x = 0.01, thr_z = -22.73;
static const double thr_curve[][2] = {{0.2, 0.75}, {0.5, 0.5}, {1.0, 0.3}, {1.5, 0.2}, {2.0, 0.1}};
static double thr_dist(double d) {
  if (d <= thr_curve[0][0]) return thr_curve[0][1];
  for (int n = 1; n < 5; n++) {
    const double *p0 = thr_curve[n - 1], *p1 = thr_curve[n];
    if (d <= p1[0]) return p0[1] + (p1[1] - p0[1]) * (d - p0[0]) / (p1[0] - p0[0]);
  }
  return thr_curve[4][1] * thr_curve[4][0] / d;
}
DREF(thr1, "tu154b2/custom/controlls/throttle_1"); DREF(thr2, "tu154b2/custom/controlls/throttle_2");
DREF(thr3, "tu154b2/custom/controlls/throttle_3");
enum { AT_NIL = 0, AT_FULL, AT_IDLE, AT_MID };
static int lev_at[3];
static const double THR_END = 0.002, THR_AWAY = 0.03;
static void play_throttle_click() {
  double z_pos = G(pilot_Z) - 0.6142, x_pos = G(pilot_X), hdg = G(pilot_head), gL, gR;
  inn_balance(thr_x, thr_z, x_pos, z_pos, hdg, gL, gR);
  gL *= 1000; gR *= 1000;
  double dist = thr_dist(std::sqrt(std::pow(z_pos - thr_z, 2) + std::pow(x_pos - thr_x, 2)));
  playLR(thr_click, gL * dist, gR * dist);
}
static void throttle_clicks() {
  bool click = false;
  const DRefB *lv[3] = {&thr1, &thr2, &thr3};
  for (int i = 0; i < 3; i++) {
    double v = G(*lv[i]);
    int now;
    if (v >= 1 - THR_END) now = AT_FULL;
    else if (v <= THR_END) now = AT_IDLE;
    else if (v > THR_AWAY && v < 1 - THR_AWAY) now = AT_MID;
    else now = lev_at[i];
    if (lev_at[i] != AT_NIL && now != lev_at[i] && (now == AT_FULL || now == AT_IDLE)) click = true;
    lev_at[i] = now != AT_NIL ? now : AT_MID;
  }
  if (click && G(view_external) == 0) play_throttle_click();
}

static double p_sw, p_sw2, p_but, p_cap, p_cap2, p_lamp;
static bool cmd_hooked = false;
static void init() {
  switcher = loadLR("Custom Sounds/metal_switch"); switcher2 = loadLR("Custom Sounds/metal_switch2");
  cap = loadLR("Custom Sounds/cap"); button = loadLR("Custom Sounds/plastic_btn");
  lamp_s = loadLR("Custom Sounds/new_snds/lustra"); skrip = loadLR("Custom Sounds/new_snds/lustra_skrip");
  thr_click = loadLR("Custom Sounds/throttle_click");
  make_watch(wSw, kSw); make_watch(wCap, kCap); make_watch(wBut, kBut);
  for (int &a : lev_at) a = AT_NIL;
  p_sw = p_sw2 = p_but = p_cap = p_cap2 = p_lamp = 0;
  if (!cmd_hooked) {   // clock (ITV) setting buttons are commands (xtlua), hooked at init: registration is by name
    static const char *const kCmd[] = {"t154/itv_h_m", "t154/itv_h_p", "t154/itv_m_m", "t154/itv_m_p"};
    for (const char *c : kCmd) on_command_name(c, itv_hnd);
    cmd_hooked = true;
  }
}
static void update() {
  double c_sw = G(rt_1) + G(rt_2) + G(rt_3) + G(ard) + G(gear_fan) + G(fuel_buzz);
  double c_sw2 = G(rt_test_1) + G(rt_test_2) + G(rt_test_3) + G(stp_test_1) + G(stp_test_2) + G(stp_test_3);
  double c_but = G(temp_1) + G(temp_2) + G(ssos_1) + G(ssos_2) + G(ssos_3) + G(srd_buzz) + G(gear_test) + G(sbros_1) + G(sbros_2);
  double c_cap = G(rt_cap_1) + G(rt_cap_2) + G(rt_cap_3) + G(fuel_cap);
  double c_cap2 = G(test_cover);
  double c_lamp = G(lamp_2);
  if (c_sw != p_sw) play_at(switcher, panel_x, panel_z, 1000);
  if (c_sw2 != p_sw2) play_at(switcher2, panel_x, panel_z, 1000);
  if (p_but != c_but) play_at(button, panel_x, panel_z, 1000);
  if (p_cap != c_cap) play_at(cap, panel_x, panel_z, 1000);
  if (p_cap2 != c_cap2) play_at(skrip, panel_x, panel_z, 700);
  if (p_lamp != c_lamp) play_at(skrip, panel2_x, panel2_z, 700);
  if (G(lamp) > 0) {
    double z_pos = G(pilot_Z) - 0.6142, x_pos = G(pilot_X), hdg = G(pilot_head), gL, gR;
    inn_balance(panel2_x, panel2_z, x_pos, z_pos, hdg, gL, gR);
    gL *= 700; gR *= 700;
    double dist = 1;
    if (z_pos - panel2_z != 0) dist = std::fmin(1, 1 / std::sqrt(std::pow(z_pos - panel2_z, 2) + std::pow(x_pos - panel2_x, 2)) / 5);
    gain(lamp_s.L, gL * dist); gain(lamp_s.R, gR * dist);
    if (!playing(lamp_s.L)) { play(lamp_s.L); play(lamp_s.R); }
  }
  // extra_sounds()
  if (changed(wSw)) play_at(switcher, panel_x, panel_z, 1000);
  if (changed(wCap)) play_at(cap, panel_x, panel_z, 1000);
  if (changed(wBut) || itv_button_pressed) { itv_button_pressed = false; play_at(button, panel_x, panel_z, 1000); }
  throttle_clicks();
  p_sw = c_sw; p_sw2 = c_sw2; p_but = c_but; p_cap = c_cap; p_cap2 = c_cap2; p_lamp = c_lamp;
}
}  // namespace fe

// =====================================================================================================================
// left_panel_sounds.lua
namespace lp {
DREF(wiper, "tu154b2/custom/switchers/wiper_left"); DREF(sgu, "sim/custom/other/sgu");
DREF(transponder_mode, "tu154b2/custom/switchers/ovhd/transponder_mode");
DREF(transponder_control, "tu154b2/custom/buttons/ovhd/transponder_control");
DREF(transponder_sign, "tu154b2/custom/buttons/ovhd/transponder_sign");
DREF(tb1, "tu154b2/custom/buttons/ovhd/transponder_but_1"); DREF(tb2, "tu154b2/custom/buttons/ovhd/transponder_but_2");
DREF(tb3, "tu154b2/custom/buttons/ovhd/transponder_but_3"); DREF(tb4, "tu154b2/custom/buttons/ovhd/transponder_but_4");
DREF(transponder_emerg, "tu154b2/custom/buttons/ovhd/transponder_emerg");
DREF(co70_mode, "sim/custom/co70_mode"); DREF(co70_pwr, "sim/custom/co70_pwr"); DREF(co70_sign, "sim/custom/co70_sign");
DREF(co70_control, "sim/custom/co70_control"); DREF(co70_mch, "sim/custom/co70_mch");
DREF(co70_sqwk_1, "sim/custom/co70_sqwk_1"); DREF(co70_sqwk_2, "sim/custom/co70_sqwk_2");
DREF(co70_sqwk_3, "sim/custom/co70_sqwk_3"); DREF(co70_sqwk_4, "sim/custom/co70_sqwk_4"); DREF(co70_sel, "sim/custom/co70_sel");
DREF(co63_mode2, "sim/custom/co63_mode2"); DREF(co63_mch, "sim/custom/co63_mch");
DREF(co63_sqwk_1, "sim/custom/co63_sqwk_1"); DREF(co63_sqwk_2, "sim/custom/co63_sqwk_2");
DREF(co63_sqwk_3, "sim/custom/co63_sqwk_3"); DREF(co63_sqwk_4, "sim/custom/co63_sqwk_4");
DREF(co63_mode, "sim/custom/co63_mode"); DREF(co63_pwr, "sim/custom/co63_pwr"); DREF(co63_sign, "sim/custom/co63_sign");
DREF(co63_control, "sim/custom/co63_control"); DREF(co63_emerg, "sim/custom/co63_emerg");
DREF(spu, "tu154b2/custom/switchers/spu_1_source"); DREF(pedal, "sim/custom/other/pedal_left_sw");
DREF(bp_1, "sim/custom/vyzov_bp_button1"); DREF(bp_2, "sim/custom/vyzov_bp_button2");
DREF(siv, "sim/custom/misc/siv1"); DREF(vhf2, "sim/custom/radios/vhf2_3_switch");
static LR rotary, rotary2, switcher, switcher2, button;
static const double panel_x = -0.87550735, panel_z = -22.569996;
static double p_sw, p_sw2, p_but, p_rot, p_rot2;
static void init() {
  rotary = loadLR("Custom Sounds/plastic_switch"); rotary2 = loadLR("Custom Sounds/rot_click");
  switcher = loadLR("Custom Sounds/metal_switch"); switcher2 = loadLR("Custom Sounds/metal_switch2");
  button = loadLR("Custom Sounds/plastic_btn");
  p_sw = p_sw2 = p_but = p_rot = p_rot2 = 0;
}
static void update() {
  double c_sw = G(wiper) + G(co70_pwr) + G(co70_mch) + G(co70_sel) + G(co63_pwr) + G(co63_mch) + G(siv) + G(vhf2);
  double c_sw2 = G(pedal);
  double c_but = G(tb1) + G(tb2) + G(tb3) + G(tb4) + G(transponder_emerg) + G(transponder_sign) + G(transponder_control) + G(bp_1) + G(bp_2);
  c_but = c_but + G(co70_sign) + G(co70_control) + G(co63_sign) + G(co63_control) + G(co63_emerg);
  double c_rot = G(sgu) + G(spu) + G(transponder_mode) + G(co63_sqwk_1) + G(co63_sqwk_2) + G(co63_sqwk_3) + G(co63_sqwk_4) +
                 G(co70_mode) + G(co63_mode) + G(co63_mode) + G(co63_mode2);
  double c_rot2 = G(co70_sqwk_1) + G(co70_sqwk_2) + G(co70_sqwk_3) + G(co70_sqwk_4);
  if (p_sw != c_sw) play_at(switcher, panel_x, panel_z, 1000);
  if (p_sw2 != c_sw2) play_at(switcher2, panel_x, panel_z, 1000);
  if (p_but != c_but) play_at(button, panel_x, panel_z, 1000);
  if (p_rot != c_rot) play_at(rotary, panel_x, panel_z, 1000);
  if (p_rot2 != c_rot2) play_at(rotary2, panel_x, panel_z, 1000);
  p_sw = c_sw; p_sw2 = c_sw2; p_but = c_but; p_rot = c_rot; p_rot2 = c_rot2;
}
}  // namespace lp

// =====================================================================================================================
// right_panel_sounds.lua
namespace rp {
DREF(wiper, "tu154b2/custom/switchers/wiper_right"); DREF(lamps, "tu154b2/custom/buttons/lamp_test_front");
DREF(spu, "sim/custom/radio/spu2_on"); DREF(pedal, "sim/custom/other/pedal_right_sw");
DREF(gear, "tu154b2/custom/controll/emerg_gear_ext");
static LR rotary, switcher, switcher2, button, gear_s;
static const double panel_x = 0.9786399;
static const double panel_z = -22.569996;
static double p_sw, p_sw2, p_but, p_rot, gear_prev;
static void init() {
  rotary = loadLR("Custom Sounds/plastic_switch"); switcher = loadLR("Custom Sounds/metal_switch");
  switcher2 = loadLR("Custom Sounds/metal_switch2"); button = loadLR("Custom Sounds/plastic_btn");
  gear_s = loadLR("Custom Sounds/gear_emer");
  p_sw = p_sw2 = p_but = p_rot = gear_prev = 0;
}
static void update() {
  double c_sw = G(wiper), c_sw2 = G(pedal), c_but = G(lamps), c_rot = G(spu), emer_gear = G(gear);
  if (p_sw != c_sw) play_at(switcher, panel_x, panel_z, 1000);
  if (p_sw2 != c_sw2) play_at(switcher2, panel_x, panel_z, 1000);
  if (p_but != c_but) play_at(button, panel_x, panel_z, 1000);
  if (p_rot != c_rot) play_at(rotary, panel_x, panel_z, 1000);
  if (gear_prev < emer_gear) play_at(gear_s, panel_x, panel_z, 800);
  p_sw = c_sw; p_sw2 = c_sw2; p_but = c_but; p_rot = c_rot; gear_prev = emer_gear;
}
}  // namespace rp

// =====================================================================================================================
// door_sounds.lua
namespace door {
DREF(pax_door_1, "tu154b2/custom/anim/pax_door_1"); DREF(pax_door_2, "tu154b2/custom/anim/pax_door_2");
DREF(pax_door_3, "tu154b2/custom/anim/pax_door_3"); DREF(cockpit_door, "tu154b2/custom/anim/cockpit_door");
SREF(vr_outside, "sim/graphics/VR/teleport_on_ground");
DREF(sc_guest, "tu154b2/custom/sc/guest");
struct Door { LR lock, unlock, closed, move; double prev; };
static Door d[3];
static void init() {
  for (auto &x : d) {   // xp154 loads the same files once per door
    x.lock = loadLR("Custom Sounds/new_snds/door_lock"); x.unlock = loadLR("Custom Sounds/new_snds/door_unlock");
    x.closed = loadLR("Custom Sounds/new_snds/door_closed"); x.move = loadLR("Custom Sounds/new_snds/door_move");
    x.prev = 0;
  }
}
static void door_logic(Door &x, double v) {
  if (v > 0 && x.prev == 0) playLR(x.unlock);
  if (v < 0.2 && x.prev > 0.2) playLR(x.lock);
  if (v < 0.3 && x.prev > 0.3) playLR(x.closed);
  if (v > 0.3 && x.prev < 0.3) playLR(x.move);
  if (v < 0.5 && x.prev > 0.5) playLR(x.move);
}
static void set_gains(Door &x, double gL, double gR) {
  for (const LR *s : {&x.unlock, &x.lock, &x.closed, &x.move}) { gain(s->L, gL); gain(s->R, gR); }
}
static void update() {
  double external = 0;
  if (G(view_external) > 0 || std::fabs(G(pilot_X)) > 1.6 || G(pilot_Y) < -1 || G(vr_outside) == 1) external = 1;
  double z_pos = (G(pilot_Z) - 0.6142) + 1.42, x_pos = G(pilot_X), hdg = G(pilot_head);
  double d1L, d1R, d2L, d2R, d3L, d3R;
  inn_balance_door(-1.87, -17.62, x_pos, z_pos, hdg, d1L, d1R);
  inn_balance_door(-1.98, -6.57, x_pos, z_pos, hdg, d2L, d2R);
  inn_balance_door(1.95, -8.12, x_pos, z_pos, hdg, d3L, d3R);
  double cpt = G(cockpit_door);
  if (z_pos < -20.8) {
    double k = 0.05 + 0.95 * cpt;
    d1L *= k; d1R *= k; d2L *= k; d2R *= k; d3L *= k; d3R *= k;
  }
  double v[3] = {G(pax_door_1), G(pax_door_2), G(pax_door_3)};
  if (G(sc_guest) == 1)   // 2026-11-16 RC5 shared cockpit: ignore door steps on a participant
    for (int i = 0; i < 3; i++) if (std::fabs(v[i] - d[i].prev) > 0.25) d[i].prev = v[i];
  for (int i = 0; i < 3; i++) door_logic(d[i], v[i]);
  double g = 800 * (1 - external);
  set_gains(d[0], d1L * g, d1R * g); set_gains(d[1], d2L * g, d2R * g); set_gains(d[2], d3L * g, d3R * g);
  for (int i = 0; i < 3; i++) d[i].prev = v[i];
}
}  // namespace door

// =====================================================================================================================
// touchdown.lua (samples are native MSFS ground sounds; the shared-cockpit touchdown counters are state)
namespace td {
SREF(gear1_deflect, "sim/flightmodel2/gear/total_deflection_rate[0]");
SREF(gear2_deflect, "sim/flightmodel2/gear/total_deflection_rate[1]");
SREF(gear3_deflect, "sim/flightmodel2/gear/total_deflection_rate[2]");
SREF(grnd_1, "sim/flightmodel2/gear/on_ground[0]"); SREF(grnd_2, "sim/flightmodel2/gear/on_ground[1]");
SREF(grnd_3, "sim/flightmodel2/gear/on_ground[2]");
SREF(pave, "sim/flightmodel/ground/surface_texture_type");
DREF(ismaster, "tu154b2/crew/ismaster");
DREF(touch_nose_n, "tu154b2/custom/sc/touch_nose_n"); DREF(touch_nose_g, "tu154b2/custom/sc/touch_nose_g");
DREF(touch_main_n, "tu154b2/custom/sc/touch_main_n"); DREF(touch_main_g, "tu154b2/custom/sc/touch_main_g");
static int s1, s2, s3, asph_main, asph_nose;
static double g1p, g2p, g3p, max_rate, nose_n_prev, main_n_prev, part_t, pub_nose, pub_main;
static bool play_touch(int s, double g) {
  if (!playing(s)) { play(s); gain(s, g); return true; }
  return false;
}
static void participant_update() {
  double nn = G(touch_nose_n), mn = G(touch_main_n);
  part_t += G(frame_time_p);
  if (part_t > 10 && G(view_external) == 0) {
    if (nn > nose_n_prev) { double g = G(touch_nose_g); if (g > 0) play_touch(asph_nose, g); else play_touch(s1, -g); }
    if (mn > main_n_prev) { double g = G(touch_main_g); if (g > 0) play_touch(asph_main, g); else play_touch(s2, -g); }
  }
  nose_n_prev = nn; main_n_prev = mn;
}
static void publish(bool nose, double g) {
  double &t = nose ? pub_nose : pub_main;
  if (t < 1.5) return;
  t = 0;
  if (nose) { SET(touch_nose_g, g); SET(touch_nose_n, G(touch_nose_n) + 1); }
  else { SET(touch_main_g, g); SET(touch_main_n, G(touch_main_n) + 1); }
}
static void init() {
  s1 = load("Custom Sounds/new_snds/touchdown.wav"); s2 = load("Custom Sounds/new_snds/touchdown.wav");
  s3 = load("Custom Sounds/new_snds/touchdown.wav");
  asph_main = load("Custom Sounds/new_snds/touch_main_asph.wav"); asph_nose = load("Custom Sounds/new_snds/touch_nose_asph.wav");
  g1p = G(grnd_1); g2p = G(grnd_2); g3p = G(grnd_3);
  max_rate = 0; nose_n_prev = G(touch_nose_n); main_n_prev = G(touch_main_n);
  part_t = 0; pub_nose = pub_main = 99;
}
static void update() {
  if (G(ismaster) == 1) { participant_update(); return; }
  part_t = 0;
  pub_nose += G(frame_time_p); pub_main += G(frame_time_p);
  double r1 = G(gear1_deflect), r2 = G(gear2_deflect), r3 = G(gear3_deflect);
  double o1 = G(grnd_1), o2 = G(grnd_2), o3 = G(grnd_3);
  bool asph = G(pave) == 3, inside = G(view_external) == 0;
  if (g1p < o1 && r1 > 0.12) {
    if (asph) { publish(true, r1 * 150); if (inside) play_touch(asph_nose, r1 * 150); }
    else { publish(true, -r1 * 300); if (inside) play_touch(s1, r1 * 300); }
  }
  if ((g2p < o2 && r2 > 0.12) || (g3p < o3 && r3 > 0.12)) {
    double g = (r2 + r3) / 2 * 200;
    if (asph) { publish(false, g); if (inside) play_touch(asph_main, g); }
    else { publish(false, -g); if (inside) play_touch(s2, g); }
  }
  if (r2 > max_rate) max_rate = r2;
  g1p = o1; g2p = o2; g3p = o3;
  nose_n_prev = G(touch_nose_n); main_n_prev = G(touch_main_n);
}
}  // namespace td

void fe_top_init() { fe::init(); }
void fe_top_update() { fe::update(); }
void left_panel_init() { lp::init(); }
void left_panel_update() { lp::update(); }
void right_panel_init() { rp::init(); }
void right_panel_update() { rp::update(); }
void door_init() { door::init(); }
void door_update() { door::update(); }
void touchdown_init() { td::init(); }
void touchdown_update() { td::update(); }

}  // namespace snd
}  // namespace t154
