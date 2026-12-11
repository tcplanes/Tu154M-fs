#include "inst.h"
namespace t154 { namespace inst { namespace pkp {

struct Ids {
  D pitch_corr_hdl, pkp_on, pkp_fail, bus27, bus36, res_pitch, pitch_int, res_roll, res_roll_bkk, ahz_flag, course_plank,
    gs_plank, dir_roll, dir_pitch, dir_roll_flag, dir_pitch_flag, absu_pnp_mode, absu_at_dif, speed_plank, power_cc;
  SimRef fail;
};
static const Ids kIds[2] = {
  {D_gauges_ahz_pitch_corr_L, D_switchers_ovhd_pkp_left_on, D_bkk_pkp_fail_left, D_elec_bus27_volt_left, D_elec_bus36_volt_left,
   D_gauges_ahz_pitch_L, D_gyro_ahz_pitch_int_L, D_gauges_ahz_roll_L, D_bkk_pkp_roll_left, D_gauges_ahz_ahz_flag_L,
   D_gauges_ahz_course_plank_L, D_gauges_ahz_gs_plank_L, D_gauges_ahz_dir_roll_L, D_gauges_ahz_dir_pitch_L,
   D_gauges_ahz_dir_roll_flag_L, D_gauges_ahz_dir_pitch_flag_L, D_absu_absu_pnp_mode_1, D_absu_at_dif_left,
   D_gauges_ahz_speed_plank_L, D_bkk_pkp_left_power_cc, "sim/operation/failures/rel_ss_ahz"},
  {D_gauges_ahz_pitch_corr_R, D_switchers_ovhd_pkp_right_on, D_bkk_pkp_fail_right, D_elec_bus27_volt_right, D_elec_bus36_volt_right,
   D_gauges_ahz_pitch_R, D_gyro_ahz_pitch_int_R, D_gauges_ahz_roll_R, D_bkk_pkp_roll_right, D_gauges_ahz_ahz_flag_R,
   D_gauges_ahz_course_plank_R, D_gauges_ahz_gs_plank_R, D_gauges_ahz_dir_roll_R, D_gauges_ahz_dir_pitch_R,
   D_gauges_ahz_dir_roll_flag_R, D_gauges_ahz_dir_pitch_flag_R, D_absu_absu_pnp_mode_1, D_absu_at_dif_right,
   D_gauges_ahz_speed_plank_R, D_bkk_pkp_right_power_cc, "sim/operation/failures/rel_cop_ahz"},
};
struct St {
  double ire, rc, rs, roff, ipe, pc, ps, pabsu, poff, pr, pp, tc, cold_seen, rs2, ps2, vpl, hpl, vact, hact, spinup;
  bool notLoaded;
  bool ready, inited;
};
static St st[2];
static const SimRef theta = XP("sim/flightmodel/position/theta"), phi = XP("sim/flightmodel/position/phi"),
  N1 = XPI("sim/flightmodel/engine/ENGN_N2_", 1), N2 = XPI("sim/flightmodel/engine/ENGN_N2_", 0), N3 = XPI("sim/flightmodel/engine/ENGN_N2_", 2);
static double drift(double a, double b) { double r = rnd01(); return (a + (b - a) * r) * (rnd_int(0, 1) * 2 - 1); }
static double wrap180(double a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
static void toward(double &v, double th, double rate) { if (v > th) v -= rate; else if (v < -th) v += rate; else v = 0; }

void init() {
  for (auto &s : st) { s = St{}; s.notLoaded = true; s.cold_seen = G(D_startup_cold_seq); }
}

static void upd(const Ids &I, St &s) {
  double passed = dt();
  bool needles = G(D_switchers_console_absu_needles_on) == 1;
  bool power = G(I.bus36) > 30 && G(I.pkp_on) == 1 && G(I.bus27) > 13 && sim(I.fail) < 6;
  s.tc += passed;
  if (G(D_startup_cold_seq) != s.cold_seen) {
    s.cold_seen = G(D_startup_cold_seq);
    s.ire = drift(4, 15); s.ipe = drift(3, 12);
    s.roff = rnd_int(0, 1) * 2 - 1; s.poff = rnd_int(0, 1) * 2 - 1;
    s.rc = s.pc = 0; s.spinup = 0;
    s.rs2 = s.ire; s.ps2 = s.ipe;
    if (G(D_tu154b2_crew_ismaster) != 1) { P(I.res_roll, s.rs2); P(I.res_pitch, s.ps2); }
  }
  if (s.tc > 0.3 && s.tc < 0.4 && s.notLoaded && N1() < 10 && N2() < 10 && N3() < 10) {
    s.ire = rnd_int(-15, 15); s.roff = rnd_int(-1, 1); s.ipe = rnd_int(-15, 15); s.poff = rnd_int(-1, 1);
    P(I.dir_roll_flag, 1); P(I.dir_pitch_flag, 1);
    s.notLoaded = false;
  } else if (s.tc > 0.3 && s.tc < 0.4 && s.notLoaded) {
    s.roff = rnd_int(-1, 1); s.poff = rnd_int(-1, 1);
    s.ire = s.ipe = s.pc = s.rc = s.pr = s.pp = 0; s.notLoaded = false;
  }
  if (!power) { s.pr = phi(); s.pp = theta(); if (s.spinup > 0) s.spinup -= passed; }
  if (!power) {
    if (std::fabs(s.ire) < 30) s.ire += passed * s.roff * 0.1;
    if (std::fabs(s.ipe) < 30) s.ipe += passed * s.poff * 0.1;
  } else {
    if (s.spinup < 110) s.spinup += passed;
    double ready = b2i(s.spinup >= 110);
    toward(s.ire, 0.1, passed * 0.05 * ready); toward(s.ipe, 0.1, passed * 0.05 * ready);
    toward(s.pr, 0.05, passed * 0.05 * ready); toward(s.pp, 0.05, passed * 0.05 * ready);
    toward(s.rc, 0.01, passed * 0.05 * ready); toward(s.pc, 0.01, passed * 0.05 * ready);
  }
  bool arrest = G(D_buttons_console_absu_arrest) > 0;
  if (arrest && power) {
    if (std::fabs(s.ire) < 0.1) { if (s.rs > 0.1) s.rc += 6 * passed; else if (s.rs < -0.1) s.rc -= 6 * passed; }
    if (std::fabs(s.ipe) < 0.1) { if (s.pabsu > 0.1) s.pc += 6 * passed; else if (s.pabsu < -0.1) s.pc -= 6 * passed; }
    if (s.pr > 0.1) s.pr -= passed; else if (s.pr < -0.1) s.pr += passed;
    if (s.pp > 0.1) s.pp -= passed; else if (s.pp < -0.1) s.pp += passed;
    if (s.ire > 0.1) s.ire -= passed * 6; else if (s.ire < -0.1) s.ire += passed * 6;
    if (s.ipe > 0.1) s.ipe -= passed * 6; else if (s.ipe < -0.1) s.ipe += passed * 6;
  }
  s.rs = phi() - s.pr + s.ire - s.rc;
  s.ps = theta() - s.pp + s.ipe - s.pc - G(I.pitch_corr_hdl) * 20;
  s.pabsu = theta() - s.pp + s.ipe - s.pc;
  s.ps = clampv(s.ps, -90, 90);
  s.pabsu = clampv(s.pabsu, -90, 90);
  double rd = s.rs - s.rs2;
  if (rd > 180) rd -= 360; else if (rd < -180) rd += 360;
  s.rs2 += rd * passed * 5;
  s.ps2 += (s.ps - s.ps2) * passed * 5;
  double flag = b2i(!power || arrest || G(I.pkp_fail) == 1);
  const bool failed = sim(I.fail) >= 6 || G(I.pkp_fail) == 1;
  if (!power && !failed) s.inited = false;
  if (power && !arrest && s.spinup >= 110 && std::fabs(wrap180(s.rs - phi())) < 3 && std::fabs(s.pabsu - theta()) < 3) s.inited = true;
  s.ready = s.inited && !arrest;
  double mode = G(I.absu_pnp_mode);
  double absu_roll = G(D_absu_absu_roll_flag), absu_pitch = G(D_absu_absu_pitch_flag);
  bool land_prep = G(D_switchers_console_absu_landing_on) > 0, nav_prep = G(D_switchers_console_absu_nav_on) > 0;
  double roll_diff = 1, pitch_diff = 1, flag_roll = 0, flag_pitch = 0;
  bool absu_pwr = G(D_absu_power_cc) > 0;
  if (needles) {
    roll_diff = 1; pitch_diff = 1;
    if (land_prep && mode == 4) roll_diff = absu_roll == 0 ? G(D_absu_absu_roll_ind) / 25 : 1;
    else if (nav_prep && mode > 0 && mode < 4) { roll_diff = absu_roll == 0 ? G(D_absu_absu_roll_ind) / 25 : 1; pitch_diff = 1; }
    if (land_prep && mode == 4) pitch_diff = absu_pitch == 0 ? G(D_absu_absu_pitch_ind) / 10 : 1;
  }
  if ((land_prep && mode == 4) || !absu_pwr) { flag_roll = absu_roll; flag_pitch = absu_pitch; }
  else if ((nav_prep && mode > 0 && mode < 4) || !absu_pwr) flag_roll = absu_roll;
  roll_diff = clampv(roll_diff, -1, 1);
  pitch_diff = clampv(pitch_diff, -1, 1);
  s.vact += (roll_diff - s.vact) * passed * 5 * b2i(absu_pwr);
  s.hact += (pitch_diff - s.hact) * passed * 5 * b2i(absu_pwr);
  double course_pl = G(D_radio_nav1_cs), glidesl_pl = -G(D_radio_nav1_gs);
  if (G(D_absu_absu_pnp_mode_1) == 4 && power) {
    double bns_pitch = G(D_failures_bns_tet_fail), bns_roll = G(D_failures_bns_tet_fail);
    course_pl = G(D_radio_nav1_cs) * (1 - bns_roll);
    glidesl_pl = -G(D_radio_nav1_gs) * (1 - bns_pitch);
    if (G(D_absu_use_second_nav) == 1) { course_pl = G(D_radio_nav2_cs) * (1 - bns_roll); glidesl_pl = -G(D_radio_nav2_gs) * (1 - bns_pitch); }
  } else { course_pl = 0; glidesl_pl = 0; }
  course_pl = clampv(course_pl, -1.2, 1.2);
  s.vpl += (course_pl - s.vpl) * passed * 5;
  s.hpl += (glidesl_pl - s.hpl) * passed * 5;
  double spd_dif = clampv(G(I.absu_at_dif) / 20, -1, 1);
  if (G(D_tu154b2_crew_ismaster) != 1) {
    P(I.ahz_flag, flag);
    if (power) {
      P(I.res_pitch, s.ps2); P(I.pitch_int, s.pabsu); P(I.res_roll, s.rs2); P(I.res_roll_bkk, s.rs);
      P(I.dir_roll, s.vact); P(I.dir_pitch, s.hact); P(I.speed_plank, spd_dif);
      P(I.course_plank, s.vpl); P(I.gs_plank, s.hpl);
      P(I.dir_roll_flag, flag_roll); P(I.dir_pitch_flag, flag_pitch);
    }
    PB(I.power_cc, power);
  }
}
void erect() { for (auto &s : st) { s.ire = s.ipe = s.pr = s.pp = s.rc = s.pc = 0; } }
bool ready(int i) { return i >= 0 && i < 2 && st[i].ready; }
void update_l() { upd(kIds[0], st[0]); }
void update_r() { upd(kIds[1], st[1]); }
}}}
