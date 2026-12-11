#include "inst.h"
#include "../../core/core_int.h"
#include <cstdio>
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
static void link_reset();
void init() {
  link_reset();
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
struct Link { double t_mis, t_log, ident, vol, want_last; int tries, nlog; };
static Link lk[2];
static const SimRef kSel[2] = {XP("sim/cockpit2/radios/actuators/audio_selection_adf1"), XP("sim/cockpit2/radios/actuators/audio_selection_adf2")};
static const SimRef kVol[2] = {XP("sim/cockpit2/radios/actuators/audio_volume_adf1"), XP("sim/cockpit2/radios/actuators/audio_volume_adf2")};
static double bcd32_hz(double khz) {
  long long d = (long long)(khz * 1000 + 0.5), b = 0;
  for (int sh = 0; sh < 32 && d > 0; sh += 4) { b |= (d % 10) << sh; d /= 10; }
  return (double)b;
}
static void link_reset() { for (Link &L : lk) { L = Link(); L.ident = L.vol = L.want_last = -1; } }
static void msfs_link(int n, bool on, double want, double got, double mode, double radial, double passed) {
  Link &L = lk[n];
  char c[96];
  const double ident = on && sim(kSel[n]) > 0.5 ? 1 : 0;
  if (ident != L.ident) {
    snprintf(c, sizeof c, "%d (>K:%s)", (int)ident, n ? "RADIO_ADF2_IDENT_SET" : "RADIO_ADF_IDENT_SET");
    plat::calc(c); L.ident = ident;
  }
  const double raw = ident > 0 ? limit(sim(kVol[n]), 0, 1) * 100 : 0;
  const double vol = raw <= 0 ? 0 : std::floor(raw / 10 + 0.5) * 10;
  if (vol != L.vol && (L.vol < 0 || vol == 0 || L.vol == 0 || std::fabs(raw - L.vol) >= 15)) {
    snprintf(c, sizeof c, "%d (>K:%s)", (int)vol, n ? "ADF2_VOLUME_SET" : "ADF_VOLUME_SET");
    plat::calc(c); L.vol = vol;
  }
  if (!on || want < 190 || want > 1799) { L.t_mis = 0; L.tries = 0; return; }
  if (want != L.want_last) { L.want_last = want; L.t_mis = 0; L.tries = 0; }
  if (std::fabs(got - want) <= 0.5) {
    if (L.tries > 0 && L.nlog < 40) { L.nlog++; log("ark15 %d: MSFS ADF tuned to %.1f kHz after %d re-send(s), last by %s", n + 1, got, L.tries,
                                                    L.tries % 2 ? "ADF_COMPLETE_SET" : "ADF_ACTIVE_SET"); }
    L.t_mis = 0; L.tries = 0;
  } else if ((L.t_mis += passed) > (L.tries < 10 ? 2.0 : 30.0)) {
    L.t_mis = 0; L.tries++;
    if (L.tries % 2) sim_set_force(kIds[n].tuned.n, want);
    else { snprintf(c, sizeof c, "%.9g (>K:%s)", bcd32_hz(want), n ? "ADF2_ACTIVE_SET" : "ADF_ACTIVE_SET"); plat::calc(c); }
    if (L.nlog < 40) { L.nlog++; log("ark15 %d: MSFS ADF %.1f kHz != disks %.0f kHz - re-send %d (%s)", n + 1, got, want, L.tries,
                                     L.tries % 2 ? "ADF_COMPLETE_SET" : "ADF_ACTIVE_SET"); }
  }
  if ((L.t_log += passed) > 20 && L.nlog < 40) {
    L.t_log = 0; L.nlog++;
    log("ark15 %d: mode %.0f disks %.0f kHz, MSFS %.1f kHz, radial %.1f, signal %.2f, ident %.0f vol %.0f", n + 1, mode, want, got, radial,
        plat::calc_num(n ? "(A:ADF SIGNAL:2, number)" : "(A:ADF SIGNAL:1, number)"), ident, vol);
  }
}
static void upd(int n) {
  const Ids &I = kIds[n]; St &s = st[n];
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  const double got = sim(I.tuned);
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
  msfs_link(n, power && MASTER, act == 1 ? fr : fl, got, mode, sa, passed);
}
void update_l() { upd(0); }
void update_r() { upd(1); }
}}}
