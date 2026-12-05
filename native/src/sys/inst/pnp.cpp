// Tu-154M native, INST: port of xp154 main_panel/pnp.lua (PNP-1 HSIs, left + right instance with main_panel.lua overrides).
#include "inst.h"
namespace t154 { namespace inst { namespace pnp {
struct Ids {
  int num; D course_ga, course_bgmk, gyro_fail, obs, obs_side, pnp_mode, obs_knob, gyro_course, pkp_obs, helper, slip, cplank,
    gsplank, gs_flag, crs_flag, main_flag, obs_flag, one, ten, hundr, absu_mode, sp_lamp, vor_lamp, nv_lamp, bus27, bus36, tks_on;
  SimRef fail_ga;
};
static const Ids kIds[2] = {
  {0, D_tks_course_ga_1, D_tks_course_bgmk_1, D_tks_fail_left, D_gauges_compas_pkp_obs_set_L, D_gauges_compas_pkp_obs_set_R,
   D_switchers_ovhd_curs_pnp_mode_1, D_gauges_compas_pkp_obs_knob_L, D_gauges_compas_pkp_gyro_course_L, D_gauges_compas_pkp_obs_L,
   D_gauges_compas_pkp_helper_course_L, D_gauges_compas_pkp_slip_angle_L, D_gauges_compas_pkp_course_plank_L,
   D_gauges_compas_pkp_gs_plank_L, D_gauges_compas_pkp_gs_flag_L, D_gauges_compas_pkp_course_flag_L, D_gauges_compas_pkp_main_flag_L,
   D_gauges_compas_pkp_obs_flag_L, D_gauges_compas_pkp_obs_one_L, D_gauges_compas_pkp_obs_ten_L, D_gauges_compas_pkp_obs_hundr_L,
   D_absu_absu_pnp_mode_1, D_lights_small_pnp_sp_left, D_lights_small_pnp_vor_left, D_lights_small_pnp_nv_left,
   D_elec_bus27_volt_left, D_elec_bus36_volt_pts250_2, D_switchers_ovhd_tks_on_1, "sim/operation/failures/rel_ss_dgy"},
  {1, D_tks_course_ga_2, D_tks_course_bgmk_2, D_tks_fail_right, D_gauges_compas_pkp_obs_set_R, D_gauges_compas_pkp_obs_set_L,
   D_switchers_ovhd_curs_pnp_mode_2, D_gauges_compas_pkp_obs_knob_R, D_gauges_compas_pkp_gyro_course_R, D_gauges_compas_pkp_obs_R,
   D_gauges_compas_pkp_helper_course_R, D_gauges_compas_pkp_slip_angle_R, D_gauges_compas_pkp_course_plank_R,
   D_gauges_compas_pkp_gs_plank_R, D_gauges_compas_pkp_gs_flag_R, D_gauges_compas_pkp_course_flag_R, D_gauges_compas_pkp_main_flag_R,
   D_gauges_compas_pkp_obs_flag_R, D_gauges_compas_pkp_obs_one_R, D_gauges_compas_pkp_obs_ten_R, D_gauges_compas_pkp_obs_hundr_R,
   D_absu_absu_pnp_mode_2, D_lights_small_pnp_sp_right, D_lights_small_pnp_vor_right, D_lights_small_pnp_nv_right,
   D_elec_bus27_volt_left, D_elec_bus36_volt_right, D_switchers_ovhd_tks_on_2, "sim/operation/failures/rel_cop_dgy"},
};
struct St { double main_scale_act, start_timer, slip_ang_act, vpl, hpl, obs_actual, obs_knob_last, obs_now, obs_course; bool notLoaded; };
static St st[2];
static const SimRef dist_wpt = XP("sim/cockpit2/radios/indicators/gps_dme_distance_nm"), uns_course = XP("sim/cockpit/radios/gps_course_degtm"),
  uns_hdef = XP("sim/cockpit/radios/gps_hdef_dot"), uns_nmpd = XP("sim/cockpit/radios/gps_hdef_nm_per_dot");
static D D_kln90_kln_course, D_kln90_kln_dev, D_kln90_kln_flag;   // KLN90B plugin datarefs (not in the registry)
void init() {
  D_kln90_kln_course = (D)dyn("tu154b2/custom/kln90/kln_course", 'f'); D_kln90_kln_dev = (D)dyn("tu154b2/custom/kln90/kln_dev", 'f');
  D_kln90_kln_flag = (D)dyn("tu154b2/custom/kln90/kln_flag", 'i');
  for (int i = 0; i < 2; i++) {
    St &s = st[i]; s = St{}; s.notLoaded = true;
    s.main_scale_act = G(kIds[i].course_ga); s.obs_now = G(kIds[i].obs); s.obs_course = G(kIds[i].obs);
  }
}
static double w360(double v) { while (v > 360) v -= 360; while (v < 0) v += 360; return v; }
static void upd(const Ids &I, St &s) {
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double obs_flg = 0, ks_flag = 0;
  double nvu_fail = b2i(G(D_failures_bns_gam_fail) == 1 || G(D_nvu_nvu_mode) * (1 - G(D_failures_nvu_fail)) == 0);
  bool v1 = G(D_b2_kontur_on) == 1;
  if (v1) nvu_fail = b2i(G(D_failures_bns_gam_fail) == 1 || G(D_uns1_on) == 0 || dist_wpt() <= 0);
  double passed = dt();
  s.start_timer += passed;
  if (s.notLoaded && s.start_timer > 0.4) {
    if (MASTER) { s.main_scale_act = G(I.course_ga); P(I.gyro_course, s.main_scale_act); }
    s.notLoaded = false;
  }
  bool power = G(I.bus27) > 13 && G(I.bus36) > 30 && G(I.tks_on) == 1 && sim(I.fail_ga) < 6;
  double mode = G(I.absu_mode), nav_sel = G(D_switchers_nav_select);
  s.main_scale_act = G(I.gyro_course);
  if (power) {
    double course = G(I.pnp_mode) == 0 ? G(I.course_bgmk) : G(I.course_ga);
    double d = s.main_scale_act - course;
    if (d > 180) d -= 360; else if (d < -180) d += 360;
    if (d > 1) s.main_scale_act -= passed * 30; else if (d < -1) s.main_scale_act += passed * 30; else s.main_scale_act -= d * passed * 20;
    s.slip_ang_act += (G(D_nvu_diss_slip_angle) - s.slip_ang_act) * passed * 10;
    s.slip_ang_act = clampv(s.slip_ang_act, -30, 30);
  }
  if (s.main_scale_act > 180) s.main_scale_act -= 360; else if (s.main_scale_act < -180) s.main_scale_act += 360;
  if (MASTER) P(I.gyro_course, s.main_scale_act);
  s.slip_ang_act = clampv(s.slip_ang_act, -20, 20);
  ks_flag = (!power || G(I.gyro_fail) == 1) ? 1 : 0;
  double course_flag = G(D_radio_nav1_cs_flag), gs_flag = G(D_radio_nav1_gs_flag);
  double course_pl = G(D_radio_nav1_cs), glidesl_pl = -G(D_radio_nav1_gs);
  double bns_fail = G(D_failures_bns_gam_fail), bns_fail2 = G(D_failures_bns_tet_fail);
  double ils_lt = G(D_radio_ils_left), ils_rt = G(D_radio_ils_right);
  bool side = (I.num == 0 && G(D_switchers_console_absu_zpu_sel) == 1) || (I.num == 1 && G(D_switchers_console_absu_zpu_sel) == 0);
  if (mode == 2 && power) {
    course_pl = clampv(G(D_radio_nav1_cs) * (1 - bns_fail) * (1 - ils_lt), -1.3, 1.3);
    glidesl_pl = 0;
    if (bns_fail == 0) s.obs_course = G(I.obs);
    obs_flg = 0;
    if (side) { s.obs_course = G(I.obs_side); obs_flg = 1; }
    course_flag = std::fmax(std::fmax(G(D_radio_nav1_cs_flag), bns_fail), ils_lt);
    gs_flag = 0;
  } else if (mode == 3 && power) {
    course_pl = clampv(G(D_radio_nav2_cs) * (1 - bns_fail) * (1 - ils_rt), -1.3, 1.3);
    glidesl_pl = 0;
    if (bns_fail == 0) s.obs_course = G(I.obs);
    obs_flg = 0;
    if (side) { s.obs_course = G(I.obs_side); obs_flg = 1; }
    course_flag = std::fmax(std::fmax(G(D_radio_nav2_cs_flag), bns_fail), ils_rt);
    gs_flag = 0;
  } else if (mode == 4 && power) {
    double sn = G(D_absu_use_second_nav);
    course_pl = G(D_radio_nav1_cs) * (1 - bns_fail) * ils_lt;
    glidesl_pl = -G(D_radio_nav1_gs) * (1 - bns_fail2) * ils_lt;
    if (sn == 1) { course_pl = G(D_radio_nav2_cs) * (1 - bns_fail) * ils_rt; glidesl_pl = -G(D_radio_nav2_gs) * (1 - bns_fail2) * ils_rt; }
    course_pl = clampv(course_pl, -1.3, 1.3);
    s.obs_course = G(I.obs);
    obs_flg = 0;
    if (side) { s.obs_course = G(I.obs_side); obs_flg = 1; }
    double sec_nav = sn;   // xp154 get(get(x)) = get(x)
    course_flag = std::fmax(std::fmax(std::fmax(G(D_radio_nav1_cs_flag), 1 - ils_lt) * (1 - sec_nav), std::fmax(G(D_radio_nav2_cs_flag), 1 - ils_rt) * sec_nav), bns_fail);
    gs_flag = std::fmax(std::fmax(std::fmax(G(D_radio_nav1_gs_flag), 1 - ils_lt) * (1 - sec_nav), std::fmax(G(D_radio_nav2_gs_flag), 1 - ils_rt) * sec_nav), bns_fail2);
  } else if (power && mode == 1 && nav_sel == 0) {
    if (v1) {
      if (nvu_fail == 0) s.obs_course = uns_course();
      course_pl = clampv(uns_hdef() * uns_nmpd() * 1.852 * 0.1 * (1 - nvu_fail), -1.3, 1.3);
    } else {
      if (nvu_fail == 0) s.obs_course = G(D_nvu_nvu_res_course);
      course_pl = -G(D_nvu_nvu_res_z) * 0.1 * (1 - nvu_fail);
    }
    glidesl_pl = 0; gs_flag = 0; course_flag = nvu_fail; obs_flg = 1;
  } else if (power && mode == 1 && nav_sel == 1) {
    s.obs_course = G(D_kln90_kln_course);
    course_pl = G(D_kln90_kln_dev) * 0.1852 * (1 - bns_fail);
    glidesl_pl = 0; gs_flag = 0;
    course_flag = std::fmax(b2i(G(D_kln90_kln_flag) == 0), bns_fail);
    double sg = G(D_anim_show_gns);
    if (sg == 1 && G(D_anim_RXP) == 0) {
      s.obs_course = G(D_SC_GNS430_dtk);
      course_pl = G(D_SC_GNS430_dev) * 0.1852 * 2.1 * (1 - bns_fail);
      course_flag = std::fmax(G(D_SC_GNS430_flag), bns_fail);
    } else if (sg >= 2) {
      s.obs_course = G(D_SC_GTN750_dtk);
      course_pl = G(D_SC_GTN750_hdef) / 2.5 * (1 - bns_fail);
      course_flag = std::fmax(G(D_SC_GTN750_flag), bns_fail);
    }
    obs_flg = 1;
  } else if (power) {
    s.obs_course = G(I.obs);
    course_pl = 0; glidesl_pl = 0; gs_flag = 0; course_flag = 0;
    if (G(D_absu_power_cc) == 0) { gs_flag = 1; course_flag = 1; }
    if (side) { s.obs_course = G(I.obs_side); obs_flg = 1; } else obs_flg = 0;
  } else { course_pl = 0; glidesl_pl = 0; gs_flag = 1; course_flag = 1; obs_flg = 1; }
  s.vpl += (course_pl - s.vpl) * passed * 5;
  s.hpl += (glidesl_pl - s.hpl) * passed * 5;
  s.vpl = clampv(s.vpl, -1.1, 1.1);
  s.hpl = clampv(s.hpl, -1.1, 1.1);
  if (power) {
    double d = s.obs_actual - s.obs_course;
    if (d > 180) d -= 360; else if (d < -180) d += 360;
    if (d > 2) s.obs_actual -= passed * 30; else if (d < -2) s.obs_actual += passed * 30; else s.obs_actual -= d * passed * 15;
  }
  s.obs_actual = w360(s.obs_actual);
  double kn = w360(G(I.obs_knob));
  double kd = kn - s.obs_knob_last;
  s.obs_knob_last = kn;
  s.obs_now = G(I.obs);
  if (std::fabs(kd) < 50) s.obs_now += kd;
  s.obs_now = w360(s.obs_now);
  if (MASTER) {
    double zk = w360(G(I.helper));
    if (power) {
      P(I.cplank, s.vpl); P(I.gsplank, s.hpl); P(I.pkp_obs, s.obs_actual); P(I.gs_flag, gs_flag); P(I.crs_flag, course_flag);
      P(I.slip, s.slip_ang_act); P(I.obs_flag, obs_flg); P(I.helper, zk);
    }
    P(I.obs, std::floor(s.obs_now + 0.4));
    P(I.main_flag, ks_flag);
    P(I.obs_knob, kn);
    double o1 = lmod(s.obs_now, 10);
    double o10 = std::floor(lmod(s.obs_now, 100) * 0.1) + std::fmax(std::fmax(o1 - 9, 0), 0);
    double o100 = std::floor(lmod(s.obs_now, 1000) * 0.01) + std::fmax(std::fmax(o10 - 9, 0), 0);
    P(I.hundr, o100); P(I.ten, o10); P(I.one, o1);
    if (power) { PB(I.sp_lamp, mode == 4); PB(I.vor_lamp, mode == 2 || mode == 3); PB(I.nv_lamp, mode == 1); }
    else { P(I.sp_lamp, 0); P(I.vor_lamp, 0); P(I.nv_lamp, 0); }
  }
}
void update_l() { upd(kIds[0], st[0]); }
void update_r() { upd(kIds[1], st[1]); }
}}}
