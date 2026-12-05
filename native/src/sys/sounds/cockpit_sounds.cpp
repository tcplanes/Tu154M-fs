// SND stream: xp154 sounds/cockpit_sounds.lua.
// Ported 1:1 (everything that reaches an L:var): PTS-250 / PO-500 inverters (start / run / stop), AGR-72 and EUP-53 gyro
// spin-up / run-down loops, RV / RN feel-loader motors, gear airflow noise, runway plate thumps, nose-gear unload shake.
// Native in the MSFS package (mode "native", no L:var): wind (inside / outside), rain (cockpit / outside / in flight),
// rolling noise (ground / asphalt) - their gains are not computed. The runway camera shake at the end of this Lua file
// (sim/general/down_slow / up_slow) is owned by the AERO stream (src/sys/aero/camera_shake.cpp) and not repeated here.
// Lua quirk kept: `power` is bool2int(...) and a Lua number is always true, so the RV / RN start tests ignore it
// (only the explicit power == 0 stops use it).
#include "sndlua.h"

namespace t154 {
namespace snd {
namespace ck {
DREF(frame_time, "tu154b2/custom/time/frame_time");
SREF(external_view, "sim/graphics/view/view_is_external");
SREF(vr_outside, "sim/graphics/VR/teleport_on_ground");
DREF(bus27_volt_L, "tu154b2/custom/elec/bus27_volt_left"); DREF(bus27_volt_R, "tu154b2/custom/elec/bus27_volt_right");
DREF(bus36_pts1_work, "tu154b2/custom/elec/bus36_pts1_work");
DREF(emerg_inv115, "tu154b2/custom/switchers/eng/emerg_inv115"); DREF(inv115_fail, "tu154b2/custom/failures/inv115_fail");
SREF(pilot_Z, "sim/aircraft/view/acf_peZ"); SREF(pilot_X, "sim/aircraft/view/acf_peX"); SREF(pilot_Y, "sim/aircraft/view/acf_peY");
DREF(cockpit_door, "tu154b2/custom/anim/cockpit_door");
SREF(pilot_head, "sim/graphics/view/pilots_head_psi");
DREF(bus36_volt_pts250_1, "tu154b2/custom/elec/bus36_volt_pts250_1");
DREF(agr_on, "tu154b2/custom/switchers/ovhd/agr_on"); DREF(agr_fail, "tu154b2/custom/failures/agr_fail");
DREF(eup_on, "tu154b2/custom/switchers/ovhd/eup_on"); SREF(eup_fail, "sim/operation/failures/rel_ss_tsi");
DREF(gear1_deflect, "tu154b2/custom/sc/gear_defl_eff_0"); DREF(gear2_deflect, "tu154b2/custom/sc/gear_defl_eff_1");
DREF(gear3_deflect, "tu154b2/custom/sc/gear_defl_eff_2"); DREF(grnd_spd, "tu154b2/custom/sc/gs_eff");
DREF(control_force_pos, "tu154b2/custom/controls/control_force_pos");
DREF(control_force_pos_rud, "tu154b2/custom/controls/control_force_pos_rud");
SREF(true_airspeed, "sim/flightmodel/position/true_airspeed");
SREF(gear1_deploy, "sim/aircraft/parts/acf_gear_deploy[0]");
SREF(pave, "sim/flightmodel/ground/surface_texture_type");

static int pts_start, pts_run, po_start, po_run, po_stop, agr_L, agr_R, eup_L, eup_R, gear_shk, rv_run, rv_stop, rn_run,
    rn_stop, gear_noise, thump;
static double po_prev, pts_prev, agr_pitch, agr_gain, eup_pitch, eup_gain, gear_1_prev, force_pos_prev, force_pos_rud_prev,
    force_pos_rud_dir, force_stopped, force_rud_stopped, plate_dist, roll_dist;
static const double thump_fade_tbl[][2] = {{-100, 1}, {0, 1}, {35, 1}, {50, 0}, {10000, 0}};

static inline double rad(double d) { return d * 3.14159265358979323846 / 180; }
static void inn_balance(double src_x, double src_z, double x, double z, double cam_hdg, double &L, double &R) {
  double dist = std::sqrt(std::pow(src_x - x, 2) + std::pow(src_z - z, 2));
  if (dist < 1) dist = 1;
  double a = cam_hdg + std::atan2(x - src_x, z - src_z) * 180 / 3.14159265358979323846;
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  L = std::fmin(1, 0.2 / std::pow(dist, 2) + (1 + std::sin(rad(a))));
  R = std::fmin(1, 0.2 / std::pow(dist, 2) + (1 + std::sin(rad(-a))));
}

static void init() {
  pts_start = load("Custom Sounds/new_snds/pts_start.wav"); pts_run = load("Custom Sounds/new_snds/pts_run.wav");
  po_start = load("Custom Sounds/new_snds/po_start.wav"); po_run = load("Custom Sounds/new_snds/po_run.wav");
  po_stop = load("Custom Sounds/new_snds/po_stop.wav");
  agr_L = load("Custom Sounds/new_snds/agr_72_L.wav"); agr_R = load("Custom Sounds/new_snds/agr_72_R.wav");
  eup_L = load("Custom Sounds/new_snds/eup53_L.wav"); eup_R = load("Custom Sounds/new_snds/eup53_R.wav");
  gear_shk = load("Custom Sounds/new_snds/gear_shake.wav");
  rv_run = load("Custom Sounds/new_snds/zagr_rv_run.wav"); rv_stop = load("Custom Sounds/new_snds/zagr_rv_stop.wav");
  rn_run = load("Custom Sounds/new_snds/zagr_rn_run.wav"); rn_stop = load("Custom Sounds/new_snds/zagr_rn_stop.wav");
  gear_noise = load("Custom Sounds/new_snds/gear_noise.wav"); thump = load("Custom Sounds/new_snds/roll_thump.wav");
  for (int h : {agr_L, agr_R, eup_L, eup_R, gear_noise}) { play(h, true); gain(h, 0); }
  gain(gear_shk, 200);
  po_prev = pts_prev = agr_pitch = agr_gain = eup_pitch = eup_gain = 0;
  gear_1_prev = 1; force_pos_prev = force_pos_rud_prev = force_pos_rud_dir = 0;
  force_stopped = force_rud_stopped = 1; plate_dist = 7; roll_dist = 0;
}

static void update() {
  double vL = G(bus27_volt_L), vR = G(bus27_volt_R);
  double power = b2i(vL > 18 || vR > 18);
  double passed = G(frame_time), run = b2i(!sim_paused_held()), external = 0;
  double dist = std::fmax(0, 1 - std::fabs(19.8 + (G(pilot_Z) - 0.6142) + 1.42) / 2);
  double po = G(emerg_inv115) * b2i(vL > 16) * (1 - G(inv115_fail));
  double pts = G(bus36_pts1_work);
  if (!playing(pts_start) && !playing(pts_run) && pts > 0) play(pts_run, true);
  if (pts > pts_prev) play(pts_start);
  if (pts == 0) { stop(pts_start); stop(pts_run); }
  if (!playing(po_start) && !playing(po_run) && po > 0) play(po_run, true);
  if (po > po_prev) { play(po_start); stop(po_run); stop(po_stop); }
  else if (po < po_prev) { stop(po_start); stop(po_run); play(po_stop); }
  po_prev = po; pts_prev = pts;
  if (G(external_view) > 0 || std::fabs(G(pilot_X)) > 1.6 || G(pilot_Y) < -1 || G(vr_outside) == 1) external = 1;
  double z_pos = (G(pilot_Z) - 0.6142) + 1.42, x_pos = G(pilot_X), plt_hdg = G(pilot_head);
  double cpt_door = std::fmin(G(cockpit_door), 0.94) + 0.06;
  double g_in = run * (1 - external);
  gain(pts_run, dist * 75 * 4 * g_in); gain(pts_start, dist * 75 * 4 * g_in);
  gain(po_run, dist * 75 * 6 * g_in); gain(po_start, dist * 75 * 6 * g_in); gain(po_stop, dist * 75 * 6 * g_in);
  double gs = G(grnd_spd);
  bool asph = G(pave) == 3;
  if (external == 0) {
    double d1 = G(gear1_deflect), d2 = G(gear2_deflect), d3 = G(gear3_deflect);
    double def_1 = std::fmin(d1, 0.07) / 0.07, def_2 = std::fmin(d2, 0.1) / 0.1, def_3 = std::fmin(d3, 0.1) / 0.1;
    if (asph) { gain(gear_shk, 100); plate_dist = 15 + 5 * lua_random(); }
    else { gain(gear_shk, 200); plate_dist = 7; }
    // 05/12 user: "constant thumping ... like driving over a taxiway light ... when flying". The MSFS one-shots ignore
    // the computed gain (an L:var bump always plays) and the old test (sum <= 0) let a NaN / stale deflection count as
    // "on the ground", so the plate thump fired every few metres in the air. Now: only with a wheel really compressed
    // (NaN-safe > test) and only while the thump would be audible (gain > 0, below 50 m/s).
    const bool on_wheels = d1 > 0.002 || d2 > 0.002 || d3 > 0.002;
    if (!on_wheels) roll_dist = 0;
    roll_dist += gs * passed;
    double thump_gn = 1000 * (-0.0002222 * gs * gs + 0.01667 * gs) * SND_INTERP(thump_fade_tbl, gs) / (2.5 + 1 * b2i(asph));
    gain(thump, thump_gn); pitch(thump, 1000 * (0.01333 * gs + 0.7));
    if (roll_dist > plate_dist) { roll_dist = 0; if (on_wheels && thump_gn > 1 && gs > 0.5) play(thump); }
    if (gear_1_prev > d1 && d1 == 0 && !playing(gear_shk)) play(gear_shk);
    else if (d1 != 0 && playing(gear_shk)) stop(gear_shk);
    gear_1_prev = d1;
  }
  // AGR-72 gyro
  if (G(bus36_volt_pts250_1) > 30 && G(agr_on) == 1 && G(agr_fail) == 0) {
    if (agr_pitch < 1) agr_pitch += passed * 0.02; else if (agr_pitch > 1) agr_pitch = 1;
    if (agr_gain < 1) agr_gain += passed * 0.05; else if (agr_gain > 1) agr_gain = 1;
  } else {
    if (agr_pitch < 0.25 && agr_gain > 0) agr_gain -= passed * 0.05 / 2;
    if (agr_pitch > 0) agr_pitch -= passed * 0.02 / 2;
    else if (agr_gain < 0) { agr_pitch = 0; agr_gain = 0; }
  }
  double aL, aR;
  inn_balance(-0.29, -21.51, x_pos, z_pos, plt_hdg, aL, aR);
  double dist_agr = std::fmax(-1 * 2.0 / 15 * std::fabs(z_pos + 21.51) + 1, 0);
  if (z_pos > -19) dist_agr *= cpt_door;
  pitch(agr_L, 400 + agr_pitch * 600); pitch(agr_R, 400 + agr_pitch * 600);
  gain(agr_L, 400 * aL * agr_gain * dist_agr * g_in); gain(agr_R, 400 * aR * agr_gain * dist_agr * g_in);
  // EUP-53 turn indicator gyro
  if (vL > 13 && G(eup_on) == 1 && G(eup_fail) < 6) {
    if (eup_pitch < 1) eup_pitch += passed * 0.03; else if (eup_pitch > 1) eup_pitch = 1;
    if (eup_gain < 1) eup_gain += passed * 0.05; else if (eup_gain > 1) eup_gain = 1;
  } else {
    if (eup_pitch < 0.25 && eup_gain > 0) eup_gain -= passed * 0.05 / 2;
    if (eup_pitch > 0) eup_pitch -= passed * 0.02 / 2;
    else if (eup_gain < 0) { eup_pitch = 0; eup_gain = 0; }
  }
  double eL, eR;
  inn_balance(-0.18, -21.51, x_pos, z_pos, plt_hdg, eL, eR);
  double dist_eup = std::fmax(-1 * 2.0 / 15 * std::fabs(z_pos + 21.51) + 1, 0);
  if (z_pos > -19) dist_eup *= cpt_door;
  pitch(eup_L, 400 + eup_pitch * 600); pitch(eup_R, 400 + eup_pitch * 600);
  gain(eup_L, 300 * eL * eup_gain * dist_eup * g_in); gain(eup_R, 300 * eR * eup_gain * dist_eup * g_in);
  // feel loaders
  double dist_zagr = std::fmax(-1 * 2.0 / 10 * std::fabs(z_pos + 21.51 - 0.1) + 1, 0);
  if (z_pos > -19) dist_zagr *= cpt_door;
  gain(rv_run, 1000 * dist_zagr * g_in); gain(rv_stop, 1000 * dist_zagr * g_in);
  gain(rn_run, 800 * dist_zagr * g_in); gain(rn_stop, 800 * dist_zagr * g_in);
  double fp = G(control_force_pos), fr = G(control_force_pos_rud);
  if (fp != force_pos_prev && !playing(rv_run)) { play(rv_run, true); force_stopped = 0; }   // `and power` always true in Lua
  else if ((fp == 1 || fp == 0) && playing(rv_run) && force_stopped == 0) { stop(rv_run); play(rv_stop); force_stopped = 1; }
  force_pos_prev = fp;
  double dr = fr - force_pos_rud_prev;
  if (dr > 0 && force_pos_rud_dir > 0 && power > 0 && !playing(rn_run)) { force_rud_stopped = 0; play(rn_run, true); }
  else if (dr < 0 && force_pos_rud_dir < 0 && power > 0 && !playing(rn_run)) { force_rud_stopped = 0; play(rn_run, true); }
  else if (dr < 0 && force_pos_rud_dir > 0 && power > 0) { force_rud_stopped = 0; play(rn_run, true); }
  else if (dr > 0 && force_pos_rud_dir < 0 && power > 0) { force_rud_stopped = 0; play(rn_run, true); }
  else if ((fr == 1 || fr == 0) && playing(rn_run) && force_rud_stopped == 0) { stop(rn_run); play(rn_stop); force_rud_stopped = 1; }
  if (power == 0 && playing(rn_run)) stop(rn_run);
  if (power == 0 && playing(rv_run)) stop(rv_run);
  force_pos_rud_dir = dr; force_pos_rud_prev = fr;
  // gear airflow noise
  double tas = std::fmax(100, G(true_airspeed) * 3.6);
  gain(gear_noise, (-1e-05 * tas * tas + 0.01 * tas - 0.9) * 1000 * std::fmin(0.2, G(gear1_deploy) / 2) * g_in);
  pitch(gear_noise, (0.001 * tas + 0.6) * 1000);
}
}  // namespace ck

void cockpit_init() { ck::init(); }
void cockpit_update() { ck::update(); }
}  // namespace snd
}  // namespace t154
