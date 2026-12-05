// Tu-154M native, stream SND (misc): ports of xp154 flight_card.lua, reg_plate.lua and obs_drums.lua.
//  - flight_card: pedestal card = 3-letter callsign + flight number (EFB flight_id base-37 or flight_number), slot
//    codes card/s1..s7 + card/shift, string card/callsign; callsign = liveries/<livery>/callsign.txt (aircraft folder
//    for no livery), re-read when acf_livery_path changes (checked twice a second, as xp154).
//  - reg_plate: painted registration on the pedestal plate, reg/s1..s10 + reg/shift + reg/text. xp154: registration.txt,
//    else a registration-looking token in the livery name, else acf_tailnum (>= 5 chars or with '-'), else blank.
// MSFS (CORE SND-2): sim_str(acf_livery_path) = "/XP/Aircraft/tu154m/liveries/<xp folder>/"; the .txt files are read
// from the packaged xp tree with the async read_file() (result arrives a frame later; one read in flight per picker).
//  - obs_drums: OBS1/OBS2 drum counters (obs/obsN_disp, _d1, _d10, _d100), 1:1.
// The callsign / registration pickers keep xp154's text rules (clean(), code(), centring with the half-slot shift).
#include "../../core/t154.h"
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cmath>

namespace t154 {
namespace misc {
namespace plates {
// ---- shared text helpers ----
static int code(char ch, bool dash) {
  unsigned char b = (unsigned char)ch;
  if (b >= 48 && b <= 57) return b - 47;
  if (b >= 65 && b <= 90) return b - 54;
  if (dash && b == 45) return 37;
  return 0;
}
static void show(const char *text, int ns, const int *slots, D shift, bool dash) {
  int n = (int)std::strlen(text);
  double pad = (ns - n) / 2.0;
  int first = (int)std::floor(pad);
  set(shift, (pad - first > 0.25) ? 1 : 0);
  for (int k = 1; k <= ns; k++) {
    int i = k - first;
    set((D)slots[k - 1], (i >= 1 && i <= n) ? code(text[i - 1], dash) : 0);
  }
}
// xp154 livery_dir(): "<ACF>/liveries/<name>/" or "<ACF>/" (rel for read_file; "/XP/..." = packaged xp tree)
static const char ACF[] = "/XP/Aircraft/tu154m/";
static void livery_name(const char *path, char *name, int cap) {
  name[0] = 0;
  int n = (int)std::strlen(path);
  while (n > 0 && (path[n - 1] == '/' || path[n - 1] == '\\')) n--;
  bool liv = false;
  for (int i = 0; i + 10 <= n; i++)
    if ((path[i] == '/' || path[i] == '\\') && !std::strncmp(path + i + 1, "liveries", 8) && (path[i + 9] == '/' || path[i + 9] == '\\')) liv = true;
  if (!liv) return;
  int b = n;
  while (b > 0 && path[b - 1] != '/' && path[b - 1] != '\\') b--;
  int len = n - b < cap - 1 ? n - b : cap - 1;
  std::memcpy(name, path + b, len); name[len] = 0;
}
static void livery_file(const char *name, const char *file, char *out, int cap) {
  if (name[0]) snprintf(out, cap, "%sliveries/%s/%s", ACF, name, file);
  else snprintf(out, cap, "%s%s", ACF, file);
}
static const char *liv_path() { const char *p = sim_str("sim/aircraft/view/acf_livery_path"); return p ? p : ""; }

// ---- flight card ----
static int card_sl[7];
static char cur_cs[4] = "", cur_num[8] = "", last_n[8] = "";
static double last_id = -1e300, last_no = -1e300, card_next_t = 0;
static char cs_path[256] = "\x01";   // last livery path seen (sentinel: never a path)
static bool cs_pending = false;
static void cs_done(const char *, const char *data, size_t len, void *) {   // xp154 read_callsign: upper, [A-Z], 3 chars
  cs_pending = false;
  char cs[4] = "";
  int m = 0;
  for (size_t i = 0; data && i < len && m < 3; i++) { char c = (char)std::toupper((unsigned char)data[i]); if (c >= 'A' && c <= 'Z') cs[m++] = c; }
  cs[m] = 0;
  if (std::strcmp(cs, cur_cs) != 0) {
    std::strcpy(cur_cs, cs);
    sets(DS_card_callsign, cs);
    log("flight_card: callsign '%s'", cs);
    char text[16];
    snprintf(text, sizeof text, "%s%s", cur_cs, cur_num);
    text[7] = 0;
    show(text, 7, card_sl, D_card_shift, false);
  }
}
static const char CH[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static void unpack_flight_id(double v, char *s) {   // xp154 card_unpack_flight_id
  long long x = (long long)std::floor(v);
  s[0] = 0;
  if (x <= 0) return;
  char tmp[5]; int n = 0;
  for (int k = 0; k < 4; k++) { int c = (int)(x % 37); x /= 37; if (c > 0) tmp[n++] = CH[c - 1]; }
  for (int i = 0; i < n; i++) s[i] = tmp[n - 1 - i];
  s[n] = 0;
}
static void card_show() {
  char text[16];
  snprintf(text, sizeof text, "%s%s", cur_cs, cur_num);
  text[7] = 0;
  show(text, 7, card_sl, D_card_shift, false);
}
static void card_update() {
  double t = run_time();
  double id_v = get(D_card_flight_id), no_v = get(D_card_flight_number);
  char n[8];
  std::strcpy(n, last_n);
  if (id_v != last_id || no_v != last_no) {
    last_id = id_v; last_no = no_v;
    unpack_flight_id(id_v, n);
    if (!n[0]) {
      long long k = (long long)std::floor(no_v);
      if (k < 0 || k > 9999) k = ((k % 10000) + 10000) % 10000;   // Lua % is floored
      if (k > 0) snprintf(n, sizeof n, "%lld", k); else n[0] = 0;
    }
    std::strcpy(last_n, n);
  }
  bool changed = std::strcmp(n, cur_num) != 0;
  if (t >= card_next_t) {
    card_next_t = t + 0.5;
    const char *p = liv_path();
    if (!cs_pending && std::strcmp(p, cs_path) != 0) {   // the livery can change at any time
      snprintf(cs_path, sizeof cs_path, "%s", p);
      char name[128], rel[256];
      livery_name(p, name, sizeof name);
      livery_file(name, "callsign.txt", rel, sizeof rel);
      cs_pending = true;
      read_file(rel, cs_done, nullptr);
    }
  }
  if (changed) { std::strcpy(cur_num, n); card_show(); }
}

// ---- registration plate ----
static int reg_sl[10];
static char reg_path[256] = "\x01", reg_name[128] = "", cur_reg[16] = "\x01";
static bool reg_pending = false;
static double reg_next_t = 0;
static void clean(const char *in, size_t len, char *r) {   // xp154 clean(): upper, [A-Z0-9-], trim '-', 10 chars
  char tmp[64]; int m = 0;
  for (size_t i = 0; i < len && in[i] && m < 63; i++) {
    char c = (char)std::toupper((unsigned char)in[i]);
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') tmp[m++] = c;
  }
  int a = 0, b = m;
  while (a < b && tmp[a] == '-') a++;
  while (b > a && tmp[b - 1] == '-') b--;
  int n = b - a > 10 ? 10 : b - a;
  std::memcpy(r, tmp + a, n); r[n] = 0;
}
// xp154 from_name(): strip " [PL cockpit]", first token [A-Z][A-Z0-9]{0,3}-[A-Z0-9]+ of >= 5 chars that is not "TU-...",
// else a bare 5-digit number -> RA-xxxxx.
static bool from_name(const char *name, char *out) {
  char n[128]; int L = 0;
  for (const char *p = name; *p && L < 127; p++) n[L++] = (char)std::toupper((unsigned char)*p);
  n[L] = 0;
  const char *pl = std::strstr(n, "[PL COCKPIT]");
  if (pl && !pl[12]) { L = (int)(pl - n); while (L > 0 && std::isspace((unsigned char)n[L - 1])) L--; n[L] = 0; }
  auto up = [](char c) { return c >= 'A' && c <= 'Z'; };
  auto an = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };
  for (int i = 0; i < L;) {   // Lua gmatch: leftmost match, then continue after it
    int j = -1, end = -1;
    if (up(n[i])) {
      int k = i + 1, q = 0;
      while (q < 3 && k < L && an(n[k]) && n[k] != '-') { k++; q++; }
      // Lua backtracks the optional chars: try the longest prefix first, then shorter
      for (int pre = k; pre >= i + 1 && j < 0; pre--) {
        if (n[pre] != '-') continue;
        int e = pre + 1;
        while (e < L && an(n[e])) e++;
        if (e > pre + 1) { j = i; end = e; }
      }
    }
    if (j < 0) { i++; continue; }
    int len = end - j;
    if (!(n[j] == 'T' && n[j + 1] == 'U' && n[j + 2] == '-') && len >= 5) { std::memcpy(out, n + j, len); out[len] = 0; return true; }
    i = end;
  }
  for (int i = 0; i + 5 <= L; i++) {   // %f[%d](%d%d%d%d%d)%f[%D]
    bool ok = (i == 0 || !std::isdigit((unsigned char)n[i - 1])) && (i + 5 == L || !std::isdigit((unsigned char)n[i + 5]));
    for (int k = 0; k < 5 && ok; k++) ok = std::isdigit((unsigned char)n[i + k]) != 0;
    if (ok) { snprintf(out, 16, "RA-%.5s", n + i); return true; }
  }
  return false;
}
static void reg_set(const char *r, const char *src) {
  if (!std::strcmp(r, cur_reg)) return;
  snprintf(cur_reg, sizeof cur_reg, "%s", r);
  show(r, 10, reg_sl, D_reg_shift, true);
  sets(DS_reg_text, r);
  log("reg_plate: '%s' from %s", r, src);
}
static void reg_done_cb(const char *, const char *data, size_t len, void *) {
  reg_pending = false;
  char r[16] = "", t[64];
  if (data) {   // f:read("*l"): first line
    size_t e = 0;
    while (e < len && data[e] != '\n' && data[e] != '\r') e++;
    clean(data, e, r);
    if (r[0]) { reg_set(r, "registration.txt"); return; }
  }
  if (reg_name[0] && from_name(reg_name, t)) { clean(t, std::strlen(t), r); reg_set(r, "livery name"); return; }
  const char *tn = sim_str("sim/aircraft/view/acf_tailnum");
  clean(tn ? tn : "", tn ? std::strlen(tn) : 0, r);
  if (std::strlen(r) >= 5 || std::strchr(r, '-')) { reg_set(r, "acf_tailnum"); return; }
  reg_set("", "none");
}
static void reg_update() {
  double t = run_time();
  if (t < reg_next_t || reg_pending) return;
  reg_next_t = t + 0.5;
  const char *p = liv_path();
  if (!std::strcmp(p, reg_path)) return;
  snprintf(reg_path, sizeof reg_path, "%s", p);
  livery_name(p, reg_name, sizeof reg_name);
  char rel[256];
  livery_file(reg_name, "registration.txt", rel, sizeof rel);
  reg_pending = true;
  read_file(rel, reg_done_cb, nullptr);
}

// ---- OBS drums ----
static int obs_id[2][4];
static double obs_disp[2], obs_pub[2] = {-1e300, -1e300};
static double wrap360(double a) { a = std::fmod(a, 360.0); if (a < 0) a += 360; return a; }
static void obs_publish(int n, double d) {
  if (obs_pub[n] == d) return;
  obs_pub[n] = d;
  double Dv = wrap360(d);
  if (Dv < 0.5) Dv += 360;
  double ones = std::fmod(Dv, 10.0);
  double c1 = std::fmax(0, std::fmin(1, ones - 9));
  double tens = std::fmod(std::floor(Dv / 10), 10.0) + c1;
  double c2 = std::fmax(0, std::fmin(1, std::fmod(Dv, 100.0) - 99));
  double hund = std::floor(Dv / 100) + c2;
  set((D)obs_id[n][0], wrap360(d)); set((D)obs_id[n][1], ones); set((D)obs_id[n][2], tens); set((D)obs_id[n][3], hund);
}
static double obs_in(int n) { return sim(n == 0 ? "sim/cockpit2/radios/actuators/nav1_obs_deg_mag_pilot" : "sim/cockpit2/radios/actuators/nav2_obs_deg_mag_pilot"); }
static void obs_update() {
  double dt = sim("sim/operation/misc/frame_rate_period");
  if (dt <= 0 || dt > 0.5) dt = 0.05;
  double k = 1 - std::exp(-14.0 * dt);
  for (int n = 0; n < 2; n++) {
    double tgt = obs_in(n);
    double diff = std::fmod((tgt - obs_disp[n]) + 540, 360.0);
    if (diff < 0) diff += 360;   // Lua % is floored
    diff -= 180;
    if (std::fabs(diff) > 120.0 || std::fabs(diff) < 0.002) obs_disp[n] = tgt;
    else obs_disp[n] += diff * k;
    obs_publish(n, obs_disp[n]);
  }
}

static void init() {
  char b[64];
  for (int k = 0; k < 7; k++) { snprintf(b, sizeof b, "tu154b2/custom/card/s%d", k + 1); card_sl[k] = dyn(b, 'i'); }
  for (int k = 0; k < 10; k++) { snprintf(b, sizeof b, "tu154b2/custom/reg/s%d", k + 1); reg_sl[k] = dyn(b, 'i'); }
  const char *sfx[4] = {"disp", "d1", "d10", "d100"};
  for (int n = 0; n < 2; n++)
    for (int j = 0; j < 4; j++) { snprintf(b, sizeof b, "tu154b2/custom/obs/obs%d_%s", n + 1, sfx[j]); obs_id[n][j] = dyn(b, 'f'); }
  for (int n = 0; n < 2; n++) { obs_disp[n] = obs_in(n); obs_publish(n, obs_disp[n]); }
  card_update();   // xp154: update() at load
  reg_update();
}
}  // namespace plates
}  // namespace misc
}  // namespace t154

static void flight_card_init() { t154::misc::plates::init(); }
static void flight_card_update() { t154::misc::plates::card_update(); t154::misc::plates::reg_update(); }
T154_SYSTEM(flight_card, 270, flight_card_init, flight_card_update)
static void obs_drums_update() { t154::misc::plates::obs_update(); }
T154_SYSTEM(obs_drums, 340, nullptr, obs_drums_update)
