// SND stream: xp154 sounds/engines_sound.lua + starter_cutout.lua.
// The engine layers of both files (inn_middle, out_idle / behind / high / mid, N1 layer, blast, starters, reverse,
// shutdown XBBN2SHUT, kvd_start_inn) are MSFS-native engine sounds in the package (EngineSoundPresets /
// EngineSoundTransitions on TURB ENG N1 / N2, contract/sound_samples.csv mode "native"): their xp154 gain / pitch math
// drives nothing in MSFS and is not ported. Ported 1:1: everything that reaches an L:var - the APU loops (cockpit /
// outside), the de-ice air loop and the outside fan rattle - with the gains that switch them on and off (snd.cpp
// publishes a loop while its gain > 1), including the head / door / window channel model and the pause / sound-off mute.
// engine_whine.lua is not a component of xp154 sounds.lua (not loaded in xp154): not ported.
#include "sndlua.h"

namespace t154 {
namespace snd {
namespace eng {
DREF(frame_time, "tu154b2/custom/time/frame_time");
SREF(external_view, "sim/graphics/view/view_is_external");
DREF(apu_n1, "tu154b2/custom/eng/apu_n1");
SREF(cam_HDG, "sim/graphics/view/view_heading"); SREF(cam_X, "sim/graphics/view/view_x");
SREF(cam_Y, "sim/graphics/view/view_y"); SREF(cam_Z, "sim/graphics/view/view_z");
SREF(pilot_X, "sim/aircraft/view/acf_peX"); SREF(pilot_Y, "sim/aircraft/view/acf_peY"); SREF(pilot_Z, "sim/aircraft/view/acf_peZ");
SREF(pilot_head, "sim/graphics/view/pilots_head_psi");
SREF(acf_hdg, "sim/flightmodel/position/psi"); SREF(acf_X, "sim/flightmodel/position/local_x");
SREF(acf_Y, "sim/flightmodel/position/local_y"); SREF(acf_Z, "sim/flightmodel/position/local_z");
DREF(cockpit_window_left, "tu154b2/custom/anim/cockpit_window_left");
DREF(cockpit_window_right, "tu154b2/custom/anim/cockpit_window_right");
DREF(pax_door_1, "tu154b2/custom/anim/pax_door_1"); DREF(pax_door_2, "tu154b2/custom/anim/pax_door_2");
DREF(pax_door_3, "tu154b2/custom/anim/pax_door_3"); DREF(cockpit_door, "tu154b2/custom/anim/cockpit_door");
SREF(main_sound_on, "sim/operation/sound/sound_on");
DREF(snd_knd_1, "tu154b2/custom/engines/knd_1"); DREF(snd_knd_3, "tu154b2/custom/engines/knd_3");
DREF(deice_started, "tu154b2/custom/anim/deice2");
DREF(mil_tech, "sim/custom/t154cfg/hide_mil");
SREF(vr_outside, "sim/graphics/VR/teleport_on_ground");

static int deice_L, deice_R, rattle_L_1, rattle_R_1, rattle_L_3, rattle_R_3, inn_apu_L, inn_apu_R, out_apu_L, out_apu_R;
static const double OUT_APU_TRIM = 1.7, INN_APU_TRIM = 1.4, rattle_level = 1.0;
static const double es_rpm2gain_tbl[][2] = {{0, 0}, {50, 0.7}, {100, 1}, {10000, 1}};
static double cam_hd, acf_hd, cam_x, cam_y, cam_z, acf_x, acf_y, acf_z, deice_coef, cam_dist_last;

static inline double rad(double d) { return d * 3.14159265358979323846 / 180; }
static inline double deg(double r) { return r * 180 / 3.14159265358979323846; }
static void out_balance(double src_x, double src_z, double src_hdg, double src_cone, double fade_deg, double fade_dist, double &L, double &R) {
  double h = rad(acf_hd);
  double x_s = acf_x + src_x * std::cos(h) - src_z * std::sin(h);
  double z_s = acf_z + src_x * std::sin(h) + src_z * std::cos(h);
  double a2s = cam_hd + deg(std::atan2(cam_x - x_s, cam_z - z_s));
  while (a2s > 180) a2s -= 360;
  while (a2s < -180) a2s += 360;
  double a2c = deg(std::atan2(cam_x - x_s, cam_z - z_s)) + acf_hd + src_hdg - 180;
  while (a2c > 180) a2c -= 360;
  while (a2c < -180) a2c += 360;
  double dist = std::sqrt(std::pow(x_s - cam_x, 2) + std::pow(z_s - cam_z, 2) + std::pow(cam_y - acf_y, 2));
  if (dist < 1) dist = 1;
  double dc = fade_dist / std::pow(dist, 1.6);
  if (dc > 1.5) dc = 1.5;
  double cone = std::fabs(a2c);
  while (cone > 180) cone -= 360;
  double cc = 1;
  if (cone > src_cone) cc = std::fmax(1 - (cone - src_cone) / fade_deg, 0);
  if (cc > 1) cc = 1;
  L = (0.05 + (1 + std::sin(rad(a2s))) * 0.7) * dc * cc;
  R = (0.05 + (1 + std::sin(rad(-a2s))) * 0.7) * dc * cc;
  if (L > 1) L = 1;
  if (R > 1) R = 1;
}
static void inn_balance(double cam_hdg, double dist, double &L, double &R) {
  L = 0.4 + (1 + std::sin(rad(cam_hdg))) * 0.7 * 0.6 + (1 - dist / 20);
  R = 0.4 + (1 + std::sin(rad(-cam_hdg))) * 0.7 * 0.6 + (1 - dist / 20);
}
static void inn_balance2(double src_x, double src_z, double x, double z, double cam_hdg, double &L, double &R) {
  double dist = std::sqrt(std::pow(src_x - x, 2) + std::pow(src_z - z, 2));
  if (dist < 1) dist = 1;
  double a = cam_hdg + deg(std::atan2(x - src_x, z - src_z));
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  L = 0.8 / std::pow(dist, 2) + (1 + std::sin(rad(a)));
  R = 0.8 / std::pow(dist, 2) + (1 + std::sin(rad(-a)));
  if (L > 1) L = 1;
  if (R > 1) R = 1;
}

static void init() {
  deice_L = load("Custom Sounds/new_snds/deice_out_L.wav"); deice_R = load("Custom Sounds/new_snds/deice_out_R.wav");
  rattle_L_1 = load("Custom Sounds/engines/fan_rattle_L.wav"); rattle_R_1 = load("Custom Sounds/engines/fan_rattle_R.wav");
  rattle_L_3 = load("Custom Sounds/engines/fan_rattle_L.wav"); rattle_R_3 = load("Custom Sounds/engines/fan_rattle_R.wav");
  inn_apu_L = load("Custom Sounds/engines/inn_apu_left.wav"); inn_apu_R = load("Custom Sounds/engines/inn_apu_right.wav");
  out_apu_L = load("Custom Sounds/engines/out_apu_left.wav"); out_apu_R = load("Custom Sounds/engines/out_apu_right.wav");
  for (int h : {rattle_L_1, rattle_R_1, rattle_L_3, rattle_R_3, inn_apu_L, inn_apu_R, out_apu_L, out_apu_R}) { play(h, true); gain(h, 0); }
  cam_hd = G(cam_HDG); acf_hd = G(acf_hdg); cam_x = G(cam_X); cam_y = G(cam_Y); cam_z = G(cam_Z);
  acf_x = G(acf_X); acf_y = G(acf_Y); acf_z = G(acf_Z);
  deice_coef = 0; cam_dist_last = 0;
}

static void update() {
  double external = 0;
  if (G(deice_started) > 0 && G(deice_started) < 1.1) deice_coef = G(deice_started);
  if (G(external_view) > 0 || std::fabs(G(pilot_X)) > 1.6 || G(pilot_Y) < -0.55 || G(vr_outside) == 1) external = 1;
  double passed = G(frame_time), main_vol = 1;
  double apu_rpm = G(apu_n1), cpt_door2 = G(cockpit_door);
  cam_hd = G(cam_HDG); acf_hd = G(acf_hdg); cam_x = G(cam_X); cam_y = G(cam_Y); cam_z = G(cam_Z);
  acf_x = G(acf_X); acf_y = G(acf_Y); acf_z = G(acf_Z);
  double apu_snd_pitch = 1100 * std::pow(std::fabs(apu_rpm * 0.01), 0.2);
  double cam_dist = std::sqrt(std::pow(acf_x - cam_x, 2) + std::pow(acf_z - cam_z, 2) + std::pow(cam_y - acf_y, 2));
  double cam_spd = passed > 0 ? -(cam_dist - cam_dist_last) / passed : 0;
  cam_dist_last = cam_dist;
  double dopp = clampd(cam_spd * 0.8, -200, 300);
  pitch(inn_apu_L, apu_snd_pitch); pitch(inn_apu_R, apu_snd_pitch);
  pitch(out_apu_L, apu_snd_pitch + dopp); pitch(out_apu_R, apu_snd_pitch + dopp);
  double rpm_gain_apu = SND_INTERP(es_rpm2gain_tbl, apu_rpm);

  if (G(mil_tech) > 0) {
    if (G(deice_started) > 0.1 && !playing(deice_L)) { play(deice_L); play(deice_R); }
    else if (G(deice_started) == 0) { stop(deice_L); stop(deice_R); }
  } else { stop(deice_L); stop(deice_R); }

  if (external == 0) {   // internal
    double z_pos = (G(pilot_Z) - 0.6142) + 1.42, x_pos = G(pilot_X), hdg = G(pilot_head);
    double dw = std::fmax(-1 * 0.4 / 10 * std::fabs(z_pos + 21.2) + 1, 0);
    double dd1 = std::fmax(-1 * 0.4 / 10 * std::fabs(z_pos + 17.62) + 1, 0);
    double dd2 = std::fmax(-1 * 0.4 / 10 * std::fabs(z_pos + 8.12) + 1, 0);
    double dd3 = std::fmax(-1 * 0.4 / 10 * std::fabs(z_pos + 6.57) + 1, 0);
    double cL, cR, w1L, w1R, w2L, w2R, d1L, d1R, d2L, d2R, d3L, d3R;
    inn_balance2(0, -21.2, x_pos, z_pos, hdg, cL, cR);
    inn_balance2(-0.7, -21.2, x_pos, z_pos, hdg, w1L, w1R);
    inn_balance2(0.7, -21.2, x_pos, z_pos, hdg, w2L, w2R);
    inn_balance2(-1.87, -17.62, x_pos, z_pos, hdg, d1L, d1R);
    inn_balance2(-1.98, -6.57, x_pos, z_pos, hdg, d2L, d2R);
    inn_balance2(1.95, -8.12, x_pos, z_pos, hdg, d3L, d3R);
    double cpt_door = std::fmin(G(cockpit_door), 0.94) + 0.06;
    double cab_t = std::fmax(0, std::fmin(1, (z_pos - -18.8) / 1.0));
    double wl = G(cockpit_window_left), wr = G(cockpit_window_right), p1 = G(pax_door_1), p2 = G(pax_door_2), p3 = G(pax_door_3);
    auto chan = [&](double c, double w1, double w2, double e1, double e2, double e3) {
      double ch = std::fmax(std::fmax(std::fmax(wl * 0.7 * dw * w1, wr * dw * 0.7 * w2), std::fmax(p1 * cpt_door * 0.8 * dd1 * e1, p2 * cpt_door * 1.1 * dd2 * e2)), p3 * cpt_door * 1 * dd3 * e3);
      if (cab_t > 0) {
        double cab = std::fmax(std::fmax(std::fmax(std::fmax(-0.0003571 * z_pos + 0.003214, 0) * c, wl * 0.7 * dw * cpt_door * w1),
                                         std::fmax(wr * dw * cpt_door * 0.7 * w2, p1 * 0.8 * dd1 * e1)), std::fmax(p2 * 1.1 * dd2 * e2, p3 * 1 * dd3 * e3));
        ch = ch * (1 - cab_t) + cab_t * cab;
      }
      return ch;
    };
    double chL = chan(cL, w1L, w2L, d1L, d2L, d3L), chR = chan(cR, w1R, w2R, d1R, d2R, d3R);
    double dist = -(G(pilot_Z) - 0.6142) - 1.42 + 9;
    double cockpit_dr = std::fmax(cab_t, cpt_door2);
    double inn_gain = 400;
    gain(deice_L, chL * main_vol * 0.5 * deice_coef); gain(deice_R, chR * main_vol * 0.5 * deice_coef);
    gain(rattle_L_1, 0); gain(rattle_R_1, 0); gain(rattle_L_3, 0); gain(rattle_R_3, 0);
    gain(out_apu_L, chL * inn_gain * main_vol * rpm_gain_apu / 2 * OUT_APU_TRIM);
    gain(out_apu_R, chR * inn_gain * main_vol * rpm_gain_apu / 2 * OUT_APU_TRIM);
    double view_head = acf_hd - cam_hd;
    while (view_head > 180) view_head -= 360;
    while (view_head < -180) view_head += 360;
    double bL, bR;
    inn_balance(view_head, dist, bL, bR);
    gain(inn_apu_L, 680 * bL * rpm_gain_apu * main_vol * (0.75 + 0.75 * cockpit_dr) * INN_APU_TRIM);
    gain(inn_apu_R, 680 * bR * rpm_gain_apu * main_vol * (0.75 + 0.75 * cockpit_dr) * INN_APU_TRIM);
  } else {   // external view
    double cd = std::sqrt(std::pow(cam_x - acf_x, 2) + std::pow(cam_y - acf_y, 2) + std::pow(cam_z - acf_z, 2));
    if (cd < 1) cd = 1;
    double dist_coef = 300 / std::pow(cd, 1.7);
    if (dist_coef > 1) dist_coef = 1;
    gain(inn_apu_L, 0); gain(inn_apu_R, 0);
    double aL, aR, r1L, r1R, r3L, r3R;
    out_balance(0, 15, 180, 120, 100, 100, aL, aR);
    out_balance(-3.34, 5, 0, 30, 120, 10, r1L, r1R);
    double rn1 = std::fabs(G(snd_knd_1));
    double gn1 = 1000 * 0.2 * std::exp(-std::pow((rn1 - 0.5) / 0.2543, 2)) * 2 * std::fmin(rn1 / 0.05, 1) * rattle_level * main_vol;
    gain(rattle_L_1, r1L * gn1); gain(rattle_R_1, r1R * gn1);
    double rp1 = std::fmin(1000 * (0.9747 * rn1 + 0.381), 2000);
    pitch(rattle_L_1, rp1); pitch(rattle_R_1, rp1);
    out_balance(3.34, 5, 0, 30, 120, 10, r3L, r3R);
    double rn3 = std::fabs(G(snd_knd_3));
    double gn3 = 1000 * 0.2 * std::exp(-std::pow((rn3 - 0.5) / 0.2543, 2)) * 2 * std::fmin(rn3 / 0.05, 1) * rattle_level * main_vol;
    gain(rattle_L_3, r3L * gn3); gain(rattle_R_3, r3R * gn3);
    double rp3 = std::fmin(1000 * (0.9747 * rn3 + 0.381), 2000);
    pitch(rattle_L_3, rp3); pitch(rattle_R_3, rp3);
    gain(out_apu_L, 1000 * aL * rpm_gain_apu * main_vol * OUT_APU_TRIM);
    gain(out_apu_R, 1000 * aR * rpm_gain_apu * main_vol * OUT_APU_TRIM);
    gain(deice_L, 200 * main_vol * dist_coef * deice_coef); gain(deice_R, 200 * main_vol * dist_coef * deice_coef);
  }
  if (sim_paused_held() || G(main_sound_on) == 0) {
    for (int h : {deice_L, deice_R, rattle_L_1, rattle_R_1, rattle_L_3, rattle_R_3, inn_apu_L, inn_apu_R, out_apu_L, out_apu_R}) gain(h, 0);
  }
}
}  // namespace eng

void engines_init() { eng::init(); }
void engines_update() { eng::update(); }
// starter_cutout.lua: kvd_start_inn loops (native) and out_starter_cutout one-shots (never played: their triggers are
// commented out in xp154) - nothing reaches an L:var; KVD_* globals are used by no other xp154 module.
void starter_cutout_init() {}
void starter_cutout_update() {}

}  // namespace snd
}  // namespace t154
