// Tu-154M native, INST: port of xp154 main_panel/tks/km5.lua (KM-5 magnetic correction units, two instances).
#include "inst.h"
namespace t154 { namespace inst { namespace km5 {
struct Ids { D bus27, bus36, fail, knob, scale, needle, course_mk, cc, tks_on; };
static const Ids kIds[2] = {
  {D_elec_bus27_volt_left, D_elec_bus36_volt_pts250_2, D_failures_tks_km1_fail, D_gauges_eng_km5_knob_1, D_gauges_eng_km5_scale_1,
   D_gauges_eng_km5_needle_1, D_tks_course_mk_1, D_tks_km5_1_cc, D_switchers_ovhd_tks_on_1},
  {D_elec_bus27_volt_right, D_elec_bus36_volt_right, D_failures_tks_km2_fail, D_gauges_eng_km5_knob_2, D_gauges_eng_km5_scale_2,
   D_gauges_eng_km5_needle_2, D_tks_course_mk_2, D_tks_km5_2_cc, D_switchers_ovhd_tks_on_2},
};
struct St { double mag_course, start_timer, needle_act, course, rand_err, stand_err, stand_err_c, stand_err_dist; bool notLoaded; };
static St st[2];
static const SimRef mag_psi = XP("sim/flightmodel/position/mag_psi"), ac_roll = XP("sim/flightmodel/position/true_phi"),
  ac_pitch = XP("sim/flightmodel/position/theta"), latitude = XP("sim/flightmodel/position/latitude"),
  g_axil = XP("sim/flightmodel/forces/g_axil"), g_nrml = XP("sim/flightmodel/forces/g_nrml"),
  flux_diff = XPI("sim/cockpit/gyros/gyr_magnetometer_diff", 0), groundspeed = XP("sim/flightmodel2/position/groundspeed"),
  slat_heat = XP("sim/cockpit2/ice/ice_surfce_heat_on");
void init() {
  for (auto &s : st) { s = St{}; s.notLoaded = true; s.stand_err_c = 1; s.stand_err_dist = 1; (void)rnd_int(0, 1); }
}
static void upd(const Ids &I, St &s) {
  double passed = dt();
  s.start_timer += passed;
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  if (s.notLoaded && s.start_timer > 0.4) {
    if (MASTER) {
      double mc = mag_psi();
      if (mc > 180) mc -= 360;
      s.needle_act = mc + rnd_int(-1, 1);
      P(I.needle, s.needle_act);
      s.rand_err = flux_diff();
    }
    s.notLoaded = false;
  }
  double true_mag = mag_psi();
  double tilt = std::sqrt(std::pow(ac_roll(), 2) + std::pow(ac_pitch(), 2));
  if (tilt < 15 && tilt > -15) tilt = 0; else if (tilt > 15) tilt -= 15; else if (tilt < -15) tilt += 15;
  double lat = latitude();
  double tilt_err = tilt * (0.5 + std::fabs(lat) / 90 * 2) * std::cos(true_mag * M_PI / 180);
  double acc_err = (g_axil() + std::sin(ac_pitch() * M_PI / 180) * g_nrml()) * 50;
  if (std::fabs(ac_roll()) < 1) s.rand_err = flux_diff();
  if (s.stand_err_dist == 1) { s.stand_err_dist = G(D_tks_flux_initial_dist); s.stand_err = G(D_tks_flux_initial_err); }
  if (s.stand_err_c > 0) s.stand_err_c -= groundspeed() * passed / s.stand_err_dist;
  double id_head = true_mag + tilt_err + acc_err + s.rand_err + s.stand_err * s.stand_err_c + 5 * slat_heat();
  if (id_head > 360) id_head -= 360; else if (id_head < 0) id_head += 360;
  bool power = G(I.bus36) > 30 && G(I.bus27) > 13 && G(I.fail) == 0 && G(I.tks_on) == 1;
  double knob = G(I.knob);
  while (knob > 180) knob -= 360;
  while (knob < -180) knob += 360;
  if (MASTER) P(I.scale, knob);
  s.needle_act = G(I.needle);
  if (MASTER) {
    if (power) {
      s.mag_course = id_head;
      if (s.mag_course > 180) s.mag_course -= 360; else if (s.mag_course < -180) s.mag_course += 360;
      double d = s.mag_course - s.needle_act;
      if (d > 180) d -= 360; else if (d < -180) d += 360;
      if (d > 1) s.needle_act += passed * 20; else if (d < -1) s.needle_act -= passed * 20; else s.needle_act += d * passed * 10;
    }
    P(I.needle, s.needle_act);
  }
  if (power) s.course = s.needle_act - knob;
  if (s.course > 180) s.course -= 360; else if (s.course < -180) s.course += 360;
  P(I.course_mk, s.course);
  PB(I.cc, power);
}
void update_l() { upd(kIds[0], st[0]); }
void update_r() { upd(kIds[1], st[1]); }
}}}
