// Tu-154M native, INST: port of xp154 main_panel/vbe_altimeter/vbe_altimeter.lua update() (VBE-SVS electronic
// altimeters, left + right instance). Drawing state for GFX in inst_display.h; alarm sample triggers for SND.
#include "inst.h"
#include "inst_display.h"
namespace t154 { namespace inst { namespace vbe {

struct Ids {
  int num; SimRef static_fail; D alt_mtr, pressure, brt_knob, press_knob, fl_knob, vbe_mode, flightlevel, mode_button,
    bus27, vbe_on, vbe_std; SimRef fail;
};
static const Ids kIds[2] = {
  {0, "sim/operation/failures/rel_static", D_gauges_alt_vbe_alt_left, D_gauges_alt_vbe_press_left, D_gauges_alt_vbe_brt_left,
   D_gauges_alt_vbe_press_knob_left, D_gauges_alt_vbe_fl_knob_left, D_gauges_alt_vbe_mode_left, D_gauges_alt_vbe_flightlevel_left,
   D_gauges_alt_vbe_mode_but_left, D_elec_bus27_volt_left, D_switchers_ovhd_vbe_1_on, D_gauges_alt_vbe_std_left,
   "sim/operation/failures/rel_ss_alt"},
  {1, "sim/operation/failures/rel_static2", D_gauges_alt_vbe_alt_right, D_gauges_alt_vbe_press_right, D_gauges_alt_vbe_brt_right,
   D_gauges_alt_vbe_press_knob_right, D_gauges_alt_vbe_fl_knob_right, D_gauges_alt_vbe_mode_right, D_gauges_alt_vbe_flightlevel_right,
   D_gauges_alt_vbe_mode_but_right, D_elec_bus27_volt_right, D_switchers_ovhd_vbe_2_on, D_gauges_alt_vbe_std_right,
   "sim/operation/failures/rel_cop_alt"},
};
struct St {
  VbeDisplay d;
  double mod_but_last, press_knob_last, fl_knob_last, flight_level, altitude_ft, altitude_mtr, altitude_msl, border_blink_timer;
  int mode_last;
};
static St st[2];
static const SimRef temp = XP("sim/weather/aircraft/temperature_ambient_deg_c"), ext = XP("sim/graphics/view/view_is_external"),
  p_amb = XP("sim/weather/aircraft/barometer_current_pas"),
  qnh_set = XP("sim/cockpit2/gauges/actuators/barometer_setting_in_hg_pilot");

void init() {
  for (int i = 0; i < 2; i++) {
    const Ids &I = kIds[i]; St &s = st[i];
    s = St{};
    s.d.power = true; s.d.mode = (int)G(I.vbe_mode); s.d.brightness = 0.5; s.mod_but_last = 0;
    s.d.press = G(I.pressure); s.press_knob_last = G(I.press_knob); s.fl_knob_last = G(I.fl_knob);
    s.d.flight_level_show = 0; s.flight_level = 0; s.d.show_border = true;
    s.d.altitude_100 = 250; s.d.altitude_1000 = 15; s.d.minus_10 = true;
    s.d.border_mode = 0; s.mode_last = 0;
  }
}

static double wrapk(double k) { while (k > 11) k -= 10; while (k < -1) k += 10; return k; }

static void upd(const Ids &I, St &s) {
  VbeDisplay &d = s.d;
  bool MASTER = G(D_tu154b2_crew_ismaster) != 1;
  double passed = dt();
  int num = I.num;
  d.power = G(I.bus27) > 13 && G(I.vbe_on) == 1 && sim(I.fail) < 6;
  if (!d.power) { d.brightness = 0; P(I.pressure, 1013); P(I.vbe_mode, 0); d.self_test_timer = 0; s.flight_level = 0; }
  else d.brightness = std::pow(G(I.brt_knob), 0.8);
  double mod_but = G(I.mode_button);
  d.mode = (int)G(I.vbe_mode);
  if (MASTER) {
    if (mod_but != s.mod_but_last && mod_but == 1) d.mode = 1 - d.mode;
    s.mod_but_last = mod_but;
    P(I.vbe_mode, d.mode);
  }
  double pk = wrapk(G(I.press_knob));
  P(I.press_knob, pk);
  d.press = G(I.pressure);
  if (MASTER) {
    double diff = pk - s.press_knob_last;
    s.press_knob_last = pk;
    if (d.power && std::fabs(diff) < 5) d.press += diff;
    d.press = clampv(d.press, 700, 1080);
    if (G(I.vbe_std) == 1) d.press = 1013;
    P(I.pressure, d.press);
  }
  s.flight_level = G(I.flightlevel);
  if (MASTER) {
    double fk = wrapk(G(I.fl_knob));
    P(I.fl_knob, fk);
    double diff = fk - s.fl_knob_last;
    s.fl_knob_last = fk;
    if (d.power && std::fabs(diff) < 5) s.flight_level += d.mode == 0 ? diff * 100 : diff * 30.4799990246;
    s.flight_level = clampv(s.flight_level, 0, 13000);
    P(I.flightlevel, s.flight_level);
    d.flight_level_show = d.mode == 0 ? s.flight_level : std::floor(s.flight_level * 3.28084 / 100 + 0.5) * 100;
    bool staticFail = sim(I.static_fail) == 6 || G(D_anim_sensors_caps) == 1;
    if (d.power && !staticFail) {
      double t = temp(), p_s = G(D_svs_p_s_smoothed);
      if (G(D_simc_t154cfg_ppd_icing) == 0 && G(D_simc_b2_kontur_90th) != 0) {
        // xp154: qnh_set(_2).put(press) + altitude_mtr = altitude_ft_pilot / _copilot (see inst.h ind_alt_ft). The left
        // VBE still sets MSFS altimeter 1 (ATC / MSFS autopilot); the right one no longer overwrites it.
        if (num == 0) qnh_set.put(d.press * 0.02953);
        s.altitude_mtr = ind_alt_ft(p_amb(), d.press * 100) * 0.3048;
        s.altitude_msl = s.altitude_mtr / 0.3048 - (d.press * 0.02952998 - 29.92) * 1000;
      } else {
        double t_avg = (288.15 - t - 273.15) / 2 * 11000 / std::fmax(11000, s.altitude_mtr) + t + 273.15;
        s.altitude_mtr = 28.96 * t_avg * std::log(d.press * 100 / p_s);
        s.altitude_msl = 28.96 * t_avg * std::log(101325 / p_s) * 3.28084;
      }
    }
    s.altitude_ft = s.altitude_mtr * 3.28084;
    P(I.alt_mtr, s.altitude_mtr);
    if (num == G(D_switchers_vbe_select)) P(D_gauges_alt_vbe_msl, s.altitude_msl);
  } else {
    s.altitude_mtr = G(I.alt_mtr);
    s.altitude_ft = s.altitude_mtr * 3.28084;
  }
  double am = s.altitude_mtr, af = s.altitude_ft;
  if (d.mode == 0) d.altitude_1000 = am > 0 ? std::floor(am * 0.001) : std::ceil(am * 0.001);
  else d.altitude_1000 = af > 0 ? std::floor(af * 0.001) : std::ceil(af * 0.001);
  if (d.mode == 0) d.altitude_100 = am > 0 ? std::floor((am - d.altitude_1000 * 1000) * 0.2) * 5 : std::ceil((am - d.altitude_1000 * 1000) * 0.2) * 5;
  else d.altitude_100 = af > 0 ? std::floor((af - d.altitude_1000 * 1000) / 15) * 15 : std::ceil((af - d.altitude_1000 * 1000) / 15) * 15;
  if (d.altitude_100 <= -100) { d.altitude_100 = std::fabs(d.altitude_100); d.negative = true; } else d.negative = false;
  d.show_E = d.altitude_1000 < 1 && d.altitude_1000 > -1;
  d.minus_1 = d.negative && d.altitude_1000 > -1;
  d.minus_10 = d.altitude_1000 <= -1;
  d.needle_angle = d.altitude_100 * 360 / 1000 + 90;
  if (d.mode == 0) {
    double fd = std::fabs(std::floor(am * 0.2) * 5 - d.flight_level_show);
    d.border_mode = (fd >= 150 && d.flight_level_show > 0) ? 2 : (fd >= 60 && d.flight_level_show > 0) ? 1 : 0;
  } else {
    double fd = std::fabs(std::floor(af / 15) * 15 - d.flight_level_show);
    d.border_mode = (fd >= 500 && d.flight_level_show > 0) ? 2 : (fd >= 200 && d.flight_level_show > 0) ? 1 : 0;
  }
  if (d.border_mode == 2) d.show_border = true;
  else if (d.border_mode == 1) { s.border_blink_timer += passed; if (s.border_blink_timer > 0.5) { s.border_blink_timer = 0; d.show_border = !d.show_border; } }
  else d.show_border = false;
  bool external = ext() == 1;
  if (((s.mode_last != d.border_mode && d.border_mode == 1) || (s.mode_last == 0 && d.border_mode == 2) || (s.mode_last == 2 && d.border_mode == 1)) &&
      d.self_test_timer > 8 && num == 0 && !external && G(D_simc_b2_kontur_90th) == 1)
    d.alarm_play++;
  s.mode_last = d.border_mode;
  d.self_test_timer += passed;
  double t = d.self_test_timer;
  if (t < 17) {
    if (t < 6) {
      if (t > 2 && t < 3.5 && num == 0 && !external && G(D_simc_b2_kontur_90th) == 1) d.alarm_play++;   // SND: play if not playing
      else if (external || t >= 3.5) d.alarm_stop++;
      d.mode = 0; d.show_E = d.minus_1 = d.minus_10 = d.show_pr2 = false;
      d.altitude_100 = 888; d.altitude_1000 = 88; d.flight_level_show = 88800; d.show_border = false;
      d.needle_angle = t * 30 + 90; d.border_mode = 2;
    } else if (t < 12) {
      d.mode = 1; d.show_E = d.minus_1 = d.minus_10 = d.show_pr2 = false;
      d.altitude_100 = 888; d.altitude_1000 = 88; d.flight_level_show = 88800; d.show_border = true;
      d.needle_angle = t * 30 + 90; d.border_mode = 2;
    } else if (t < 16) {
      d.mode = 1; d.show_pr2 = true; d.show_E = d.minus_1 = d.minus_10 = false;
      d.altitude_100 = -1; d.altitude_1000 = 0; d.flight_level_show = 0; d.show_border = false; d.border_mode = 2;
    } else { d.show_pr2 = false; d.mode = 0; d.show_border = false; }
  }
}
void update_l() { upd(kIds[0], st[0]); }
void update_r() { upd(kIds[1], st[1]); }
}  // namespace vbe
const VbeDisplay &vbe_display(int num) { return vbe::st[num ? 1 : 0].d; }
}}
