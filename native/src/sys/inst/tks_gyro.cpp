#include "inst.h"
#include "../../core/core_int.h"
namespace t154 { namespace inst { namespace gyro {

static const double rc_1 = 0.0000012, phi_c_1 = 75, rc_2 = 0.0000014, phi_c_2 = 85, vk_timout = 15;
struct Ga {
  double angle_prev, rpm_prev, block_prev, fail_arm_prev, temp_prev, heat_prev, angle, corr, heading, prec, stab;
};
static Ga g1, g2;
static double start_timer, vk_timer, true_psi_prev, stand_err, stand_err_dist;
static bool notLoaded;
static double lat_prev = 1e9, lon_prev = 1e9, psi_rep_prev = 1e9;
static const SimRef true_psi = XP("sim/flightmodel/position/psi"), mag_psi = XP("sim/flightmodel2/position/mag_psi"),
  latitude = XP("sim/flightmodel/position/latitude"), longitude = XP("sim/flightmodel/position/longitude"), fail_1 = XP("sim/operation/failures/rel_ss_dgy"),
  fail_2 = XP("sim/operation/failures/rel_cop_dgy"), yaw_rate = XP("sim/flightmodel/position/R"),
  ac_roll = XP("sim/flightmodel/position/true_phi"), pitch_rate = XP("sim/flightmodel/position/Q"),
  ac_pitch = XP("sim/flightmodel/position/theta"), g_axil = XP("sim/flightmodel/forces/g_axil"),
  g_nrml = XP("sim/flightmodel/forces/g_nrml"), g_side = XP("sim/flightmodel/forces/g_side"),
  oat = XP("sim/weather/aircraft/temperature_ambient_deg_c"), pushback = XP("bp/connected"),
  eng1_N1 = XPI("sim/flightmodel/engine/ENGN_N1_", 0), chok = XPI("sim/flightmodel2/gear/is_chocked", 1);

static const char *const kSync[6] = {"T154_SYNC_GYRO_HOLD", "T154_SYNC_GYRO_GA1", "T154_SYNC_GYRO_GA2", "T154_SYNC_GYRO_BGMK1",
                                     "T154_SYNC_GYRO_BGMK2", "T154_SYNC_GYRO_STATE"};
static int sy_id[6] = {-1, -1, -1, -1, -1, -1};
static double sy_pub[6], sy_t[6];
static bool sy_hold;
static double w180(double d) { d = std::fmod(d, 360.0); return d > 180 ? d - 360 : d < -180 ? d + 360 : d; }
static double sy_in(int k) { const double v = lvar_get(sy_id[k]); return std::isfinite(v) ? v : 0; }
static void sy_init() {
  for (int k = 0; k < 6; k++) { if (sy_id[k] < 0) sy_id[k] = lvar_id(kSync[k]); sy_pub[k] = 1e9; sy_t[k] = -1; }
  sy_hold = false;
}
static void sy_out(int k, double v, double eps) {
  const double t = run_time();
  if (std::fabs(w180(v - sy_pub[k])) < eps || (sy_t[k] >= 0 && t >= sy_t[k] && t - sy_t[k] < 0.25)) return;
  sy_pub[k] = v; sy_t[k] = t; lvar_set(sy_id[k], v);
}
bool sync_held() { return sy_hold; }
double sync_heading(int k) { return w180(true_psi() + sy_in(k)); }
void sync_publish(int k, double heading) { sy_out(k, w180(heading - true_psi()), 0.1); }

void align() {
  g1.corr = g1.angle - mag_psi(); g2.corr = g2.angle - mag_psi();
  log("tks: gyros aligned to %.1f mag (EFB)", mag_psi());
}
void init() {
  start_timer = 0; vk_timer = 0; notLoaded = true; lat_prev = lon_prev = psi_rep_prev = 1e9;
  double o = oat();
  g1 = Ga{}; g2 = Ga{};
  sy_init();
  g1.angle_prev = std::fmin(45, 90 * rnd01()); g1.temp_prev = o;
  g1.angle = rnd01() * 360; g1.heading = g1.angle;
  g2.angle_prev = std::fmin(45, 90 * rnd01()); g2.temp_prev = o;
  g2.angle = rnd01() * 360; g2.heading = g2.angle;
  true_psi_prev = true_psi();
  stand_err = rnd01() * 3 - 1;
  stand_err_dist = rnd01() * 200 + 500;
}

struct Ga3 { double rpm, a, block, fail_arm, temp, heat, amp; };
static Ga3 ga3(double pwr, double rpm_prev, double a_prev, double block, double fail_arm, double heat_pwr, double temp_out,
               double temp_prev, double heat_prev, double dt) {
  const double rpm_fail_th = 2500, a_fail_th = 2, I_lit = 8.6 / 1000, rpm_max = 22000, a_max = 45, c_corr = 0.2,
    M_fric = 0.00075, M_mot = 0.65, M_gimb = 3;
  double f_bear = std::fmax(0.00125, -1.5e-05 * temp_prev + 0.00155);
  double torq = std::fmin(rpm_max - rpm_prev, M_mot / I_lit) * pwr * (1 - block);
  double amp = (5 + 2.7 * (torq - 27) / 48) * pwr;
  double rpm = rpm_prev - rpm_prev * f_bear * dt + torq * dt;
  double a = a_prev;
  if (rpm > rpm_max) rpm = rpm_max;
  if (rpm > 20000) fail_arm = 1;
  double L = I_lit * std::fmax(rpm, 100) / 60 * 2 * M_PI;
  double w_p = M_fric / L * 180 / M_PI;
  if (pwr > 0 && block == 0 && std::fabs(a_prev) > 0.001) a = a - std::fmin(a * c_corr, M_gimb) * dt;
  else if ((pwr == 0 || block > 0) && rpm > 500) a = a_prev + w_p * dt;
  a = clampv(a, -a_max, a_max);
  if (fail_arm == 1 && a > a_fail_th && pwr > 0) { block = 1; fail_arm = 0; }
  else if (rpm < rpm_fail_th && fail_arm == 0 && block > 0) block = 0;
  double temp = temp_prev + (-(temp_prev - temp_out) * 0.005 + 1 * heat_prev * heat_pwr) * 0.035 * dt;
  double heat = temp < 10 ? 1 : temp > 10 + 15 ? 0 : heat_prev;
  return {rpm, a, block, fail_arm, temp, heat, amp};
}

static double ga_precession(double rpm, double gyro_psi, double a_side, double a_fwd, double a_nrml, double rc, double phi_c,
                            double temp, double gyro_angle_speed) {
  rc = rc * (1 + (20 - temp) / 200);
  double I = 8.6 / 1000;
  double L = I * std::fmax(rpm, 100) / 60 * 2 * M_PI;
  double m_rot = 8.8;
  double F_side = m_rot * a_side, F_acc = m_rot * a_fwd;
  double M_side = F_side * std::cos(gyro_psi * M_PI / 180) * rc;
  double M_fwd = F_acc * std::sin((gyro_psi + phi_c) * M_PI / 180) * rc;
  a_nrml = a_nrml - 9.81;
  double M_nrm = a_nrml * m_rot * rc * std::cos(phi_c * M_PI / 180);
  double w_p = (M_side + M_fwd) / L * 180 / M_PI;
  double w_p_g = M_nrm / L * 180 / M_PI;
  double w_p_a = 1.0 / 9 * L * gyro_angle_speed;
  return w_p + w_p_g + w_p_a;
}

static double drift(double a, double b) { double r = rnd01(); return (a + (b - a) * r) * (rnd_int(0, 1) * 2 - 1); }

static double channel(Ga &g, Ga3 &r, double power, double heat_work, double temp_out, double passed, double head_rate_ga,
                      double w_earth, double a_side, double a_fwd, double a_nrm, double rc, double phi_c, double stab_src,
                      double mgv_roll, double phi, double km_mag, bool corr_on, double mode, double corr_speed_max,
                      double corr_turn, double earth_rot_corr) {
  r = ga3(power, g.rpm_prev, g.angle_prev, g.block_prev, g.fail_arm_prev, heat_work, temp_out, g.temp_prev, g.heat_prev, passed);
  double angle_speed = 0;
  if (passed != 0) angle_speed = (r.a - g.angle_prev) / passed;
  g.rpm_prev = r.rpm; g.angle_prev = r.a;
  if (G(D_buttons_ovhd_tks_signal_off) > 0) r.block = 0;
  g.block_prev = r.block; g.fail_arm_prev = r.fail_arm; g.temp_prev = r.temp; g.heat_prev = r.heat;
  double w_p = 0;
  if (passed != 0) { w_p = ga_precession(r.rpm, g.angle, a_side, a_fwd, a_nrm, rc, phi_c, r.temp, angle_speed); g.prec += w_p * passed; }
  g.angle = g.angle + head_rate_ga * passed * (0.9 + 0.1 * r.rpm / 22000) + (w_p - w_earth) * passed;
  if (g.angle < 0) g.angle = 360 + g.angle; else if (g.angle > 360) g.angle -= 360;
  g.stab = g.stab - (g.stab - stab_src) * passed / 7;
  double roll = phi - mgv_roll * g.stab;
  double gimb = std::atan(std::tan(g.angle * M_PI / 180) / std::cos(roll * M_PI / 180)) * 180 / M_PI;
  if (g.angle > 270) gimb += 360; else if (g.angle > 90) gimb += 180;
  double corr_speed = 0, corr_dir = -1;
  if (corr_on) {
    if (mode == 0) {
      double d = km_mag - g.heading;
      if (((d > 180 || d < -180) && g.heading < km_mag) || (((d < 180 && d >= 0) || d > -180) && g.heading > km_mag)) corr_dir = 1;
      corr_speed = corr_dir * std::fmin(std::fabs(g.heading - km_mag) * corr_speed_max, corr_speed_max) * passed;
    } else if (mode == 1) corr_speed = -corr_turn * passed;
  }
  g.corr = g.corr + corr_speed - earth_rot_corr * passed;
  g.heading = gimb - g.corr;
  if (g.heading < 0) g.heading = 360 + g.heading; else if (g.heading > 360) g.heading -= 360;
  double ind = g.heading;
  if (ind > 180 && ind < 360) ind -= 360;
  return ind;
}

void update() {
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  start_timer += passed;
  if (notLoaded && start_timer > 0.3) {
    if (MASTER) {
      if (eng1_N1() > 20) {
        g1.angle_prev = 0; g1.rpm_prev = 22000; g1.temp_prev = 25; g1.corr = g1.angle - mag_psi();
        g2.angle_prev = 0; g2.rpm_prev = 22000; g2.temp_prev = 25; g2.corr = g2.angle - mag_psi();
      } else {
        double c = mag_psi();
        if (c > 180) c -= 360;
        P(D_tks_course_ga_1, c + rnd01() * 2 - 1);
        P(D_tks_course_ga_2, c + rnd01() * 2 - 1);
      }
    }
    P(D_tks_flux_initial_err, stand_err);
    P(D_tks_flux_initial_dist, stand_err_dist);
    notLoaded = false;
  }
  {
    double la = latitude(), lo = longitude(), ps = true_psi();
    if (lat_prev < 1e8 && passed > 0 && passed < 1) {
      double dps = ps - psi_rep_prev; if (dps > 180) dps -= 360; else if (dps < -180) dps += 360;
      bool jump = std::fabs(la - lat_prev) > 0.03 || std::fabs(lo - lon_prev) > 0.05 ||
                  (pushback() != 1 && std::fabs(dps - yaw_rate() * passed) > 8);
      if (jump && !notLoaded && MASTER && eng1_N1() > 20) {
        g1.corr = g1.angle - mag_psi(); g2.corr = g2.angle - mag_psi();
        log("tks: reposition detected (d_lat %.3f d_lon %.3f d_psi %.1f): gyros re-aligned to %.1f mag", la - lat_prev, lo - lon_prev, dps, mag_psi());
      }
    }
    lat_prev = la; lon_prev = lo; psi_rep_prev = ps;
  }
  double force = G(D_tks_startup_state);
  if (force != 0 && !notLoaded) {
    if (MASTER) {
      if (force == 1) {
        g1.angle_prev = 0; g1.rpm_prev = 22000; g1.temp_prev = 25;
        g2.angle_prev = 0; g2.rpm_prev = 22000; g2.temp_prev = 25;
        g1.block_prev = g2.block_prev = 0;
        g1.corr = g1.angle - mag_psi(); g2.corr = g2.angle - mag_psi();
      } else if (force == 2) {
        g1.rpm_prev = g2.rpm_prev = 0;
        g1.angle_prev = std::fmin(45, 90 * rnd01());
        g2.angle_prev = std::fmin(45, 90 * rnd01());
        g1.block_prev = g2.block_prev = g1.fail_arm_prev = g2.fail_arm_prev = 0;
        g1.corr = g1.angle - mag_psi() + drift(5, 25);
        g2.corr = g2.angle - mag_psi() + drift(5, 25);
      }
    }
    P(D_tks_startup_state, 0);
  }
  if (eng1_N1() < 20 && chok() > 0) P(D_tks_efb_mag, mag_psi());
  double v27 = G(D_elec_bus27_volt_left);
  double power_1 = b2i(v27 > 13 && G(D_elec_bus36_volt_pts250_2) > 30 && G(D_switchers_ovhd_tks_on_1) == 1 && fail_1() < 6);
  double power_2 = b2i(v27 > 13 && G(D_elec_bus36_volt_right) > 30 && G(D_switchers_ovhd_tks_on_2) == 1 && fail_2() < 6);
  double heat_work = b2i(v27 > 13) * G(D_switchers_ovhd_tks_heat);
  P(D_tks_ga_heat_cc, 12.5 * (g1.heat_prev + g2.heat_prev) * heat_work);
  P(D_tks_tks_cc, 4 * (power_1 + power_2));
  double source = G(D_switchers_ovhd_tks_mode_right), mode = G(D_switchers_ovhd_tks_mode);
  double corr_turn = G(D_switchers_ovhd_tks_course_set) * 3;
  double lat_now = latitude();
  double R = yaw_rate();
  const double true_now = true_psi();
  bool ext_turn = false;
  double hd_rate = 0;
  if (passed > 0 && passed < 1) {
    double dh = true_now - true_psi_prev;
    if (dh > 180) dh -= 360; else if (dh < -180) dh += 360;
    hd_rate = dh / passed;
    const double ph = ac_roll() * M_PI / 180, th = ac_pitch() * M_PI / 180;
    const double body_hd = std::fabs(std::cos(th)) > 0.05 ? (R * std::cos(ph) + pitch_rate() * std::sin(ph)) / std::cos(th) : hd_rate;
    ext_turn = pushback() == 1 || std::fabs(hd_rate - body_hd) > 0.5;
    if (ext_turn) R = hd_rate;
  }
  if (std::fabs(R) > 0.15) { vk_timer += passed; if (vk_timer > vk_timout) vk_timer = vk_timout; }
  else if (std::fabs(R) < 0.15 && vk_timer > 0) { vk_timer -= passed; if (vk_timer < 0) vk_timer = 0; }
  double vk = b2i(vk_timer < vk_timout / 2);
  double temp_out = G(D_bleed_cockpit_temp) * 3 / 4 + oat() / 4;
  double Q = pitch_rate(), thet = ac_pitch(), phi = ac_roll(), head_rate_ga = 0, true_head = true_psi();
  true_psi_prev = true_head;
  if (ext_turn) head_rate_ga = hd_rate;
  else if (thet != 90 && thet != -90) head_rate_ga = (R * std::cos(phi * M_PI / 180) + Q * std::sin(phi * M_PI / 180)) / std::cos(thet * M_PI / 180);
  double w_earth = 360 * std::sin(lat_now * M_PI / 180) / 86164;
  double gs = g_side(), gn = g_nrml(), ga = g_axil();
  double a_side = std::cos(phi * M_PI / 180) * gs * 9.81 + std::sin(phi * M_PI / 180) * gn * 9.81;
  double a_fwd = std::cos(thet * M_PI / 180) * ga * 9.81 + std::sin(thet * M_PI / 180) * gn * 9.81;
  double a_nrm = std::cos(phi * M_PI / 180) * gn * 9.81;
  double km_mag = G(D_tks_course_mk_1);
  if (km_mag < 0) km_mag += 360;
  double corr_speed_max = (0.1 + 3 * G(D_buttons_ovhd_tks_corrr_button)) * vk;
  double earth_rot_corr = 360 * std::sin(G(D_rotary_ovhd_tks_lat_set) * M_PI / 180) / 86164;
  Ga3 r1, r2;
  double ind1 = channel(g1, r1, power_1, heat_work, temp_out, passed, head_rate_ga, w_earth, a_side, a_fwd, a_nrm, rc_1, phi_c_1,
                        G(D_switchers_ovhd_stabil_ga_main), G(D_gyro_mgv_contr_roll), phi, km_mag, source == 1, mode,
                        corr_speed_max, corr_turn, earth_rot_corr);
  double ind2 = channel(g2, r2, power_2, heat_work, temp_out, passed, head_rate_ga, w_earth, a_side, a_fwd, a_nrm, rc_2, phi_c_2,
                        G(D_switchers_ovhd_stabil_ga_reserv), G(D_bkk_pkp_roll_right), phi, km_mag, source == 0, mode,
                        corr_speed_max, corr_turn, earth_rot_corr);
  {
    const bool hold = sy_in(0) > 0.5;
    if (hold != sy_hold) { sy_hold = hold; log("tks: gyro simulation %s (T154_SYNC_GYRO_HOLD)", hold ? "suspended, headings from the sync values" : "resumed"); }
    if (hold && !notLoaded) {
      const int sb = (int)sy_in(5);
      Ga *g[2] = {&g1, &g2};
      Ga3 *r[2] = {&r1, &r2};
      double *ind[2] = {&ind1, &ind2};
      for (int k = 0; k < 2; k++) {
        const bool up = (sb >> k) & 1, lock = (sb >> (k + 2)) & 1;
        const double h = sync_heading(1 + k), h360 = h < 0 ? h + 360 : h;
        g[k]->corr += g[k]->heading - h360; g[k]->heading = h360; *ind[k] = h;
        if (g[k]->corr > 360) g[k]->corr -= 360; else if (g[k]->corr < -360) g[k]->corr += 360;
        if (up && g[k]->rpm_prev < 20000) { g[k]->rpm_prev = 22000; g[k]->angle_prev = 0; g[k]->temp_prev = 25; g[k]->fail_arm_prev = 1; }
        g[k]->block_prev = lock; r[k]->block = lock; r[k]->a = g[k]->angle_prev;
      }
    } else if (!notLoaded) {
      sync_publish(1, power_1 > 0 ? ind1 : G(D_tks_course_ga_1));
      sync_publish(2, power_2 > 0 ? ind2 : G(D_tks_course_ga_2));
      sy_out(5, (r1.rpm > 20000) + 2 * (r2.rpm > 20000) + 4 * (r1.block == 1) + 8 * (r2.block == 1), 0.5);
    }
  }
  if (MASTER) {
    if (power_1 > 0 && !notLoaded) P(D_tks_course_ga_1, ind1);
    if (power_2 > 0 && !notLoaded) P(D_tks_course_ga_2, ind2);
    P(D_tks_vk90, vk);
    P(D_tks_ga1_tilt, b2i(std::fabs(r1.a) > 43));
    P(D_tks_ga2_tilt, b2i(std::fabs(r2.a) > 43));
    P(D_tks_fail_left, b2i(power_1 == 0 || r1.block == 1));
    P(D_tks_fail_right, b2i(power_2 == 0 || r2.block == 1));
  }
  P(D_tks_ga_1_cc, r1.amp);
  P(D_tks_ga_2_cc, r2.amp);
}
}}}
