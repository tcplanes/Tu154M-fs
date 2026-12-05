// SND stream: xp154 sounds/cabin_sounds2.lua, ported 1:1: windscreen wipers (fast / slow / motor / park), pilot seat and
// armrest motion, FE armrest, cockpit door open / close (direction from custom_slider_on[7]), FE table.
#include "sndlua.h"

namespace t154 {
namespace snd {
namespace cab2 {
DREF(frame_time, "tu154b2/custom/time/frame_time");
DREF(bus36_volt_L, "tu154b2/custom/elec/bus36_volt_left"); DREF(bus36_volt_R, "tu154b2/custom/elec/bus36_volt_right");
DREF(wiper_swtch_left, "tu154b2/custom/switchers/wiper_left"); DREF(wiper_swtch_right, "tu154b2/custom/switchers/wiper_right");
DREF(seat1, "sim/custom/other/left_seat_move"); DREF(seat2, "sim/custom/other/right_seat_move");
SREF(arm1, "sim/flightmodel2/misc/custom_slider_ratio[10]"); SREF(arm2, "sim/flightmodel2/misc/custom_slider_ratio[11]");
DREF(arm3, "sim/custom/anim/rise_chair_arm_eng");
DREF(cockpit_door, "tu154b2/custom/anim/cockpit_door");
SREF(slider_8, "sim/cockpit2/switches/custom_slider_on[7]");
DREF(table_move, "sim/custom/eng_table_move");
SREF(pilot_Z, "sim/aircraft/view/acf_peZ"); SREF(pilot_X, "sim/aircraft/view/acf_peX");
SREF(pilot_head, "sim/graphics/view/pilots_head_psi");

static const double seat_L_x = -0.490728, seat_L_z = -22.561953, seat_R_x = 0.490728, seat_R_z = -22.561953,
    seat_FE_x = 0.102207, seat_FE_z = -21.221266, wiper_L_x = -0.5593857, wiper_L_z = -23.334754, wiper_R_x = 0.5593857,
    wiper_R_z = -23.334754, door_x = 0.16225632, door_z = -20.738304, dist_gain = 5;
struct Wiper { LR fst, sl, eng, off; double vol; double x, z; double sw; };
static Wiper W[2];
static LR seatS[2], armS[3], door_open, door_close, table_s;
static double seat_last[2], arm_last[3], table_move_last;
static double x_pos, z_pos, plt_hdg;

static void inn_balance(double src_x, double src_z, double cam_hdg, double &L, double &R) {
  double dist = std::sqrt(std::pow(src_x - x_pos, 2) + std::pow(src_z - z_pos, 2));
  if (dist < 1) dist = 1;
  double a = cam_hdg + std::atan2(x_pos - src_x, z_pos - src_z) * 180 / 3.14159265358979323846;
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  double r = a * 3.14159265358979323846 / 180;
  L = std::fmin(1, 0.2 / std::pow(dist, 2) + (1 + std::sin(r)));
  R = std::fmin(1, 0.2 / std::pow(dist, 2) + (1 + std::sin(-r)));
}
// xp154 distance attenuation: min(1, 1 / |head - (sx, sz)| / dist_gain), 1 when the head z equals the source z
static double dist_att(double sx, double sz) {
  if (z_pos - sz == 0) return 1;
  return std::fmin(1, 1 / std::sqrt(std::pow(z_pos - sz, 2) + std::pow(x_pos - sx, 2)) / dist_gain);
}
static void set_gain(const LR &s, double gL, double gR) { gain(s.L, gL); gain(s.R, gR); }
static void play2(const LR &s) { play(s.L); play(s.R); }

static void init() {
  for (int i = 0; i < 2; i++) {
    W[i].fst = loadLR("Custom Sounds/new_snds/wiper_fast"); W[i].sl = loadLR("Custom Sounds/new_snds/wiper_slow");
    W[i].eng = loadLR("Custom Sounds/new_snds/wiper_eng"); W[i].off = loadLR("Custom Sounds/new_snds/wiper_off");
    W[i].vol = 0;
    seatS[i] = loadLR("Custom Sounds/new_snds/seat_move");
    seat_last[i] = 0;
  }
  W[0].x = wiper_L_x; W[0].z = wiper_L_z; W[1].x = wiper_R_x; W[1].z = wiper_R_z;
  for (int i = 0; i < 3; i++) { armS[i] = loadLR("Custom Sounds/new_snds/arm"); arm_last[i] = 0; }
  door_open = loadLR("Custom Sounds/new_snds/door_open"); door_close = loadLR("Custom Sounds/new_snds/door_close");
  table_s = loadLR("Custom Sounds/new_snds/table");
  table_move_last = 0;
}

static void update() {
  double passed = G(frame_time);
  z_pos = G(pilot_Z) - 0.6142; x_pos = G(pilot_X); plt_hdg = G(pilot_head);
  bool power_36 = G(bus36_volt_L) > 15 || G(bus36_volt_R) > 15;
  W[0].sw = G(wiper_swtch_left); W[1].sw = G(wiper_swtch_right);
  for (int i = 0; i < 2; i++) {   // fast / slow strokes (left wiper first, then right, as in xp154)
    Wiper &w = W[i];
    double gL, gR;
    inn_balance(w.x, w.z, plt_hdg, gL, gR);
    double d = dist_att(w.x, w.z);
    if (power_36 && (w.sw == 1 || w.sw == -1)) {
      const LR &s = w.sw == 1 ? w.fst : w.sl;
      set_gain(s, gL * 700 * d, gR * 700 * d);
      if (!playing(s.L)) play2(s);
    } else { stop(w.fst.L); stop(w.sl.L); stop(w.fst.R); stop(w.sl.R); }
  }
  for (int i = 0; i < 2; i++) {   // motor run-up / park
    Wiper &w = W[i];
    double gL, gR;
    inn_balance(w.x, w.z, plt_hdg, gL, gR);
    double d = dist_att(w.x, w.z);
    gL *= 700 * d; gR *= 700 * d;
    set_gain(w.eng, gL * w.vol, gR * w.vol);
    if (power_36 && std::fabs(w.sw) > 0) {
      if (!playing(w.eng.L)) play2(w.eng);
      if (w.vol < 1) w.vol += 3 * passed;
    } else if (w.vol > 0) {
      w.vol -= 3 * passed;
      set_gain(w.off, gL * w.vol, gR * w.vol);
      if (!playing(w.off.L)) play2(w.off);
    } else { w.vol = 0; stop(w.eng.L); stop(w.off.L); stop(w.eng.R); stop(w.off.R); }
  }
  // pilot seats
  const double sx[2] = {seat_L_x, seat_R_x}, sz[2] = {seat_L_z, seat_R_z};
  double seat[2] = {G(seat1), G(seat2)};
  for (int i = 0; i < 2; i++) {
    if (seat[i] != seat_last[i]) {
      double aL, aR, bL, bR;
      inn_balance(sx[i] - 0.2, sz[i], plt_hdg, aL, aR);
      inn_balance(sx[i] + 0.2, sz[i], plt_hdg, bL, bR);
      double d = dist_att(sx[i], sz[i]);
      set_gain(seatS[i], std::fmax(aL, bL) * 700 * d, std::fmax(aR, bR) * 700 * d);
      if (!playing(seatS[i].L)) play2(seatS[i]);
    }
    seat_last[i] = seat[i];
  }
  // armrests
  double arm[2] = {G(arm1), G(arm2)};
  for (int i = 0; i < 2; i++) {
    if (arm[i] > 0 && arm[i] < 1) {
      double aL, aR, bL, bR;
      inn_balance(sx[i] - 0.2, sz[i], plt_hdg, aL, aR);
      inn_balance(sx[i] + 0.2, sz[i], plt_hdg, bL, bR);
      double d = dist_att(sx[i], sz[i]);
      set_gain(armS[i], std::fmax(aL, bL) * 700 * d, std::fmax(aR, bR) * 700 * d);
      if (std::fabs(arm[i] - arm_last[i]) > 0.2 && !playing(armS[i].L)) play2(armS[i]);
      arm_last[i] = arm[i];
    }
  }
  double arm_M = G(arm3);
  if (arm_M > 0 && arm_M < 0.6) {
    double gL, gR;
    inn_balance(seat_FE_x, seat_FE_z + 0.1, plt_hdg, gL, gR);
    double d = dist_att(seat_FE_x, seat_FE_z);
    set_gain(armS[2], gL * 700 * d, gR * 700 * d);
    if (arm_last[2] != arm_M && !playing(armS[2].L)) play2(armS[2]);
    arm_last[2] = arm_M;
  }
  // cockpit door
  double door_butt = G(slider_8), door_anim = G(cockpit_door);
  if (door_anim > 0 && door_anim < 1) {
    double gL, gR;
    inn_balance(door_x, door_z, plt_hdg, gL, gR);
    double d = dist_att(door_x, door_z);
    set_gain(door_open, gL * 800 * d, gR * 800 * d); set_gain(door_close, gL * 800 * d, gR * 800 * d);
    if (door_anim >= 0.01 && door_anim <= 0.3) {
      const LR &s = door_butt == 1 ? door_open : door_close;
      if (!playing(s.L)) play2(s);
    }
  }
  // FE table (xp154 distance term uses x_pos - seat_FE_x + 0.3)
  double tm = G(table_move);
  if (tm > 0 && tm < 1) {
    double gL, gR;
    inn_balance(seat_FE_x + 0.3, seat_FE_z, plt_hdg, gL, gR);
    double d = 1;
    if (z_pos - seat_FE_z != 0) d = std::fmin(1, 1 / std::sqrt(std::pow(z_pos - seat_FE_z, 2) + std::pow(x_pos - seat_FE_x + 0.3, 2)) / dist_gain);
    set_gain(table_s, gL * 800 * d, gR * 800 * d);
    if (std::fabs(tm - table_move_last) > 0.2 && !playing(table_s.L)) play2(table_s);
    table_move_last = tm;
  }
}
}  // namespace cab2

void cabin2_init() { cab2::init(); }
void cabin2_update() { cab2::update(); }
}  // namespace snd
}  // namespace t154
