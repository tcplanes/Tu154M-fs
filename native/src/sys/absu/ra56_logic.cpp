// Tu-154M native, INST: port of xp154 main_panel/absu/ra56_pitch_logic.lua, ra56_roll_logic.lua and ra56_yaw_logic.lua.
// These model the RA-56 triplex servo actuators: three hydraulic channels, failure voting / KOLC disconnect, PPN-13
// test. The three xp154 files are line-for-line the same apart from these per-channel differences, which are kept here:
//   - ids
//   - surface limit (pitch 0.345, roll 0.4, yaw 0.4)
//   - fail delay (pitch 0.05, roll 0.06, yaw 0.055)
//   - which channel the ra56_*_fail count disables (otk)
// One instance per xp154 file, run in xp154 order: pitch, roll, yaw.
// The random initial channel positions (math.random) use rnd01.
#include "../inst/inst.h"
namespace t154 { namespace absu { namespace ra56 {
using namespace ::t154::inst;
struct Ids { D h1, h2, h3, ra56_fail, f1, f2, f3, contr, cmd, ppn_ra, hod1, hod2, hod3; double lim, delay; int axis; };
static const Ids kIds[3] = {
  {D_switchers_eng_hydro_ra56_elev_1, D_switchers_eng_hydro_ra56_elev_2, D_switchers_eng_hydro_ra56_elev_3, D_failures_absu_ra56_pitch_fail,
   D_failures_absu_ra1_pitch_fail, D_failures_absu_ra2_pitch_fail, D_failures_absu_ra3_pitch_fail, D_absu_contr_pitch, D_absu_cmd_pitch,
   D_simc_t154_ppn13_lamp1, D_absu_d_ra1_p, D_absu_d_ra2_p, D_absu_d_ra3_p, 0.345, 0.05, 0},
  {D_switchers_eng_hydro_ra56_ail_1, D_switchers_eng_hydro_ra56_ail_2, D_switchers_eng_hydro_ra56_ail_3, D_failures_absu_ra56_roll_fail,
   D_failures_absu_ra1_roll_fail, D_failures_absu_ra2_roll_fail, D_failures_absu_ra3_roll_fail, D_absu_contr_roll, D_absu_cmd_roll,
   D_simc_t154_ppn13_lamp2, D_absu_d_ra1_r, D_absu_d_ra2_r, D_absu_d_ra3_r, 0.4, 0.06, 1},
  {D_switchers_eng_hydro_ra56_rud_1, D_switchers_eng_hydro_ra56_rud_2, D_switchers_eng_hydro_ra56_rud_3, D_failures_absu_ra56_yaw_fail,
   D_failures_absu_ra1_yaw_fail, D_failures_absu_ra2_yaw_fail, D_failures_absu_ra3_yaw_fail, D_absu_contr_yaw, D_absu_cmd_yaw,
   D_simc_t154_ppn13_lamp3, D_absu_d_ra1_y, D_absu_d_ra2_y, D_absu_d_ra3_y, 0.4, 0.055, 2},
};
struct St {
  double act, ra[3], p_kolc[3], p_kolct[3], act_prev, start_timer, locked[3], fail[3], fail_timer[3];
};
static St st[3];
static const double kolc_zad = 0.5, c_cent = 0.1, c_ra56 = 2, c_act = 1, c_hs = 0.5;

void init() {
  for (int k = 0; k < 3; k++) {
    St &s = st[k];
    s.act = 0;
    for (int i = 0; i < 3; i++) s.ra[i] = rnd01() * 0.12 - 0.06;
    for (int i = 0; i < 3; i++) { s.p_kolc[i] = 0; s.p_kolct[i] = 0; s.locked[i] = 1; s.fail[i] = 1; s.fail_timer[i] = 0; }
    s.act_prev = 0; s.start_timer = 10;
  }
}
static double ra_gs(double gs) {
  if (gs > 180) return 6.122841035013264e-12 * std::exp(0.122947593444847 * gs) * 50;
  return 0.025 / 180 * gs * 50;
}
static void upd(const Ids &I, St &s) {
  if (G(D_tu154b2_crew_ismaster) == 1) return;
  double dt_ = dt();
  double gs[3] = {G(D_hydro_gs_press_1), G(D_hydro_gs_press_2), G(D_hydro_gs_press_3)};
  double cmd = G(I.cmd);
  double avt = G(D_absu_kolc);
  if (s.start_timer > 0) {
    if (s.start_timer > 5) { s.locked[0] = s.locked[1] = s.locked[2] = 1; }
    avt = 1;
    s.start_timer -= dt_;
  }
  double fc = G(I.ra56_fail);
  double otk[3];
  if (I.axis == 0) { otk[0] = b2i(fc == 1); otk[1] = b2i(fc > 1); otk[2] = 0; }
  else if (I.axis == 1) { otk[0] = b2i(fc == 1); otk[1] = 0; otk[2] = b2i(fc == 2); }
  else { otk[0] = 0; otk[1] = b2i(fc > 0); otk[2] = b2i(fc > 1); }
  double ppn = G(I.ppn_ra), snp = G(D_simc_t154_ppn13_sbk_test), pol = G(D_simc_t154_ppn13_pol);
  bool ppn_test[3] = {ppn + G(D_simc_t154_ppn13_t1) > 1 && snp > 0 && pol > 0, ppn + G(D_simc_t154_ppn13_t2) > 1 && snp > 0 && pol > 0,
                      ppn + G(D_simc_t154_ppn13_t3) > 1 && snp > 0 && pol > 0};
  double power27 = G(D_absu_power_27);
  double pow_36 = b2i(G(D_elec_bus36_volt_left) > 30);
  double power = b2i(G(D_absu_power_cc) > 0 && pow_36 > 0);
  double pw[3] = {G(I.h1) * pow_36, G(I.h2) * pow_36, G(I.h3) * pow_36};
  for (int i = 0; i < 3; i++) s.fail[i] = power27 == 1 ? s.p_kolc[i] : 1;
  double d[3];
  for (int i = 0; i < 3; i++) {
    d[i] = (cmd - s.ra[i] * (1 - otk[i])) * ra_gs(gs[i]) * c_ra56 * (1 - s.fail[i]) * power;
    d[i] = clampv(d[i], -0.8, 0.8);
  }
  for (int i = 0; i < 3; i++) if (std::fabs(d[i] * dt_) > std::fabs(cmd - s.ra[i])) d[i] = (cmd - s.ra[i]) / dt_;
  for (int i = 0; i < 3; i++) s.ra[i] = s.ra[i] + d[i] * dt_ - (s.ra[i] - s.act) * c_hs * s.fail[i] * (1 - s.locked[i]);
  double r1 = s.ra[0], r2 = s.ra[1], r3 = s.ra[2];
  if (power27 == 1) {
    if ((std::fabs(r1 - r2) > 0.075 && std::fabs(r2 - r3) < 0.075 && s.p_kolc[1] == 0) || ppn_test[0] || pw[0] == 0) s.p_kolct[0] = kolc_zad;
    else if (s.p_kolct[0] > 0 && avt == 1) s.p_kolct[0] -= dt_;
    if ((std::fabs(r1 - r2) > 0.075 && std::fabs(r3 - r2) > 0.075 && std::fabs(r1 - r3) < 0.075) || ppn_test[1] || pw[1] == 0) s.p_kolct[1] = kolc_zad;
    else if (s.p_kolct[1] > 0 && avt == 1) s.p_kolct[1] -= dt_;
    if ((std::fabs(r3 - r1) > 0.075 && std::fabs(r1 - r2) < 0.075) || ppn_test[2] || pw[2] == 0) s.p_kolct[2] = kolc_zad;
    else if (s.p_kolct[2] > 0 && avt == 1) s.p_kolct[2] -= dt_;
    if (std::fabs(r3 - r1) > 0.075 && std::fabs(r3 - r2) > 0.075 && std::fabs(r1 - r2) > 0.075) { s.p_kolct[0] = kolc_zad; s.p_kolct[2] = kolc_zad; }
    else {
      if (s.p_kolct[0] > 0 && avt == 1) s.p_kolct[0] -= dt_;
      if (s.p_kolct[2] > 0 && avt == 1) s.p_kolct[2] -= dt_;
    }
    for (int i = 0; i < 3; i++) s.p_kolc[i] = (s.p_kolct[i] > 0 || pw[i] == 0) ? 1 : 0;
    if (s.p_kolc[0] + s.p_kolc[1] + s.p_kolc[2] > 1 && avt == 0) s.p_kolc[0] = s.p_kolc[1] = s.p_kolc[2] = 1;
  } else {
    for (int i = 0; i < 3; i++) { s.p_kolc[i] = 0; s.p_kolct[i] = 0; }
  }
  for (int i = 0; i < 3; i++)
    if ((s.fail[i] + avt == 0 || pw[i] * avt == 1) && power27 == 1 && s.locked[i] == 1) s.locked[i] = 0;
  double centr = s.act * c_cent;
  double f1 = s.fail[0], f2 = s.fail[1], f3 = s.fail[2];
  if (f1 + f2 + f3 == 0) s.act = s.act + ((r1 + r2 + r3) / 3 - s.act) * c_act - centr;
  else if (f1 == 1 && f2 == 0 && f3 == 0) s.act = s.act + ((r2 + r3) / 2 - s.act) * c_act - centr;
  else if (f2 == 1 && f1 == 0 && f3 == 0) s.act = s.act + ((r1 + r3) / 2 - s.act) * c_act - centr;
  else if (f3 == 1 && f1 == 0 && f2 == 0) s.act = s.act + ((r1 + r2) / 2 - s.act) * c_act - centr;
  else if (f1 == 1 && f3 == 1) s.act = s.act + (r2 - s.act) * c_act - centr;
  else if (f2 == 1 && f3 == 1) s.act = s.act + (r1 - s.act) * c_act - centr;
  else if (f1 == 1 && f2 == 1) s.act = s.act + (r3 - s.act) * c_act - centr;
  else s.act = s.act_prev - centr;
  s.act_prev = s.act;
  s.act = clampv(s.act, -I.lim, I.lim);
  for (int i = 0; i < 3; i++) {
    if (s.p_kolc[i] > 0) { if (s.fail_timer[i] <= I.delay) s.fail_timer[i] += dt_; }
    else s.fail_timer[i] = 0;
  }
  PB(I.f1, s.fail_timer[0] > I.delay); PB(I.f2, s.fail_timer[1] > I.delay); PB(I.f3, s.fail_timer[2] > I.delay);
  P(I.contr, s.act);
  P(I.hod1, d[0]); P(I.hod2, d[1]); P(I.hod3, d[2]);
}
void update_pitch() { upd(kIds[0], st[0]); }
void update_roll() { upd(kIds[1], st[1]); }
void update_yaw() { upd(kIds[2], st[2]); }
}}}
