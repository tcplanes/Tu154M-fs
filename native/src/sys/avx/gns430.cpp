// Tu-154M native, AVX: port of xp154 Custom Module/main_panel/gns430.lua (GNS430 #2 supplement: power of the X-Plane
// GPS units, knob angles, DIRECT arm, GNS430_dev / dtk / flag for the NVU-SNS path). The Tu-154M has no GNS430 fitted
// (show_gns 1 is mapped away by gtn750), but the module runs every frame in xp154 (gps power, KLN_power, gns_lit).
#include "avx.h"

namespace t154 {
namespace avx {
namespace gns {

static double dir_arm, gps_course_prev, gps_switchover_timer, gps_dest_prev, gps_dest_app_prev, but_sound, rot_sound, appr;
static bool overrideSet;
static D d_kln_power;
static const SimRef s_override{"sim/operation/override/override_gps", -1};
static const SimRef s_crs{"sim/cockpit/radios/gps2_course_degtm2", -1};
static const SimRef s_hdef{"sim/cockpit/radios/gps2_hdef_dot2", -1};
static const SimRef s_fromto{"sim/cockpit/radios/gps2_fromto2", -1};
static const SimRef s_dot{"sim/cockpit/radios/gps2_hdef_nm_per_dot", -1};
static const SimRef s_gps2_power{"sim/cockpit2/radios/actuators/gps2_power", -1};
static const SimRef s_gps1_power{"sim/cockpit2/radios/actuators/gps_power", -1};
static const SimRef s_lat{"sim/flightmodel/position/latitude", -1};
static const SimRef s_lon{"sim/flightmodel/position/longitude", -1};
static const SimRef s_magv{"sim/flightmodel/position/magnetic_variation", -1};

static double distance(double lat, double lon, double lat2, double lon2) {
  double phi_1 = lat * M_PI / 180, phi_2 = lat2 * M_PI / 180, phi = phi_2 - phi_1, lam = (lon2 - lon) * M_PI / 180;
  double a = std::sin(phi / 2) * std::sin(phi / 2) + std::cos(phi_1) * std::cos(phi_2) * std::sin(lam / 2) * std::sin(lam / 2);
  double c = 2 * std::atan2(std::sqrt(a), std::sqrt(1 - a));
  return 6371 * c / 1.852;
}
static double crs(double lat, double lon, double lat2, double lon2, double magvar) {
  double phi_1 = lat * M_PI / 180, phi_2 = lat2 * M_PI / 180, lam = (lon2 - lon) * M_PI / 180;
  double course = std::atan2(std::sin(lam) * std::cos(phi_2), std::cos(phi_1) * std::sin(phi_2) - std::sin(phi_1) * std::cos(phi_2) * std::cos(lam)) + magvar * M_PI / 180;
  course = course / M_PI * 180;
  if (course < 0) course = 360 + course; else if (course > 360) course = course - 360;
  return course;
}
static double x_trk(double plat, double plon, double lat, double lon, double lat2, double lon2) {
  double d13 = distance(lat, lon, plat, plon) * 1.852 / 6371;
  double tet13 = crs(lat, lon, plat, plon, 0), tet12 = crs(lat, lon, lat2, lon2, 0);
  return std::asin(std::sin(d13) * std::sin((tet13 - tet12) * M_PI / 180)) * 6371;
}

enum Kind { K_LB_DN, K_LB_UP, K_LS_DN, K_LS_UP, K_RB_DN, K_RB_UP, K_RS_DN, K_RS_UP, K_DIRECT, K_ARM0, K_ENT, K_BTN };
struct Reg { const char *n; int k; };
static const Reg REGS[] = {
  {"sim/GPS/g430n2_coarse_down", K_LB_DN}, {"sim/GPS/g430n2_coarse_up", K_LB_UP}, {"sim/GPS/g430n2_fine_down", K_LS_DN},
  {"sim/GPS/g430n2_fine_up", K_LS_UP}, {"sim/GPS/g430n2_chapter_dn", K_RB_DN}, {"sim/GPS/g430n2_chapter_up", K_RB_UP},
  {"sim/GPS/g430n2_page_dn", K_RS_DN}, {"sim/GPS/g430n2_page_up", K_RS_UP}, {"sim/GPS/g430n2_direct", K_DIRECT},
  {"sim/GPS/g430n2_fpl", K_ARM0}, {"sim/GPS/g430n2_proc", K_ARM0}, {"sim/GPS/g430n2_clr", K_ARM0},
  {"sim/GPS/g430n2_ent", K_ENT}, {"sim/GPS/g430n2_menu", K_BTN}, {"sim/GPS/g430n2_obs", K_BTN},
  {"sim/GPS/g430n2_cdi", K_BTN}, {"sim/GPS/g430n2_zoom_out", K_BTN}, {"sim/GPS/g430n2_zoom_in", K_BTN},
  {"sim/GPS/g430n2_msg", K_BTN}, {"sim/GPS/g430n2_cursor", K_BTN},
};
static void hnd_reg(Phase ph, void *ud) {
  const Reg *r = (const Reg *)ud;
  int k = r->k;
  // same body as hnd() without the placeholder; xp154 handlers return 1: X-Plane's own command runs too
  switch (k) {
    case K_LB_DN: if (ph == CONTINUE) set(D_rotary_GNS430_LB_angle, get(D_rotary_GNS430_LB_angle) - 10); break;
    case K_LB_UP: if (ph == CONTINUE) set(D_rotary_GNS430_LB_angle, get(D_rotary_GNS430_LB_angle) + 10); break;
    case K_LS_DN: if (ph == CONTINUE) set(D_rotary_GNS430_LS_angle, get(D_rotary_GNS430_LS_angle) - 10); break;
    case K_LS_UP: if (ph == CONTINUE) set(D_rotary_GNS430_LS_angle, get(D_rotary_GNS430_LS_angle) + 10); break;
    case K_RB_DN: if (ph == CONTINUE) { rot_sound += 1; set(D_rotary_GNS430_RB_angle, get(D_rotary_GNS430_RB_angle) - 10); } break;
    case K_RB_UP: if (ph == CONTINUE) { rot_sound -= 1; set(D_rotary_GNS430_RB_angle, get(D_rotary_GNS430_RB_angle) + 10); } break;
    case K_RS_DN: if (ph == CONTINUE) { rot_sound -= 1; set(D_rotary_GNS430_RS_angle, get(D_rotary_GNS430_RS_angle) - 10); } break;
    case K_RS_UP: if (ph == CONTINUE) { rot_sound -= 1; set(D_rotary_GNS430_RS_angle, get(D_rotary_GNS430_RS_angle) + 10); } break;
    case K_DIRECT:
      if (ph == BEGIN) { but_sound = 1; if (dir_arm == 0) dir_arm = 1; else { set(D_SC_GNS430_dir, 1); dir_arm = 0; } }
      else if (ph == END) but_sound = 0;
      break;
    case K_ARM0:
      if (ph == BEGIN) { but_sound = 1; dir_arm = 0; } else if (ph == END) but_sound = 0;
      break;
    case K_ENT:
      if (ph == CONTINUE) { but_sound = 1; set(D_radio_kontur_sync, 1); if (dir_arm == 1) set(D_SC_GNS430_dir, 1); dir_arm = 0; }
      else if (ph == END) but_sound = 0;
      break;
    default:
      if (ph == CONTINUE) but_sound = 1; else if (ph == END) but_sound = 0;
  }
  run_sim_default(r->n, ph);
}

static void init() {
  dir_arm = gps_course_prev = gps_switchover_timer = gps_dest_prev = gps_dest_app_prev = but_sound = rot_sound = appr = 0;
  overrideSet = false;
  d_kln_power = (D)dyn("tu154b2/custom/KLN_power", 'i');
  for (const Reg &r : REGS) on_sim_command(r.n, hnd_reg, (void *)&r);
}

static void update() {
  double passed = get(D_time_frame_time);
  double magvar = s_magv.get();
  double wp_lat = get(D_radio_dest_lat), wp_lon = get(D_radio_dest_lon);
  double wp_lat2 = get(D_radio_dest_lat2), wp_lon2 = get(D_radio_dest_lon2);
  double d = -1, course = 0;
  double curr_dest = get(D_radio_curr_wp), curr_dest_app = get(D_radio_curr_wp_app);
  double app_lat = get(D_radio_dest_app_lat), app_lon = get(D_radio_dest_app_lon);
  double app_lat2 = get(D_radio_dest_app_lat2), app_lon2 = get(D_radio_dest_app_lon2);
  double n_wp = get(D_radio_gns_n_waypoints);
  double clat = s_lat.get(), clon = s_lon.get();
  if (wp_lat != 0 && wp_lon != 0) {
    d = distance(wp_lat, wp_lon, clat, clon);
    if (wp_lat2 != 0 && wp_lon2 != 0) course = crs(wp_lat, wp_lon, wp_lat2, wp_lon2, magvar);
    if (curr_dest == n_wp - 1 && app_lat != 0 && app_lon != 0) course = crs(wp_lat, wp_lon, app_lat, app_lon, magvar);
  }
  (void)course;
  double pw = get(D_switchers_ovhd_kln_on) * b2i(get(D_elec_bus27_volt_left) > 13 || get(D_elec_bus27_volt_right) > 13);
  set(d_kln_power, pw);
  s_gps2_power.set(pw);
  s_gps1_power.set(pw);
  set(D_lights_gns430_lit, s_gps2_power.get() * 0.7);
  if (get(D_anim_show_gns) == 1 && !overrideSet) { s_override.set(0); overrideSet = true; }
  else if (get(D_anim_show_gns) == 0) overrideSet = false;
  if (get(D_tu154b2_crew_ismaster) != 1) {
    set(D_SC_GNS430_flag, b2i(s_fromto.get() == 0 || s_gps2_power.get() == 0));
    if ((d < 3 && d > 0 && get(D_radio_appr_phase) == 0 && curr_dest == n_wp - 1) || (curr_dest_app != gps_dest_app_prev && appr == 0)) {
      appr = 1; set(D_radio_appr_phase, 1);
    } else if ((get(D_radio_appr_phase) == 1 && curr_dest < n_wp - 1) || curr_dest != gps_dest_prev) {
      appr = 0; set(D_radio_appr_phase, 0);
    }
    double gps_course = s_crs.get();
    double z = s_hdef.get() * 1.852 * s_dot.get();
    double cross = 0;
    if (curr_dest < n_wp - 1 && appr == 0) cross = x_trk(clat, clon, wp_lat, wp_lon, wp_lat2, wp_lon2);
    else if (curr_dest == n_wp - 1 && std::fabs(app_lat) > 0.1 && std::fabs(app_lon) > 0.1 && appr == 0) cross = x_trk(clat, clon, wp_lat, wp_lon, app_lat, app_lon);
    else if (appr == 1) cross = x_trk(clat, clon, app_lat, app_lon, app_lat2, app_lon2);
    if (std::fabs(gps_course - gps_course_prev) > 2) gps_switchover_timer = 30;
    gps_course_prev = gps_course;
    if ((curr_dest != gps_dest_prev && appr == 0) || (curr_dest_app != gps_dest_app_prev && appr == 1) || get(D_SC_GNS430_dir) > 0) gps_switchover_timer = 0;
    if (gps_switchover_timer > 0) { gps_switchover_timer -= passed; if (gps_switchover_timer < 1) gps_switchover_timer = 0; }
    gps_dest_app_prev = curr_dest_app;
    gps_dest_prev = curr_dest;
    double side = z * (1 - std::fmin(gps_switchover_timer, 1)) - cross * std::fmin(gps_switchover_timer, 1);
    if (get(D_SC_GNS430_flag) == 1) side = 0;
    set(D_SC_GNS430_dev, side);
    set(D_SC_GNS430_dtk, gps_course);
  }
  set(D_taws_taws_button, but_sound);
  set(D_rotary_GNS430_tss_rot, rot_sound);
}

}  // namespace gns
}  // namespace avx
}  // namespace t154

T154_SYSTEM(gns430, ::t154::avx::ORD_GNS, ::t154::avx::gns::init, ::t154::avx::gns::update)
