#include "avx.h"
#include "avx_screens.h"
#include "navdb.h"
#include "../../core/core_int.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace t154 {
namespace avx {

static KlnScreen gK;
const KlnScreen &kln_screen() { return gK; }

namespace kln {

enum { TY_APT = 0, TY_VOR = 1, TY_NDB = 2, TY_INT = 3, TY_ANY = 9 };
struct Wpt {
  char id[6];
  int type;
  double lat, lon;
  int ref;
  bool ok;
};
static Wpt none_wpt() { Wpt w; memset(&w, 0, sizeof w); memcpy(w.id, "     ", 6); w.type = -1; w.ref = -1; w.ok = false; return w; }

enum { FPL_MAX = 30 };
static Wpt fpl[FPL_MAX]; static int fpl_n;
static Wpt act[FPL_MAX + 1]; static int act_n;
static int act_active;

static int power_knob; static double power_on, power_timer, brt; static bool power_154;
enum Mode { M_OFF, M_WELCOME, M_SELFTEST, M_DATABASE, M_RUN };
static Mode mode; static double mode_timer;
static double gps_time; static int gps_num;
static double flash_t; static int flash;
static double gps_lat, gps_lon, gps_spd, gps_trk, magvar;
static double DTK, XTK, dist, bearing, scalefactor; static int tofrom;
static int wpt_alert; static double alert_dist;
static int lgrp, lsub, rgrp, rsub;
static bool lcrsr, rcrsr, scan, msg_page;
static int lsel, lview, fpl_state;
struct Edit { int chr; char txt[6]; Wpt cand; };
static Edit ed[2];
static Wpt wpage[4];
static int near_num[3]; static Wpt near_list[3][9]; static int near_n[3]; static double near_t[3];
static int dct; static Wpt dct_wpt; static bool dct_edit;
static char status_msg[16]; static double status_t;
static double ent_hold;
static double ref_vor_t; static Wpt ref_vor;
static bool was_active;
static int ang_bl, ang_l, ang_br, ang_r;

static D d_kln_course, d_kln_dev, d_kln_flag, d_kln_fail, d_wpt, d_msg, d_state, d_power_but, d_scan, d_brt,
    d_kln_pow, d_ang_bl, d_ang_l, d_ang_br, d_ang_r, d_obs, d_apr;
static const SimRef s_lat{"sim/flightmodel/position/latitude", -1}, s_lon{"sim/flightmodel/position/longitude", -1},
    s_gs{"sim/flightmodel/position/groundspeed", -1}, s_hpath{"sim/flightmodel/position/hpath", -1},
    s_magv{"sim/flightmodel/position/magnetic_variation", -1}, s_elev{"sim/flightmodel/position/elevation", -1},
    s_zh{"sim/cockpit2/clock_timer/zulu_time_hours", -1}, s_zm{"sim/cockpit2/clock_timer/zulu_time_minutes", -1},
    s_zs{"sim/cockpit2/clock_timer/zulu_time_seconds", -1}, s_days{"sim/time/local_date_days", -1};

static const double PI = M_PI;
static double distance(double lat1, double lon1, double lat2, double lon2) {
  lat1 *= PI / 180; lon1 *= PI / -180; lat2 *= PI / 180; lon2 *= PI / -180;
  double a = std::sin((lat1 - lat2) / 2), b = std::sin((lon1 - lon2) / 2);
  double d = 2 * std::asin(std::sqrt(std::fmin(1, a * a + std::cos(lat1) * std::cos(lat2) * b * b)));
  return d * 10800 / PI;
}
static double course(double lat1, double lon1, double lat2, double lon2) {
  lat1 *= PI / 180; lon1 *= PI / -180; lat2 *= PI / 180; lon2 *= PI / -180;
  double c = std::fmod(std::atan2(std::sin(lon1 - lon2) * std::cos(lat2),
                                  std::cos(lat1) * std::sin(lat2) - std::sin(lat1) * std::cos(lat2) * std::cos(lon1 - lon2)), 2 * PI);
  c = c * 180 / PI + magvar;
  if (c < 0) c += 360; else if (c > 360) c -= 360;
  return c;
}
static void intermediate(double lat1, double lon1, double lat2, double lon2, double f, double *lat, double *lon) {
  double d = distance(lat1, lon1, lat2, lon2) * PI / 10800;
  if (d < 1e-9) { *lat = lat2; *lon = lon2; return; }
  double p1 = lat1 * PI / 180, l1 = lon1 * PI / 180, p2 = lat2 * PI / 180, l2 = lon2 * PI / 180;
  double A = std::sin((1 - f) * d) / std::sin(d), B = std::sin(f * d) / std::sin(d);
  double x = A * std::cos(p1) * std::cos(l1) + B * std::cos(p2) * std::cos(l2);
  double y = A * std::cos(p1) * std::sin(l1) + B * std::cos(p2) * std::sin(l2);
  double z = A * std::sin(p1) + B * std::sin(p2);
  *lat = std::atan2(z, std::sqrt(x * x + y * y)) * 180 / PI;
  *lon = std::atan2(y, x) * 180 / PI;
}
static double xtk_nm(const Wpt &a, const Wpt &b) {
  double d13 = distance(a.lat, a.lon, gps_lat, gps_lon) * PI / 10800;
  double t = (course(a.lat, a.lon, gps_lat, gps_lon) - course(a.lat, a.lon, b.lat, b.lon)) * PI / 180;
  return std::asin(std::sin(d13) * std::sin(t)) / PI * -10800;
}
static double wrap180(double a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
static int lround_(double v) { return (int)std::floor(v + 0.5); }

typedef char Line[24];
static void put(char *dst, int col, const char *s, int maxc = 23) {
  for (int i = 0; s[i] && col + i < 23 && i < maxc; i++) dst[col + i] = s[i];
}
static void fit(char *out, const char *s, int n, bool right = false) {
  int l = (int)strlen(s); if (l > n) l = n;
  memset(out, ' ', n); out[n] = 0;
  if (right) memcpy(out + n - l, s, l); else memcpy(out, s, l);
}
static void convtime(double seconds, char *o) {
  if (!(seconds >= 0) || !std::isfinite(seconds)) { strcpy(o, "--:--"); return; }
  double minutes = seconds / 60; int hours = (int)std::floor(minutes / 60);
  if (hours > 24) { strcpy(o, "--:--"); return; }
  int m = (int)((minutes / 60 - hours) * 60);
  if (hours == 0) snprintf(o, 8, "  :%02d", m); else snprintf(o, 8, "%2d:%02d", hours, m);
}
static void dynaround(double num, int len, char *o) {
  char b[32]; snprintf(b, sizeof b, "%.6f", num);
  const char *dot = strchr(b, '.'); int idp = dot ? (int)(dot - b) + 1 : (int)strlen(b) + 1;
  if (idp > len - 1) {
    char r[32]; snprintf(r, sizeof r, "%d", lround_(num));
    if ((int)strlen(r) > len) { memset(o, '9', len); o[len] = 0; return; }
    fit(o, r, len, true); return;
  }
  char f[32]; snprintf(f, sizeof f, "%.1f", num);
  if ((int)strlen(f) == 5) f[3] = 0;
  fit(o, f, len, true);
}
static void latlon(double v, bool lon, char *o) {
  int se = v < 0; if (se) v = -v;
  int h = (int)std::floor(v); double mi = (v - h) * 60; int sec = lround_((mi - std::floor(mi)) * 100); if (sec == 100) sec = 0;
  snprintf(o, 16, "%c%3d*%02d.%02d'", lon ? (se ? 'W' : 'E') : (se ? 'S' : 'N'), h, (int)std::floor(mi), sec);
}
static void cdi_scale(double dev, double range, int tf, char *o) {
  dev /= range; if (dev > 1) dev = 1; else if (dev < -1) dev = -1;
  char s[12]; memcpy(s, "qqqqqiqqqqq", 12);
  if (tf == 2) s[5] = 'j';
  int ch = (int)std::floor(dev * 5.5 + 6.5);
  int letter = (int)std::floor(dev * 55 + 66 - ch * 10);
  if (ch == 12) { ch = 11; letter = 10; }
  if (ch < 1) ch = 1;
  if (letter < 1) letter = 1; else if (letter > 10) letter = 10;
  unsigned char a = (unsigned char)(0xC0 + letter - 1);
  if (ch == 6 && tf == 1) a = (unsigned char)(0xCA + letter - 1);
  else if (ch == 6 && tf == 2) a = (unsigned char)(0xD4 + letter - 1);
  if (letter == 10 && ch != 11) s[ch] = (char)(ch == 5 && tf == 1 ? 0xCA : ch == 5 && tf == 2 ? 0xD4 : 0xC0);
  s[ch - 1] = (char)a;
  if (letter == 1 && ch != 1) s[ch - 2] = (char)(ch == 7 && tf == 1 ? 0xD3 : ch == 7 && tf == 2 ? 0xDD : 0xC9);
  memcpy(o, s, 12);
}
static int c2v(char c) { return c >= '0' && c <= '9' ? 1 + c - '0' : c >= 'A' && c <= 'Z' ? 11 + c - 'A' : 0; }
static char v2c(int v) { v = ((v % 37) + 37) % 37; return v == 0 ? ' ' : v <= 10 ? (char)('0' + v - 1) : (char)('A' + v - 11); }

static std::vector<int> IDX;
static int idx_count = -1;
static int rtype(const navdb::Rec *r) {
  if (r->type & navdb::T_AIRPORT) return TY_APT;
  if (r->type & navdb::T_VOR) return TY_VOR;
  if (r->type & navdb::T_NDB) return TY_NDB;
  if (r->type & navdb::T_FIX) return TY_INT;
  return -1;
}
static bool idx_ready() {
  if (!navdb::xplm_ready() || !navdb::all_loaded()) return false;
  int n = navdb::count();
  if (n == idx_count) return true;
  IDX.clear(); IDX.reserve(n);
  for (int i = 0; i < n; i++) { const navdb::Rec *r = navdb::rec(i); if (r && r->id[0] && rtype(r) >= 0) IDX.push_back(i); }
  std::sort(IDX.begin(), IDX.end(), [](int a, int b) {
    const navdb::Rec *x = navdb::rec(a), *y = navdb::rec(b);
    int c = strcmp(x->id, y->id);
    return c != 0 ? c < 0 : rtype(x) < rtype(y);
  });
  idx_count = n;
  log("KLN 90B: waypoint index %d entries", (int)IDX.size());
  return true;
}
static Wpt from_ref(int ref) {
  Wpt w = none_wpt();
  const navdb::Rec *r = navdb::rec(ref);
  if (!r) return w;
  fit(w.id, r->id, 5);
  w.type = rtype(r); w.lat = r->lat; w.lon = r->lon; w.ref = ref; w.ok = true;
  return w;
}
static size_t lower(const char *key) {
  return (size_t)(std::lower_bound(IDX.begin(), IDX.end(), key, [](int a, const char *k) { return strcmp(navdb::rec(a)->id, k) < 0; }) - IDX.begin());
}
static Wpt find_ident(const char *txt, int chr, int type) {
  char key[8]; int n = chr < 5 ? chr : 5;
  memcpy(key, txt, n); key[n] = 0;
  bool exact = false;
  while (n > 0 && key[n - 1] == ' ') { key[--n] = 0; exact = true; }
  Wpt w = none_wpt(); fit(w.id, key, 5);
  if (n == 0 || !idx_ready()) return w;
  const char *first = nullptr; double best = 1e9; int bref = -1;
  for (size_t i = lower(key); i < IDX.size(); i++) {
    const navdb::Rec *r = navdb::rec(IDX[i]);
    if (strncmp(r->id, key, n) != 0) break;
    if (exact && r->id[n]) break;
    if (type != TY_ANY && rtype(r) != type) continue;
    if (first && strcmp(first, r->id) != 0) break;
    first = r->id;
    double d = distance(gps_lat, gps_lon, r->lat, r->lon);
    if (d < best) { best = d; bref = IDX[i]; }
  }
  return bref >= 0 ? from_ref(bref) : w;
}
static Wpt next_wpt(const Wpt &w, int type, int dir) {
  if (!idx_ready() || IDX.empty()) return w;
  char key[8]; memcpy(key, w.id, 5); key[5] = 0; for (int k = 4; k >= 0 && key[k] == ' '; k--) key[k] = 0;
  long n = (long)IDX.size(), i = (long)lower(key);
  for (long step = 0; step < n; step++) {
    if (dir > 0) { if (i < n && !strcmp(navdb::rec(IDX[i])->id, key)) { i++; continue; } }
    else i--;
    if (i < 0) i = n - 1; if (i >= n) i = 0;
    const navdb::Rec *r = navdb::rec(IDX[i]);
    if (rtype(r) == type && strcmp(r->id, key) != 0) return find_ident(r->id, 5, type).ok ? find_ident(r->id, 5, type) : from_ref(IDX[i]);
    if (dir > 0) i++;
  }
  return w;
}
static void nearest(int t) {
  near_n[t] = 0;
  static const int TB[3] = {navdb::T_AIRPORT, navdb::T_VOR, navdb::T_NDB};
  int a = navdb::first_of_type(TB[t]), b = navdb::last_of_type(TB[t]);
  if (a < 0 || b < a) return;
  double dd[9];
  for (int i = a; i <= b; i++) {
    const navdb::Rec *r = navdb::rec(i);
    if (!r || !(r->type & TB[t]) || !r->id[0]) continue;
    double d = distance(gps_lat, gps_lon, r->lat, r->lon);
    int k = near_n[t];
    if (k == 9 && d >= dd[8]) continue;
    if (k < 9) near_n[t]++; else k = 8;
    while (k > 0 && dd[k - 1] > d) { dd[k] = dd[k - 1]; near_list[t][k] = near_list[t][k - 1]; k--; }
    dd[k] = d; near_list[t][k] = from_ref(i);
  }
  near_t[t] = run_time();
}
static Wpt closest_vor() {
  if (near_t[TY_VOR] < 0 || run_time() - near_t[TY_VOR] > 3) nearest(TY_VOR);
  return near_n[TY_VOR] > 0 ? near_list[TY_VOR][0] : none_wpt();
}

static bool same(const Wpt &a, const Wpt &b) { return a.type == b.type && !memcmp(a.id, b.id, 5) && a.lat == b.lat && a.lon == b.lon; }
static int nearest_leg() {
  int nummin = 2; double dmin = 1e9;
  for (int num = 2; num <= fpl_n; num++) {
    const Wpt &a = fpl[num - 2], &b = fpl[num - 1];
    double ld = distance(a.lat, a.lon, b.lat, b.lon);
    double f2 = ld > 0 ? 5 / ld : 0.1; if (f2 > 0.1) f2 = 0.1;
    for (double f1 = 0; f1 <= 1; f1 += f2) {
      double la, lo; intermediate(a.lat, a.lon, b.lat, b.lon, f1, &la, &lo);
      double d = distance(gps_lat, gps_lon, la, lo);
      if (d <= dmin) { dmin = d; nummin = num; }
    }
  }
  return nummin;
}
static void activate_fpl0() {
  if (gps_num < 4 || fpl_n < 2) return;
  int num = nearest_leg();
  act_n = 0;
  for (int k = num - 1; k <= fpl_n; k++) act[act_n++] = fpl[k - 1];
  act_active = num;
  wpt_alert = 0;
}
static void direct_to(const Wpt &w) {
  Wpt p = none_wpt(); memcpy(p.id, "    $", 6); p.lat = gps_lat; p.lon = gps_lon; p.ok = true; p.type = TY_ANY;
  act_n = 0; act_active = 0;
  for (int k = 0; k < fpl_n; k++) if (same(fpl[k], w)) {
    act[act_n++] = p;
    for (int j = k; j < fpl_n; j++) act[act_n++] = fpl[j];
    act_active = k + 1;
    break;
  }
  if (act_n == 0) { act[0] = p; act[1] = w; act_n = 2; }
  wpt_alert = 0;
}
static double turn_anticipation(double brg) {
  if (act_n < 3) return 0;
  double crs2 = course(act[1].lat, act[1].lon, act[2].lat, act[2].lon);
  double gspeed = gps_spd * 1.94384449;
  double b = 57.3 * std::atan(gspeed / 362.1);
  double r = gspeed * gspeed / (std::tan(b * PI / 180) * 68625.4);
  double a = std::fabs(wrap180(crs2 - brg)) * PI / 180;
  if (!std::isfinite(r)) r = 0;
  return r * std::tan(a / 2) + (gspeed / 3600) * (b / 8);
}
static void sequence() {
  for (int k = 0; k + 1 < act_n; k++) act[k] = act[k + 1];
  act_n--; act_active = act_active > 0 ? act_active + 1 : 0;
  if (act_n == 1) { act_n = 0; act_active = 0; }
  wpt_alert = 0; alert_dist = 0;
}
static void navigate(double passed) {
  (void)passed;
  if (act_n >= 2 && same(act[0], act[1])) sequence();
  if (act_n < 2 || gps_num < 4) { tofrom = 0; XTK = 0; wpt_alert = 0; return; }
  const Wpt &A = act[0], &B = act[1];
  bearing = course(gps_lat, gps_lon, B.lat, B.lon);
  dist = distance(gps_lat, gps_lon, B.lat, B.lon);
  tofrom = 1;
  XTK = xtk_nm(A, B);
  double ld = distance(A.lat, A.lon, B.lat, B.lon);
  double f1 = ld > 0 ? 1 - dist / ld : 1;
  double la, lo; intermediate(A.lat, A.lon, B.lat, B.lon, f1, &la, &lo);
  DTK = course(la, lo, B.lat, B.lon);
  double kts = gps_spd * 1.94384449;
  if (kts < 1) return;
  if (act_n == 2) {
    wpt_alert = (dist / kts * 3600 <= 36 && (alert_dist <= 0 || dist <= alert_dist)) ? 1 : 0;
    alert_dist = dist;
  } else {
    double d2 = dist - turn_anticipation(bearing);
    if (d2 / kts * 3600 <= 20 && wpt_alert == 0) { wpt_alert = 1; alert_dist = d2; }
    if (wpt_alert == 1 && (d2 > alert_dist || d2 < 0)) { sequence(); return; }
    alert_dist = d2;
  }
}

static double save_t = -1;
static void save_fpl() {
  char buf[FPL_MAX * 64 + 32]; int o = 0;
  o += snprintf(buf + o, sizeof buf - o, "KLN90B FPL0 %d\n", fpl_n);
  for (int k = 0; k < fpl_n; k++) o += snprintf(buf + o, sizeof buf - o, "%.5s|%d|%.8f|%.8f\n", fpl[k].id, fpl[k].type, fpl[k].lat, fpl[k].lon);
  write_file("work/kln90b_fpl0.txt", buf, (unsigned)o);
}
static void fpl_loaded(const char *, const char *data, unsigned len, void *) {
  if (!data || !len) return;
  std::string s(data, len);
  int n = 0; const char *p = s.c_str();
  if (sscanf(p, "KLN90B FPL0 %d", &n) != 1) return;
  fpl_n = 0;
  for (const char *q = strchr(p, '\n'); q && *q && fpl_n < FPL_MAX && fpl_n < n; q = strchr(q, '\n')) {
    q++;
    Wpt w = none_wpt(); char id[8] = {0};
    if (sscanf(q, "%5[^|]|%d|%lf|%lf", id, &w.type, &w.lat, &w.lon) != 4) break;
    fit(w.id, id, 5); w.ok = true; w.ref = -1;
    fpl[fpl_n++] = w;
  }
}
static void fpl_changed() {
  save_t = run_time() + 2;
  if (act_active > 0 || act_n == 0) { act_n = 0; act_active = 0; activate_fpl0(); }
}

static int k_ll, k_ls, k_rl, k_rs; static bool k_ent, k_clr, k_dto, k_msg;
enum Cmd { C_PWR, C_BRT_UP, C_BRT_DN, C_LCRSR, C_RCRSR, C_SCAN, C_LL_CCW, C_LS_CCW, C_LS_CW, C_LL_CW, C_MSG, C_ALT, C_DTO, C_CLR,
           C_ENT, C_RL_CCW, C_RS_CCW, C_RS_CW, C_RL_CW, C_NAVGPS, C_APR, C_OBS, C_TEST,
           C_LKYBD, C_RKYBD };
struct CmdName { const char *n; int c; };
static const CmdName CMDS[] = {
  {"custom/KLN90/Toggle_Power_Switch", C_PWR}, {"custom/KLN90/Increase_Brightness", C_BRT_UP}, {"custom/KLN90/Decrease_Brightness", C_BRT_DN},
  {"custom/KLN90/Toggle_Left_Cursor", C_LCRSR}, {"custom/KLN90/Toggle_Right_Cursor", C_RCRSR}, {"custom/KLN90/Toggle_Scan_Mode", C_SCAN},
  {"custom/KLN90/Turn_Left_Large_Knob_Counterclockwise", C_LL_CCW}, {"custom/KLN90/Turn_Left_Small_Knob_Counterclockwise", C_LS_CCW},
  {"custom/KLN90/Turn_Left_Small_Knob_Clockwise", C_LS_CW}, {"custom/KLN90/Turn_Left_Large_Knob_Clockwise", C_LL_CW},
  {"custom/KLN90/Toggle_Message_Page", C_MSG}, {"custom/KLN90/Toggle_Altitude_Page", C_ALT}, {"custom/KLN90/Toggle_Direct_To_Page", C_DTO},
  {"custom/KLN90/Press_CLR", C_CLR}, {"custom/KLN90/Press_ENT", C_ENT},
  {"custom/KLN90/Turn_Right_Large_Knob_Counterclockwise", C_RL_CCW}, {"custom/KLN90/Turn_Right_Small_Knob_Counterclockwise", C_RS_CCW},
  {"custom/KLN90/Turn_Right_Small_Knob_Clockwise", C_RS_CW}, {"custom/KLN90/Turn_Right_Large_Knob_Clockwise", C_RL_CW},
  {"custom/KLN90/MD_41_Toggle_NAV-GPS", C_NAVGPS}, {"custom/KLN90/MD_41_Toggle_Approach", C_APR}, {"custom/KLN90/MD_41_Toggle_OBS-LEG", C_OBS},
  {"custom/KLN90/MD_41_Test_Lamps", C_TEST},
};
static void on_cmd(Phase ph, void *ud);
static bool variant() { return get(D_anim_show_gns) == 0; }
#ifdef T154_KLN_INTERNAL
static const bool EXTERNAL = false;
#else
static const bool EXTERNAL = true;
#endif
static const char *const HEVT[] = {"KLN90B_Power_Toggle", "KLN90B_Brt_Inc", "KLN90B_Brt_Dec", "KLN90B_LeftCursor_Toggle",
  "KLN90B_RightCursor_Toggle", "KLN90B_RightScan_Toggle", "KLN90B_LeftLargeKnob_Left", "KLN90B_LeftSmallKnob_Left",
  "KLN90B_LeftSmallKnob_Right", "KLN90B_LeftLargeKnob_Right", "KLN90B_MSG_Push", "KLN90B_ALT_Push", "KLN90B_DCT_Push",
  "KLN90B_CLR_Push", "KLN90B_ENT_Push", "KLN90B_RightLargeKnob_Left", "KLN90B_RightSmallKnob_Left", "KLN90B_RightSmallKnob_Right",
  "KLN90B_RightLargeKnob_Right", nullptr, "KLN90B_ApprArm_Push", nullptr, nullptr};
static void ext_event(int c) {
  if (c < 0 || c >= (int)(sizeof HEVT / sizeof HEVT[0]) || !HEVT[c]) return;
  char code[96]; snprintf(code, sizeof code, "(>H:%s)", HEVT[c]); plat::calc(code);
}
void panel_cmd(int c) {
  if (c == C_LKYBD || c == C_RKYBD) {
    if (EXTERNAL && variant()) plat::calc(c == C_LKYBD ? "(>H:KLN90B_LeftKeyboard_Toggle)" : "(>H:KLN90B_RightKeyboard_Toggle)");
    return;
  }
  for (const CmdName &n : CMDS) if (n.c == c) { on_cmd(BEGIN, (void *)&n); return; }
}
static void on_cmd(Phase ph, void *ud) {
  const CmdName *c = (const CmdName *)ud;
  if (!variant()) return;
  if (EXTERNAL) {
    if (ph != BEGIN) return;
    ext_event(c->c);
    switch (c->c) {
      case C_LL_CCW: ang_bl--; break; case C_LL_CW: ang_bl++; break; case C_LS_CCW: ang_l--; break; case C_LS_CW: ang_l++; break;
      case C_RL_CCW: ang_br--; break; case C_RL_CW: ang_br++; break; case C_RS_CCW: ang_r--; break; case C_RS_CW: ang_r++; break;
      default: break;
    }
    return;
  }
  if (c->c == C_ENT && ph == CONTINUE) {
    ent_hold += get(D_time_frame_time);
    if (ent_hold > 3) { lgrp = 3; lsub = 1; rgrp = 5; rsub = 1; ent_hold = 0; }
    return;
  }
  if (ph != BEGIN) return;
  switch (c->c) {
    case C_PWR: power_knob = power_knob ? 0 : 1; break;
    case C_BRT_UP: brt = std::fmin(1, brt + 0.1); break;
    case C_BRT_DN: brt = std::fmax(0.1, brt - 0.1); break;
    case C_LCRSR: lcrsr = !lcrsr; ed[0].chr = 0; fpl_state = 0; break;
    case C_RCRSR: rcrsr = !rcrsr; ed[1].chr = 0; break;
    case C_SCAN: scan = !scan; break;
    case C_LL_CCW: k_ll = -1; ang_bl--; break;
    case C_LL_CW: k_ll = 1; ang_bl++; break;
    case C_LS_CCW: k_ls = -1; ang_l--; break;
    case C_LS_CW: k_ls = 1; ang_l++; break;
    case C_RL_CCW: k_rl = -1; ang_br--; break;
    case C_RL_CW: k_rl = 1; ang_br++; break;
    case C_RS_CCW: k_rs = -1; ang_r--; break;
    case C_RS_CW: k_rs = 1; ang_r++; break;
    case C_MSG: k_msg = true; break;
    case C_DTO: k_dto = true; break;
    case C_CLR: k_clr = true; break;
    case C_ENT: k_ent = true; ent_hold = 0; break;
    default: break;
  }
}

static void edit_knob(Edit &e, int large, int small, int type) {
  if (large && e.chr > 0) { e.chr += large; if (e.chr < 1) e.chr = 5; if (e.chr > 5) e.chr = 1; }
  if (small) {
    if (e.chr == 0) { e.chr = 1; memcpy(e.txt, small > 0 ? "A    " : "9    ", 6); }
    else {
      char t[6]; memcpy(t, e.cand.id, 6);
      int v = c2v(t[e.chr - 1]) + small;
      if (v < 0) v = 36; if (v > 36) v = 0;
      t[e.chr - 1] = v2c(v);
      for (int k = e.chr; k < 5; k++) t[k] = ' ';
      memcpy(e.txt, t, 6);
    }
    e.cand = find_ident(e.txt, e.chr, type);
  }
}
static void edit_text(const Edit &e, char *g5, char *b5) {
  memcpy(g5, e.cand.id, 5); g5[5] = 0;
  memset(b5, ' ', 5); b5[5] = 0;
  if (e.chr > 0) { char c = e.cand.id[e.chr - 1]; b5[e.chr - 1] = c == ' ' ? '#' : c; }
}

static Line G[7], B[7];
static void clear_frame() { for (int r = 0; r < 7; r++) { memset(G[r], ' ', 23); G[r][23] = 0; memset(B[r], ' ', 23); B[r][23] = 0; } }
static void half(int row, int side, const char *s) { char t[16]; fit(t, s, 11); put(G[row], side ? 12 : 0, t); }
static void halfb(int row, int side, const char *s) { char t[16]; fit(t, s, 11); put(B[row], side ? 12 : 0, t); }

static void nav1(int side) {
  char t[32], u[16];
  if (gps_num < 4) half(3, side, "GS    ---kt");
  else { snprintf(u, sizeof u, "%d", lround_(gps_spd * 1.94384449)); fit(t, u, 4, true); char v[16]; snprintf(v, sizeof v, "GS   %skt", t); half(3, side, v); }
  if (act_n < 2 || gps_num < 4) {
    half(1, side, "qq       qq"); halfb(1, side, "  F#L#A#G  ");
    half(2, side, "DIS  --.-nm"); half(4, side, "ETE   --:--"); half(5, side, "BRG    ---*");
    return;
  }
  snprintf(t, sizeof t, "%.5s%c%.5s", act[0].id, (wpt_alert && !flash) ? ' ' : '=', act[1].id); half(0, side, t);
  char sc[12]; cdi_scale(XTK, scalefactor, tofrom, sc); half(1, side, sc);
  dynaround(dist, 4, u); snprintf(t, sizeof t, "DIS  %snm", u); half(2, side, t);
  convtime(dist / (gps_spd * 1.94384449) * 3600, u); snprintf(t, sizeof t, "ETE   %s", u); half(4, side, t);
  snprintf(t, sizeof t, "BRG    %03d*", lround_(bearing) % 360); half(5, side, t);
}
static void nav2(int side) {
  char t[32], u[16];
  half(0, side, "PRESENT POS");
  if (gps_num >= 4) {
    if (run_time() - ref_vor_t > 3 || !ref_vor.ok) { ref_vor = closest_vor(); ref_vor_t = run_time(); }
    if (ref_vor.ok) {
      snprintf(t, sizeof t, "%.5s%03d*fr", ref_vor.id, lround_(course(ref_vor.lat, ref_vor.lon, gps_lat, gps_lon)) % 360); half(2, side, t);
      dynaround(distance(ref_vor.lat, ref_vor.lon, gps_lat, gps_lon), 4, u); snprintf(t, sizeof t, "     %snm", u); half(3, side, t);
    }
    latlon(gps_lat, false, t); half(4, side, t);
    latlon(gps_lon, true, t); half(5, side, t);
  } else {
    half(2, side, "--- ---*fr"); half(3, side, "  ---- -nm"); half(4, side, "- --*--.--'"); half(5, side, "----*--.--'");
  }
}
static int fpl_rows() { return fpl_n + 1; }
static void fpl0_page() {
  char t[32];
  for (int line = 1; line <= 6; line++) {
    int num = lview + line;
    int row = line - 1;
    bool sel = lcrsr && lsel == num;
    if (num <= fpl_n) {
      const Wpt &w = fpl[num - 1];
      char arrow = ' ';
      if (ed[0].chr == 0 && fpl_state == 0 && act_n >= 2 && act_active > 0) {
        bool direct = act[0].id[4] == '$' || !memcmp(act[0].id, "     ", 5);
        if (num == act_active) arrow = (wpt_alert && !flash) ? ' ' : (direct ? '=' : '<');
        else if (num == act_active - 1 && !direct) arrow = ';';
      }
      if (sel && fpl_state == 1) {
        snprintf(t, sizeof t, "DEL %.5s ?", w.id); half(row, 0, t);
        if (flash) { char b[16]; fit(b, t, 11); for (char *p = b; *p; p++) if (*p == ' ') *p = '#'; halfb(row, 0, b); }
      } else if (sel && ed[0].chr > 0) {
        char g5[6], b5[6]; edit_text(ed[0], g5, b5);
        snprintf(t, sizeof t, "%c%2d:%s  ", arrow, num, g5); half(row, 0, t);
        snprintf(t, sizeof t, "    %s  ", b5); halfb(row, 0, t);
      } else {
        snprintf(t, sizeof t, "%c%2d:%.5s  ", arrow, num, w.id); half(row, 0, t);
        if (sel) { snprintf(t, sizeof t, "    %.5s  ", w.id); for (int k = 4; k < 9; k++) if (t[k] == ' ') t[k] = '#'; halfb(row, 0, t); }
      }
    } else if (num == fpl_n + 1 && num <= FPL_MAX) {
      if (sel && ed[0].chr > 0) {
        char g5[6], b5[6]; edit_text(ed[0], g5, b5);
        snprintf(t, sizeof t, " %2d:%s  ", num, g5); half(row, 0, t);
        snprintf(t, sizeof t, "    %s  ", b5); halfb(row, 0, t);
      } else {
        snprintf(t, sizeof t, " %2d:       ", num); half(row, 0, t);
        if (sel) halfb(row, 0, "    #####  ");
      }
    }
  }
}
static void fpl0_logic() {
  if (!lcrsr) { lsel = 1; lview = 0; ed[0].chr = 0; fpl_state = 0; return; }
  if (lsel < 1) lsel = 1;
  if (ed[0].chr > 0) {
    edit_knob(ed[0], k_ll, k_ls, TY_ANY);
    if (k_clr) { ed[0].chr = 0; k_clr = false; }
    if (k_ent) {
      k_ent = false;
      if (ed[0].cand.ok && fpl_n < FPL_MAX) {
        int at = lsel - 1; if (at > fpl_n) at = fpl_n;
        for (int k = fpl_n; k > at; k--) fpl[k] = fpl[k - 1];
        fpl[at] = ed[0].cand; fpl_n++; lsel++;
        fpl_changed();
      }
      ed[0].chr = 0;
    }
  } else if (fpl_state == 1) {
    if (k_ent) {
      k_ent = false;
      if (lsel <= fpl_n) { for (int k = lsel - 1; k + 1 < fpl_n; k++) fpl[k] = fpl[k + 1]; fpl_n--; fpl_changed(); }
      fpl_state = 0;
    }
    if (k_clr || k_ll || k_ls) { fpl_state = 0; k_clr = false; }
  } else {
    if (k_ll) { lsel += k_ll; if (lsel < 1) lsel = fpl_rows(); if (lsel > fpl_rows()) lsel = 1; }
    if (k_ls && lsel <= FPL_MAX) { ed[0].chr = 0; edit_knob(ed[0], 0, k_ls, TY_ANY); }
    if (k_clr && lsel <= fpl_n) { fpl_state = 1; k_clr = false; }
  }
  if (lsel < lview + 1) lview = lsel - 1;
  if (lsel > lview + 6) lview = lsel - 6;
}
static const char *TYN[4] = {"APT", "VOR", "NDB", "INT"};
static void wpt_page(int t, int sub) {
  char x[32], u[16];
  Wpt &w = wpage[t];
  if (rcrsr && ed[1].chr > 0) {
    char g5[6], b5[6]; edit_text(ed[1], g5, b5);
    half(0, 1, g5); halfb(0, 1, b5);
  } else {
    if (t < 3 && near_num[t] > 0) snprintf(x, sizeof x, "%.5s nr %d", w.id, near_num[t]); else snprintf(x, sizeof x, "%.5s", w.id);
    half(0, 1, x);
    if (rcrsr) { char b[8]; memcpy(b, w.id, 5); b[5] = 0; for (char *p = b; *p; p++) if (*p == ' ') *p = '#'; halfb(0, 1, b); }
  }
  const navdb::Rec *r = w.ok && w.ref >= 0 ? navdb::rec(w.ref) : nullptr;
  if (!w.ok) return;
  if (sub == 2) { latlon(w.lat, false, x); half(4, 1, x); latlon(w.lon, true, x); half(5, 1, x); return; }
  if (r && t != TY_APT && t != TY_INT && r->name && r->name[0]) half(1, 1, r->name);
  if (t == TY_APT && r) { snprintf(u, sizeof u, "%d", lround_(r->elev_m * 3.28084)); fit(x, u, 6, true); char y[16]; snprintf(y, sizeof y, "ELV%sft", x); half(3, 1, y); }
  if (t == TY_VOR && r) { snprintf(x, sizeof x, "     %6.2f", r->freq / 100.0); half(2, 1, x); }
  if (t == TY_NDB && r) { snprintf(x, sizeof x, "      %5d", r->freq); half(2, 1, x); }
  if (gps_num >= 4) {
    if (t == TY_VOR) snprintf(x, sizeof x, "     %03d*fr", lround_(course(w.lat, w.lon, gps_lat, gps_lon)) % 360);
    else snprintf(x, sizeof x, "     %03d*to", lround_(course(gps_lat, gps_lon, w.lat, w.lon)) % 360);
    half(4, 1, x);
    dynaround(distance(w.lat, w.lon, gps_lat, gps_lon), 4, u); snprintf(x, sizeof x, "     %snm", u); half(5, 1, x);
  }
}
static void wpt_logic(int t) {
  Wpt &w = wpage[t];
  if (rcrsr) {
    if (ed[1].chr == 0 && k_rs) { edit_knob(ed[1], 0, k_rs, t); k_rs = 0; }
    else if (ed[1].chr > 0) {
      edit_knob(ed[1], k_rl, k_rs, t); k_rl = k_rs = 0;
      if (k_ent) { k_ent = false; if (ed[1].cand.ok) { w = ed[1].cand; if (t < 3) near_num[t] = 0; } ed[1].chr = 0; rcrsr = false; }
      if (k_clr) { k_clr = false; ed[1].chr = 0; }
    }
    return;
  }
  if (scan && k_rs) {
    if (t < 3) {
      nearest(t);
      int n = near_num[t] + k_rs;
      if (n < 0) n = near_n[t]; if (n > near_n[t]) n = 0;
      near_num[t] = n;
      if (n > 0) w = near_list[t][n - 1];
      else w = next_wpt(w, t, 0 > k_rs ? -1 : 1);
    } else w = next_wpt(w, t, k_rs);
    k_rs = 0;
  }
  if (t < 3 && near_num[t] > 0 && run_time() - near_t[t] > 5) {
    nearest(t);
    if (near_num[t] <= near_n[t]) w = near_list[t][near_num[t] - 1];
  }
}

static void status_row(const char *lname, const char *rname) {
  char t[32];
  snprintf(t, sizeof t, "%-5.5s%%%s    %%%-5.5s", lname, "enr-leg", rname);
  put(G[6], 0, t);
  if (lcrsr || dct) put(B[6], 1, "CRSR");
  if (rcrsr) put(B[6], 18, "CRSR");
  if (status_t > 0) put(B[6], 6, status_msg);
}
static void build_run(double passed) {
  const char *lname = "", *rname = "";
  char ln[8], rn[8];
  if (k_dto) {
    k_dto = false;
    dct = 1; dct_edit = false; ed[0].chr = 0;
    if (rgrp >= 6 && rgrp <= 9 && wpage[rgrp - 6].ok) dct_wpt = wpage[rgrp - 6];
    else if (lgrp == 3 && lcrsr && lsel <= fpl_n) dct_wpt = fpl[lsel - 1];
    else if (act_n >= 2) dct_wpt = act[1];
    else dct_wpt = none_wpt();
    ed[0].cand = dct_wpt;
  }
  if (dct) {
    if (k_ls || (ed[0].chr > 0 && k_ll)) { if (ed[0].chr == 0) ed[0].cand = dct_wpt; edit_knob(ed[0], k_ll, k_ls, TY_ANY); dct_wpt = ed[0].cand; }
    k_ll = k_ls = 0;
    if (k_clr) {
      k_clr = false;
      if (ed[0].chr > 0 || dct_wpt.ok) { ed[0].chr = 0; dct_wpt = none_wpt(); ed[0].cand = dct_wpt; } else dct = 0;
    }
    if (k_ent) {
      k_ent = false;
      if (dct_wpt.ok) {
        direct_to(dct_wpt); dct = 0; ed[0].chr = 0;
        if (!(lgrp == 4 && lsub == 1)) { rgrp = 5; rsub = 1; }
      } else if (!dct_wpt.ok && !memcmp(dct_wpt.id, "     ", 5) && fpl_n >= 2) { activate_fpl0(); dct = 0; }
    }
  }
  if (k_msg) { k_msg = false; msg_page = !msg_page; }
  if (!dct) {
    if (!lcrsr || lgrp != 3) {
      if (!lcrsr && k_ll) { lgrp = lgrp == 3 ? 4 : 3; lsub = 1; }
      if (!lcrsr && k_ls && lgrp == 4) { lsub += k_ls; if (lsub < 1) lsub = 2; if (lsub > 2) lsub = 1; }
      if (lcrsr && lgrp != 3) lcrsr = false;
    }
    if (lgrp == 3) fpl0_logic();
  }
  if (!rcrsr) {
    if (k_rl) { rgrp += k_rl; if (rgrp < 5) rgrp = 9; if (rgrp > 9) rgrp = 5; rsub = 1; k_rl = 0; }
    if (k_rs && !(scan && rgrp >= 6)) { rsub += k_rs; if (rsub < 1) rsub = 2; if (rsub > 2) rsub = 1; k_rs = 0; }
  } else if (rgrp == 5) rcrsr = false;
  if (rgrp >= 6) wpt_logic(rgrp - 6);
  clear_frame();
  for (int r = 0; r < 6; r++) G[r][11] = '|';
  if (msg_page) {
    put(G[1], 0, "      NO MESSAGES      ");
    for (int r = 0; r < 6; r++) G[r][11] = ' ';
  } else {
    if (dct) {
      half(0, 0, "DIRECT TO: ");
      char g5[6], b5[6]; Edit e = ed[0]; e.cand = dct_wpt;
      edit_text(e, g5, b5);
      char t[16]; snprintf(t, sizeof t, "  %s    ", g5); half(2, 0, t);
      if (e.chr == 0 && dct_wpt.ok) { snprintf(t, sizeof t, "  %s", g5); for (int k = 2; k < 7; k++) if (t[k] == ' ') t[k] = '#'; halfb(2, 0, t); }
      else { snprintf(t, sizeof t, "  %s", b5); halfb(2, 0, t); }
      lname = "     ";
    } else if (lgrp == 3) { fpl0_page(); lname = "FPL 0"; }
    else { if (lsub == 1) nav1(0); else nav2(0); snprintf(ln, sizeof ln, "NAV %d", lsub); lname = ln; }
    if (rgrp == 5) { if (rsub == 1) nav1(1); else nav2(1); snprintf(rn, sizeof rn, "NAV %d", rsub); }
    else { wpt_page(rgrp - 6, rsub); snprintf(rn, sizeof rn, "%s %d", TYN[rgrp - 6], rsub); }
    rname = rn;
  }
  if (status_t > 0) status_t -= passed;
  status_row(lname, rname);
}
static void build_welcome() {
  clear_frame();
  put(G[0], 0, " GPS             ORS 20");
  put(G[3], 0, "    PRESS LEFT CRSR");
  put(G[4], 0, "      TO CUSTOMIZE");
  put(G[5], 0, "       THIS PAGE");
  put(B[6], 0, "#SELF#TEST#IN#PROGRESS#");
}
static void build_selftest() {
  clear_frame();
  char t[32];
  put(G[0], 0, "DIS  34.5NM|DATE/TIME");
  int day = (int)s_days.get() + 1;
  static const char *MON[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  static const int ML[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int m = 0; while (m < 11 && day > ML[m]) { day -= ML[m]; m++; }
  snprintf(t, sizeof t, "qqqqqjq\xC9\xC0qq|  %02d %s --", day, MON[m]); put(G[1], 0, t);
  snprintf(t, sizeof t, "OBS IN %03d*|%02d:%02d:%02dUTC", 315, (int)s_zh.get(), (int)s_zm.get(), (int)s_zs.get()); put(G[2], 0, t);
  snprintf(t, sizeof t, "   OUT 315*|ALT %05dFT", std::max(0, lround_(s_elev.get() * 3.28084))); put(G[3], 0, t);
  put(G[4], 0, "RMI    130*|BARO:29.92@");
  put(G[5], 0, "ANNUN    ON|  APPROVE?");
  if (flash) put(B[5], 14, "APPROVE?");
  put(G[6], 0, "     ");
  put(B[6], 18, "CRSR");
  G[6][14] = flash ? 'e' : ' '; G[6][15] = flash ? 'n' : ' '; G[6][16] = flash ? 't' : ' ';
}
static void build_database() {
  clear_frame();
  char t[32];
  put(G[0], 0, "     INTERNATIONAL");
  put(G[1], 0, "   DATA BASE CYCLE");
  snprintf(t, sizeof t, "       %s", navdb::cycle()); put(G[2], 0, t);
  put(G[5], 0, "     ACKNOWLEDGE?");
  if (flash) put(B[5], 0, "     ACKNOWLEDGE?");
  G[6][14] = flash ? 'e' : ' '; G[6][15] = flash ? 'n' : ' '; G[6][16] = flash ? 't' : ' ';
}

static void reset_unit() {
  mode = M_OFF; mode_timer = 0; gps_time = 0; gps_num = 0;
  act_n = 0; act_active = 0; tofrom = 0; XTK = DTK = dist = bearing = 0; wpt_alert = 0; alert_dist = 0;
  lgrp = 4; lsub = 2; rgrp = 6; rsub = 1; lcrsr = rcrsr = false; lsel = 1; lview = 0; fpl_state = 0;
  ed[0].chr = ed[1].chr = 0; dct = 0; msg_page = false; status_t = 0; scalefactor = 5;
  for (int t = 0; t < 3; t++) { near_num[t] = 0; near_t[t] = -1; near_n[t] = 0; }
  ref_vor_t = -10; ref_vor = none_wpt();
}

static void init() {
  d_kln_course = (D)dyn("tu154b2/custom/kln90/kln_course", 'f'); d_kln_dev = (D)dyn("tu154b2/custom/kln90/kln_dev", 'f');
  d_kln_flag = (D)dyn("tu154b2/custom/kln90/kln_flag", 'i'); d_kln_fail = (D)dyn("tu154b2/custom/kln90/kln_fail_flag", 'i');
  d_wpt = (D)dyn("custom/KLN90/WPT", 'i'); d_msg = (D)dyn("custom/KLN90/MSG", 'f');
  d_state = (D)dyn("custom/KLN90/kln_state", 'i');
  d_power_but = (D)dyn("custom/KLN90/power_but", 'i'); d_scan = (D)dyn("custom/KLN90/scan_mode", 'i');
  d_brt = (D)dyn("custom/KLN90/display_brughtness", 'f'); d_kln_pow = (D)dyn("tu154b2/custom/KLN_power", 'i');
  d_ang_bl = (D)dyn("custom/KLN90/3D_B_L_Angle", 'i'); d_ang_l = (D)dyn("custom/KLN90/3D_L_Angle", 'i');
  d_ang_br = (D)dyn("custom/KLN90/3D_B_R_Angle", 'i'); d_ang_r = (D)dyn("custom/KLN90/3D_R_Angle", 'i');
  d_obs = (D)dyn("custom/KLN90/OBS", 'i'); d_apr = (D)dyn("custom/KLN90/APR", 'i');
  for (const CmdName &c : CMDS) on_command_name(c.n, on_cmd, (void *)&c);
  power_knob = 0; power_on = 0; power_timer = 0; power_154 = false; brt = 0.8; flash_t = 0; flash = 0;
  fpl_n = 0; was_active = false; ang_bl = ang_l = ang_br = ang_r = 0; ent_hold = 0;
  for (int t = 0; t < 4; t++) wpage[t] = none_wpt();
  dct_wpt = none_wpt();
  reset_unit();
  memset(&gK, 0, sizeof gK);
  read_file("work/kln90b_fpl0.txt", fpl_loaded, nullptr);
}

static void outputs_off() {
  set(d_kln_course, 0); set(d_kln_dev, 0); set(d_kln_flag, 0); set(d_wpt, 0); set(d_msg, 0);
}

static void update_external() {
  const bool v = variant();
  plat::calc(v ? "0 (>L:KLN90B_Disabled)" : "1 (>L:KLN90B_Disabled)");
  plat::calc(v && get(d_kln_pow) > 0 ? "1 (>L:T154_KLN90B_ELEC)" : "0 (>L:T154_KLN90B_ELEC)");
#ifdef T154_MSFS2020
  {
    static int cool = 0;
    const bool want = v && get(d_kln_pow) > 0, on = plat::calc_num("(A:CIRCUIT SWITCH ON:11, bool)") > 0.5;
    if (cool > 0) cool--;
    else if (want != on) { plat::calc("11 (>K:ELECTRICAL_CIRCUIT_TOGGLE)"); cool = 30; }
  }
#endif
  gK.visible = false;
  if (!v) {
    if (was_active) { outputs_off(); set(d_kln_fail, 0); set(d_state, 0); was_active = false; }
    return;
  }
  was_active = true;
  const double pwr = plat::calc_num("(L:KLN90B_Power, bool)");
  set(d_power_but, pwr > 0.5 ? 1 : 0); set(d_state, pwr > 0.5 && get(d_kln_pow) > 0 ? 1 : 0);
  set(d_scan, plat::calc_num("(L:KLN90B_RightScan, bool)") > 0.5 ? 1 : 0);
  set(d_brt, plat::calc_num("(L:KLN90B_Brightness, number)"));
  set(d_ang_bl, ang_bl); set(d_ang_l, ang_l); set(d_ang_br, ang_br); set(d_ang_r, ang_r);
  set(d_obs, 1); set(d_apr, 0);
  const double tf = plat::calc_num("(L:KLN90B_HSI_TF_FLAGS, number)");
  const bool fail = get(d_state) == 0 || plat::calc_num("(L:KLN90B_IntegrityWarn, bool)") > 0.5;
  set(d_kln_fail, fail ? 1 : 0);
  if (!fail && tf > 0.5) {
    set(d_kln_course, plat::calc_num("(A:GPS WP DESIRED TRACK, degrees)"));
#ifdef T154_MSFS2020
    set(d_kln_dev, plat::calc_num("(A:GPS WP CROSS TRK, nautical miles)"));
#else
    set(d_kln_dev, -plat::calc_num("(L:KLN90B_XTK, nautical miles)"));
#endif
    set(d_kln_flag, tf > 1.5 ? 2 : 1);
    set(d_wpt, plat::calc_num("(L:KLN90B_WptLight, bool)") > 0.5 ? 1 : 0);
    set(d_msg, plat::calc_num("(L:KLN90B_MsgLight, bool)") > 0.5 ? 1 : 0);
  } else outputs_off();
  {
    static int n = 0;
    if (++n >= 300) {
      n = 0;
      log("KLN chain: pwr %.0f state %.0f tf %.0f integ %.0f xtk_num %.4f xtk_nm %.4f gps_xtk_nm %.4f dtk %.1f -> course %.1f dev %.4f flag %.0f fail %.0f",
          pwr, get(d_state), tf, plat::calc_num("(L:KLN90B_IntegrityWarn, bool)"), plat::calc_num("(L:KLN90B_XTK, number)"),
          plat::calc_num("(L:KLN90B_XTK, nautical miles)"), plat::calc_num("(A:GPS WP CROSS TRK, nautical miles)"),
          plat::calc_num("(A:GPS WP DESIRED TRACK, degrees)"), get(d_kln_course), get(d_kln_dev), get(d_kln_flag), get(d_kln_fail));
      log("KLN chain: ABSU nav_select %.0f nav_on %.0f roll mode %.0f/%.0f roll cmd %.1f gyro course %.1f", get(D_switchers_nav_select),
          get(D_switchers_console_absu_nav_on), get(D_absu_roll_main_mode), get(D_absu_roll_sub_mode), get(D_absu_absu_roll_ind),
          get(D_gauges_compas_pkp_gyro_course_L));
    }
  }
}

static void update() {
  if (EXTERNAL) { update_external(); return; }
  if (!variant()) {
    if (was_active) { outputs_off(); set(d_kln_fail, 0); set(d_state, 0); was_active = false; }
    gK.visible = false;
    k_ll = k_ls = k_rl = k_rs = 0; k_ent = k_clr = k_dto = k_msg = false;
    return;
  }
  was_active = true;
  double passd = get(D_time_frame_time);
  if (get(d_kln_pow) > 0 && power_knob > 0) {
    if (power_on < 1) power_on += passd / 7; else { power_on = 1; power_154 = true; }
  } else { power_on = 0; power_154 = false; }
  if (power_154) power_timer = std::fmin(1, power_timer + passd / 5); else power_timer = 0;
  bool on = power_knob && power_154;
  set(d_state, on ? 1 : 0);
  set(d_power_but, power_knob); set(d_scan, scan ? 1 : 0); set(d_brt, brt);
  set(d_ang_bl, ang_bl); set(d_ang_l, ang_l); set(d_ang_br, ang_br); set(d_ang_r, ang_r);
  set(d_obs, 1); set(d_apr, 0);
  if (save_t > 0 && run_time() > save_t) { save_t = -1; save_fpl(); }
  if (!on) {
    if (mode != M_OFF) reset_unit();
    outputs_off(); set(d_kln_fail, 1);
    gK.visible = false;
    k_ll = k_ls = k_rl = k_rs = 0; k_ent = k_clr = k_dto = k_msg = false;
    return;
  }
  navdb::tick();
  double passed = std::fmin(passd, 0.1);
  flash_t += passed; if (flash_t > 0.5) { flash = !flash; flash_t = 0; }
  gps_lat = s_lat.get(); gps_lon = s_lon.get(); gps_spd = s_gs.get(); magvar = s_magv.get();
  gps_trk = lua_mod(s_hpath.get() + magvar, 360);
  if (gps_num < 8) { gps_time += passed / 1.5; if (gps_time > 15.0 * (gps_num + 1)) gps_num++; }
  if (mode == M_OFF) { mode = M_WELCOME; mode_timer = 15; }
  scalefactor = 5;
  if (mode == M_RUN && act_n == 0 && fpl_n >= 2) activate_fpl0();
  navigate(passed);
  if (mode == M_WELCOME) {
    build_welcome();
    mode_timer -= passed;
    if (mode_timer <= 0) { mode = M_SELFTEST; idx_ready(); }
    k_ent = k_clr = false;
  } else if (mode == M_SELFTEST) {
    build_selftest();
    if (k_ent) { mode = M_DATABASE; k_ent = false; }
  } else if (mode == M_DATABASE) {
    build_database();
    if (k_ent) {
      mode = M_RUN; k_ent = false;
      lgrp = 4; lsub = 2; rgrp = 6; rsub = 1;
      nearest(TY_APT);
      if (near_n[TY_APT] > 0) wpage[TY_APT] = near_list[TY_APT][0];
      if (near_n[TY_APT] > 0 && !wpage[TY_VOR].ok) { nearest(TY_VOR); if (near_n[TY_VOR]) wpage[TY_VOR] = near_list[TY_VOR][0]; }
      if (!wpage[TY_NDB].ok) { nearest(TY_NDB); if (near_n[TY_NDB]) wpage[TY_NDB] = near_list[TY_NDB][0]; }
    }
  } else {
    build_run(passed);
  }
  k_ll = k_ls = k_rl = k_rs = 0; k_ent = k_clr = k_dto = k_msg = false;
  set(d_kln_fail, gps_num < 4 ? 1 : 0);
  if (mode == M_RUN) {
    set(d_kln_course, DTK); set(d_kln_dev, XTK); set(d_kln_flag, tofrom); set(d_wpt, wpt_alert); set(d_msg, 0);
  } else outputs_off();
  for (int r = 0; r < 7; r++) { memcpy(gK.g[r], G[r], 24); memcpy(gK.b[r], B[r], 24); }
  gK.cage = mode == M_RUN;
  gK.brt = brt * power_timer;
  gK.visible = true;
}

}
}
}

T154_SYSTEM(kln90b, ::t154::avx::ORD_GNS, ::t154::avx::kln::init, ::t154::avx::kln::update)
