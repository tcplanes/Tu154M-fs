// Tu-154M native, AVX: UNS-1 uns_util.lua (geodesy, parsing, formatting) + uns_debug.lua (log levels, dbg[32]) +
// the item store (Lua table identity -> uid) + the CDU view primitives of uns_draw.lua (V_put / V_line).
// uns_debug.lua's files (uns1_log.txt, uns1_state.txt, uns1_perf*.txt) are not written: there is no aircraft output
// folder in MSFS; dlog goes to the core log at the same levels.
#include "uns.h"
#include "../../core/logx.h"
#include <cstdlib>

namespace t154 {
namespace avx {
namespace uns {

// ---------------------------------------------------------------- scratch formatting
const char *F(const char *fmt, ...) {
  static char ring[48][160];
  static int k = 0;
  char *b = ring[k]; k = (k + 1) % 48;
  va_list a; va_start(a, fmt); std::vsnprintf(b, 160, fmt, a); va_end(a);
  return b;
}

// ---------------------------------------------------------------- geodesy
double gc_dist(double lat1, double lon1, double lat2, double lon2) {
  double p1 = lat1 * D2R, p2 = lat2 * D2R;
  double dp = p2 - p1, dl = (lon2 - lon1) * D2R;
  double a = std::pow(std::sin(dp / 2), 2) + std::cos(p1) * std::cos(p2) * std::pow(std::sin(dl / 2), 2);
  return 2 * R_NM * std::asin(std::fmin(1, std::sqrt(a)));
}
double gc_brg(double lat1, double lon1, double lat2, double lon2) {
  double p1 = lat1 * D2R, p2 = lat2 * D2R;
  double dl = (lon2 - lon1) * D2R;
  double y = std::sin(dl) * std::cos(p2);
  double x = std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl);
  return norm360(std::atan2(y, x) * R2D);
}
void gc_dest(double lat, double lon, double brg, double dist, double *olat, double *olon) {
  double p1 = lat * D2R, l1 = lon * D2R, b = brg * D2R, d = dist / R_NM;
  double p2 = std::asin(std::sin(p1) * std::cos(d) + std::cos(p1) * std::sin(d) * std::cos(b));
  double l2 = l1 + std::atan2(std::sin(b) * std::sin(d) * std::cos(p1), std::cos(d) - std::sin(p1) * std::sin(p2));
  *olat = p2 * R2D; *olon = norm180(l2 * R2D);
}
void gc_xtk(double latA, double lonA, double latB, double lonB, double lat, double lon, double *xt_o, double *at_o, double *len_o) {
  double d13 = gc_dist(latA, lonA, lat, lon) / R_NM;
  double t13 = gc_brg(latA, lonA, lat, lon) * D2R;
  double t12 = gc_brg(latA, lonA, latB, lonB) * D2R;
  double xt = std::asin(clamp(std::sin(d13) * std::sin(t13 - t12), -1, 1));
  double c = std::cos(xt);
  double at = 0;
  if (std::fabs(c) > 1e-12) at = std::acos(clamp(std::cos(d13) / c, -1, 1));
  if (std::cos(t13 - t12) < 0) at = -at;
  if (xt_o) *xt_o = xt * R_NM;
  if (at_o) *at_o = at * R_NM;
  if (len_o) *len_o = gc_dist(latA, lonA, latB, lonB);
}
bool gc_intersect(double lat1, double lon1, double b1, double lat2, double lon2, double b2, double *olat, double *olon) {
  const double PI = 3.14159265358979323846;
  double p1 = lat1 * D2R, l1 = lon1 * D2R, p2 = lat2 * D2R, l2 = lon2 * D2R;
  double t13 = b1 * D2R, t23 = b2 * D2R;
  double dp = p2 - p1, dl = l2 - l1;
  double d12 = 2 * std::asin(std::sqrt(std::pow(std::sin(dp / 2), 2) + std::cos(p1) * std::cos(p2) * std::pow(std::sin(dl / 2), 2)));
  if (d12 < 1e-9) return false;
  double ta = std::acos(clamp((std::sin(p2) - std::sin(p1) * std::cos(d12)) / (std::sin(d12) * std::cos(p1)), -1, 1));
  double tb = std::acos(clamp((std::sin(p1) - std::sin(p2) * std::cos(d12)) / (std::sin(d12) * std::cos(p2)), -1, 1));
  double t12, t21;
  if (std::sin(l2 - l1) > 0) { t12 = ta; t21 = 2 * PI - tb; } else { t12 = 2 * PI - ta; t21 = tb; }
  double a1 = lua_mod(t13 - t12 + PI, 2 * PI) - PI;
  double a2 = lua_mod(t21 - t23 + PI, 2 * PI) - PI;
  if (std::sin(a1) == 0 && std::sin(a2) == 0) return false;
  if (std::sin(a1) * std::sin(a2) < 0) return false;
  double a3 = std::acos(-std::cos(a1) * std::cos(a2) + std::sin(a1) * std::sin(a2) * std::cos(d12));
  double d13 = std::atan2(std::sin(d12) * std::sin(a1) * std::sin(a2), std::cos(a2) + std::cos(a1) * std::cos(a3));
  double p3 = std::asin(std::sin(p1) * std::cos(d13) + std::cos(p1) * std::sin(d13) * std::cos(t13));
  double dl13 = std::atan2(std::sin(t13) * std::sin(d13) * std::cos(p1), std::cos(d13) - std::sin(p1) * std::sin(p3));
  *olat = p3 * R2D; *olon = norm180((l1 + dl13) * R2D);
  return true;
}
double turn_radius(double gs_kt, double bank) {
  double v = std::fmax(gs_kt, 100) * 0.514444;
  return v * v / (G * std::tan(bank * D2R)) / 1852;
}

// ---------------------------------------------------------------- formatting
const char *fmt_lat(double lat) {
  char h = lat >= 0 ? 'N' : 'S'; lat = std::fabs(lat);
  double d = std::floor(lat), m = (lat - d) * 60;
  if (m >= 59.995) { d += 1; m = 0; }
  return F("%c%02d %05.2f", h, (int)d, m);
}
const char *fmt_lon(double lon) {
  char h = lon >= 0 ? 'E' : 'W'; lon = std::fabs(lon);
  double d = std::floor(lon), m = (lon - d) * 60;
  if (m >= 59.995) { d += 1; m = 0; }
  return F("%c%03d %05.2f", h, (int)d, m);
}
const char *fmt_alt(double ft, double ta) {
  if (isnil(ft)) return "-----";
  if (isnil(ta)) ta = 18000;
  if (ft >= ta) return F("FL%03d", (int)std::floor(ft / 100 + 0.5));
  return F("%d", (int)std::floor(ft + 0.5));
}
const char *fmt_crs(double c) {
  if (isnil(c)) return "---";
  int v = (int)std::floor(norm360(c) + 0.5); if (v == 0) v = 360;
  return F("%03d", v);
}
const char *fmt_time(double min) {
  if (isnil(min) || min < 0 || min > 5999) return "--:--";
  double h = std::floor(min / 60), m = std::floor(min - h * 60 + 0.5);
  if (m == 60) { h += 1; m = 0; }
  return F("%d:%02d", (int)h, (int)m);
}
const char *fmt_zulu(double sec) {
  sec = lua_mod(sec, 86400);
  double h = std::floor(sec / 3600), m = std::floor((sec - h * 3600) / 60);
  return F("%02d%02d", (int)h, (int)m);
}
const char *fmt_dist(double d) {
  if (isnil(d)) return "----";
  if (d < 100) return F("%.1f", d);
  return F("%d", (int)std::floor(d + 0.5));
}
const char *fmt_freq_vor(double f) { return F("%.2f", f / 100); }
const char *lpad(const char *s, int n) {
  int l = (int)std::strlen(s);
  if (l >= n) return F("%s", s);
  return F("%*s", n, s);
}
const char *rpad(const char *s, int n) {
  int l = (int)std::strlen(s);
  if (l >= n) return F("%.*s", n, s);
  return F("%-*s", n, s);
}

// ---------------------------------------------------------------- parsing
// Lua tonumber for decimal text (surrounding spaces allowed); NIL when not a number
double tonum(const char *s) {
  if (!s) return NIL;
  while (*s == ' ' || *s == '\t') s++;
  if (!*s) return NIL;
  char *e = nullptr;
  double v = std::strtod(s, &e);
  if (e == s) return NIL;
  while (*e == ' ' || *e == '\t') e++;
  if (*e) return NIL;
  return v;
}
static bool all_digits(const char *s, int n) { for (int i = 0; i < n; i++) if (s[i] < '0' || s[i] > '9') return false; return true; }
static bool digits_dots(const char *s, int n) { if (n <= 0) return false; for (int i = 0; i < n; i++) if (!((s[i] >= '0' && s[i] <= '9') || s[i] == '.')) return false; return true; }
// parse_latlon dm(): degrees / minutes text, NIL = invalid
static double dm(const char *str, int n, int degdigits) {
  char b[40];
  double d, m;
  if (n <= degdigits) { std::snprintf(b, sizeof b, "%.*s", n, str); d = tonum(b); m = 0; }
  else {
    std::snprintf(b, sizeof b, "%.*s", degdigits, str); d = tonum(b);
    char ms[40]; std::snprintf(ms, sizeof ms, "%.*s", n - degdigits, str + degdigits);
    if (!std::strchr(ms, '.') && (int)std::strlen(ms) > 2) { char t[40]; std::snprintf(t, sizeof t, "%.2s.%s", ms, ms + 2); std::strcpy(ms, t); }
    m = tonum(ms); if (isnil(m)) m = 0;
  }
  if (isnil(d) || m >= 60) return NIL;
  return d + m / 60;
}
bool parse_latlon(const char *src, double *lat, double *lon) {
  char s[64]; int k = 0;
  for (int i = 0; src[i] && k < 63; i++) if (src[i] != ' ' && src[i] != '\t' && src[i] != '\n' && src[i] != '\r') s[k++] = src[i];
  s[k] = 0;
  int L = k;
  if (L >= 4 && (s[0] == 'N' || s[0] == 'S')) {
    int e = -1;
    for (int i = 1; i < L; i++) if (s[i] == 'E' || s[i] == 'W') { e = i; break; }
    if (e > 1 && e < L - 1 && digits_dots(s + 1, e - 1) && digits_dots(s + e + 1, L - e - 1)) {
      double la = dm(s + 1, e - 1, 2), lo = dm(s + e + 1, L - e - 1, 3);
      if (isnil(la) || isnil(lo) || la > 90 || lo > 180) return false;
      if (s[0] == 'S') la = -la;
      if (s[e] == 'W') lo = -lo;
      *lat = la; *lon = lo; return true;
    }
  }
  auto quad = [&](double la, double lo, char h) {
    if (h == 'N') { *lat = la; *lon = -lo; } else if (h == 'E') { *lat = la; *lon = lo; }
    else if (h == 'S') { *lat = -la; *lon = lo; } else { *lat = -la; *lon = -lo; }
    return true;
  };
  auto isq = [](char c) { return c == 'N' || c == 'E' || c == 'S' || c == 'W'; };
  if (L == 5 && all_digits(s, 2) && isq(s[2]) && all_digits(s + 3, 2))
    return quad((s[0] - '0') * 10 + (s[1] - '0'), 100 + (s[3] - '0') * 10 + (s[4] - '0'), s[2]);
  if (L == 5 && all_digits(s, 4) && isq(s[4]))
    return quad((s[0] - '0') * 10 + (s[1] - '0'), (s[2] - '0') * 10 + (s[3] - '0'), s[4]);
  return false;
}
double parse_alt(const char *s) {
  if (s[0] == '@') s++;
  int L = (int)std::strlen(s);
  if (L > 2 && s[0] == 'F' && s[1] == 'L' && all_digits(s + 2, L - 2)) return std::atof(s + 2) * 100;
  if (L == 3 && all_digits(s, 3)) return std::atof(s) * 100;
  if ((L == 4 || L == 5) && all_digits(s, L)) return std::atof(s);
  return NIL;
}
int split(const char *s, char sep, char out[][32], int max) {
  int n = 0, k = 0;
  for (int i = 0;; i++) {
    char c = s[i];
    if (c == sep || c == 0) {
      if (n < max) { out[n][k < 31 ? k : 31] = 0; }
      n++; k = 0;
      if (!c) break;
    } else if (n < max && k < 31) out[n][k++] = c;
  }
  return n < max ? n : max;
}
void trim(const char *s, char *out, int n) {
  while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
  int L = (int)std::strlen(s);
  while (L > 0 && (s[L - 1] == ' ' || s[L - 1] == '\t' || s[L - 1] == '\n' || s[L - 1] == '\r')) L--;
  std::snprintf(out, n, "%.*s", L, s);
}
void upper_nospace(const char *s, char *out, int n) {
  int k = 0;
  for (int i = 0; s[i] && k < n - 1; i++) {
    char c = s[i];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    out[k++] = c;
  }
  out[k] = 0;
}

// ---------------------------------------------------------------- debug
static D dbg_ref = D_COUNT;
static double dbgv[32];
int DBG_seq = 0;
void dlog(int level, const char *fmt, ...) {
  if (dbg_ref == D_COUNT) dbg_ref = (D)dyn("tu154b2/custom/uns/debug", 'i');
#if defined(T154_BRIDGE)   // exe log window: level 1 always (uns1 DEBUG), level >= 2 still gated by uns/debug (TRACE)
  if (!*fmt || (level > 1 && get(dbg_ref) < level)) return;
#else
  if (level > 0 && get(dbg_ref) < level) return;
#endif
  char b[256];
  va_list a; va_start(a, fmt); std::vsnprintf(b, sizeof b, fmt, a); va_end(a);
#if defined(T154_BRIDGE)
  if (level > 0) { ::t154::logx(level > 1 ? LOGL_TRACE : LOGL_DEBUG, "uns1", "%s%s", FMS_ID == 2 ? "FMS2: " : "", b); return; }
#endif
  ::t154::log("UNS-1%s: %s", FMS_ID == 2 ? " FMS2" : "", b);
}
void dbg_set(int i, double v) { if (FMS_ID == 2) return; if (i >= 0 && i < 32) dbgv[i] = has(v) ? v : 0; }
void dbg_flush() { for (int i = 0; i < 32; i++) seta(DA_uns_dbg, i, dbgv[i]); }

// ---------------------------------------------------------------- items
static int uid_n = 0;
int new_uid() { return ++uid_n; }
static Item grave[32];
static int grave_k = 0;
Item *itp(int uid) {
  static Item dummy;
  if (!uid) return &dummy;
  for (int k = 0; k < FPL.n; k++) if (FPL.items[k].uid == uid) return &FPL.items[k];
  for (int j = 0; j < 32; j++) { int k = (grave_k - 1 - j + 64) % 32; if (grave[k].uid == uid) return &grave[k]; }
  for (int f = 1; f <= 2; f++) {   // an item of the other FMS's plan (crossfill memo semantics)
    Fpl &o = fms_inst(f).fpl;
    if (&o == &FPL) continue;
    for (int k = 0; k < o.n; k++) if (o.items[k].uid == uid) return &o.items[k];
  }
  return &dummy;
}
int fpl_index(int uid) {
  if (!uid) return 0;
  for (int k = 0; k < FPL.n; k++) if (FPL.items[k].uid == uid) return k + 1;
  return 0;
}
Item item_wpt(const Wpt &w) { Item it; it.uid = new_uid(); it.t = IT_WPT; it.w = w; return it; }
Item item_disc(const char *label) { Item it; it.uid = new_uid(); it.t = IT_DISC; it.label = label ? label : "*NO LINK*"; return it; }
void fpl_insert(int pos, const Item &it) {
  if (FPL.n >= MAXI) { dlog(0, "flight plan full (%d items)", MAXI); return; }
  if (pos < 1) pos = 1;
  if (pos > FPL.n + 1) pos = FPL.n + 1;
  for (int k = FPL.n; k >= pos; k--) FPL.items[k] = FPL.items[k - 1];
  FPL.items[pos - 1] = it;
  FPL.n++;
}
void fpl_remove(int pos) {
  if (pos < 1 || pos > FPL.n) return;
  grave[grave_k] = FPL.items[pos - 1]; grave_k = (grave_k + 1) % 32;
  for (int k = pos - 1; k < FPL.n - 1; k++) FPL.items[k] = FPL.items[k + 1];
  FPL.n--;
}
int fpl_count_wpts() { int n = 0; for (int k = 0; k < FPL.n; k++) if (FPL.items[k].t == IT_WPT) n++; return n; }

// ---------------------------------------------------------------- view
void View::clear() {
  std::memset(cells, 0, sizeof cells); ngfx = 0; special = VS_NONE; title = ""; n = 1; nopage = false; notitle = false;
  sub_override = 0; title_col = 0; mbox = 0; overlay = false; std::memset(ov_cells, 0, sizeof ov_cells);
  on = false; err = ""; disp_off = 0; lab[0] = ""; lab[1] = ""; tgap = 0; pgfmt = ""; tcol = 0; tleft = ""; tleft_col = 0;
  for (double &x : sp) x = 0;
}
void V_put(View &v, int r, int c, const char *s, int col, bool small, bool inv) {
  if (!s) return;
  for (int i = 0; s[i]; i++) {
    int cc = c + i;
    if (cc >= 1 && cc <= 24 && r >= 1 && r <= 11) {
      Cell &e = v.cells[r][cc];
      e.ch = s[i]; e.col = (uint8_t)(col ? col : C_G); e.small = small; e.inv = inv;
    }
  }
}
void V_line(View &v, double c1, double r1, double c2, double r2, int col, double w) {
  if (v.ngfx >= 48) return;
  VLine &l = v.gfx[v.ngfx++];
  l.c1 = (float)c1; l.r1 = (float)r1; l.c2 = (float)c2; l.r2 = (float)r2; l.col = (uint8_t)(col ? col : C_O); l.w = (float)w;
}

}  // namespace uns
}  // namespace avx
}  // namespace t154

// ---------------------------------------------------------------- uns_debug.lua key_log / dump_state / DBG
namespace t154 {
namespace avx {
namespace uns {
int DBG_errors = 0;
Str<96> DBG_last_error;
int dbg_level() { dlog(9, ""); return (int)get(dbg_ref); }
void dbg_level_set(int l) { dlog(9, ""); set(dbg_ref, l); }
void key_log(const char *name) { dlog(1, "KEY %s page %s", name, UI.page.c()); }
// xp154 wrote the full state to a text file; natively the summary goes to the log (level 0) and work/uns1_state.txt
void dump_state(const char *reason) {
  static char buf[16384];
  int n = 0;
  auto w = [&](const char *fmt, ...) {
    if (n >= (int)sizeof buf - 2) return;
    va_list a; va_start(a, fmt); int k = std::vsnprintf(buf + n, sizeof buf - n, fmt, a); va_end(a);
    if (k > 0) n += k < (int)sizeof buf - n ? k : (int)sizeof buf - n - 1;
    buf[n++] = '\n'; buf[n] = 0;
  };
  w("UNS-1 state dump  reason: %s", reason ? reason : "");
  w("POS lat %.5f lon %.5f alt %.0f ft  gs %.0f kt  trk %.1f mag (%.1f true)  hdg %.1f mag  tas %.0f  magvar %.1f  onground %d",
    POS.lat, POS.lon, POS.alt, POS.gs, POS.trk_mag, POS.trk, POS.hdg_mag, POS.tas, POS.magvar, POS.on_ground ? 1 : 0);
  w("LN mode %s to %d fr %d xtk %.2f dtk %.1f dist %.1f roll %.1f appr %d", LN.mode.c(), LN.to_it, LN.fr_it, LN.xtk, LN.dtk, LN.dist_to, LN.roll, LN.appr);
  w("VN active %d mode %s tgt_alt %.0f vdev %.0f", VN.active ? 1 : 0, VN.mode.c(), nz(VN.tgt_alt), VN.vdev);
  for (int i = 1; i <= FPL.n; i++) {
    const Item &it = IT(i);
    if (it.t != IT_WPT) w("%3d %s", i, it.label.c());
    else w("%3d %-7s %-5s %10.5f %11.5f via=%-7s leg=%-2s proc=%-5s", i, it.w.id.c(), it.w.kind.c(), it.w.lat, it.w.lon, it.via.c(), it.leg.c(), it.proc.c());
  }
  write_file("work/uns1_state.txt", buf, (unsigned)n);
  dlog(0, "state dumped (%s)", reason ? reason : "");
}
}  // namespace uns
}  // namespace avx
}  // namespace t154
