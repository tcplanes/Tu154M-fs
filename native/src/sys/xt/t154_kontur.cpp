// xp154 xtlua/init/scripts/T154.kontur: KONTUR-10TS MFI pair (left / right) logic: the 22 kontur/* button commands,
// power-up self test, WX / TCAS / TAWS / NAV page selection and ranges, info pages and knobs, EFIS map control
// (sim/cockpit2/EFIS/*), weather radar test sequence, TAWS auto pop-up, and the data page (ILS deviation, radio
// altitude / VVI, GPS distance / ETA, cross-track, lat / long strings).
// Kept as xp154 (copy-paste asymmetries are behaviour):
//  - the right unit's test ends at 19 s (left 17 s) and most right-unit "test done" blocks write the PILOT EFIS
//    (efis_1); kontur/rls_btn_r clears the copilot EFIS but sets the pilot EFIS airport flag to 0.
//  - kontur/zoomin_btn_r / zoomout_btn_r change rng_wx_l (rng_wx_r is copied from rng_wx_l every frame) and
//    kontur/btn1_btn_r toggles dist_mode_l; kontur/btn3_btn_r drives kontur_wx_test_l.
//  - wx_last / change_gps_time / nostab_* / gnd_trk have no dataref output.
// The AVX radar (src/sys/avx/radar.cpp, radar_kontur.lua) adds its own handler on kontur/info_btn_l/_r; both run, as in
// X-Plane (core handlers stack).
#include "xt.h"
#include <cstdio>
#include <cstring>

namespace t154 {
namespace xt {
namespace {

// sim datarefs
const char *const E1_FIX = "sim/cockpit2/EFIS/EFIS_fix_on", *const E1_WXR = "sim/cockpit2/EFIS/EFIS_weather_on",
                  *const E1_NDB = "sim/cockpit2/EFIS/EFIS_ndb_on", *const E1_VOR = "sim/cockpit2/EFIS/EFIS_vor_on",
                  *const E1_APT = "sim/cockpit2/EFIS/EFIS_airport_on", *const E1_TCAS = "sim/cockpit2/EFIS/EFIS_tcas_on",
                  *const E1_MODE = "sim/cockpit/switches/EFIS_map_submode",
                  *const E1_RANGE = "sim/cockpit/switches/EFIS_map_range_selector";
const char *const E2_FIX = "sim/cockpit2/EFIS/EFIS_fix_on_copilot", *const E2_WXR = "sim/cockpit2/EFIS/EFIS_weather_on_copilot",
                  *const E2_NDB = "sim/cockpit2/EFIS/EFIS_ndb_on_copilot",
                  *const E2_TCAS = "sim/cockpit2/EFIS/EFIS_tcas_on_copilot",
                  *const E2_MODE = "sim/cockpit2/EFIS/map_mode_copilot", *const E2_RANGE = "sim/cockpit2/EFIS/map_range_copilot";
const char *const BRT = "sim/cockpit2/switches/instrument_brightness_ratio";   // [14] left, [15] right
const char *const WXR_MODE = "sim/cockpit2/EFIS/EFIS_weather_mode", *const WX_TILT = "sim/cockpit2/EFIS/EFIS_weather_tilt",
                  *const WX_AUTO_TILT = "sim/cockpit2/EFIS/EFIS_weather_auto_tilt";
const char *const PASSED = "sim/operation/misc/frame_rate_period", *const RUN_TIME = "sim/time/total_running_time_sec";
const char *const RADIOALT = "sim/cockpit2/gauges/indicators/radio_altimeter_height_ft_pilot";
const char *const GS = "sim/flightmodel/position/groundspeed", *const GPS_DME = "sim/cockpit2/radios/indicators/gps_dme_distance_nm",
                  *const GPS_MIN = "sim/cockpit2/radios/indicators/gps_dme_time_min",
                  *const UTC_H = "sim/cockpit2/clock_timer/zulu_time_hours", *const UTC_M = "sim/cockpit2/clock_timer/zulu_time_minutes",
                  *const DTK = "sim/cockpit/radios/gps_course_degtm", *const BEAR = "sim/cockpit2/radios/indicators/gps_bearing_deg_mag",
                  *const LAT = "sim/flightmodel/position/latitude", *const LON = "sim/flightmodel/position/longitude";

struct Side {
  D pow, onoff, nav, tcas, tcas_aux, taws, wx, wx_aux, test, on, info_page, nav_menu, dist_mode, gps_time_mode, button_lit,
      knob1, knob2, pow_lit, ubs_pow, bus27;
  double test_timer, test_start, knob1_loc, knob2_loc, rng_wx, rng_tcas, rng_taws;
  int k;   // 0 left, 1 right (kontur_wx_side value of this unit)
};
Side L, R;
Side *const kSides[2] = {&L, &R};

D d_wx_test_l, d_wx_side, d_weather_lit, d_weather_sys, d_weather_mode, d_wx_mode, d_taws_rdy, d_tcas_pow, d_36v,
    d_wx_test_init, d_kntr_1_brt_sw, d_kntr_2_brt_sw, d_wx2000_gain, d_rru_l, d_rru_r;
D d_kontur_on, d_gns, d_vbe1, d_vbe2, d_rls, d_srpbz_brt, d_tcas_mode, d_taws_message, d_rdr_fail;
D d_gmk_crs_in, d_diss_slip, d_gmk_crs, d_fpu_crs, d_crs_plank1, d_gs_plank1, d_crs_flag1, d_gs_flag1, d_crs_plank2,
    d_gs_plank2, d_crs_flag2, d_gs_flag2, d_diff_crs, d_diff_gs, d_crs_fl, d_gs_fl;
D d_vvi_in, d_vvi, d_radioalt, d_vvi_rv, d_uns1_on, d_uns2_on, d_kln, d_scp, d_gs_kmh, d_gs_kts;
D d_gps_dme_km, d_gps_hours, d_gps_min, d_gps_hours_eta, d_gps_min_eta, d_zbok_test, d_zbok_nm, d_zbok;

double weather_test_timer, radar_test_init, wx_taws_sw_r, aircraft_loaded, change_gps_time, start_vvi_check, start_vvi,
    radioalt_check, taws_timer, taws_message_prev;
char lat_buf[40], lon_buf[40];

inline double g(D d) { return xg(d); }

bool powered(const Side &s) { return g(s.pow) > 0 && g(s.bus27) > 0 && g(s.onoff) < 1; }

// "test done" block of the button handlers: timers reset, unit on, EFIS layers; ef = EFIS set cleared (1 / 2), vor = EFIS
// range whose < 5 sets the pilot VOR layer (0 none), apt = pilot airport layer value; clears nav and the two pages za, zb
void test_done(Side &s, int ef, int vor, double apt, D za, D zb) {
  s.test_timer = 0; s.test_start = 0;
  xs(s.test, 0); xs(s.on, 1); xs(s.info_page, 0);
  if (ef == 1) { sim_set(E1_FIX, 0); sim_set(E1_WXR, 0); sim_set(E1_NDB, 0); sim_set(E1_TCAS, 0); }
  else { sim_set(E2_FIX, 0); sim_set(E2_WXR, 0); sim_set(E2_NDB, 0); sim_set(E2_TCAS, 0); }
  if (vor) sim_set(E1_VOR, sim(vor == 1 ? E1_RANGE : E2_RANGE) < 5 ? 1 : 0);
  sim_set(E1_APT, apt);
  xs(s.nav, 0); xs(za, 0); xs(zb, 0);
}
// the common guard + timer of the left (17 s) / right (19 s) unit
bool test_due(Side &s) { return powered(s) && s.test_start > 0 && s.test_timer > (s.k == 0 ? 17 : 19); }
// test-done block shared by zoomout / btn1 / btn2 / btn3 / info (and the right unit's tcas / taws / zoom)
void std_done(Side &s, int vor, D za, D zb) { if (test_due(s)) test_done(s, 1, vor, 1, za, zb); }

void page_off(Side &s) {
  xs(s.nav, 0); xs(s.tcas, 0); xs(s.tcas_aux, 0); xs(s.taws, 0); xs(s.wx, 0); xs(s.wx_aux, 0);
}

// ---- commands ----
template <Side *S, bool clear_wx> void onoff(int ph, double) {
  if (ph != 0) return;
  Side &s = *S;
  if (g(s.pow) > 0 && g(s.bus27) > 0) {
    if (g(s.onoff) < 1) {
      xs(s.onoff, 1); s.test_timer = 0; s.test_start = 0; xs(s.test, 0); xs(s.on, 0); xs(s.nav, 0);
    } else {
      if (clear_wx) { xs(s.wx, 0); xs(d_wx_test_l, 0); }
      xs(s.onoff, 0); xs(s.nav, 0); s.test_start = 1;
    }
  } else {
    xs(s.onoff, 0); page_off(s);
    s.test_start = 1; s.test_timer = 0; xs(s.test, 0);
    s.rng_wx = 3; s.rng_tcas = 2; s.rng_taws = 2;
  }
}
void wx_page(Side &s) { xs(s.tcas, 0); xs(s.taws, 0); xs(s.tcas_aux, 0); xs(s.wx_aux, 0); xs(s.wx, 1); }
void rls_l(int ph, double) {
  if (ph != 0) return;
  if (powered(L) && g(L.wx) < 1) wx_page(L);
  if (test_due(L)) test_done(L, 1, 1, 1, L.tcas, L.taws);
}
void rls_r(int ph, double) {
  if (ph != 0) return;
  if (powered(R)) {
    if (g(R.wx) < 1) wx_page(R);
    if (R.test_start > 0 && R.test_timer > 19) test_done(R, 2, 0, 0, R.tcas, R.taws);
  }
}
void nav_l(int ph, double) {
  if (ph != 0) return;
  xs(L.nav, powered(L) && g(L.nav) < 1 && (g(L.tcas) > 0 || g(L.taws) > 0 || g(L.wx) > 0) ? 1 : 0);
}
void nav_r(int ph, double) {
  if (ph != 0) return;
  if (powered(R)) xs(R.nav, g(R.nav) < 1 && g(R.taws) + g(R.tcas) + g(R.wx) > 0 ? 1 : 0);
}
template <Side *S> void tcas_btn(int ph, double) {
  if (ph != 0) return;
  Side &s = *S;
  if (powered(s) && g(s.tcas) < 1) { xs(s.tcas, 1); xs(s.tcas_aux, 0); xs(s.wx, 0); xs(s.wx_aux, 0); xs(s.taws, 0); }
  std_done(s, s.k == 0 ? 1 : 0, s.wx, s.taws);
}
template <Side *S> void taws_btn(int ph, double) {
  if (ph != 0) return;
  Side &s = *S;
  if (powered(s) && g(s.info_page) < 1 && g(s.taws) < 1) {
    xs(s.tcas, 0); xs(s.tcas_aux, 0); xs(s.wx, 0); xs(s.wx_aux, 0); xs(s.taws, 1);
  }
  std_done(s, s.k == 0 ? 1 : 0, s.wx, s.tcas);
}
template <Side *S, int dir> void zoom(int ph, double) {   // dir -1 zoom in, +1 zoom out
  if (ph != 0) return;
  Side &s = *S;
  if (g(s.info_page) > 0) xs(s.info_page, dir < 0 ? 1 : 2);
  if (powered(s) && g(s.info_page) < 1) {
    if (dir < 0) {
      if (g(s.wx) > 0 && L.rng_wx > 1 && g(d_wx_side) == s.k) L.rng_wx -= 1;
      else if (g(s.taws) > 0 && s.rng_taws > 1 && g(d_taws_rdy) == 1) s.rng_taws -= 1;
      else if (g(s.tcas) > 0 && s.rng_tcas > 1) s.rng_tcas -= 1;
    } else {
      if (g(s.wx) > 0 && L.rng_wx < 5 && g(d_wx_side) == s.k) L.rng_wx += 1;
      else if (g(s.taws) > 0 && s.rng_taws < 7 && g(d_taws_rdy) == 1) s.rng_taws += 1;
      else if (g(s.tcas) > 0 && s.rng_tcas < 4) s.rng_tcas += 1;
    }
  }
  // left: zoom in checks the pilot range for VOR, zoom out does not; right: both check the copilot range
  std_done(s, s.k == 1 ? 2 : (dir < 0 ? 1 : 0), s.wx, s.taws);
}
void toggle(D d) { xs(d, g(d) < 1 ? 1 : 0); }
template <Side *S> void btn1(int ph, double) {
  if (ph != 0) return;
  Side &s = *S;
  const double menu = g(s.nav_menu);
  if (g(d_wx_side) == s.k) {
    if (menu == 2) toggle(L.dist_mode);
    else if (menu == 3) toggle(s.gps_time_mode);
  } else {
    if (menu == 2) {
      if (g(s.nav) > 0) toggle(s.gps_time_mode);
      else xs(d_wx_side, s.k);
    } else if (menu == 3) xs(d_wx_side, s.k);
  }
  std_done(s, 0, s.wx, s.taws);
}
template <Side *S> void btn2(int ph, double) {
  if (ph != 0) return;
  Side &s = *S;
  if (g(s.info_page) > 0 && g(s.ubs_pow) > 0) xs(s.info_page, 3);
  if (s.k == 0) {
    if (g(s.wx) > 0 && g(d_tcas_pow) > 0) xs(s.tcas_aux, g(s.tcas_aux) == 0 ? 1 : 0);
  } else if (g(s.wx) > 0) {
    xs(s.tcas_aux, g(s.tcas_aux) == 0 && g(d_tcas_pow) > 0 ? 1 : 0);
  }
  std_done(s, 0, s.wx, s.taws);
}
template <Side *S> void btn3(int ph, double duration) {
  Side &s = *S;
  if (ph == 0) {
    if (g(s.info_page) > 0) { xs(s.info_page, 0); xs(s.nav, 0); xs(s.wx, 0); xs(s.taws, 0); }
    if (g(s.tcas) > 0) xs(s.wx_aux, g(s.wx_aux) == 0 && g(d_weather_lit) == 1 ? 1 : 0);
    if (g(s.taws) > 0 && g(s.info_page) < 1) xs(s.taws, g(s.taws) == 1 && g(d_taws_rdy) == 1 ? 2 : 1);
    if (g(s.wx) > 0 && g(s.info_page) < 1 && g(d_wx_side) == s.k && g(s.nav_menu) == 0) {
      const double m = g(d_wx_mode);
      if (m == 2) { radar_test_init = 1; xs(d_wx_mode, 1); }
      else if (m == 1) { radar_test_init = 0; xs(d_wx_mode, 3); xs(d_wx_test_l, -1); sim_set(WX_AUTO_TILT, 1); }
      else if (m == 3) xs(d_wx_mode, 4);
      else if (m == 4) xs(d_wx_mode, 3);
    }
    std_done(s, 0, s.wx, s.taws);
  } else if (ph == 1) {
    if (duration > 4 && g(s.wx) > 0 && g(s.info_page) < 1 && g(d_wx_side) == s.k) {
      xs(d_wx_mode, 2); xs(d_wx_test_l, 0); sim_set(WX_TILT, 0);
    }
  }
}
template <Side *S> void info(int ph, double duration) {
  Side &s = *S;
  if (ph == 0) {
    if (g(s.nav) > 0 && g(s.nav_menu) < 1) change_gps_time = 1;
    else if (g(s.nav_menu) > 0) xs(s.nav_menu, 0);
    std_done(s, 0, s.wx, s.taws);
  }
  if (ph == 1) {
    if (duration > 3) { xs(s.nav_menu, 1); if (change_gps_time > 0) change_gps_time = 0; }
    if (duration > 5) { xs(s.info_page, 1); xs(s.nav_menu, 0); if (change_gps_time > 0) change_gps_time = 0; }
  }
}
template <Side *S> void ovhd_onoff(int ph, double) {
  if (ph != 0) return;
  Side &s = *S;
  if (g(s.pow) > 0) {
    xs(s.pow, 0); xs(s.onoff, 0); page_off(s);
    s.test_timer = 0; s.test_start = 0; xs(s.test, 0); xs(s.on, 0);
  } else {
    xs(s.pow, 1); xs(s.onoff, 1); s.test_start = 1;
  }
}

// ---- per frame ----
void unit_common(Side &s, bool right) {
  if (g(s.bus27) < 1) {
    xs(s.onoff, 1); xs(s.on, 0); page_off(s);
    s.test_start = 0; s.test_timer = 0; xs(s.test, 0); xs(s.pow_lit, 0);
  }
  if (g(s.nav_menu) > 0) {
    if (g(s.knob2) - s.knob2_loc > 9.9) {
      if (g(s.nav) > 0) { if (g(s.nav_menu) < 3) xs(s.nav_menu, g(s.nav_menu) + 1); }
      else if (g(s.nav_menu) < 2) xs(s.nav_menu, g(s.nav_menu) + 1);
      s.knob2_loc = g(s.knob2);
    }
    if (s.knob2_loc - g(s.knob2) > 9.9) {
      if (g(s.nav_menu) > 1) xs(s.nav_menu, g(s.nav_menu) - 1);
      s.knob2_loc = g(s.knob2);
    }
  }
  if (g(s.nav_menu) == 1) {
    if (g(s.knob1) - s.knob1_loc > 9.9) {
      if (g(s.button_lit) < 1) xs(s.button_lit, g(s.button_lit) + 0.1);
      s.knob1_loc = g(s.knob1);
    }
    if (s.knob1_loc - g(s.knob1) > 9.9) {
      if (g(s.button_lit) > 0) xs(s.button_lit, g(s.button_lit) - 0.1);
      s.knob1_loc = g(s.knob1);
    }
  } else {
    s.knob1_loc = g(s.knob1);
  }
  if (g(s.button_lit) > 1) xs(s.button_lit, 1);
  else if (g(s.button_lit) < 0) xs(s.button_lit, 0);
  if (g(s.nav_menu) > 2 && g(s.nav) < 1) xs(s.nav_menu, 2);
  if (!right) {
    if (g(s.nav_menu) > 1 && g(s.nav) < 1 && g(d_wx_side) == 1 && g(s.wx) == 0) xs(s.nav_menu, 1);
  } else if (g(s.nav_menu) > 1 && g(s.nav) == 0 && g(d_wx_side) == 0 && g(s.wx) == 0) {
    xs(s.nav_menu, 1);
  }
  if (powered(s)) xs(s.pow_lit, 1);
  else { xs(s.pow_lit, 0); xs(s.button_lit, 0); }
  if (powered(s) && s.test_start > 0) {
    s.test_timer += sim(PASSED);
    const double t = s.test_timer;
    const int bi = right ? 15 : 14;
    if (t < (right ? 21 : 23)) {
      if (t < 3) sim_set(BRT, 0, bi);
      if (t > 3 && t < 3.5) { sim_set(BRT, 0.6, bi); if (right) xs(s.button_lit, 0.6); }
      if (t > 3) { xs(s.test, 1); if (!right) xs(s.button_lit, 0.6); }
      if (t > (right ? 7 : 6)) xs(s.test, 2);
      if (t > (right ? 13 : 12)) xs(s.test, 3);
      if (t > (right ? 16 : 14)) xs(s.test, 4);
      if (t > (right ? 19 : 17)) xs(s.test, 5);
    }
  }
}

void kontur_left() {
  unit_common(L, false);
  if (g(d_weather_sys) < 1) {
    weather_test_timer = 0; radar_test_init = 0; xs(d_wx_test_l, 0); xs(d_wx_mode, 2);
  }
  if (g(d_weather_sys) > 0 && g(d_36v) > 0 && g(d_wx_test_l) > -1) {
    if (g(L.on) > 0 && radar_test_init > 0) {
      weather_test_timer += sim(PASSED);
      if (weather_test_timer < 20 && g(d_weather_sys) > 0) {
        if (weather_test_timer > 5) xs(d_wx_test_l, 1);
        if (weather_test_timer > 12) xs(d_wx_test_l, 2);
      } else if (g(d_weather_sys) > 0) {
        weather_test_timer = 0; radar_test_init = 0; xs(d_wx_test_l, -1); sim_set(WX_AUTO_TILT, 1);
      }
    } else {
      weather_test_timer = 0;
    }
  }
  const double tm = g(d_tcas_mode);
  sim_set(E1_TCAS, (g(L.tcas) > 0 || g(L.tcas_aux) > 0) && (tm > 2 || tm == -1) ? 1 : 0);
  const bool wx_ok = sim(WXR_MODE) > 0 && g(d_weather_sys) > 0 && g(d_36v) > 0;
  sim_set(E1_WXR, wx_ok && (g(L.wx) > 0 || g(L.wx_aux) > 0) ? 1 : 0);
  sim_set(E2_WXR, wx_ok && (g(R.wx) > 0 || g(R.wx_aux) > 0) ? 1 : 0);
  xs(d_wx_test_init, radar_test_init);
}

void kontur_right() {
  unit_common(R, true);
  if (g(R.wx) > 0 && wx_taws_sw_r == 2) { wx_taws_sw_r = 1; xs(R.taws, 0); }
  if (g(R.taws) > 0 && wx_taws_sw_r == 1) { xs(R.wx, 0); wx_taws_sw_r = 2; }
  if (g(R.taws) > 0) { wx_taws_sw_r = 2; xs(R.tcas, 0); }
  if (g(R.wx) > 0) wx_taws_sw_r = 1;
}

// Lua number concatenation of math.floor results (integral) -> %d
void dms(char *out, size_t n, double dec, bool lon) {
  const double a = std::fabs(dec), deg = std::floor(a), mins = std::floor((a - deg) * 60);
  const double secs = std::floor((((a - deg) * 60) - mins) * 60 + 0.5);
  if (!lon) std::snprintf(out, n, "%s %d,%d.%d", dec > 0 ? "N" : "S", (int)deg, (int)mins, (int)secs);
  else std::snprintf(out, n, "%s%s%d,%d.%d", dec > 0 ? "E" : "W", deg < 100 ? "0" : "", (int)deg, (int)mins, (int)secs);
}

void kontur_data() {
  const double brt1 = g(L.on) > 0 || g(L.test) > 0 ? g(d_kntr_1_brt_sw) : 0;
  const double brt2 = g(R.on) > 0 || g(R.test) > 0 ? g(d_kntr_2_brt_sw) : 0;
  sim_set(BRT, brt1, 14);
  sim_set(BRT, brt2, 15);
  xs(d_gmk_crs, g(d_gmk_crs_in));
  xs(d_fpu_crs, g(d_gmk_crs_in) + g(d_diss_slip));
  if (g(d_crs_flag1) < 1) { xs(d_diff_crs, g(d_crs_plank1) * 5); xs(d_crs_fl, 1); }
  else if (g(d_crs_flag2) < 1) { xs(d_diff_crs, g(d_crs_plank2) * 5); xs(d_crs_fl, 1); }
  else { xs(d_diff_crs, 0); xs(d_crs_fl, 0); }
  if (g(d_gs_flag1) < 1) { xs(d_diff_gs, g(d_gs_plank1) * 5); xs(d_gs_fl, 1); }
  else if (g(d_gs_flag2) < 1) { xs(d_diff_gs, g(d_gs_plank2) * 5); xs(d_gs_fl, 1); }
  else { xs(d_diff_gs, 0); xs(d_gs_fl, 0); }
  xs(d_weather_lit, g(d_weather_sys) > 0 && g(d_36v) > 0 && g(d_rdr_fail) == 0 ? 1 : 0);
  if (g(R.ubs_pow) < 1 && g(R.info_page) > 2) xs(R.info_page, 2);
  if (g(L.ubs_pow) < 1 && g(L.info_page) > 2) xs(L.info_page, 2);
  // nostab_l / nostab_r: locals only
  xs(d_vvi, g(d_vvi_in) * 0.00508);
  const double ra = sim(RADIOALT) * 0.3048;
  if (ra < 780) {
    xs(d_radioalt, ra);
    if (g(d_radioalt) > 5) {
      if (start_vvi_check > 0) { radioalt_check = g(d_radioalt); start_vvi = sim(RUN_TIME); start_vvi_check = 0; }
      if (sim(RUN_TIME) - start_vvi > 0.5 && start_vvi_check < 1) {
        xs(d_vvi_rv, (g(d_radioalt) - radioalt_check) * 2);
        start_vvi_check = 1;
      }
    }
  } else {
    xs(d_radioalt, 780); xs(d_vvi_rv, 0);
  }
  if (g(L.pow) > 0) xs(d_srpbz_brt, brt1);   // the brightness written above
  else if (g(R.pow) > 0) xs(d_srpbz_brt, brt2);
  sim_set(E1_MODE, g(L.tcas) > 0 ? 5 : 1);
  sim_set(E2_MODE, g(R.tcas) > 0 ? 5 : 1);
  const double tm = g(d_tcas_mode);
  sim_set(E2_TCAS, (g(R.tcas) > 0 || g(R.tcas_aux) > 0) && (tm > 2 || tm == -1) ? 1 : 0);
  if (aircraft_loaded > 0) xs(d_rls, 1);
  if (g(L.wx) > 0) sim_set(E1_RANGE, L.rng_wx);
  else if (g(L.taws) > 0) sim_set(E1_RANGE, L.rng_taws);
  else if (g(L.tcas) > 0) sim_set(E1_RANGE, L.rng_tcas);
  if (g(R.wx) > 0) sim_set(E2_RANGE, R.rng_wx);
  else if (g(R.taws) > 0) sim_set(E2_RANGE, R.rng_taws);
  else if (g(R.tcas) > 0) sim_set(E2_RANGE, R.rng_tcas);
  R.rng_wx = L.rng_wx;
  const double msg = g(d_taws_message);
  if (msg > 0 && msg != taws_message_prev && msg != 10) taws_timer = 0.1;
  else if (msg == 0) taws_timer = 0;
  if (taws_timer > 0) taws_timer += sim(PASSED);
  if (taws_timer > 0.5) {
    for (Side *s : kSides)
      if (g(s->taws) != 1) {
        xs(s->tcas, 0); xs(s->tcas_aux, 0); xs(s->wx, 0); xs(s->wx_aux, 0); xs(s->taws, 1); s->rng_taws = 2;
      }
    taws_timer = 0;
  }
  if (g(L.taws) > 1 && g(d_taws_rdy) == 0) xs(L.taws, 1);
  if (g(R.taws) > 1 && g(d_taws_rdy) == 0) xs(R.taws, 1);
  xs(R.dist_mode, g(L.dist_mode));
  taws_message_prev = msg;
  xs(d_uns1_on, g(d_kln));
  xs(d_uns2_on, g(d_kln));
  char b[40];
  dms(b, sizeof b, sim(LAT), false);
  if (std::strcmp(b, lat_buf)) { std::memcpy(lat_buf, b, sizeof b); sets(DS_simc_kontur_latitude, lat_buf); }
  dms(b, sizeof b, sim(LON), true);
  if (std::strcmp(b, lon_buf)) { std::memcpy(lon_buf, b, sizeof b); sets(DS_simc_kontur_longitude, lon_buf); }
  if (g(d_scp) != 1) { xs(d_gs_kmh, sim(GS) * 3.6); xs(d_gs_kts, sim(GS) * 1.94); }
  const double dme = sim(GPS_DME);
  xs(d_gps_dme_km, dme > 540 ? 999.9 : dme * 1.852);
  const double gmin = sim(GPS_MIN);
  if (gmin > 9999) {
    xs(d_gps_hours, 0); xs(d_gps_min, 0); xs(d_gps_hours_eta, 0); xs(d_gps_min_eta, 0);
  } else {
    if (gmin > 59.99) { xs(d_gps_hours, gmin / 60); xs(d_gps_min, gmin - 60 * g(d_gps_hours)); }
    else { xs(d_gps_hours, 0); xs(d_gps_min, gmin); }
    const double um = sim(UTC_M), uh = sim(UTC_H);
    if (um + g(d_gps_min) > 59.99) {
      xs(d_gps_min_eta, (um + g(d_gps_min)) - 60);
      xs(d_gps_hours_eta, uh + ((um + g(d_gps_min)) / 60));
    } else {
      xs(d_gps_hours_eta, uh + g(d_gps_hours));
      xs(d_gps_min_eta, um + gmin);
    }
  }
  double rb = lmod(sim(DTK) - sim(BEAR) + 360, 360);
  if (rb > 180) rb -= 360;
  if (rb < 0) {
    if (rb > -180) { rb = -rb; xs(d_zbok_test, -dme * std::sin(rb * (3.14159265358979323846 / 180))); }
    else xs(d_zbok_test, -999);
  } else {
    xs(d_zbok_test, rb < 180 ? dme * std::sin(rb * (3.14159265358979323846 / 180)) : 999);
  }
  xs(d_zbok_nm, g(d_zbok_test));
  xs(d_zbok, g(d_zbok_test) * 1.852);
}

void after_physics() {
  if (g(d_kontur_on) > 0) {
    xs(d_gns, 1);
    kontur_left();
    kontur_right();
    kontur_data();
  } else {
    xs(L.pow, 0); xs(R.pow, 0); xs(L.ubs_pow, 0); xs(R.ubs_pow, 0);
  }
}

void aircraft_load() {
  sim_set(E1_FIX, 0); sim_set(E1_WXR, 0); sim_set(E1_NDB, 0); sim_set(E1_TCAS, 0);
  xs(L.nav, 0); xs(L.on, 0); xs(L.test, 0); xs(L.onoff, 0); xs(R.onoff, 0); xs(L.wx, 0); xs(L.taws, 0);
  xs(R.nav, 0); xs(R.on, 0); xs(R.test, 0); xs(R.taws, 0);
  xs(d_vbe1, 0); xs(d_vbe2, 0);
  aircraft_loaded = 1;
  xs(L.button_lit, 0.3); xs(R.button_lit, 0.3);
}

void side_init(Side &s, char c, D bus27, int k) {
  char b[96];
  auto K = [&](const char *fmt) { std::snprintf(b, sizeof b, fmt, c == 'l' ? "left" : "right"); return xd(b); };
  auto Kc = [&](const char *fmt) { std::snprintf(b, sizeof b, fmt, c); return xd(b); };
  s.pow = K("sim/custom/kontur/%s_power"); s.onoff = K("sim/custom/kontur/%s_onoff"); s.nav = K("sim/custom/kontur/%s_nav");
  s.tcas = K("sim/custom/kontur/%s_tcas"); s.tcas_aux = K("sim/custom/kontur/%s_tcas_aux");
  s.taws = K("sim/custom/kontur/%s_taws"); s.wx = K("sim/custom/kontur/%s_wx"); s.wx_aux = K("sim/custom/kontur/%s_wx_aux");
  s.test = K("sim/custom/kontur/%s_test"); s.on = K("sim/custom/kontur/%s_on");
  s.info_page = K("sim/custom/kontur/%s_info_page"); s.nav_menu = K("sim/custom/kontur/%s_nav_menu");
  s.gps_time_mode = K("sim/custom/kontur/%s_gps_time_mod"); s.pow_lit = K("sim/custom/kontur/light/%s_power");
  s.ubs_pow = K("sim/custom/ubs/%s_power");
  s.dist_mode = Kc("sim/custom/kontur/dist_mode_%c"); s.button_lit = Kc("sim/custom/kontur/button_lights_%c");
  s.knob1 = Kc("sim/custom/kontur/info_knob1_%c"); s.knob2 = Kc("sim/custom/kontur/info_knob2_%c");
  s.bus27 = bus27; s.k = k;
  s.test_timer = 0; s.test_start = 1; s.knob1_loc = xg(s.knob1); s.knob2_loc = 0;
  s.rng_wx = 3; s.rng_tcas = 2; s.rng_taws = 2;
}

void chunk() {
  side_init(L, 'l', xd("tu154b2/custom/elec/bus27_volt_left"), 0);
  side_init(R, 'r', xd("tu154b2/custom/elec/bus27_volt_right"), 1);
  d_wx_test_l = xd("sim/custom/kontur/left_wx_test");
  d_wx_side = xd("sim/custom/kontur/wx_side");
  d_weather_lit = xd("sim/custom/kontur/weather_lit");
  d_weather_sys = xd("sim/custom/kontur/weather_sys");
  d_weather_mode = xd("sim/custom/kontur/weather_mode");
  d_wx_mode = xd("tu154b2/custom/radar/mode_set");
  d_taws_rdy = xd("tu154b2/custom/taws/disp_rdy");
  d_tcas_pow = xd("sim/custom/tcas2000/tcas_pwr");
  d_36v = xd("tu154b2/custom/elec/bus36_volt_left");
  d_wx_test_init = xd("sim/custom/kontur/wx_test_run");
  d_kntr_1_brt_sw = xd("sim/custom/kontur/kntr_1_brt_sw");
  d_kntr_2_brt_sw = xd("sim/custom/kontur/kntr_2_brt_sw");
  d_wx2000_gain = xd("sim/custom/wx2000_gain");
  d_rru_l = xd("sim/custom/kontur/rru_l");
  d_rru_r = xd("sim/custom/kontur/rru_r");
  d_kontur_on = xd("tu154b2/custom/b2/kontur_on");
  d_gns = xd("tu154b2/custom/anim/show_gns");
  d_vbe1 = xd("tu154b2/custom/switchers/ovhd/vbe_1_on");
  d_vbe2 = xd("tu154b2/custom/switchers/ovhd/vbe_2_on");
  d_rls = xd("tu154b2/custom/switchers/console/rls_mode");
  d_srpbz_brt = xd("tu154b2/custom/rotary/srpbz/brightness");
  d_tcas_mode = xd("tu154b2/custom/tcas/mode_set");
  d_taws_message = xd("tu154b2/custom/taws/taws_message");
  d_rdr_fail = xd("tu154b2/custom/failures/radar_fail");
  d_gmk_crs_in = xd("tu154b2/custom/tks/kln_psi");
  d_diss_slip = xd("tu154b2/custom/nvu/diss_slip_angle");
  d_gmk_crs = xd("sim/custom/kontur/course_gmk");
  d_fpu_crs = xd("sim/custom/kontur/course_fpu");
  d_crs_plank1 = xd("tu154b2/custom/radio/nav1_cs"); d_gs_plank1 = xd("tu154b2/custom/radio/nav1_gs");
  d_crs_flag1 = xd("tu154b2/custom/radio/nav1_cs_flag"); d_gs_flag1 = xd("tu154b2/custom/radio/nav1_gs_flag");
  d_crs_plank2 = xd("tu154b2/custom/radio/nav2_cs"); d_gs_plank2 = xd("tu154b2/custom/radio/nav2_gs");
  d_crs_flag2 = xd("tu154b2/custom/radio/nav2_cs_flag"); d_gs_flag2 = xd("tu154b2/custom/radio/nav2_gs_flag");
  d_diff_crs = xd("sim/custom/kontur/crs_diff"); d_diff_gs = xd("sim/custom/kontur/gs_diff");
  d_crs_fl = xd("sim/custom/kontur/crs_fl"); d_gs_fl = xd("sim/custom/kontur/gs_fl");
  d_vvi_in = xd("tu154b2/custom/gauges/vvi_left");
  d_vvi = xd("sim/custom/kontur/vvi");
  d_radioalt = xd("sim/custom/kontur/radioalt");
  d_vvi_rv = xd("sim/custom/kontur/vvi_rv");
  d_uns1_on = xd("sim/custom/uns1_on"); d_uns2_on = xd("sim/custom/uns2_on");
  d_kln = xd("tu154b2/custom/switchers/ovhd/kln_on");
  d_scp = xd("tu154b2/crew/ismaster");
  d_gs_kmh = xd("sim/custom/kontur/gs_kmh"); d_gs_kts = xd("sim/custom/kontur/gs_kts");
  d_gps_dme_km = xd("sim/custom/kontur/gps_dme_km");
  d_gps_hours = xd("sim/custom/kontur/gps_dme_hours"); d_gps_min = xd("sim/custom/kontur/gps_dme_min");
  d_gps_hours_eta = xd("sim/custom/kontur/gps_dme_hours_eta"); d_gps_min_eta = xd("sim/custom/kontur/gps_dme_min_eta");
  d_zbok_test = xd("sim/custom/kontur/zbok_test");
  d_zbok_nm = xd("sim/custom/kontur/zbok_nm"); d_zbok = xd("sim/custom/kontur/zbok");

  weather_test_timer = radar_test_init = wx_taws_sw_r = aircraft_loaded = change_gps_time = 0;
  start_vvi_check = 1; start_vvi = radioalt_check = taws_message_prev = 0;
  lat_buf[0] = lon_buf[0] = 0;
  xs(d_wx2000_gain, 0); xs(d_rru_l, 0.5); xs(d_rru_r, 0.5); xs(d_weather_mode, 1);
  xs(d_kntr_1_brt_sw, 0.7); xs(d_kntr_2_brt_sw, 0.7);
  sim_set(BRT, 0.6, 14); sim_set(BRT, 0.6, 15);
  taws_timer = 0;

  xcmd_name("kontur/onoff_btn_l", onoff<&L, true>);
  xcmd_name("kontur/rls_btn_l", rls_l);
  xcmd_name("kontur/nav_btn_l", nav_l);
  xcmd_name("kontur/tcas_btn_l", tcas_btn<&L>);
  xcmd_name("kontur/taws_btn_l", taws_btn<&L>);
  xcmd_name("kontur/zoomin_btn_l", zoom<&L, -1>);
  xcmd_name("kontur/zoomout_btn_l", zoom<&L, 1>);
  xcmd_name("kontur/btn1_btn_l", btn1<&L>);
  xcmd_name("kontur/btn2_btn_l", btn2<&L>);
  xcmd_name("kontur/btn3_btn_l", btn3<&L>);
  xcmd_name("kontur/info_btn_l", info<&L>);
  xcmd_name("kontur/onoff_btn_r", onoff<&R, false>);
  xcmd_name("kontur/rls_btn_r", rls_r);
  xcmd_name("kontur/nav_btn_r", nav_r);
  xcmd_name("kontur/tcas_btn_r", tcas_btn<&R>);
  xcmd_name("kontur/taws_btn_r", taws_btn<&R>);
  xcmd_name("kontur/zoomin_btn_r", zoom<&R, -1>);
  xcmd_name("kontur/zoomout_btn_r", zoom<&R, 1>);
  xcmd_name("kontur/btn1_btn_r", btn1<&R>);
  xcmd_name("kontur/btn2_btn_r", btn2<&R>);
  xcmd_name("kontur/btn3_btn_r", btn3<&R>);
  xcmd_name("kontur/info_btn_r", info<&R>);
  xcmd_name("kontur/ovhd_onoff_l", ovhd_onoff<&L>);
  xcmd_name("kontur/ovhd_onoff_r", ovhd_onoff<&R>);
}

}  // namespace
T154_XT_SCRIPT(kontur, "T154.kontur", P_KONTUR, chunk, aircraft_load, nullptr, after_physics)
}  // namespace xt
}  // namespace t154
