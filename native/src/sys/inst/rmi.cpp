// Tu-154M native, INST: port of xp154 main_panel/rmi.lua (UGR / RMI radio compass indicators, left + right instance;
// both write sim/custom/radio/compass_adf1/2 as in xp154, the right instance last).
#include "inst.h"
namespace t154 { namespace inst { namespace rmi {
struct Ids { D course_bgmk, bus36, scale, b1, b2, s1, s2; };
static const Ids kIds[2] = {
  {D_tks_course_bgmk_2, D_elec_bus36_volt_right, D_gauges_compas_radiocomp_scale_left, D_gauges_compas_bearing_1_left,
   D_gauges_compas_bearing_2_left, D_gauges_compas_source_1_switch_left, D_gauges_compas_source_2_switch_left},
  {D_tks_course_bgmk_1, D_elec_bus36_volt_pts250_2, D_gauges_compas_radiocomp_scale_right, D_gauges_compas_bearing_1_right,
   D_gauges_compas_bearing_2_right, D_gauges_compas_source_1_switch_right, D_gauges_compas_source_2_switch_right},
};
struct St { double scale, a[4], act[4]; };
static St st[2];
void init() {
  for (int i = 0; i < 2; i++) {
    St &s = st[i];
    s.scale = rnd_int(-180, 180); P(kIds[i].scale, s.scale);
    for (double &v : s.a) v = rnd_int(-180, 180);
    for (double &v : s.act) v = rnd_int(-180, 180);
  }
}
static void upd(const Ids &I, St &s) {
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  bool power = G(I.bus36) > 30;
  if (power) {
    double d = s.scale - G(I.course_bgmk);
    if (d > 180) d -= 360; else if (d < -180) d += 360;
    if (d > 1) s.scale -= passed * 30; else if (d < -1) s.scale += passed * 30; else s.scale -= d * passed * 20;
  }
  if (s.scale > 180) s.scale -= 360; else if (s.scale < -180) s.scale += 360;
  if (MASTER) P(I.scale, s.scale);
  if (power) {
    double s1 = G(I.s1), s2 = G(I.s2), s3 = G(D_switchers_ovhd_ushdb_mode_1), s4 = G(D_switchers_ovhd_ushdb_mode_2);
    double arkL = G(D_radio_ark15_L_cc), arkR = G(D_radio_ark15_R_cc), navL = G(D_radio_nav1_pow_cc), navR = G(D_radio_nav2_pow_cc);
    if (s1 == 1 && arkL == 1) s.a[0] = G(D_radio_adf_bear_1); else if (s1 == 3 && navL == 1) s.a[0] = G(D_radio_vor_bear_1);
    if (s2 == 2 && arkR == 1) s.a[1] = G(D_radio_adf_bear_2); else if (s2 == 4 && navR == 1) s.a[1] = G(D_radio_vor_bear_2);
    if (s3 == 0 && arkL == 1) s.a[2] = G(D_radio_adf_bear_1); else if (s3 == 1 && navL == 1) s.a[2] = G(D_radio_vor_bear_1);
    if (s4 == 0 && arkR == 1) s.a[3] = G(D_radio_adf_bear_2); else if (s4 == 1 && navR == 1) s.a[3] = G(D_radio_vor_bear_2);
    for (int k = 0; k < 4; k++) {
      double d = s.a[k] - s.act[k];
      while (d > 180) d -= 360;
      while (d < -180) d += 360;
      s.act[k] += d * passed * 2;
    }
  }
  if (MASTER) { P(I.b1, s.act[0]); P(I.b2, s.act[1]); P(D_simc_radio_compass_adf1, s.act[2]); P(D_simc_radio_compass_adf2, s.act[3]); }
}
void update_l() { upd(kIds[0], st[0]); }
void update_r() { upd(kIds[1], st[1]); }
}}}
