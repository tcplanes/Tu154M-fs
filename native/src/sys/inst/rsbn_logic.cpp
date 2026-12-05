// Tu-154M native, INST: port of xp154 main_panel/rsbn/rsbn_logic.lua (RSBN receiver: nearest beacon on the channel,
// slant distance, azimuth, morse ident). rsbn.dat is compiled in (rsbn_data.gen.h, gen_rsbn.js).
#include "inst.h"
#include "rsbn_data.gen.h"
#include <cstring>
namespace t154 { namespace inst { namespace rsbn_logic {

static const char *kMorse1[36] = {"12", "2111", "2121", "211", "1", "1121", "221", "1111", "11", "1222", "212", "1211", "22",
  "21", "222", "1221", "2212", "121", "111", "2", "112", "1112", "122", "2112", "2122", "2211", "12222", "11222", "11122",
  "11112", "11111", "21111", "22111", "22211", "22221", "22222"};
static const char *kMorse2 = "ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890";

static bool notLoaded;
static double start_timer, channel_set, table_read_timer, chan_last, morse_tmr, morse_dot, morse_dash;
static int morse_ind, morse_char, n_mrs_1, n_mrs_2, mrs_1[8], mrs_2[8];
static const char *idnt, *idnt_prev;
static short work[kRsbnN]; static int work_n;
static double beacon_dist, beacon_lat, beacon_lon, beacon_azimuth, beacon_elevation, dist_show, azimuth_show;
static bool beacon_none;
static const double morse_timout = 0.4;
static const SimRef latitude = XP("sim/flightmodel/position/latitude"), longitude = XP("sim/flightmodel/position/longitude"),
  elevation = XP("sim/flightmodel/position/elevation");

static inline double rad(double d) { return d * M_PI / 180; }
static double calc_range(double lat1, double lon1, double lat2, double lon2, double *drad = nullptr) {
  double d = std::acos(std::sin(rad(lat1)) * std::sin(rad(lat2)) + std::cos(rad(lat1)) * std::cos(rad(lat2)) * std::cos(rad(lon1 - lon2)));
  if (drad) *drad = d;
  return d * 180 / M_PI * 60;
}
static double calc_true_course(double lat1, double lon1, double lat2, double lon2, double dist) {
  double tc = 0, d = rad(dist / 60);
  if (d == 0) return 0;
  if (lat1 > 89.9999) tc = M_PI;
  else if (lat1 < -89.9999) tc = 0;
  else if (std::sin(rad(lon2 - lon1)) > 0)
    tc = std::acos((std::sin(rad(lat2)) - std::sin(rad(lat1)) * std::cos(d)) / (std::sin(d) * std::cos(rad(lat1))));
  else tc = 2 * M_PI - std::acos((std::sin(rad(lat2)) - std::sin(rad(lat1)) * std::cos(d)) / (std::sin(d) * std::cos(rad(lat1))));
  return tc * 180 / M_PI;
}
static void get_morse(const char *id) {
  n_mrs_1 = n_mrs_2 = 0;
  mrs_1[0] = mrs_2[0] = 0;
  if (std::strlen(id) == 2) {
    const char *c1 = std::strchr(kMorse2, id[0]), *c2 = std::strchr(kMorse2, id[1]);
    if (!c1 || !c2 || !id[0] || !id[1]) return;   // xp154: Lua error (unknown char) -> no morse
    const char *s1 = kMorse1[c1 - kMorse2], *s2 = kMorse1[c2 - kMorse2];
    for (int i = 0; s1[i] && i < 8; i++) { mrs_1[i] = s1[i] - '0'; n_mrs_1 = i + 1; }
    for (int i = 0; s2[i] && i < 8; i++) { mrs_2[i] = s2[i] - '0'; n_mrs_2 = i + 1; }
  }
}
void init() {
  notLoaded = true; start_timer = channel_set = table_read_timer = chan_last = 0;
  morse_tmr = morse_dot = morse_dash = 0; morse_ind = 1; morse_char = 1; n_mrs_1 = n_mrs_2 = 0;
  idnt = ""; idnt_prev = idnt; work_n = 0;
  beacon_dist = beacon_lat = beacon_lon = beacon_azimuth = beacon_elevation = dist_show = azimuth_show = 0; beacon_none = true;
}
static void chan_select() {
  channel_set = G(D_buttons_ovhd_rsbn_ch_ten) * 10 + G(D_buttons_ovhd_rsbn_ch_one);
  if (channel_set != chan_last && kRsbnN > 0) {
    work_n = 0; table_read_timer = 0;
    for (int k = 0; k < kRsbnN; k++) if (kRsbn[k].chan == channel_set) work[work_n++] = (short)k;
  }
  chan_last = channel_set;
}
static void get_nearest(double plat, double plon) {
  double dist = 21600, rl = 0, rlo = 0, re = 0; const char *rid = "";
  for (int k = 0; k < work_n; k++) {
    const RsbnBeacon &b = kRsbn[work[k]];
    double bd = calc_range(b.lat, b.lon, plat, plon);
    if (bd < dist) { dist = bd; rl = b.lat; rlo = b.lon; re = b.elev; rid = b.icao; }
  }
  beacon_dist = dist; beacon_lat = rl; beacon_lon = rlo; beacon_elevation = re; beacon_none = false; idnt = rid;
}
static void morse_step(const int *m, int n, double pause, int next) {
  if (morse_ind <= n) {
    if (morse_tmr > 0 && morse_tmr < morse_timout / 2) {
      if (m[morse_ind - 1] == 1) { morse_dot = 1; morse_dash = 0; }
      else if (m[morse_ind - 1] == 2) { morse_dot = 0; morse_dash = 1; }
    } else if (morse_tmr > morse_timout / 2 && morse_tmr < morse_timout) { morse_dot = 0; morse_dash = 0; }
    else if (morse_tmr > morse_timout) { morse_tmr = 0; morse_ind++; }
  } else { morse_tmr = pause; morse_ind = 1; morse_char = next; }
}
void update() {
  double passed = dt();
  double plat = latitude(), plon = longitude(), pelev = elevation();
  bool power = G(D_switchers_ovhd_rsbn_on) == 1 && G(D_elec_bus27_volt_left) > 13 && G(D_elec_bus115_1_volt) > 100 && G(D_failures_rsbn_fail) == 0;
  double receiving = 1;
  PB(D_radio_rsbn_cc, power);
  if (power) chan_select();
  if (table_read_timer == 0 && work_n > 0 && power) get_nearest(plat, plon);
  else if (work_n == 0 || !power) { beacon_dist = beacon_lat = beacon_lon = beacon_elevation = 0; beacon_none = true; }
  if (!beacon_none) {   // xp154 compares beacon_name with "none" (a beacon named "none" does not exist in rsbn.dat)
    beacon_dist = calc_range(beacon_lat, beacon_lon, plat, plon);
    beacon_azimuth = calc_true_course(beacon_lat, beacon_lon, plat, plon, beacon_dist);
  }
  double res = 0;
  if (!beacon_none) res = std::sqrt(std::pow(beacon_dist * 1852, 2) + std::pow(pelev - beacon_elevation, 2));
  double lim = 4120 * (std::sqrt(std::fmax(pelev, 0)) + std::sqrt(std::fmax(beacon_elevation, 0))) + 20000;
  if (beacon_dist * 1852 < std::fabs(pelev - beacon_elevation) || res > lim) { receiving = 0; res = 0; beacon_azimuth = 0; }
  if (!power) receiving = -1;
  if (power && G(D_buttons_ovhd_rsbn_control_azimuth) == 1) beacon_azimuth = 1;
  if (power && G(D_buttons_ovhd_rsbn_control_distance) == 1) res = 2000;
  if (std::strcmp(idnt, idnt_prev) != 0) get_morse(idnt);
  if (morse_char == 1) morse_step(mrs_1, n_mrs_1, -0.7, 2);
  else morse_step(mrs_2, n_mrs_2, -5, 1);
  idnt_prev = idnt;
  morse_tmr += passed;
  table_read_timer += passed;
  if (table_read_timer > 1) table_read_timer = 0;
  if (res != 0 && res == res) { dist_show = res; P(D_rsbn_dist_init, dist_show); }
  if (beacon_azimuth != 0 && beacon_azimuth == beacon_azimuth) { azimuth_show = beacon_azimuth; P(D_rsbn_azimuth_init, azimuth_show * 100); }
  start_timer += passed;
  if (notLoaded && start_timer > 2) { dist_show = G(D_rsbn_dist_init); azimuth_show = G(D_rsbn_azimuth_init) / 100; notLoaded = false; }
  if (G(D_tu154b2_crew_ismaster) != 1) {
    P(D_rsbn_distance, dist_show * 0.001);
    if (azimuth_show == azimuth_show) P(D_rsbn_azimuth, azimuth_show);
    P(D_failures_rsbn_rec, receiving);
    P(D_rsbn_morse_dot, morse_dot * receiving);
    P(D_rsbn_morse_dash, morse_dash * receiving);
  }
}
}}}
