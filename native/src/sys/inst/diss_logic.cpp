// Tu-154M native, INST: port of xp154 main_panel/diss/diss_logic.lua (DISS-013 doppler: 3 beams, ground speed, drift).
// sasl.probeTerrain has no MSFS WASM equivalent: probe() models a flat ground plane under the aircraft
// (y - y_agl, normal up, dry). Request INST-2 asks CORE for a terrain / water probe.
#include "inst.h"
namespace t154 { namespace inst { namespace diss_logic {
static const double B = 90 - 64, gamma_ = 35;
static double g_spd, slip_angle, warmup_timer, g_spd_prev, slip_angle_prev, check_timer, angle[3], water[3];
static bool beam_fail[3];
static double beam[3][3];
static const SimRef vel_x = XP("sim/flightmodel/position/local_vx"), vel_y = XP("sim/flightmodel/position/local_vy"),
  vel_z = XP("sim/flightmodel/position/local_vz"), ac_x = XP("sim/flightmodel/position/local_x"),
  ac_y = XP("sim/flightmodel/position/local_y"), ac_z = XP("sim/flightmodel/position/local_z"),
  agl = XP("sim/flightmodel2/position/y_agl"), wave_amplitude = XP("sim/weather/aircraft/wave_amplitude"),
  ac_pitch = XP("sim/flightmodel2/position/true_theta"), ac_roll = XP("sim/flightmodel2/position/true_phi"),
  psi_true = XP("sim/flightmodel2/position/true_psi");
static inline double rad(double d) { return d * M_PI / 180; }
static void mm(double &u, double &v, double &w, double m11, double m12, double m13, double m21, double m22, double m23,
               double m31, double m32, double m33) {
  double a = u * m11 + v * m12 + w * m13, b = u * m21 + v * m22 + w * m23, c = u * m31 + v * m32 + w * m33;
  u = a; v = b; w = c;
}
static void rotate(double &u, double &v, double &w, double phi, double theta, double psi) {
  mm(u, v, w, std::cos(rad(phi)), -std::sin(rad(phi)), 0, std::sin(rad(phi)), std::cos(rad(phi)), 0, 0, 0, 1);
  mm(u, v, w, 1, 0, 0, 0, std::cos(rad(theta)), -std::sin(rad(theta)), 0, std::sin(rad(theta)), std::cos(rad(theta)));
  mm(u, v, w, std::cos(rad(psi)), 0, std::sin(rad(psi)), 0, 1, 0, -std::sin(rad(psi)), 0, std::cos(rad(psi)));
}
struct Probe { bool hit; double x, y, z, nx, ny, nz, wet; };
static Probe probe(double x, double y, double z, double gy) { return {true, x, gy, z, 0, 1, 0, 0}; }
static void beam_intersect(double x, double y, double z, double u, double v, double w, double gy, double &ang, double &wat) {
  double d_max = std::fabs(y / v);
  double x_new = x + u * d_max, z_new = z + w * d_max;
  double L = std::sqrt(std::pow(u * d_max, 2) + std::pow(w * d_max, 2));
  double tgt = 0, L_gnd = 0, dy = 0, ag = 0, d_add = d_max / 30, d_scan = d_max / 3, water = 0;
  if (L != 0) tgt = std::atan(y / L) * 180 / M_PI;
  Probe p = probe(x_new, y, z_new, gy);
  if (p.hit) {
    water = p.wet;
    L_gnd = std::sqrt(std::pow(p.x - x, 2) + std::pow(p.z - z, 2));
    dy = y - p.y;
    if (L_gnd != 0) ag = std::atan(dy / L_gnd) * 180 / M_PI;
  }
  while (ag < tgt && L_gnd > 0 && d_scan < d_max) {
    d_scan += d_add;
    x_new = x + u * d_scan; z_new = z + w * d_scan;
    p = probe(x_new, y, z_new, gy);
    if (p.hit) {
      water = p.wet;
      L_gnd = std::sqrt(std::pow(p.x - x, 2) + std::pow(p.z - z, 2));
      if (L_gnd != 0) ag = std::atan(dy / L_gnd) * 180 / M_PI;
    }
  }
  ang = p.hit ? std::acos((-u * p.nx + -v * p.ny + -w * p.nz)) * 180 / M_PI : 0;
  wat = water;
}
void init() {
  g_spd = slip_angle = warmup_timer = g_spd_prev = slip_angle_prev = check_timer = 0;
  for (int i = 0; i < 3; i++) { angle[i] = water[i] = 0; beam_fail[i] = false; }
  double psis[3] = {-gamma_, -(180 - gamma_), -(180 + gamma_)};
  for (int i = 0; i < 3; i++) { beam[i][0] = 0; beam[i][1] = 0; beam[i][2] = -1; rotate(beam[i][0], beam[i][1], beam[i][2], 0, -(90 - B), psis[i]); }
}
void update() {
  double passed = dt();
  double x = ac_x(), y = ac_y(), z = ac_z(), pitch = ac_pitch(), roll = ac_roll(), yaw = psi_true();
  double gy = y - agl();
  double vx = vel_x(), vy = vel_y(), vz = vel_z();
  double r[3][3];
  for (int i = 0; i < 3; i++) { r[i][0] = beam[i][0]; r[i][1] = beam[i][1]; r[i][2] = beam[i][2]; rotate(r[i][0], r[i][1], r[i][2], -roll, pitch, -yaw); }
  double water_sw = 1 - G(D_switchers_ovhd_diss_mode);
  double dopp[3];
  for (int i = 0; i < 3; i++) dopp[i] = (r[i][0] * vx + r[i][1] * vy + r[i][2] * vz) * (1 - 0.05 * water[i] + 0.05 * water_sw);
  const double cB = std::cos((90 - B) * M_PI / 180), cg = std::cos(gamma_ * M_PI / 180), sg = std::sin(gamma_ * M_PI / 180);
  check_timer += passed;
  if (check_timer > 0.3) {
    for (int i = 0; i < 3; i++) beam_intersect(x, y, z, r[i][0], r[i][1], r[i][2], gy, angle[i], water[i]);
    double speed = std::sqrt(std::pow(0.5 * (dopp[1] - dopp[0]) / cB / cg, 2) + std::pow(0.5 * (dopp[2] - dopp[1]) / cB / sg, 2));
    double wave = wave_amplitude();
    const double lim[3] = {45.5, 45, 44.5};
    for (int i = 0; i < 3; i++)
      beam_fail[i] = angle[i] > lim[i] - rnd_int(0, 2 * (1 - wave) * water[i]) || (water[i] == 1 && wave < 0.1) ||
                     std::fabs(dopp[i]) < 10 || speed < 180 / 3.6;
    check_timer = 0;
  }
  bool power = G(D_switchers_ovhd_diss_on) == 1 && G(D_elec_bus27_volt_left) > 13 && G(D_elec_bus36_volt_left) > 30 && G(D_elec_bus115_1_volt) > 100;
  PB(D_nvu_diss_cc, power);
  bool fail = G(D_failures_diss_fail) == 1;
  bool warmup = warmup_timer > 180;
  if (power) { if (warmup_timer < 300) warmup_timer = warmup_timer + passed + rnd_int(0.01, 0.1); }
  else if (warmup_timer > 0) warmup_timer -= passed / 5;
  int mode = 0;
  double nvu_mode = G(D_switchers_ovhd_nvu_calc_set);
  if (power && warmup && fail) mode = 2;
  else if (power && warmup && nvu_mode == 1 && !(beam_fail[0] || beam_fail[1] || beam_fail[2])) mode = 1;
  else if (power && warmup && nvu_mode != -1) mode = 2;
  else if (power && warmup && nvu_mode == -1) mode = 3;
  else if (!power) { g_spd_prev = 0; slip_angle_prev = 0; }
  if (mode == 1 || mode == 3) {
    if (mode == 3) { dopp[0] = 70; dopp[1] = -70.2; dopp[2] = -69.8; }
    double Wz = 0.5 * (dopp[1] - dopp[0]) / cB / cg, Wx = 0.5 * (dopp[2] - dopp[1]) / cB / sg;
    slip_angle = std::atan(Wx / Wz) * 180 / M_PI;
    g_spd = std::sqrt(Wz * Wz + Wx * Wx);
    g_spd_prev = g_spd; slip_angle_prev = slip_angle;
  } else if (mode == 2) { g_spd = g_spd_prev; slip_angle = slip_angle_prev; }
  if (G(D_tu154b2_crew_ismaster) != 1) { P(D_nvu_diss_slip_angle, slip_angle); P(D_nvu_diss_groundspeed, g_spd * 3.6); P(D_nvu_diss_mode, mode); }
}
}}}
