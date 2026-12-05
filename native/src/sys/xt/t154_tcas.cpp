// xp154 xtlua/init/scripts/T154.tcasCAS67: CAS-67 / TCAS-2000 control panel (power, self test, transponder code and
// flight id display lines, VFR code, TA select, FL readout). The tcas2000/* knob commands: CLICKS
// (sys/clicks/cmd_xtlua.cpp); the shared locals (code digits, cursor, bus27) are clicks::TcasState.
// Not ported: simDR_fid (X-Plane string dataref sim/cockpit2/radios/actuators/flight_id): no string sim interface in
// MSFS (requests_CORE_XTLUA.md XT-1).
#include "xt.h"
#include "../clicks/clicks_state.h"
#include <cstdio>
#include <cstring>
#include <string>

namespace t154 {
namespace xt {
namespace {

double tcas_test_start, mode_prev, vfr_timeout, vfr_sqwk_set, fl_mode_timeout, aircraft_loaded;
const char *const CHAR_ARR[] = {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S",
                                "T", "U", "V", "W", "X", "Y", "Z", " ", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "("};

// Lua tostring of a number (%.14g)
std::string num(double v) {
  char b[32];
  snprintf(b, sizeof b, "%.14g", v);
  return b;
}
// char_arr[i]: nil (Lua error: the rest of after_physics is skipped) unless i is an integer 1..38
bool ch(double i, std::string &out) {
  if (!(i >= 1 && i <= 38) || i != std::floor(i)) return false;
  out += CHAR_ARR[(int)i - 1];
  return true;
}
double txt_gap(double ind) { return ind == 27 ? 38 : ind; }
void line(DS id, const std::string &s) { sets(id, s.c_str()); }
std::string fl_digits(double fl) {
  if (fl < 10) return "000" + num(fl);
  if (fl < 100) return "00" + num(fl);
  if (fl < 1000) return "0" + num(fl);
  return num(fl);
}
const D FLT[8] = {D_tcas2000_flt_no_1, D_tcas2000_flt_no_2, D_tcas2000_flt_no_3, D_tcas2000_flt_no_4,
                  D_tcas2000_flt_no_5, D_tcas2000_flt_no_6, D_tcas2000_flt_no_7, D_tcas2000_flt_no_8};
D d_master;

// flight id half (4 chars from slot b..b+3); cursor = 1..4 within this half or 0; blink = |ping_pong| > 0.5
bool fid_half(int b, int cursor, bool blink, std::string &out) {
  for (int k = 0; k < 4; k++) {
    const double v = xg(FLT[b + k]);
    if (cursor == k + 1) {
      if (blink) { if (!ch(txt_gap(v), out)) return false; }
      else out += " ";
    } else if (!ch(v, out)) return false;
  }
  return true;
}

void tcas() {
  auto &T = clicks::tcas_state();
  const double flight_level = std::floor(sim("sim/flightmodel2/position/pressure_altitude") / 100);
  const double sel = xg(D_simc_tcas2000_ta_sel_l) + xg(D_simc_tcas2000_ta_sel_r);
  const double ta = xg(D_simc_tcas2000_ta_sel);
  if (xg(D_tcas_mode_set) > 2 && sel > 0 && ta == 0) xs(D_simc_tcas2000_ta_sel, 0.5);
  else if (ta == 0.5 && sel < 1) xs(D_simc_tcas2000_ta_sel, 1);
  else if (ta == 1 && sel > 0) xs(D_simc_tcas2000_ta_sel, 0.4);
  else if (ta == 0.4 && sel < 1) xs(D_simc_tcas2000_ta_sel, 0);

  if (xg(D_switchers_ovhd_tra_67_on) < 1 && xg(D_tcas_screen_mode) < 100) xs(D_tcas_screen_mode, -1);
  if (aircraft_loaded > 0) {
    if (sim("sim/operation/prefs/startup_running") > 0) {
      xs(D_simc_tcas2000_tcas_pwr, 1);
      xs(D_simc_tcas2000_mode, 5);
    }
    aircraft_loaded = 0;
  }
  if (xg(D_tcas_fl_mode) > 0) {
    fl_mode_timeout = fl_mode_timeout - 0.05;
    if (fl_mode_timeout < 2) xs(D_tcas_fl_mode, 0);
  } else fl_mode_timeout = 40;
  if (T.unit_sel > 0 && T.unit_sel_timeout > 0) {
    T.unit_sel_timeout = T.unit_sel_timeout - 4 * sp();
    if (T.unit_sel_timeout < 2) T.unit_sel = 0;
  }
  if (xg(D_elec_bus27_volt_left) > 5) T.bus27 = 1;
  else if (xg(D_elec_bus27_volt_right) > 5) T.bus27 = 1;
  else T.bus27 = 0;
  if (!(T.bus27 > 0 && xg(D_switchers_ovhd_tra_67_on) > 0)) xs(D_simc_tcas2000_tcas_pwr, 0);
  if (xg(D_simc_tcas2000_tcas_pwr) < 1) {
    xs(D_tcas_screen_mode, 100);
    xs(D_simc_tcas2000_mode, 0);
    xs(D_tcas_level_mode, 0);
    xs(D_tcas_range_set, 3);
  }
  double mode = xg(D_simc_tcas2000_mode);
  xs(D_switchers_tcas_tcas_mode, mode < 3 ? mode : mode - 1);

  const double ping = std::fabs(sim("sim/graphics/animation/ping_pong_2"));
  const bool blink = ping > 0.5;
  if (xg(d_master) != 1) {
    if (mode == -1 && tcas_test_start < 1) tcas_test_start = 8;
    if (tcas_test_start > 1) {
      tcas_test_start = tcas_test_start - xg(D_time_frame_time);
      if (tcas_test_start < 2 && xg(D_simc_tcas2000_mode) == -1) {
        xs(D_simc_tcas2000_mode, 0);
        xs(D_simc_tcas2000_cas67_screen_test, 0);
      }
      if (xg(D_simc_tcas2000_tcas_pwr) == 0) {
        xs(D_simc_tcas2000_cas67_screen_test, 0);
        tcas_test_start = 0;
      }
    }
    const double disp = xg(D_tcas_screen_mode);
    if (disp < 100) {
      // simDR_fid = char_arr[flt_1..7]: X-Plane string dataref (not ported, XT-1); the lookup still errors on a bad index
      { std::string fid; for (int k = 0; k < 7; k++) if (!ch(xg(FLT[k]), fid)) return; }
      if (disp > -1) {
        xs(D_simc_tcas2000_code, T.sqwk_1000 * 1000 + T.sqwk_0100 * 100 + T.sqwk_0010 * 10 + T.sqwk_0001);
        sim_set("sim/cockpit2/radios/actuators/transponder_code", xg(D_simc_tcas2000_code));
      }
      mode = xg(D_simc_tcas2000_mode);
      const double xpdr_rply = sim("sim/cockpit/radios/transponder_light");
      if (sim("sim/operation/failures/rel_xpndr") > 0 || xg(D_simc_tcas2000_sel12) > 0) {
        line(DS_simc_tcas2000_line2, blink ? "FAIL" : "");
        line(DS_simc_tcas2000_line1, "////");
        xs(D_simc_tcas2000_cas67_reply, 0);
      } else if (mode > 3 && xg(D_tcas_tcas_fail) > 0) {
        xs(D_simc_tcas2000_mode, 2);
      } else if (xg(D_tcas_fl_mode) == 1) {
        if (xg(D_tcas_tcas_alt_fail) == 0) {
          line(DS_simc_tcas2000_line1, fl_digits(flight_level));
          line(DS_simc_tcas2000_line2, " FL ");
        } else {
          line(DS_simc_tcas2000_line2, " FL ");
          line(DS_simc_tcas2000_line1, "----");
        }
      } else if (xg(D_simc_tcas2000_atcfid) == 0) {
        const std::string a = num(T.sqwk_1000), b = num(T.sqwk_0100), c = num(T.sqwk_0010), d = num(T.sqwk_0001);
        const std::string all = a + b + c + d;
        if (T.unit_sel == 1) line(DS_simc_tcas2000_line1, blink ? all : " " + b + c + d);
        else if (T.unit_sel == 2) line(DS_simc_tcas2000_line1, blink ? all : a + " " + c + d);
        else if (T.unit_sel == 3) line(DS_simc_tcas2000_line1, blink ? all : a + b + " " + d);
        else if (T.unit_sel == 4) line(DS_simc_tcas2000_line1, blink ? all : a + b + c + " ");
        else line(DS_simc_tcas2000_line1, all);
        const double disp2 = xg(D_tcas_screen_mode);
        if (disp2 > -1 && disp2 < 100) {
          mode = xg(D_simc_tcas2000_mode);
          if (mode == -1) {
            if (tcas_test_start > 6) {
              line(DS_simc_tcas2000_line1, "))))");
              line(DS_simc_tcas2000_line2, "))))");
              xs(D_simc_tcas2000_cas67_screen_test, -2);
            } else {
              if (xg(D_tcas_tcas_alt_fail) > 0) {
                line(DS_simc_tcas2000_line2, " FL ");
                line(DS_simc_tcas2000_line1, "----");
              } else {
                line(DS_simc_tcas2000_line1, fl_digits(flight_level));
                line(DS_simc_tcas2000_line2, " FL ");
              }
              xs(D_simc_tcas2000_cas67_screen_test, -1);
            }
            xs(D_simc_tcas2000_cas67_reply, 0);
          }
          if (xg(D_simc_tcas2000_mode) == 0) { line(DS_simc_tcas2000_line2, "STBY"); xs(D_simc_tcas2000_cas67_reply, 0); mode_prev = 0; }
          if (xg(D_simc_tcas2000_mode) == 1) { line(DS_simc_tcas2000_line2, "ON  "); xs(D_simc_tcas2000_cas67_reply, xpdr_rply); mode_prev = 1; }
          if (xg(D_simc_tcas2000_mode) == 2) { line(DS_simc_tcas2000_line2, "ALT "); xs(D_simc_tcas2000_cas67_reply, xpdr_rply); mode_prev = 2; }
          if (xg(D_simc_tcas2000_mode) == 3) {
            line(DS_simc_tcas2000_line2, "VFR ");
            xs(D_simc_tcas2000_cas67_reply, xpdr_rply);
            if (T.unit_sel != 0) xs(D_tcas2000_sqwk_vfr, T.sqwk_1000 * 1000 + T.sqwk_0100 * 100 + T.sqwk_0010 * 10 + T.sqwk_0001);
            if (vfr_sqwk_set == 1) {
              const double v = xg(D_tcas2000_sqwk_vfr);
              T.sqwk_1000 = std::floor(v * 0.001);
              T.sqwk_0100 = std::floor(v * 0.01) - T.sqwk_1000 * 10;
              T.sqwk_0010 = std::floor(v * 0.1) - T.sqwk_1000 * 100 - T.sqwk_0100 * 10;
              T.sqwk_0001 = v - T.sqwk_1000 * 1000 - T.sqwk_0100 * 100 - T.sqwk_0010 * 10;
              xs(D_simc_tcas2000_code, v);
              sim_set("sim/cockpit2/radios/actuators/transponder_code", v);
              xs(D_simc_tcas2000_mode, mode_prev);
            }
          }
          if (xg(D_simc_tcas2000_mode) == 4) { line(DS_simc_tcas2000_line2, "TA  "); xs(D_simc_tcas2000_cas67_reply, xpdr_rply); mode_prev = 4; }
          if (xg(D_simc_tcas2000_mode) == 5) { line(DS_simc_tcas2000_line2, "T/RA"); xs(D_simc_tcas2000_cas67_reply, xpdr_rply); mode_prev = 5; }
        } else if (disp2 == -1) {
          line(DS_simc_tcas2000_line2, "FAIL");
          xs(D_simc_tcas2000_cas67_reply, 0);
        } else if (disp2 == -10) {
          line(DS_simc_tcas2000_line2, "IDNT");
          xs(D_simc_tcas2000_cas67_reply, 0);
        }
      } else {
        if (xg(D_tcas_screen_mode) == -10) xs(D_simc_tcas2000_atcfid, 0);
        const int u = (int)T.unit_sel;
        std::string l1, l2;
        if (!fid_half(0, (T.unit_sel >= 1 && T.unit_sel <= 4 && T.unit_sel == u) ? u : 0, blink, l1)) return;
        line(DS_simc_tcas2000_line1, l1);
        if (!fid_half(4, (T.unit_sel >= 5 && T.unit_sel <= 8 && T.unit_sel == u) ? u - 4 : 0, blink, l2)) return;
        line(DS_simc_tcas2000_line2, l2);
      }
    } else {
      const double code = xg(D_simc_tcas2000_code);
      T.sqwk_1000 = std::floor(code * 0.001);
      T.sqwk_0100 = std::floor(code * 0.01) - T.sqwk_1000 * 10;
      T.sqwk_0010 = std::floor(code * 0.1) - T.sqwk_1000 * 100 - T.sqwk_0100 * 10;
      T.sqwk_0001 = code - T.sqwk_1000 * 1000 - T.sqwk_0100 * 100 - T.sqwk_0010 * 10;
      xs(D_simc_tcas2000_mode, 0);
      line(DS_simc_tcas2000_line1, "////");
      line(DS_simc_tcas2000_line2, "FAIL");
    }
    sets(DS_simc_tcas2000_line1_sc, gets(DS_simc_tcas2000_line1));
    sets(DS_simc_tcas2000_line2_sc, gets(DS_simc_tcas2000_line2));
  } else {
    line(DS_simc_tcas2000_line1, std::string(gets(DS_simc_tcas2000_line1_sc)).substr(0, 4));
    line(DS_simc_tcas2000_line2, std::string(gets(DS_simc_tcas2000_line2_sc)).substr(0, 4));
  }
  if (xg(D_simc_tcas2000_mode) == 3) {
    if (vfr_timeout > 0 && T.unit_sel == 0) vfr_timeout = vfr_timeout - xg(D_time_frame_time);
  } else {
    vfr_timeout = 3;
    vfr_sqwk_set = 0;
  }
  if ((vfr_timeout <= 0 || xg(D_tcas_screen_mode) == -10) && vfr_sqwk_set < 1) vfr_sqwk_set = 1;
}

void after() {
  if (xg(D_simc_b2_kontur_90th) > 0) tcas();
  else {
    xs(D_switchers_ovhd_tra_67_on, 0);
    xs(D_switchers_ovhd_tcas_on, 0);
  }
}
void chunk() {
  tcas_test_start = mode_prev = vfr_timeout = vfr_sqwk_set = fl_mode_timeout = aircraft_loaded = 0;
  d_master = xd("tu154b2/crew/ismaster");
}
void load() { aircraft_loaded = 1; }

}  // namespace
T154_XT_SCRIPT(tcas, "T154.tcasCAS67", P_TCAS, chunk, load, nullptr, after)
}  // namespace xt
}  // namespace t154
