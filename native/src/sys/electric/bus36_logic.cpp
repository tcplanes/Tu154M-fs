// Tu-154M native: port of xp154 Custom Module/electric_system/bus36_logic.lua.
// 36 V busses: left / right from transformers TR-1 (bus115 1) / TR-2 (bus115 3) with cross-feed, PTS-250 1 / 2
// static inverters from 27 V.
#include "elec_util.h"

namespace t154 { namespace elec { namespace b36 {

static double pts2_timer = 0;

static void init() { pts2_timer = 0; }

static void update() {
  const double passed = dt();
  if (!(passed > 0) || !master()) return;

  const double tr1_sw = get(D_switchers_eng_bus36_tr_left_to_right);
  const double tr2_sw = get(D_switchers_eng_bus36_tr_right_to_left);
  const double tr1_volt = (get(D_elec_bus115_1_volt) / 3.27) * (1 - get(D_failures_tr1_fail));
  const double tr2_volt = (get(D_elec_bus115_3_volt) / 3.27) * (1 - get(D_failures_tr2_fail));
  double src_L = 0, src_R = 0;   // L: 0 = TR1, 1 = TR2; R: 0 = TR2, 1 = TR1

  double bus_L_volt = 0;
  if (tr1_sw == 0 && tr1_volt > 30) { bus_L_volt = tr1_volt; src_L = 0; }
  else { src_L = 1; bus_L_volt = tr2_volt * (1 - get(D_failures_tr1_switch_fail)); }

  double bus_R_volt = 0;
  if (tr2_sw == 0 && tr2_volt > 30) { src_R = 0; bus_R_volt = tr2_volt; }
  else { src_R = 1; bus_R_volt = tr1_volt * (1 - get(D_failures_tr2_switch_fail)); }

  setf(D_elec_bus36_volt_left, bus_L_volt);
  setf(D_elec_bus36_volt_right, bus_R_volt);
  setf(D_elec_bus36_src_L, src_L);
  setf(D_elec_bus36_src_R, src_R);
  setf(D_elec_bus36_tr1_work, tr1_volt > 0 ? 1 : 0);
  setf(D_elec_bus36_tr2_work, tr2_volt > 0 ? 1 : 0);

  // PTS-250 busses
  const double bus27_L = get(D_elec_bus27_volt_left);
  const double bus27_R = get(D_elec_bus27_volt_right);
  double pts_1_volt = 0;
  if (bus27_R > 13 && (get(D_switchers_eng_pts250_on) == 1 || get(D_switchers_ovhd_agr_on) == 1) && get(D_failures_pts250_1_fail) == 0) {
    pts_1_volt = 36;
    setf(D_elec_bus36_pts1_work, 1);
  } else {
    pts_1_volt = 0;
    setf(D_elec_bus36_pts1_work, 0);
  }
  double pts_2_volt = 0;
  if (bus_L_volt < 30 && get(D_switchers_eng_pts250_mode) == 0) {
    if (pts2_timer < 1) pts2_timer = pts2_timer + passed * 3;
  } else {
    pts2_timer = 0;
  }
  if ((pts2_timer > 0.99 || get(D_switchers_eng_pts250_mode) == 1) && bus27_L > 13 && get(D_failures_pts250_2_fail) == 0) {
    pts_2_volt = 36;
    setf(D_elec_bus36_pts2_work, 1);
  } else {
    pts_2_volt = 0;
    setf(D_elec_bus36_pts2_work, 0);
  }

  const double bus_1_volt = pts_1_volt > 0 ? 36 : 0;   // (xp154 pts_1_fail branch is a constant false)
  double bus_2_volt = 0;
  if (bus_L_volt > 30) {
    bus_2_volt = bus_L_volt;
    setf(D_elec_bus36_amp_left, get(D_elec_bus36_amp_left) + get(D_elec_bus36_amp_pts250_2) * 1.05);
  } else {
    bus_2_volt = pts_2_volt;
    setf(D_elec_bus27_amp_left, get(D_elec_bus27_amp_left) + get(D_elec_bus36_amp_pts250_2) * 1.4);
  }
  setf(D_elec_bus36_volt_pts250_1, bus_1_volt);
  setf(D_elec_bus36_volt_pts250_2, bus_2_volt);
  setf(D_elec_bus36_source_left, src_L);
  setf(D_elec_bus36_source_right, src_R);
}

}  // namespace b36
}  // namespace elec
}  // namespace t154

T154_SYSTEM(elec_bus36, 123, ::t154::elec::b36::init, ::t154::elec::b36::update)
