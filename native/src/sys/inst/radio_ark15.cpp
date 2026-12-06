// Tu-154M native, INST: port of xp154 main_panel/radio/ark15.lua update() (ARK-15 ADF 1 / 2: power, frequency disks,
// backlight, bearing needle + signal). sw_reset (mode off at 0.3 s on a cold start) is CLICKS sw_init group 12;
// rotary / button / switch sounds (inn_balance) -> SND. math.random -> rnd01.
#include "inst.h"
namespace t154 { namespace inst { namespace ark15 {
struct Ids {
  SimRef left_freq, right_freq, active, fail, adf, adf_pow, tuned;
  D mode, channel, h_l, t_l, o_l, h_r, t_r, o_r, ramka, left_lit, right_lit, all_lit, bus27, bus36, cc, signal, bear;
};
static const Ids kIds[2] = {
  {"sim/cockpit2/radios/actuators/adf1_left_frequency_hz", "sim/cockpit2/radios/actuators/adf1_right_frequency_hz",
   "sim/cockpit2/radios/actuators/adf1_right_is_selected", "sim/operation/failures/rel_adf1",
   "sim/cockpit2/radios/indicators/adf1_relative_bearing_deg", "sim/cockpit2/radios/actuators/adf1_power", "sim/cockpit2/radios/actuators/adf1_frequency_hz",
   D_switchers_ovhd_ark_1_mode, D_switchers_ovhd_ark_1_channel, D_switchers_ovhd_ark_1_hundr_left, D_switchers_ovhd_ark_1_tens_left,
   D_switchers_ovhd_ark_1_ones_left, D_switchers_ovhd_ark_1_hundr_right, D_switchers_ovhd_ark_1_tens_right, D_switchers_ovhd_ark_1_ones_right,
   D_buttons_ovhd_ark_1_ramka, D_lights_ark1_left_lit, D_lights_ark1_right_lit, D_lights_ark1_all_lit, D_elec_bus27_volt_left,
   D_elec_bus36_volt_left, D_radio_ark15_L_cc, D_radio_ark15_L_signal, D_radio_adf_bear_1},
  {"sim/cockpit2/radios/actuators/adf2_left_frequency_hz", "sim/cockpit2/radios/actuators/adf2_right_frequency_hz",
   "sim/cockpit2/radios/actuators/adf2_right_is_selected", "sim/operation/failures/rel_adf2",
   "sim/cockpit2/radios/indicators/adf2_relative_bearing_deg", "sim/cockpit2/radios/actuators/adf2_power", "sim/cockpit2/radios/actuators/adf2_frequency_hz",
   D_switchers_ovhd_ark_2_mode, D_switchers_ovhd_ark_2_channel, D_switchers_ovhd_ark_2_hundr_left, D_switchers_ovhd_ark_2_tens_left,
   D_switchers_ovhd_ark_2_ones_left, D_switchers_ovhd_ark_2_hundr_right, D_switchers_ovhd_ark_2_tens_right, D_switchers_ovhd_ark_2_ones_right,
   D_buttons_ovhd_ark_2_ramka, D_lights_ark2_left_lit, D_lights_ark2_right_lit, D_lights_ark2_all_lit, D_elec_bus27_volt_right,
   D_elec_bus36_volt_right, D_radio_ark15_R_cc, D_radio_ark15_R_signal, D_radio_adf_bear_2},
};
struct St { bool disks_set, master_last; double angle, dir_ran; };
static St st[2];
void init() {
  for (int i = 0; i < 2; i++) { st[i].disks_set = false; st[i].angle = rnd_int(-180, 180); st[i].dir_ran = 1; st[i].master_last = G(D_tu154b2_crew_ismaster) != 1; }
}
static void disk(D h, D t, D o, double fr) {
  double hh = std::floor(fr / 100), tt = std::floor(fr / 10) - hh * 10, oo = fr - hh * 100 - tt * 10;
  if (tt == 0) tt = 10;
  P(h, hh); P(t, tt); P(o, oo);
}
static double read_disks(D h, D t, D o) {
  double f100 = G(h);
  while (f100 > 17) { f100 -= 17; P(h, f100); }
  while (f100 < 1) { f100 += 17; P(h, f100); }
  double f10 = G(t); if (f10 == 10) f10 = 0;
  double f1 = G(o);
  while (f1 > 9) { f1 -= 10; P(o, f1); }
  while (f1 < 0) { f1 += 10; P(o, f1); }
  return f100 * 100 + f10 * 10 + f1;
}
static void upd(int n) {
  const Ids &I = kIds[n]; St &s = st[n];
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  double mode = G(I.mode);
  bool power = mode > 0 && G(I.bus27) > 13 && G(I.bus36) > 30 && sim(I.fail) < 6;
  P(I.cc, b2i(power));
  sim_set(I.adf_pow, b2i(power) * 2);
  double lf = sim(I.left_freq), rf = sim(I.right_freq);
  double act = G(I.channel);
  sim_set(I.active, act);
  P(I.left_lit, b2i(power && act == 0)); P(I.right_lit, b2i(power && act == 1)); P(I.all_lit, b2i(power));
  if (lf > 1799) { sim_set(I.left_freq, 1799); lf = 1799; }
  if (lf < 100) { sim_set(I.left_freq, 100); lf = 100; }
  if (rf > 1799) { sim_set(I.right_freq, 1799); rf = 1799; }
  if (rf < 100) { sim_set(I.right_freq, 100); rf = 100; }
  if (!s.disks_set || s.master_last != MASTER) {
    disk(I.h_l, I.t_l, I.o_l, lf); disk(I.h_r, I.t_r, I.o_r, rf); s.disks_set = true;
  }
  s.master_last = MASTER;
  double fl = read_disks(I.h_l, I.t_l, I.o_l);
  if (MASTER) sim_set(I.left_freq, fl);
  double fr = read_disks(I.h_r, I.t_r, I.o_r);
  if (MASTER) sim_set(I.right_freq, fr);
  // GitHub #9 (06/12): the left / right disk rows have no MSFS write, so the ADF never tuned. The selected channel's
  // frequency goes to adfN_frequency_hz (ADF_COMPLETE_SET, BCD32 Hz in core/sim.cpp). X-Plane does this itself.
  if (MASTER) sim_set(I.tuned, act == 1 ? fr : fl);
  double sa = sim(I.adf), signal = 0;
  if (power) {
    if (sa > 90.01 || sa < 89.99) signal = 1 + (rnd01() - 0.49999) * 0.2; else signal = rnd01() * 0.2;
    if (mode == 1 && signal > 0.5) s.angle = sa + (rnd01() - 0.49999) * 30 * passed;
    else if (mode == 3) { s.angle += G(I.ramka) * passed * 20; signal *= std::fabs(std::cos((sa - s.angle) * M_PI / 180)); }
    else if (mode == 1) s.angle += (rnd01() - 0.2) * 30 * passed * (s.dir_ran * 2 - 1);
  }
  if (s.angle > 180) s.angle -= 360; else if (s.angle < -180) s.angle += 360;
  if (rnd01() > 0.99) s.dir_ran = 1 - s.dir_ran;
  if (MASTER) { P(I.bear, s.angle); P(I.signal, signal); }
}
void update_l() { upd(0); }
void update_r() { upd(1); }
}}}
