// Tu-154M native, AVX: port of xp154 main_panel/uns1/uns_pages2.lua part A - DATA 1/4..4/4, GPSSTAT, ADCSTAT, HOLDPOS,
// DEFPOS, DPERF, DISK, MAINT, CONFIG, SWVERS, MAINTLOG, PLTMENU, NAVDATA, NDPROC, NDLEGS, NDRWY, NDAWY, pilot directory
// stubs, FPLMENU, fpl_invert, FPLWIND / fpl_wind_at, APPRPLAN, RAIMPRED, FLTLOG, HOLDENTRY.
// These registrations replace the uns_pages.lua versions of DATA / MAINT / FPLMENU, as the Lua include order did.
#include "uns_pg.h"

namespace t154 {
namespace avx {
namespace uns {

static const int LSKROW[6] = {0, 3, 5, 7, 9, 11};
static const char DEGS[2] = {DEG, 0};
static const char *lr(double v) { return F("%s%04.1f", v < 0 ? "L" : "R", std::fabs(v)); }
static const char *ew(double v) { return F("%s%5.1f", v < 0 ? "W" : "E", std::fabs(v)); }
static const char *sim_date_s() {
  int doy = (int)sim("sim/time/local_date_days");
  int y = (int)sim("sim/time/local_date_year"); if (y < 2000) y = 2026;
  int md[12] = {31, (y % 4 == 0) ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int d = doy + 1, m = 1;
  while (m <= 12 && d > md[m - 1]) { d -= md[m - 1]; m++; }
  return F("%02d-%s-%02d", d, MON[(m > 12 ? 12 : m) - 1], y % 100);
}
static bool gps_ok() { return POS.valid && !SETTINGS.gps_desel; }
static double dr_since = NIL;
static const char *nav_mode_q(int *q) {
  if (gps_ok()) { dr_since = NIL; *q = 1; return "GPS"; }
  double t = os_clock();
  if (isnil(dr_since)) dr_since = t;
  int qq = 1 + (int)std::floor((t - dr_since) / 30); *q = qq > 99 ? 99 : qq;
  return POS.tas > 50 ? "DR" : "NO SENSOR";
}
static int two() { return 2; }
static int four() { return 4; }

// ---------------------------------------------------------------- DATA 1/4 .. 4/4
static void data_open() { CTX.d3sel = false; }
static void data_build(View &v, int sub) {
  v.title = "DATA";
  if (sub == 1) {
    PL(v, 3, "NAV DATA"); PL(v, 5, "PILOT DATA"); PL(v, 7, "PERF"); PL(v, 9, "DISK"); PL(v, 11, "HOLD POS");
    // right side as the late DATA override (user): ACARS, CPDLC, MSG LOG, X FILL (dual FMS), MAINT
    PR(v, 3, "ACARS"); PR(v, 5, "CPDLC"); PR(v, 7, "MSG LOG"); PR(v, 11, "MAINT");
    if (xfill_menu_avail()) PR(v, 9, "X FILL");
  } else if (sub == 2) {
    int q; const char *mode = nav_mode_q(&q);
    LB(v, 2, 1, "NAV MODE"); T(v, 3, 1, mode, C_G); TR(v, 3, F("Q:%02d", q), C_G);
    PL(v, 5, "GPS1"); T(v, 5, 9, SETTINGS.gps_desel ? "D" : (POS.valid ? "01" : "FAIL"), (SETTINGS.gps_desel || !POS.valid) ? C_Y : C_G);
    PR(v, 5, "ADC"); T(v, 5, 14, "VALID", C_G);
  } else if (sub == 3) {
    LB(v, 2, 1, "FMS1 POS"); T(v, 3, 1, latlon_txt(POS.lat, POS.lon), C_G);
    if (CTX.d3sel) {
      T(v, 4, 1, "GPS1", C_W, true); T(v, 4, 6, latlon_txt(POS.lat, POS.lon), C_G, true);
      T(v, 6, 1, "N-S  0.0NM   E-W  0.0NM", C_G, true);
      T(v, 7, 2, "GPS1", C_W); TR(v, 7, "0.0", C_G);
    } else { PL(v, 7, "GPS1"); TR(v, 7, SETTINGS.gps_desel ? "D" : "0.0", C_G); }
  } else {
    // HDG field (manual heading; LIST -> HDG SOURCE)
    bool mh = has(SETTINGS.man_hdg);
    LB(v, 2, 1, mh ? "HDG (MAN)" : "HDG (GMK)"); FLD(v, 3, 1, F("%s%c", fmt_crs(POS.hdg_mag), DEG), mh ? C_C : C_G, "hdg", 4);
    double th = sim("sim/flightmodel/position/theta"), ph = sim("sim/flightmodel/position/phi");
    LBR(v, 2, "PITCH"); TR(v, 3, F("%+.1f", th), C_G);
    LB(v, 4, 1, "ROLL"); T(v, 5, 1, lr(ph), C_G);
    bool mv = has(SETTINGS.man_var);
    LBR(v, 4, "VAR"); FLD(v, 5, 1, F("%s%s", ew(POS.magvar), mv ? " (MAN)" : ""), mv ? C_C : C_G, "var", 6, true);
    LB(v, 6, 1, "ROLL CMD"); T(v, 7, 1, LN.valid ? lr(LN.roll) : "----", C_G);
    LBR(v, 6, "DATE"); TR(v, 7, sim_date_s(), C_G);
    LBR(v, 8, "UTC"); TR(v, 9, hhmm(POS.zulu), C_G);
    if (mv) PL(v, 11, "CANCEL MAN VAR");
  }
}
static void data_lsk(char s, int r, int sub) {
  if (sub == 1) {
    static const char *L[5] = {"NAVDATA", "PLTMENU", "DPERF", "DISK", "HOLDPOS"};
    if (s == 'L') goto_page(L[r - 1]);
    else if (r == 1) goto_page("DL");
    else if (r == 2) goto_page("CPDLC");
    else if (r == 3) goto_page("DLLOG");
    else if (r == 5) goto_page("MAINT");
    else if (r == 4 && xfill_menu_avail()) fms_xfill("MSTR");
  } else if (sub == 2) {
    if (s == 'L' && r == 2) goto_page("GPSSTAT"); else if (s == 'R' && r == 2) goto_page("ADCSTAT");
  } else if (sub == 3) {
    if (s == 'L' && r == 3) CTX.d3sel = !CTX.d3sel;
  } else {
    if (s == 'L' && r == 1) set_cursor("hdg");
    else if (s == 'R' && r == 2) set_cursor("var");
    else if (s == 'L' && r == 5 && has(SETTINGS.man_var)) { SETTINGS.man_var = NIL; save_request(); flash("MAN VAR CANCELED"); }
  }
}
static bool data_on_list() {
  if (UI.page == "DATA" && UI.sub == 4 && cur_is("hdg")) { UI.cur = ""; goto_page("HDGSRC"); return true; }
  return false;
}
static int data_fields(const char *id, int op, const char *b, const char **err) {
  if (streq(id, "hdg")) {
    if (op == FE_HAS) return 1;
    if (op == FE_PM) return -1;
    if (!*b) { SETTINGS.man_hdg = NIL; save_request(); return 1; }
    double x = tonum(b); if (isnil(x) || x > 360) { *err = "INVALID ENTRY"; return 0; }
    SETTINGS.man_hdg = lua_mod(x, 360); save_request(); return 1;
  }
  if (!streq(id, "var")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  // ^([EW]?)(%d+%.?%d*)$
  char h = 0; const char *p = b;
  if (*p == 'E' || *p == 'W') h = *p++;
  const char *q = p; int nd = 0; while (*q >= '0' && *q <= '9') { q++; nd++; }
  if (!nd) { *err = "INVALID ENTRY"; return 0; }
  if (*q == '.') { q++; while (*q >= '0' && *q <= '9') q++; }
  if (*q) { *err = "INVALID ENTRY"; return 0; }
  double n = tonum(p);
  if (isnil(n) || n > 180) { *err = "INVALID ENTRY"; return 0; }
  SETTINGS.man_var = h == 'W' ? -n : n;
  save_request(); dlog(1, "manual variation %g", SETTINGS.man_var);
  return 1;
}

// ---------------------------------------------------------------- GPS / ADC status
static void gpsstat_build(View &v, int sub) {
  v.title = "GPS1";
  if (sub == 1) {
    LB(v, 2, 1, "STATUS"); T(v, 3, 1, SETTINGS.gps_desel ? "DESELECTED" : (POS.valid ? "NAV" : "FAIL"), SETTINGS.gps_desel ? C_Y : C_G);
    LBR(v, 2, "SATELLITES"); TR(v, 3, "9", C_G);
    LB(v, 4, 1, "HFOM"); T(v, 5, 1, "0.03NM", C_G); LBR(v, 4, "VFOM"); TR(v, 5, "33FT", C_G);
    LB(v, 6, 1, "HDOP"); T(v, 7, 1, "0.9", C_G); LBR(v, 6, "VDOP"); TR(v, 7, "1.3", C_G);
    LB(v, 8, 1, "RAIM"); T(v, 9, 1, "AVAILABLE", C_G); LBR(v, 8, "MODE"); TR(v, 9, LN.appr == 2 ? "APPR" : "ENRTE", C_G);
    PL(v, 11, SETTINGS.gps_desel ? "SELECT" : "DESELECT");
  } else {
    LB(v, 2, 1, "GPS1 POS"); T(v, 3, 1, latlon_txt(POS.lat, POS.lon), C_G);
    LB(v, 4, 1, "GS"); T(v, 5, 1, F("%d", (int)std::floor(POS.gs + 0.5)), C_G);
    LBR(v, 4, "TRK"); TR(v, 5, F("%s%c", fmt_crs(POS.trk_mag), DEG), C_G);
    LB(v, 6, 1, "GPS ALT"); T(v, 7, 1, F("%d", (int)std::floor(POS.alt + 0.5)), C_G);
    LBR(v, 6, "UTC"); TR(v, 7, hhmm(POS.zulu), C_G);
  }
  PR(v, 11, "RETURN");
}
static void gpsstat_lsk(char s, int r, int sub) {
  if (s == 'L' && r == 5 && sub == 1) {
    SETTINGS.gps_desel = !SETTINGS.gps_desel; save_request();
    if (SETTINGS.gps_desel) msg_add("GPS 1 DESELECT", 1);
  } else if (s == 'R' && r == 5) goto_page("DATA", 2, true);
}
static void adcstat_build(View &v, int) {
  bool xfl = CTX.adc_xfl && fms_dual();
  const char *xm = xfl ? "(XFL)" : "";
  v.title = "ADC"; v.nopage = true;
  LB(v, 2, 1, "STATUS"); T(v, 3, 1, xfl ? "XFILL" : "VALID", C_G);
  LB(v, 4, 1, "TAS"); T(v, 5, 1, F("%d%s", (int)std::floor(POS.tas + 0.5), xm), C_G);
  if (!xfl) { LBR(v, 4, "MACH"); TR(v, 5, F(".%03d", (int)std::floor(POS.mach * 1000 + 0.5)), C_G); }
  LB(v, 6, 1, "SAT"); T(v, 7, 1, F("%d%cC%s", (int)std::floor(POS.sat + 0.5), DEG, xm), C_G);
  LBR(v, 6, "BARO ALT"); TR(v, 7, F("%d%s", (int)std::floor(POS.alt + 0.5), xm), C_G);
  LB(v, 8, 1, "FUEL FLOW"); T(v, 9, 1, F("%d", (int)std::floor(POS.ff + 0.5)), C_G);
  if (fms_dual()) PL(v, 11, xfl ? "LOCAL" : "XFILL");
  PR(v, 11, "RETURN");
}
static void adcstat_lsk(char s, int r, int) {
  if (s == 'R' && r == 5) goto_page("DATA", 2, true);
  else if (s == 'L' && r == 5 && fms_dual()) CTX.adc_xfl = !CTX.adc_xfl;
}

// ---------------------------------------------------------------- HOLD POS / DEFINE POS
static void holdpos_open() { CTX.hp_has = true; CTX.hp_lat = POS.lat; CTX.hp_lon = POS.lon; }
static void holdpos_build(View &v, int) {
  v.title = "HOLD POS"; v.nopage = true;
  double hl = CTX.hp_has ? CTX.hp_lat : POS.lat, ho = CTX.hp_has ? CTX.hp_lon : POS.lon;
  LB(v, 2, 1, "FMS1 POS"); PL(v, 3, sub_s(latlon_txt(hl, ho), 1, 22), C_G);
  LB(v, 4, 1, "GPS1"); T(v, 5, 1, latlon_txt(POS.lat, POS.lon), C_G);
  double d = gc_dist(hl, ho, POS.lat, POS.lon);
  LB(v, 6, 1, "DIFF"); T(v, 7, 1, F("%s/%sNM", fmt_crs(norm360(gc_brg(hl, ho, POS.lat, POS.lon) - POS.magvar)), fmt_dist(d)), C_G);
  PR(v, 11, "RETURN");
}
static void holdpos_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) { CTX.dp_has = false; goto_page("DEFPOS"); }
  else if (s == 'R' && r == 5) go_back();
}
static void defpos_build(View &v, int) {
  v.title = "DEFINE POS"; v.nopage = true;
  const Wpt &w = CTX.dp_w;
  LB(v, 2, 1, "REF WPT"); FLD(v, 3, 1, CTX.dp_has ? w.id.c() : "-----", C_G, "ref", 5);
  if (CTX.dp_has) {
    double dist = gc_dist(w.lat, w.lon, POS.lat, POS.lon);
    LB(v, 4, 1, "RAD/DIS TO PPOS");
    T(v, 5, 1, F("%s/%sNM", crs_deg(norm360(gc_brg(w.lat, w.lon, POS.lat, POS.lon) - magvar_at(w.lat, w.lon))), fmt_dist(dist)), C_G);
    LB(v, 6, 1, "REF POS"); T(v, 7, 1, latlon_txt(w.lat, w.lon), C_G);
  }
  // position update (manual 5-113): FMS position entered -> ACCEPT; > 10' from the held position: VERIFY POSITION
  LB(v, 8, 1, "FMS1 POS");
  FLD(v, 9, 1, CTX.dp_np ? latlon_txt(CTX.dp_nlat, CTX.dp_nlon) : latlon_txt(POS.lat, POS.lon), CTX.dp_np ? C_C : C_G, "fpos", 18);
  if (CTX.dp_np) { if (CTX.dp_verify) T(v, 10, 1, "VERIFY POSITION", C_Y, true); PL(v, 11, "ACCEPT"); }
  PR(v, 11, "RETURN");
  if (!CTX.dp_has && !has_cur()) UI.cur = "ref";
}
static void defpos_lsk(char s, int r, int) {
  if (s == 'L' && r == 4) { set_cursor("fpos"); return; }
  if (s == 'L' && r == 5 && CTX.dp_np) {
    double hl = CTX.hp_has ? CTX.hp_lat : POS.lat, ho = CTX.hp_has ? CTX.hp_lon : POS.lon;
    double diff = std::fmax(std::fabs(CTX.dp_nlat - hl), std::fabs(CTX.dp_nlon - ho)) * 60;
    if (diff > 10 && !CTX.dp_verify) { CTX.dp_verify = true; return; }
    XT.bias_dlat += CTX.dp_nlat - hl; XT.bias_dlon += CTX.dp_nlon - ho;
    dlog(1, "FMS position update %.4f %.4f (bias %.4f %.4f)", CTX.dp_nlat, CTX.dp_nlon, XT.bias_dlat, XT.bias_dlon);
    CTX.dp_np = false; CTX.dp_verify = false; CTX.dp_has = false; flash("POSITION UPDATED"); go_back(); return;
  }
  if (s == 'L' && r == 1) set_cursor("ref"); else if (s == 'R' && r == 5) go_back();
}
static void cb_dp(const Wpt &w) { CTX.dp_has = true; CTX.dp_w = w; }
static int defpos_fields(const char *id, int op, const char *b, const char **err) {
  if (streq(id, "fpos")) {
    if (op == FE_HAS) return 1;
    if (op == FE_PM) return -1;
    double la, lo; if (!parse_latlon(b, &la, &lo)) { *err = "INVALID ENTRY"; return 0; }
    CTX.dp_np = true; CTX.dp_nlat = la; CTX.dp_nlon = lo; CTX.dp_verify = false; return 1;
  }
  if (!streq(id, "ref")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  if (!*b) return 1;
  ask_wpt(b, pos_wpt(), cb_dp); return 1;
}

// ---------------------------------------------------------------- DATA/PERF, DISK, MAINT, CONFIG, S/W, MAINT LOG
static void dperf_build(View &v, int) {
  v.title = "DATA/PERF"; v.nopage = true;
  LB(v, 2, 1, "PERFORMANCE DATA BASE"); T(v, 3, 1, "NOT LOADED", C_Y);
  LB(v, 4, 1, "AIRCRAFT"); T(v, 5, 1, "------", C_G); LBR(v, 4, "ENGINES"); TR(v, 5, "------", C_G);
  LB(v, 6, 1, "V1/VR/V2"); T(v, 7, 1, "---/---/---", C_G); LBR(v, 6, "VREF"); TR(v, 7, "---", C_G);
  PR(v, 11, "RETURN");
}
static void ret_back(char s, int r, int) { if (s == 'R' && r == 5) go_back(); }
static void disk_build(View &v, int) {
  v.title = "DISK MENU"; v.nopage = true;
  PL(v, 3, "DISK CONTENTS"); PL(v, 5, "DISK LOAD"); PL(v, 7, "PLT DATA SAVE"); PL(v, 9, "START DATA RECORDING");
  PR(v, 11, "RETURN");
  LB(v, 10, 1, "DISK: OUTPUT/FMS PLANS");
}
static void disk_lsk(char s, int r, int) {
  if (s == 'L' && (r == 1 || r == 2)) goto_page("FMSFILES");
  else if (s == 'L' && r == 3) { save_request(); flash("PILOT DATA SAVED"); }
  else if (s == 'L' && r == 4) { dump_state("data recording"); flash("DATA RECORDED"); }
  else if (s == 'R' && r == 5) go_back();
}
static void maint_build(View &v, int) {
  v.title = "MAINT";
  PL(v, 3, "CONFIG"); PL(v, 5, "STATIC TEST"); PL(v, 7, "DYNAMIC TEST"); PL(v, 9, "S/W VERS");
  PR(v, 5, "MAINT LOG"); PR(v, 7, "CLEAR LOG"); PR(v, 11, "RETURN");
}
static void maint_lsk(char s, int r, int) {
  if (s == 'L' && r == 1) goto_page("CONFIG");
  else if (s == 'L' && (r == 2 || r == 3)) flash(POS.on_ground ? "TEST PASSED" : "ON GROUND ONLY");
  else if (s == 'L' && r == 4) goto_page("SWVERS");
  else if (s == 'R' && r == 2) goto_page("MAINTLOG");
  else if (s == 'R' && r == 3) { DBG_errors = 0; DBG_last_error = ""; flash("LOG CLEARED"); }
  else if (s == 'R' && r == 5) goto_page("DATA");
}
static void config_build(View &v, int) {
  v.title = "CONFIG"; v.nopage = true;
  bool dual = fms_dual();
  LB(v, 2, 1, "FMS"); T(v, 3, 1, dual ? "UNS-1K DUAL" : "UNS-1K SINGLE", C_G); LBR(v, 2, "SCN"); TR(v, 3, "602.0", C_G);
  if (dual) { LB(v, 10, 1, "DUAL FMS CONFIG"); PL(v, 11, SETTINGS.dual_sync ? "SYNC+INIT XFILL" : "XFILL (PULL)"); }
  LB(v, 4, 1, "SENSORS"); T(v, 5, 1, "GPS1 ADC", C_G); LBR(v, 4, "NAV DB"); TR(v, 5, navdb::cycle(), C_G);
  LB(v, 6, 1, "STEERING"); T(v, 7, 1, "ABSU NVU ROLL", C_G); LBR(v, 6, "NVU/SNS"); TR(v, 7, AP.sns ? "SNS" : "NVU", AP.sns ? C_G : C_Y);
  LB(v, 8, 1, "ABSU ROLL MODE"); T(v, 9, 1, AP.roll_mode == 3 ? "NVU" : F("%g", AP.roll_mode), AP.roll_mode == 3 ? C_G : C_C);
  LBR(v, 8, "VNAV"); TR(v, 9, "ADVISORY", C_G);
  PR(v, 11, "RETURN");
}
static void config_lsk(char s, int r, int) {
  if (s == 'R' && r == 5) go_back();
  else if (s == 'L' && r == 5 && fms_dual()) {
    if (!POS.on_ground) { flash("ON GROUND ONLY"); return; }
    SETTINGS.dual_sync = !SETTINGS.dual_sync; save_request();
    if (!SETTINGS.dual_sync) { PAIR.sync = false; PAIR.indep = false; }
  }
}
static void swvers_build(View &v, int) {
  v.title = "S/W VERSIONS"; v.nopage = true;
  LB(v, 2, 1, "FMC"); T(v, 3, 1, "602.0", C_G); LBR(v, 2, "AUX"); TR(v, 3, "2.1", C_G);
  LB(v, 4, 1, "ANA"); T(v, 5, 1, "A", C_G); LBR(v, 4, "BSTRP"); TR(v, 5, "1.1", C_G);
  LB(v, 6, 1, "ARINC"); T(v, 7, 1, "11", C_G); LBR(v, 6, "ASCB"); TR(v, 7, "----", C_G);
  LB(v, 8, 1, "NAV DB"); T(v, 9, 1, navdb::cycle(), C_G);
  PR(v, 11, "RETURN");
}
static void maintlog_build(View &v, int) {
  v.title = "MAINT LOG"; v.nopage = true;
  LB(v, 2, 1, "FMS ERRORS"); T(v, 3, 1, F("%d", DBG_errors), DBG_errors > 0 ? C_Y : C_G); LBR(v, 2, F("LOG LEVEL %d", dbg_level()));
  LB(v, 4, 1, "SEQ / LNAV MODE"); T(v, 5, 1, F("%d / %s", DBG_seq, LN.mode.c()), C_G);
  LB(v, 6, 1, "LAST ERROR"); T(v, 7, 1, sub_s(!DBG_last_error.empty() ? DBG_last_error.c() : "NONE", -24), C_C, true);
  LB(v, 8, 1, "DATALINK"); T(v, 9, 1, sub_s(DL.last_result.c(), 1, 12), C_G); LBR(v, 6, "IDENTS"); TR(v, 7, F("%d", navdb::count()), C_G);
  PL(v, 11, "DUMP"); PR(v, 3, "LOG LVL"); PR(v, 11, "RETURN");
}
static void maintlog_lsk(char s, int r, int) {
  if (s == 'L' && r == 5) { dump_state("CDU request"); flash("STATE DUMPED"); }
  else if (s == 'R' && r == 1) { dbg_level_set((dbg_level() + 1) % 3); SETTINGS.debug = dbg_level(); save_request(); }
  else if (s == 'R' && r == 5) go_back();
}

// ---------------------------------------------------------------- DATA/PLT
static void pltmenu_build(View &v, int) {
  v.title = "DATA/PLT"; v.nopage = true;
  PL(v, 3, "SID"); PL(v, 5, "STAR"); PL(v, 7, "APPROACH"); PL(v, 9, "RUNWAY");
  PR(v, 3, "AIRPORT"); PR(v, 5, "ALIGN PT"); PR(v, 7, "WAYPOINT"); PR(v, 9, "ROUTE"); PR(v, 11, "RETURN");
}
static void pltmenu_lsk(char s, int r, int) {
  static const char *L[4] = {"PSID", "PSTAR", "PAPPR", "PRWY"};
  if (s == 'L') goto_page(r <= 4 ? L[r - 1] : "PLTMENU");
  else if (r == 1) goto_page("PAPT");
  else if (r == 2) goto_page("PALIGN");
  else if (r == 3) goto_page("PILOT");
  else if (r == 4) goto_page("ROUTES");
  else if (r == 5) goto_page("DATA");
}
#define PDIR(ID, TITLE) \
  static void pd_##ID(View &v, int) { v.title = TITLE; v.nopage = true; T(v, 5, 1, "DIRECTORY EMPTY", C_C); PR(v, 11, "RETURN"); }
PDIR(PSID, "PLT SID") PDIR(PSTAR, "PLT STAR") PDIR(PAPPR, "PLT APPROACH") PDIR(PRWY, "PLT RUNWAY") PDIR(PAPT, "PLT AIRPORT") PDIR(PALIGN, "ALIGN PT")
#undef PDIR
static void pd_lsk(char s, int r, int) { if (s == 'R' && r == 5) goto_page("PLTMENU"); }

// ---------------------------------------------------------------- DATA/NAV
static void navdata_open() { UI.cur = "ident"; }
static void navdata_build(View &v, int sub) {
  v.title = "DATA/NAV";
  if (sub == 1) {
    LB(v, 2, 1, "IDENT"); FLD(v, 3, 1, "-----", C_G, "ident", 5);
    PL(v, 5, "SID"); PL(v, 7, "STAR"); PL(v, 9, "APPROACH");
    PR(v, 5, "RUNWAY"); PR(v, 7, "AIRWAY"); PR(v, 11, "RETURN");
  } else {
    // NAVDB.eff "<a> - <b>" or "<a>-<b>" / "<a>/<b>"
    char a[40] = "--", b[40] = "--";
    const char *eff = navdb::eff(); if (!eff) eff = "";
    const char *sep = std::strstr(eff, " - ");
    if (sep) {
      char t[40]; std::snprintf(t, sizeof t, "%.*s", (int)(sep - eff), eff); trim(t, a, sizeof a);
      trim(sep + 3, b, sizeof b);
    } else {
      const char *p = eff; while (*p == ' ') p++;
      int l = 0; while (p[l] && p[l] != ' ' && p[l] != '-' && p[l] != '/') l++;
      const char *q = p + l; while (*q == ' ') q++;
      if (l && (*q == '-' || *q == '/')) {
        q++; while (*q == ' ') q++;
        int m = 0; while (q[m] && q[m] != ' ') m++;
        if (m) { std::snprintf(a, sizeof a, "%.*s", l, p); std::snprintf(b, sizeof b, "%.*s", m, q); }
      }
    }
    LB(v, 2, 1, "ACTIVE"); LBR(v, 2, "INACTIVE");
    LB(v, 3, 1, "AIRAC"); T(v, 3, 7, navdb::cycle(), C_G); TR(v, 3, "----", C_G);
    LB(v, 4, 1, "EFFECTIVE"); T(v, 5, 1, a, C_G, true);
    LB(v, 6, 1, "EXPIRES"); T(v, 7, 1, b, C_G, true);
    LB(v, 8, 1, "REGION"); T(v, 9, 1, "WORLDWIDE", C_G); TR(v, 9, "-----", C_G);
    LB(v, 10, 1, "STANDARD/EXTENDED"); PR(v, 11, "RETURN");
  }
}
static void nd_reset(const char *kind) {
  CTX.nd_kind = kind; CTX.nd_has_apt = false; CTX.nd_rwy = ""; CTX.nd_proc = ""; CTX.nd_trans = ""; CTX.nd_fix = ""; CTX.nd_awy = "";
}
static void navdata_lsk(char s, int r, int) {
  static const char *K[3] = {"SID", "STAR", "APPCH"};
  if (s == 'L' && r == 1) set_cursor("ident");
  else if (s == 'L' && r >= 2 && r <= 4) { nd_reset(K[r - 2]); goto_page("NDPROC"); }
  else if (s == 'R' && r == 2) { nd_reset("RWY"); goto_page("NDRWY"); }
  else if (s == 'R' && r == 3) { nd_reset(""); goto_page("NDAWY"); }
  else if (s == 'R' && r == 5) goto_page("DATA");
}
static int navdata_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "ident")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  if (!*b) return 1;
  static Wpt c[32];
  double la = POS.lat, lo = POS.lon;
  int n = lookup_ident(b, &la, &lo, nullptr, c, 32);
  if (n == 0) { Wpt *p = pilot_find(b); if (p) { c[0] = *p; n = 1; } }
  if (n == 0) { static Wpt w, cc[32]; int nc; const char *e; Wpt pw = pos_wpt(); if (make_wpt_from_entry(b, &pw, &w, cc, &nc, &e)) { c[0] = w; n = 1; } }
  if (n == 0) { *err = "NOT IN DATA BASE"; return 0; }
  confirm_wpt(c, n, nullptr);
  return 1;
}

// procedure review
static const char *ND_[400];
static int nd_kindi() { return CTX.nd_kind == "STAR" ? navdb::CIFP_STAR : CTX.nd_kind == "APPCH" ? navdb::CIFP_APPCH : navdb::CIFP_SID; }
enum { ND_RWY, ND_PROC, ND_TRANS };
static int nd_list(int which, const char **out) {
  if (!CTX.nd_has_apt) return 0;
  const char *icao = CTX.nd_apt.id.c();
  if (which == ND_RWY) return runway_list(icao, out, 400);
  if (which == ND_TRANS) return CTX.nd_proc.empty() ? 0 : proc_transitions(icao, nd_kindi(), CTX.nd_proc.c(), out, 400);
  if (CTX.nd_kind == "STAR") {
    static const char *all[400], *rws[64];
    int na = procs_for(icao, navdb::CIFP_STAR, nullptr, all, 400), n = 0;
    for (int i = 0; i < na; i++) { int nr = proc_runways(icao, navdb::CIFP_STAR, all[i], rws, 64); if (rwy_ok(rws, nr, CTX.nd_rwy.c())) out[n++] = all[i]; }
    return n;
  }
  if (CTX.nd_kind == "APPCH") {
    static const char *all[400];
    int na = procs_for(icao, navdb::CIFP_APPCH, nullptr, all, 400), n = 0;
    for (int i = 0; i < na; i++) {
      const char *x = all[i];
      char num[5] = {0}; bool hn = false;
      auto al = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
      if (al(x[0]) && x[1] >= '0' && x[1] <= '9' && x[2] >= '0' && x[2] <= '9') { num[0] = x[1]; num[1] = x[2]; if (al(x[3])) num[2] = x[3]; hn = true; }
      if (!hn || CTX.nd_rwy.empty() || streq(F("RW%s", num), CTX.nd_rwy.c())) out[n++] = x;
    }
    return n;
  }
  return procs_for(icao, navdb::CIFP_SID, CTX.nd_rwy.c(), out, 400);
}
static int nd_which(const char *c) { return streq(c, "rwy") ? ND_RWY : streq(c, "proc") ? ND_PROC : streq(c, "trans") ? ND_TRANS : -1; }
static Item ND_ITEMS[MAXI];
static int nd_items() {
  if (!CTX.nd_has_apt || CTX.nd_proc.empty()) return 0;
  const char *icao = CTX.nd_apt.id.c();
  Wpt start = CTX.nd_apt; bool rw_start = false;
  if (!CTX.nd_rwy.empty()) {
    navdb::CifpRwy *r = nullptr;
    if (get_runway(icao, CTX.nd_rwy.c(), &r) && r) {
      start = Wpt(); start.id = CTX.nd_rwy; start.lat = r->lat; start.lon = r->lon; start.kind = "RWY"; start.elev = r->elev; start.hdg = r->hdg; rw_start = true;
    }
  }
  static const navdb::CifpLeg *legs[400];
  int nl = proc_legs(icao, nd_kindi(), CTX.nd_proc.c(), CTX.nd_rwy.empty() ? nullptr : CTX.nd_rwy.c(), CTX.nd_trans.empty() ? nullptr : CTX.nd_trans.c(), legs, 400);
  const char *kind = CTX.nd_kind == "APPCH" ? "APP" : CTX.nd_kind.c();
  double elev = has(start.elev) ? start.elev : nz(CTX.nd_apt.elev);
  int n = 0;
  if (CTX.nd_kind == "SID" && rw_start) ND_ITEMS[n++] = item_wpt(start);
  n += proc_items(kind, icao, CTX.nd_proc.c(), &start, elev, legs, nl, ND_ITEMS + n, MAXI - n);
  return n;
}
static int ndproc_n() { int w = nd_which(UI.cur.c()); if (w < 0) return 1; int n = nd_list(w, ND_); int p = (n + 7) / 8; return p < 1 ? 1 : p; }
static void ndproc_open() { UI.cur = "apt"; }
static const char *nd_name() { return CTX.nd_kind == "STAR" ? "STAR" : CTX.nd_kind == "APPCH" ? "APPR" : "SID"; }
static void ndproc_build(View &v, int sub) {
  const char *name = nd_name();
  v.title = F("NAV/%s", name);
  int w = nd_which(UI.cur.c());
  if (w >= 0) {
    const char *lab = w == ND_RWY ? "SEL RUNWAY" : w == ND_PROC ? F("SEL %s", name) : "SEL TRANS";
    int n = nd_list(w, ND_);
    list_left(v, sub, lab, ND_, n, w == ND_RWY ? rwy_short : (w == ND_PROC && CTX.nd_kind == "APPCH") ? app_name : nullptr);
  }
  LBR(v, 2, "AIRPORT"); FLD(v, 3, 1, CTX.nd_has_apt ? CTX.nd_apt.id.c() : "----", C_G, "apt", 4, true);
  LBR(v, 4, "RUNWAY"); FLD(v, 5, 1, !CTX.nd_rwy.empty() ? rwy_short(CTX.nd_rwy.c()) : "--", C_G, "rwy", 3, true);
  LBR(v, 6, name);
  FLD(v, 7, 1, !CTX.nd_proc.empty() ? (CTX.nd_kind == "APPCH" ? app_name(CTX.nd_proc.c()) : CTX.nd_proc.c()) : "------", C_G, "proc", 6, true);
  LBR(v, 8, "TRANS"); FLD(v, 9, 1, !CTX.nd_trans.empty() ? CTX.nd_trans.c() : "------", C_G, "trans", 6, true);
  if (!CTX.nd_proc.empty() && !has_cur()) PL(v, 11, F("%s LEGS", name));
  PR(v, 11, "RETURN");
}
static void ndproc_lsk(char s, int r, int) {
  static const char *F4[4] = {"apt", "rwy", "proc", "trans"};
  if (s == 'R' && r <= 4) { set_cursor(F4[r - 1]); UI.sub = 1; }
  else if (s == 'R' && r == 5) goto_page("NAVDATA");
  else if (s == 'L' && r == 5 && !CTX.nd_proc.empty()) goto_page("NDLEGS");
}
static int ndproc_fields(const char *id, int op, const char *b, const char **err) {
  int w = nd_which(id); bool apt = streq(id, "apt");
  if (op == FE_HAS) return w >= 0 || apt;
  if (op == FE_PM || (w < 0 && !apt)) return -1;
  if (apt) {
    if (!is_alpha4(b)) { *err = "INVALID ENTRY"; return 0; }
    Wpt a; if (!get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
    S8 k = CTX.nd_kind; nd_reset(k.c()); CTX.nd_has_apt = true; CTX.nd_apt = a;
    UI.cur = CTX.nd_kind == "SID" ? "rwy" : "proc"; UI.sub = 1; return 1;
  }
  if (*b) {
    int n = nd_list(w, ND_);
    const char *x = pick(ND_, n, b, (w == ND_PROC && CTX.nd_kind == "APPCH") ? app_name : nullptr);
    if (!x) { *err = "INVALID ENTRY"; return 0; }
    if (w == ND_RWY) { CTX.nd_rwy = x; CTX.nd_proc = ""; CTX.nd_trans = ""; }
    else if (w == ND_PROC) { CTX.nd_proc = x; CTX.nd_trans = ""; }
    else CTX.nd_trans = x;
  }
  const char *nf = w == ND_RWY ? "proc" : w == ND_PROC ? "trans" : nullptr;
  if (nf && streq(nf, "trans") && nd_list(ND_TRANS, ND_) == 0) nf = nullptr;
  if (nf) { UI.cur = nf; UI.sub = 1; } else UI.cur = "";
  return 1;
}
static int ndlegs_n() { int n = nd_items(); int p = (n + 3) / 4; return p < 1 ? 1 : p; }
static void ndlegs_build(View &v, int sub) {
  v.title = F("NAV/%s", nd_name());
  int n = nd_items();
  const Wpt *prev = nullptr;
  for (int i = 1; i <= (sub - 1) * 4 && i <= n; i++) if (ND_ITEMS[i - 1].t == IT_WPT) prev = &ND_ITEMS[i - 1].w;
  for (int i = 1; i <= 4; i++) {
    int k = (sub - 1) * 4 + i;
    if (k > n) break;
    const Item &it = ND_ITEMS[k - 1];
    int r = LSKROW[i];
    T(v, r, 1, num2(k), C_W);
    if (it.t == IT_WPT) {
      T(v, r, 4, F("%s%s", it.w.id.c(), it.ovfly ? "*" : ""), C_G);
      if (prev) {
        double c = norm360(gc_brg(prev->lat, prev->lon, it.w.lat, it.w.lon) - magvar_at(it.w.lat, it.w.lon));
        TR(v, r - 1, crs_deg(c), C_G, true, 8); TR(v, r - 1, F("%sNM", fmt_dist(gc_dist(prev->lat, prev->lon, it.w.lat, it.w.lon))), C_G, true, 17);
      }
      if (it.alt.has()) TR(v, r, cons_txt(it.alt), C_G);
      prev = &it.w;
    } else T(v, r, 4, !it.label.empty() ? it.label.c() : "DISC", C_W);
  }
  if (n == 0) T(v, 5, 1, "NO LEGS", C_C);
  PR(v, 11, "RETURN");
}
static void ndlegs_lsk(char s, int r, int) { if (s == 'R' && r == 5) goto_page("NDPROC"); }

static int ndrwy_n() {
  if (CTX.nd_has_apt && CTX.nd_rwy.empty()) { int n = runway_list(CTX.nd_apt.id.c(), ND_, 400); int p = (n + 7) / 8; return p < 1 ? 1 : p; }
  return 1;
}
static void ndrwy_open() { UI.cur = "apt"; }
static void ndrwy_build(View &v, int sub) {
  v.title = "NAV/RNWY";
  LBR(v, 2, "AIRPORT"); FLD(v, 3, 1, CTX.nd_has_apt ? CTX.nd_apt.id.c() : "----", C_G, "apt", 4, true);
  LBR(v, 4, "RUNWAY"); FLD(v, 5, 1, !CTX.nd_rwy.empty() ? rwy_short(CTX.nd_rwy.c()) : "--", C_G, "rwy", 3, true);
  if (CTX.nd_has_apt && CTX.nd_rwy.empty()) { int n = runway_list(CTX.nd_apt.id.c(), ND_, 400); list_left(v, sub, "SEL RUNWAY", ND_, n, rwy_short); }
  if (!CTX.nd_rwy.empty()) {
    navdb::CifpRwy *r = nullptr;
    if (get_runway(CTX.nd_apt.id.c(), CTX.nd_rwy.c(), &r) && r) {
      LB(v, 2, 1, CTX.nd_rwy.c());
      T(v, 3, 1, fmt_lat(r->lat), C_G); T(v, 4, 1, fmt_lon(r->lon), C_G);
      LB(v, 6, 1, "CRS"); T(v, 7, 1, crs_deg(norm360(nz(r->hdg) - magvar_at(r->lat, r->lon))), C_G);
      LB(v, 8, 1, "ELEV"); T(v, 9, 1, F("%d", (int)std::floor(nz(r->elev) + 0.5)), C_G);
      if (has(r->len)) { LBR(v, 6, "LENGTH FT"); TR(v, 7, F("%d", (int)std::floor(r->len * 3.28084 + 0.5)), C_G); }
    }
  }
  PR(v, 11, "RETURN");
}
static void ndrwy_lsk(char s, int r, int) {
  if (s == 'R' && r == 1) set_cursor("apt");
  else if (s == 'R' && r == 2) { CTX.nd_rwy = ""; set_cursor("rwy"); }
  else if (s == 'R' && r == 5) goto_page("NAVDATA");
}
static int ndrwy_fields(const char *id, int op, const char *b, const char **err) {
  bool apt = streq(id, "apt"), rwy = streq(id, "rwy");
  if (op == FE_HAS) return apt || rwy;
  if (op == FE_PM || !(apt || rwy)) return -1;
  if (apt) {
    if (!is_alpha4(b)) { *err = "INVALID ENTRY"; return 0; }
    Wpt a; if (!get_airport(b, &a)) { *err = "NOT IN DATA BASE"; return 0; }
    nd_reset("RWY"); CTX.nd_has_apt = true; CTX.nd_apt = a; UI.cur = "rwy"; UI.sub = 1; return 1;
  }
  if (!CTX.nd_has_apt) return 0;
  int n = runway_list(CTX.nd_apt.id.c(), ND_, 400);
  const char *x = pick(ND_, n, b); if (!x) { *err = "INVALID ENTRY"; return 0; }
  CTX.nd_rwy = x; return 1;
}

// airway review: the fixes of an airway in chain order from an end point of the component holding `near`
static S8 AC_[400];
static int awy_chain(const char *name, const char *near) {
  static const navdb::AwySeg *segs[2000];
  int ns = navdb::airway_segments(name, segs, 2000);
  if (ns <= 0) return 0;
  static S8 node[800]; static int deg[800]; int nn = 0;
  auto idx = [&](const char *id) { for (int i = 0; i < nn; i++) if (node[i] == id) return i; if (nn < 800) { node[nn] = id; deg[nn] = 0; return nn++; } return -1; };
  static int ea[2000], eb[2000];
  for (int s = 0; s < ns; s++) { ea[s] = idx(segs[s]->a); eb[s] = idx(segs[s]->b); if (ea[s] >= 0) deg[ea[s]]++; if (eb[s] >= 0) deg[eb[s]]++; }
  int st = -1;
  if (near && *near) for (int i = 0; i < nn; i++) if (node[i] == near) { st = i; break; }
  if (st < 0) st = 0;
  // component ends (BFS)
  static bool seen[800]; static int q[800];
  for (int i = 0; i < nn; i++) seen[i] = false;
  int nq = 0, h = 0, end = -1; q[nq++] = st; seen[st] = true;
  while (h < nq) {
    int x = q[h++];
    if (deg[x] == 1 && end < 0) end = x;
    for (int s = 0; s < ns; s++) {
      int y = ea[s] == x ? eb[s] : (eb[s] == x ? ea[s] : -1);
      if (y >= 0 && !seen[y]) { seen[y] = true; q[nq++] = y; }
    }
  }
  int a = end >= 0 ? end : st;
  for (int i = 0; i < nn; i++) seen[i] = false;
  int n = 0, x = a;
  while (x >= 0 && !seen[x] && n < 400) {
    seen[x] = true; AC_[n++] = node[x];
    int nx = -1;
    for (int s = 0; s < ns && nx < 0; s++) {
      int y = ea[s] == x ? eb[s] : (eb[s] == x ? ea[s] : -1);
      if (y >= 0 && !seen[y]) nx = y;
    }
    x = nx;
  }
  return n;
}
static int ndawy_n() {
  if (!CTX.nd_awy.empty()) { int n = awy_chain(CTX.nd_awy.c(), CTX.nd_fix.c()); int p = (n + 7) / 8; return p < 1 ? 1 : p; }
  if (!CTX.nd_fix.empty()) { int n = airways_at(CTX.nd_fix.c(), ND_, 400); int p = (n + 7) / 8; return p < 1 ? 1 : p; }
  return 1;
}
static void ndawy_open() { UI.cur = "fix"; }
static void ndawy_build(View &v, int sub) {
  v.title = "AIRWAYS";
  if (!CTX.nd_awy.empty()) {
    int n = awy_chain(CTX.nd_awy.c(), CTX.nd_fix.c());
    LB(v, 2, 1, CTX.nd_awy.c());
    for (int i = 1; i <= 8; i++) {
      int k = (sub - 1) * 8 + i;
      if (k > n) break;
      int col = i <= 4 ? 1 : 13, r = 2 + ((i - 1) % 4) * 2 + 1;
      T(v, r, col, num2(k), C_W); T(v, r, col + 3, AC_[k - 1].c(), AC_[k - 1] == CTX.nd_fix ? C_C : C_G);
    }
  } else {
    LBR(v, 2, "NAVAID/FIX"); FLD(v, 3, 1, !CTX.nd_fix.empty() ? CTX.nd_fix.c() : "-----", C_G, "fix", 5, true);
    if (!CTX.nd_fix.empty()) {
      int n = airways_at(CTX.nd_fix.c(), ND_, 400);
      list_left(v, sub, "SEL AIRWAY", ND_, n, nullptr);
      if (n == 0) T(v, 5, 1, "NO AIRWAYS", C_C);
      if (!has_cur()) UI.cur = "awy";
    }
  }
  PR(v, 11, "RETURN");
}
static void ndawy_lsk(char s, int r, int) {
  if (s == 'R' && r == 5) { if (!CTX.nd_awy.empty()) { CTX.nd_awy = ""; UI.sub = 1; UI.cur = "awy"; } else goto_page("NAVDATA"); }
  else if (s == 'R' && r == 1 && CTX.nd_awy.empty()) set_cursor("fix");
}
static int ndawy_fields(const char *id, int op, const char *b, const char **err) {
  bool fix = streq(id, "fix"), awy = streq(id, "awy");
  if (op == FE_HAS) return fix || awy;
  if (op == FE_PM || !(fix || awy)) return -1;
  if (fix) { if (!*b) return 1; nd_reset(""); CTX.nd_fix = b; UI.sub = 1; UI.cur = "awy"; return 1; }
  int n = airways_at(CTX.nd_fix.c(), ND_, 400);
  const char *x = pick(ND_, n, b); if (!x) { *err = "INVALID ENTRY"; return 0; }
  CTX.nd_awy = x; UI.sub = 1; return 1;
}

// the pilot waypoint directory returns to the DATA/PLT menu (wraps the uns_pages.lua PILOT lsk)
static void (*pilot_lsk_old)(char, int, int) = nullptr;
static void pilot_lsk_new(char s, int r, int sub) { if (s == 'R' && r == 5) goto_page("PLTMENU"); else if (pilot_lsk_old) pilot_lsk_old(s, r, sub); }

// ---------------------------------------------------------------- FPL MENU, invert
bool fpl_invert(const char **err) {
  static Item en[MAXI], out[MAXI];
  int ne = 0;
  if (FPL.has_orig && !(FPL.n >= 1 && IT(1).proc == "ORIG")) { en[ne] = item_wpt(FPL.orig); en[ne].proc = "ORIG"; ne++; }
  for (int k = 1; k <= FPL.n && ne < MAXI; k++) {
    const Item &it = IT(k);
    const S8 &p = it.proc;
    if (it.t == IT_WPT && p != "SID" && p != "STAR" && p != "APP" && p != "MAP" && p != "RWYDEP" && p != "RWYARR") en[ne++] = it;
  }
  if (ne < 2) { *err = "NO FPL"; return false; }
  Wpt orig = FPL.orig; bool ho = FPL.has_orig;
  int no = 0;
  for (int i = ne - 1; i >= 0; i--) {
    const Item &it = en[i];
    const Item *nx = i + 1 < ne ? &en[i + 1] : nullptr;
    Wpt w = it.w;
    if (it.proc == "ORIG" && ho) w = orig;
    Item ni = item_wpt(w);
    ni.via = nx ? (nx->via.empty() ? "" : nx->via.c()) : "DIR";
    if (nx && nx->via.empty()) ni.via = "";
    ni.ovfly = it.ovfly;
    out[no++] = ni;
  }
  // Lua: via = nx and nx.via or "DIR" (a nil via of the next item gives "DIR")
  for (int i = 0; i < no; i++) {
    int src = ne - 1 - i;
    const Item *nx = src + 1 < ne ? &en[src + 1] : nullptr;
    out[i].via = (nx && !nx->via.empty()) ? nx->via.c() : "DIR";
  }
  out[0].via = "";
  if (out[0].w.kind == "APT") out[0].proc = "ORIG";
  if (out[no - 1].w.kind == "APT") out[no - 1].proc = "DEST";
  FPL.n = no; for (int i = 0; i < no; i++) FPL.items[i] = out[i];
  FPL.has_orig = out[0].proc == "ORIG"; if (FPL.has_orig) FPL.orig = out[0].w;
  FPL.has_dest = out[no - 1].proc == "DEST"; if (FPL.has_dest) FPL.dest = out[no - 1].w;
  FPL.dep = Dep(); FPL.arr = ArrP();
  lnav_set_leg_item(0, 0, "FPL inverted");
  fpl_changed("inverted");
  return true;
}
static void fplmenu_build(View &v, int sub) {
  v.title = "FPL MENU";
  const char *m = CTX.fpl_mode.c();
  auto opt = [&](int row, const char *txt, const char *mode) { if (streq(m, mode)) T(v, row, 2, txt, C_C, true); else PL(v, row, txt); };
  if (sub == 1) {
    opt(3, "NORMAL", "NORMAL"); opt(5, "CLEARANCE", "CLEARANCE"); opt(7, "PPOS TO WPT", "PPOS");
    PL(v, 9, "DEPART");
    if (CTX.clr_armed) { PRI(v, 11, "DELETE FPL"); T(v, 11, 1, F("%cDELETE FPL", ARR_L), C_Y); } else PL(v, 11, "DELETE FPL");
    if (cur_is("store")) { LBR(v, 2, "ROUTE NAME"); FLD(v, 3, 1, "", C_G, "store", 8, true); } else PR(v, 3, "STORE FPL");
    if (xfill_avail("FPL")) PR(v, 5, "XFILL FPL");
    PR(v, 7, "RAIM PRED"); PR(v, 9, "ARRIVE"); PR(v, 11, "RETURN");
  } else {
    opt(3, "COMPRESSED", "COMPRESSED"); opt(5, "WPT TO DEST", "DEST"); opt(7, "WPT DEFN", "DEFN");
    PL(v, 9, "FPL WINDS"); PL(v, 11, "APPR PLAN");
    if (CTX.inv_armed) PRI(v, 3, "INVERT FPL"); else PR(v, 3, "INVERT FPL");
    PR(v, 5, "TEMP COMP"); PR(v, 7, "FLT LOG"); PR(v, 9, "UNILINK RTE"); PR(v, 11, "RETURN");
  }
}
static void fplmenu_lsk(char s, int r, int sub) {
  auto mode = [](const char *m) { CTX.fpl_mode = m; goto_page("FPL"); };
  if (!(s == 'L' && r == 5 && sub == 1)) CTX.clr_armed = false;
  if (!(s == 'R' && r == 1 && sub == 2)) CTX.inv_armed = false;
  if (sub == 1) {
    if (s == 'L') {
      if (r == 1) mode("NORMAL"); else if (r == 2) mode("CLEARANCE"); else if (r == 3) mode("PPOS");
      else if (r == 4) goto_page("DEPART");
      else if (r == 5) {
        if (CTX.clr_armed) { fpl_clear(); lnav_set_leg_item(0, 0, "delete fpl"); CTX.clr_armed = false; goto_page("FPL"); }
        else CTX.clr_armed = true;
      }
    } else {
      if (r == 1) set_cursor("store");
      else if (r == 2) { if (xfill_avail("FPL")) fms_xfill("FPL"); }
      else if (r == 3) goto_page("RAIMPRED");
      else if (r == 4) goto_page("ARRIVE");
      else if (r == 5) goto_page("FPL");
    }
  } else {
    if (s == 'L') {
      if (r == 1) mode("COMPRESSED"); else if (r == 2) mode("DEST"); else if (r == 3) mode("DEFN");
      else if (r == 4) goto_page("FPLWIND"); else if (r == 5) goto_page("APPRPLAN");
    } else {
      if (r == 1) {
        if (CTX.inv_armed) { CTX.inv_armed = false; const char *e = nullptr; if (fpl_invert(&e)) { CTX.fpl_mode = "NORMAL"; goto_page("FPL"); } else flash(e); }
        else CTX.inv_armed = true;
      } else if (r == 2) goto_page("TEMPCOMP");
      else if (r == 3) goto_page("FLTLOG");
      else if (r == 4) goto_page("SBFPL");
      else if (r == 5) goto_page("FPL");
    }
  }
}
static int fplmenu_fields(const char *id, int op, const char *b, const char **err) {
  if (!streq(id, "store")) return op == FE_HAS ? 0 : -1;
  if (op == FE_HAS) return 1;
  if (op == FE_PM) return -1;
  const char *name = *b ? b : F("%s%s", FPL.has_orig ? FPL.orig.id.c() : "", FPL.has_dest ? FPL.dest.id.c() : "");
  if (!*name) { *err = "NO FPL"; return 0; }
  store_route(name); flash(F("STORED %s", name)); return 1;
}

// ---------------------------------------------------------------- FPL WIND
static int wind_rows(int *l) { int n = 0; for (int k = 1; k <= FPL.n; k++) if (IT(k).t == IT_WPT) l[n++] = k; return n; }
static bool hasw(const Item &x) { return x.t == IT_WPT && has(x.wind_dir); }
bool fpl_wind_at3(int k, double *wd, double *ws, bool *interp) {
  if (k >= 1 && k <= FPL.n && has(IT(k).wind_dir)) { *wd = IT(k).wind_dir; *ws = IT(k).wind_spd; *interp = false; return true; }
  int a = 0, b = 0;
  for (int j = k - 1; j >= 1; j--) if (j <= FPL.n && hasw(IT(j))) { a = j; break; }
  for (int j = k + 1; j <= FPL.n; j++) if (hasw(IT(j))) { b = j; break; }
  *interp = true;
  if (a && b) {
    double f = (double)(k - a) / (b - a);
    const Item &A = IT(a), &B = IT(b);
    double ax = std::sin(A.wind_dir * D2R) * A.wind_spd, ay = std::cos(A.wind_dir * D2R) * A.wind_spd;
    double bx = std::sin(B.wind_dir * D2R) * B.wind_spd, by = std::cos(B.wind_dir * D2R) * B.wind_spd;
    double x = ax + (bx - ax) * f, y = ay + (by - ay) * f;
    *wd = norm360(std::atan2(x, y) * R2D); *ws = std::sqrt(x * x + y * y); return true;
  }
  int c = a ? a : b;
  if (c) { *wd = IT(c).wind_dir; *ws = IT(c).wind_spd; return true; }
  return false;
}
bool fpl_wind_at(int k, double *wd, double *ws) { bool i; return fpl_wind_at3(k, wd, ws, &i); }
static int fplwind_n() { int l[MAXI]; int n = wind_rows(l); int p = (n + 4) / 5; return p < 1 ? 1 : p; }
static void fplwind_build(View &v, int sub) {
  v.title = "FPL WIND";
  int l[MAXI]; int n = wind_rows(l);
  for (int i = 1; i <= 5; i++) {
    int idx = (sub - 1) * 5 + i; if (idx > n) break;
    int k = l[idx - 1], r = LSKROW[i];
    T(v, r, 1, num2(k), C_W); T(v, r, 4, IT(k).w.id.c(), C_G);
    double d, s; bool ip;
    bool ok = fpl_wind_at3(k, &d, &s, &ip);
    const char *txt = ok ? F("%03d%cT/%3d", (int)lua_mod(std::floor(d + 0.5), 360), DEG, (int)std::floor(s + 0.5)) : F("---%cT/---", DEG);
    FLD(v, r, 1, txt, (ok && !ip) ? C_C : C_G, F("w%d", i), 9, true);
  }
}
static void fplwind_lsk(char s, int r, int) { if (s == 'R') set_cursor(F("w%d", r)); }
static int fplwind_fields(const char *id, int op, const char *b, const char **err) {
  bool w = id[0] == 'w' && id[1] >= '0' && id[1] <= '9' && !id[2];
  if (op == FE_HAS) return w;
  if (!w || op == FE_PM) return -1;
  int i = id[1] - '0';
  int l[MAXI]; int n = wind_rows(l);
  int idx = (UI.sub - 1) * 5 + i;
  if (idx > n || idx < 1) return 0;
  Item &it = IT(l[idx - 1]);
  if (streq(b, "0") || streq(b, "DEL")) { it.wind_dir = NIL; it.wind_spd = NIL; save_request(); return 1; }
  double d = NIL, sp = NIL;
  const char *sl = std::strchr(b, '/');
  if (sl) {
    char a[8]; int la = (int)(sl - b);
    if (la >= 1 && la <= 3) { std::snprintf(a, sizeof a, "%.*s", la, b); if (is_digits(a) && is_digits(sl + 1)) { d = tonum(a); sp = tonum(sl + 1); } }
  } else if (is_digits(b) && (slen(b) == 5 || slen(b) == 6)) {
    char a[4]; std::snprintf(a, sizeof a, "%.3s", b); d = tonum(a); sp = tonum(b + 3);
  }
  if (isnil(d) || d > 360 || isnil(sp) || sp > 300) { *err = "INVALID ENTRY"; return 0; }
  it.wind_dir = lua_mod(d, 360); it.wind_spd = sp; save_request(); return 1;
}
static void fplwind_prevnext(int d) { int n = fplwind_n(); UI.sub = (int)lua_mod(UI.sub - 1 + d, n) + 1; }

// ---------------------------------------------------------------- APPR PLAN / RAIM PRED / FLT LOG
static int appr_list(int *l) { int n = 0; for (int k = 1; k <= FPL.n; k++) if (IT(k).proc == "APP" || IT(k).proc == "MAP") l[n++] = k; return n; }
static int apprplan_n() { int l[MAXI]; int n = appr_list(l); int p = (n + 3) / 4; return p < 1 ? 1 : p; }
static void apprplan_build(View &v, int sub) {
  v.title = "APPR PLAN";
  int l[MAXI]; int n = appr_list(l);
  if (n == 0) T(v, 5, 1, "NO APPROACH IN FPL", C_C);
  const Wpt *prev = nullptr;
  int pi = (sub - 1) * 4;
  if (pi >= 1 && pi <= n) { const Item &x = IT(l[pi - 1]); if (x.t == IT_WPT) prev = &x.w; }
  for (int i = 1; i <= 4; i++) {
    int idx = (sub - 1) * 4 + i; if (idx > n) break;
    int k = l[idx - 1], r = LSKROW[i];
    const Item &it = IT(k);
    T(v, r, 1, num2(k), C_W);
    if (it.t == IT_WPT) {
      T(v, r, 4, it.w.id.c(), it.proc == "MAP" ? C_C : C_G);
      if (prev) {
        TR(v, r - 1, crs_deg(norm360(gc_brg(prev->lat, prev->lon, it.w.lat, it.w.lon) - magvar_at(it.w.lat, it.w.lon))), C_G, true, 8);
        TR(v, r - 1, F("%sNM", fmt_dist(gc_dist(prev->lat, prev->lon, it.w.lat, it.w.lon))), C_G, true, 17);
      }
      if (it.alt.has()) TR(v, r, cons_txt(it.alt), C_G);
      prev = &it.w;
    } else T(v, r, 4, it.label.c(), C_W);
  }
  LB(v, 2, 1, !FPL.arr.app.empty() ? app_name(FPL.arr.app.c()) : "");
  PR(v, 11, "RETURN");
}
static void apprplan_lsk(char s, int r, int) { if (s == 'R' && r == 5) goto_page("FPLMENU", 2, true); }
static void raim_build(View &v, int) {
  v.title = "RAIM PRED"; v.nopage = true;
  LB(v, 2, 1, "DEST"); T(v, 3, 1, FPL.has_dest ? FPL.dest.id.c() : "----", C_G);
  LBR(v, 2, "ETA"); TR(v, 3, hhmm(PERF.eta_dest), C_G);
  LB(v, 4, 1, "RAIM AT ETA +/-15 MIN"); T(v, 5, 1, FPL.has_dest ? "AVAILABLE" : "------", C_G);
  LB(v, 6, 1, "APPR RAIM"); T(v, 7, 1, FPL.has_dest ? "AVAILABLE" : "------", C_G);
  PR(v, 11, "RETURN");
}
static void raim_lsk(char s, int r, int) { if (s == 'R' && r == 5) goto_page("FPLMENU", 1, true); }
static void fltlog_build(View &v, int) {
  v.title = "FLT LOG"; v.nopage = true;
  LB(v, 2, 1, "TAKEOFF"); T(v, 3, 1, hhmm(PERF.takeoff_z), C_G);
  LBR(v, 2, "LANDING"); TR(v, 3, hhmm(PERF.land_z), C_G);
  double at = PERF.airborne_t;
  LB(v, 4, 1, "FLIGHT TIME"); T(v, 5, 1, has(PERF.takeoff_z) ? F("%d+%02d", (int)std::floor(at / 3600), (int)std::floor(lua_mod(at, 3600) / 60)) : "-+--", C_G);
  LBR(v, 4, "FUEL USED"); TR(v, 5, F("%d", (int)std::floor(PERF.used)), C_G);
  LB(v, 6, 1, "FUEL TAKEOFF"); T(v, 7, 1, has(PERF.takeoff_fuel) ? F("%d", (int)std::floor(PERF.takeoff_fuel)) : "-----", C_G);
  LBR(v, 6, "FUEL ONBOARD"); TR(v, 7, F("%d", (int)std::floor(POS.fob)), C_G);
  LB(v, 8, 1, "FLT NBR"); T(v, 9, 1, !FPL.flt_id.empty() ? FPL.flt_id.c() : "-------", C_G);
  PR(v, 11, "RETURN");
}

// ---------------------------------------------------------------- HOLD ENTRY
static const char *E3[3] = {"DIRECT", "PARALLEL", "TEARDROP"};
static const char *E3S[3] = {"DRECT", "PARLL", "TRDRP"};
static const char *entry_options(const Hold *h, bool ok[3]) {
  double trk = NIL;
  const char *autoe = lnav_hold_entry(h, &trk);
  double ib = has(h->inbd_true) ? h->inbd_true : norm360(h->inbd + magvar_at(h->fix.lat, h->fix.lon));
  double rel = norm180(nz(trk, POS.trk) - (ib + 180));
  double rh = h->turn == 'R' ? -rel : rel;
  for (int i = 0; i < 3; i++) ok[i] = streq(autoe, E3[i]);
  auto nearb = [&](double b) { return std::fabs(norm180(rh - b)) <= 20; };
  if (nearb(0)) { ok[2] = true; ok[1] = true; }
  if (nearb(70)) { ok[2] = true; ok[0] = true; }
  if (nearb(-110)) { ok[1] = true; ok[0] = true; }
  return autoe;
}
static void holdentry_build(View &v, int) {
  v.title = "HOLD ENTRY"; v.nopage = true;
  const Hold *h = CTX.hd_has ? HD() : nullptr;
  if (!h || !h->fix.valid()) { T(v, 5, 1, "NO HOLD DEFINED", C_C); PR(v, 11, "RETURN"); return; }
  bool ok[3]; const char *autoe = entry_options(h, ok);
  bool man = !h->entry.empty() && h->entry != "AUTO";
  const char *cur = man ? h->entry.c() : autoe;
  LB(v, 2, 1, F("FIX %s", h->fix.id.c()));
  for (int i = 0; i < 3; i++) {
    int r = LSKROW[i + 1];
    if (streq(E3[i], cur)) T(v, r, 2, E3S[i], C_C);
    else if (ok[i]) PL(v, r, E3S[i]);
    else T(v, r, 2, E3S[i], C_G, true);
  }
  if (man) PL(v, 9, "AUTO");
  const char *as = autoe;
  for (int i = 0; i < 3; i++) if (streq(autoe, E3[i])) as = E3S[i];
  LBR(v, 2, "COMPUTED"); TR(v, 3, as, C_G);
  PR(v, 11, "RETURN");
}
static void holdentry_lsk(char s, int r, int) {
  if (s == 'R' && r == 5) { UI.page = "HOLD"; UI.sub = 1; UI.cur = ""; return; }
  if (!CTX.hd_has) return;
  Hold *h = HD();
  if (!h->fix.valid() || h->active) return;
  bool ok[3]; entry_options(h, ok);
  if (s == 'L' && r <= 3) { if (ok[r - 1]) h->entry = E3[r - 1]; else flash("ENTRY NOT AVAILABLE"); }
  else if (s == 'L' && r == 4) h->entry = "AUTO";
}

#define PG(name, n, b, l, o, menu, pn, en, fl) static const Page P_##b = {name, n, b, l, o, menu, nullptr, pn, nullptr, en, nullptr, fl};
static const Page P_data_build = {"DATA", four, data_build, data_lsk, data_open, nullptr, nullptr, nullptr, data_on_list, nullptr, nullptr, data_fields};
PG("GPSSTAT", two, gpsstat_build, gpsstat_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("ADCSTAT", nullptr, adcstat_build, adcstat_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("HOLDPOS", nullptr, holdpos_build, holdpos_lsk, holdpos_open, nullptr, nullptr, nullptr, nullptr)
PG("DEFPOS", nullptr, defpos_build, defpos_lsk, nullptr, nullptr, nullptr, nullptr, defpos_fields)
PG("DPERF", nullptr, dperf_build, ret_back, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("DISK", nullptr, disk_build, disk_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("MAINT", nullptr, maint_build, maint_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("CONFIG", nullptr, config_build, config_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("SWVERS", nullptr, swvers_build, ret_back, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("MAINTLOG", nullptr, maintlog_build, maintlog_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PLTMENU", nullptr, pltmenu_build, pltmenu_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PSID", nullptr, pd_PSID, pd_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PSTAR", nullptr, pd_PSTAR, pd_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PAPPR", nullptr, pd_PAPPR, pd_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PRWY", nullptr, pd_PRWY, pd_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PAPT", nullptr, pd_PAPT, pd_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("PALIGN", nullptr, pd_PALIGN, pd_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("NAVDATA", two, navdata_build, navdata_lsk, navdata_open, nullptr, nullptr, nullptr, navdata_fields)
PG("NDPROC", ndproc_n, ndproc_build, ndproc_lsk, ndproc_open, nullptr, nullptr, nullptr, ndproc_fields)
PG("NDLEGS", ndlegs_n, ndlegs_build, ndlegs_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("NDRWY", ndrwy_n, ndrwy_build, ndrwy_lsk, ndrwy_open, nullptr, nullptr, nullptr, ndrwy_fields)
PG("NDAWY", ndawy_n, ndawy_build, ndawy_lsk, ndawy_open, nullptr, nullptr, nullptr, ndawy_fields)
PG("FPLMENU", two, fplmenu_build, fplmenu_lsk, nullptr, nullptr, nullptr, nullptr, fplmenu_fields)
PG("FPLWIND", fplwind_n, fplwind_build, fplwind_lsk, nullptr, "FPLMENU", fplwind_prevnext, nullptr, fplwind_fields)
PG("APPRPLAN", apprplan_n, apprplan_build, apprplan_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("RAIMPRED", nullptr, raim_build, raim_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("FLTLOG", nullptr, fltlog_build, ret_back, nullptr, nullptr, nullptr, nullptr, nullptr)
PG("HOLDENTRY", nullptr, holdentry_build, holdentry_lsk, nullptr, nullptr, nullptr, nullptr, nullptr)
#undef PG
void pages2_register_a() {
  const Page *L[] = {&P_data_build, &P_gpsstat_build, &P_adcstat_build, &P_holdpos_build, &P_defpos_build, &P_dperf_build, &P_disk_build,
                     &P_maint_build, &P_config_build, &P_swvers_build, &P_maintlog_build, &P_pltmenu_build, &P_pd_PSID, &P_pd_PSTAR,
                     &P_pd_PAPPR, &P_pd_PRWY, &P_pd_PAPT, &P_pd_PALIGN, &P_navdata_build, &P_ndproc_build, &P_ndlegs_build,
                     &P_ndrwy_build, &P_ndawy_build, &P_fplmenu_build, &P_fplwind_build, &P_apprplan_build, &P_raim_build,
                     &P_fltlog_build, &P_holdentry_build};
  for (auto p : L) pages_register(p);
  // PILOT: RETURN goes to DATA/PLT
  static Page pilot;
  const Page *op = page_find_base("PILOT");
  if (op && op->lsk != pilot_lsk_new) { pilot = *op; pilot_lsk_old = op->lsk; pilot.lsk = pilot_lsk_new; pages_register(&pilot); }
  (void)DEGS;
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
