// xp154 xtlua/init/scripts/T154.egpws: SRPBZ (EGPWS) panel lamps, inhibit flags, TAWS self test.
// Cockpit commands egpws/dis_rppz and srpbz/onoff: CLICKS (sys/clicks/cmd_xtlua.cpp). The other egpws/* commands are
// registered here (keyboard / code).
#include "xt.h"

namespace t154 {
namespace xt {
namespace {

double srpbz_start, srpbz_timer, bus27, bus36, egpws_started, egpws_started2, egpws_on, sppz_lit_on, rppz_lit_on,
    test_lit_on, sppz_test_set, vbe_on, var_on;
D d_ismaster, d_gdefl;

void toggle_dis(D id, int phase) {
  if (phase == 0) {
    if (xg(id) == 0 && xg(D_kontur_srpbz) > 0) xs(id, 1);
    else xs(id, 0);
    xs(D_taws_taws_button, 1);
  } else if (phase == 2) xs(D_taws_taws_button, 0);
}
void qfeqnh(int phase, double) {
  if (phase == 0) {
    if (xg(D_kontur_srpbz) > 0) xs(D_switchers_ovhd_egpws_mode, xg(D_switchers_ovhd_egpws_mode) == 0 ? 1 : 0);
    xs(D_taws_taws_button, 1);
  } else if (phase == 2) xs(D_taws_taws_button, 0);
}
void dis_sound(int p, double) { toggle_dis(D_egpws_dis_sound, p); }
void dis_gear(int p, double) { toggle_dis(D_egpws_dis_gear, p); }
void dis_flaps(int p, double) { toggle_dis(D_egpws_dis_flaps, p); }
void dis_gs(int p, double) { toggle_dis(D_egpws_dis_gs, p); }

void chunk() {
  srpbz_start = srpbz_timer = bus27 = bus36 = egpws_started = egpws_started2 = egpws_on = 0;
  sppz_lit_on = rppz_lit_on = test_lit_on = sppz_test_set = vbe_on = var_on = 0;
  xs(D_simc_kontur_srpbz_lit_set, 0.7);
  d_ismaster = xd("tu154b2/crew/ismaster");
  d_gdefl = xd("tu154b2/custom/sc/gear_defl_host");
  xcmd(C_egpws_qfeqnh_chng, qfeqnh);
  xcmd(C_egpws_dis_sound, dis_sound);
  xcmd(C_egpws_dis_gear, dis_gear);
  xcmd(C_egpws_dis_flaps, dis_flaps);
  xcmd(C_egpws_dis_gs, dis_gs);
}
void load() {
  if (sim("sim/operation/prefs/startup_running") > 0) xs(D_kontur_srpbz, 1);
}

void egpws() {
  const double taws_mode = xg(D_taws_mode_set);
  if (bus27 > 0 && taws_mode > 3) xs(D_lights_srpbz_fail, 1);
  if (xg(D_elec_bus27_volt_left) > 5) bus27 = 1;
  else if (xg(D_elec_bus27_volt_right) > 5) bus27 = 1;
  else bus27 = 0;
  if (xg(D_elec_bus36_volt_left) > 0) bus36 = 1;
  else if (xg(D_elec_bus36_volt_right) > 0) bus36 = 1;
  else bus36 = 0;
  if (xg(D_switchers_ovhd_vbe_1_on) > 0) vbe_on = 1;
  else if (xg(D_switchers_ovhd_vbe_2_on) > 0) vbe_on = 1;
  else vbe_on = 0;
  if (xg(D_switchers_ovhd_var_left) > 0) var_on = 1;
  else if (xg(D_switchers_ovhd_var_right) > 0) var_on = 1;
  else var_on = 0;

  if (bus36 > 0 && xg(D_kontur_srpbz) > 0) {
    xs(D_simc_kontur_srpbz_lit, xg(D_simc_kontur_srpbz_lit_set));
    const double lit = xg(D_simc_kontur_srpbz_lit);
    xs(D_simc_kontur_srpbz_sppz_lit, (xg(D_taws_sppz_fail) > 0 || taws_mode == 5) ? lit : 0);
    xs(D_simc_kontur_srpbz_rppz_lit, (xg(D_taws_rppz_fail) > 0 || taws_mode == 5) ? lit : 0);
    xs(D_simc_kontur_srpbz_test_lit, test_lit_on > 0 ? lit : 0);
    double on_gnd = sim("sim/flightmodel/failures/onground_all");
    if (xg(d_ismaster) == 1) on_gnd = xg(d_gdefl) > 0.05 ? 1 : 0;
    test_lit_on = on_gnd > 0 ? 1 : 0;
    rppz_lit_on = taws_mode == 4 ? 1 : 0;
    if (taws_mode == 4) sppz_lit_on = 1;
    else if (vbe_on > 0 && var_on > 0) sppz_lit_on = 0;
    else sppz_lit_on = 1;
    if (xg(D_elec_rv5_right_cc) < 1) egpws_on = 0;
  } else {
    xs(D_egpws_dis_sound, 0);
    xs(D_egpws_dis_gear, 0);
    xs(D_egpws_dis_flaps, 0);
    xs(D_egpws_dis_rppz, 0);
    xs(D_egpws_dis_gs, 0);
    srpbz_timer = 0;
    srpbz_start = 1;
    egpws_started = 0;
    egpws_on = 0;
    xs(D_simc_kontur_srpbz_lit, 0);
    xs(D_simc_kontur_srpbz_test_lit, 0);
    xs(D_simc_kontur_srpbz_rppz_lit, 0);
    xs(D_simc_kontur_srpbz_sppz_lit, 0);
  }
  if (taws_mode == 5) {
    sppz_test_set = 1;
    xs(D_egpws_dis_sound, -1);
    xs(D_egpws_dis_gear, -1);
    xs(D_egpws_dis_flaps, -1);
    xs(D_egpws_dis_rppz, -1);
    xs(D_egpws_dis_gs, -1);
    xs(D_switchers_ovhd_egpws_mode, -1);
  } else if (sppz_test_set > 0) {
    xs(D_egpws_dis_sound, 0);
    xs(D_egpws_dis_gear, 0);
    xs(D_egpws_dis_flaps, 0);
    xs(D_egpws_dis_rppz, 0);
    xs(D_egpws_dis_gs, 0);
    xs(D_switchers_ovhd_egpws_mode, 1);
    sppz_test_set = 0;
  }
}
void after() {
  if (xg(D_simc_b2_kontur_90th) > 0) egpws();
  else xs(D_kontur_srpbz, 0);
}

}  // namespace
T154_XT_SCRIPT(egpws, "T154.egpws", P_EGPWS, chunk, load, nullptr, after)
}  // namespace xt
}  // namespace t154
