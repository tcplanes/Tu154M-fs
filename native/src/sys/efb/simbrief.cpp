// Tu-154M native EFB: SimBrief (efb_win/efb_sb.lua) - latest OFP of a user name / pilot ID through the MSFS network API
// (xml.fetcher.php?json=1), JSON parsed into SbOfp; load / fuel to Load and Balance, distances / levels to the
// Calculations inputs, route to the UNS-1 (tu154b2/custom/uns/simbrief_uplink). The X-Plane .fms export has no MSFS
// target: it reports "could not save" as xp154 does on a write failure.
// Allocation happens only when a fetch completes (parser + briefing text), never per frame.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "efb.h"
#if !defined(T154_DESK)
#include <MSFS/MSFS_Network.h>
#endif

namespace t154 {
namespace efb {

SbOfp SB;
bool SB_ok = false, SB_busy = false;
char SB_err[160] = "";
static std::string gText;
const char *SB_text = "";
int SB_gen = 0;

// ---- JSON (DOM in a node vector) ---------------------------------------------------------------------------------------
struct JNode { char t; std::string s; double n; std::vector<std::pair<std::string, int>> kv; std::vector<int> arr; };
struct JParser {
  const char *s; size_t i, n; std::vector<JNode> nodes; bool bad = false;
  void ws() { while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++; }
  static void utf8(std::string &o, unsigned cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
    else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 63)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
  }
  bool str(std::string &o) {
    if (i >= n || s[i] != '"') return false;
    i++;
    while (i < n && s[i] != '"') {
      char c = s[i++];
      if (c != '\\') { o += c; continue; }
      if (i >= n) return false;
      char e = s[i++];
      switch (e) {
        case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break; case 'b': o += '\b'; break; case 'f': o += '\f'; break;
        case 'u': {
          unsigned cp = i + 4 <= n ? (unsigned)strtoul(std::string(s + i, 4).c_str(), nullptr, 16) : 63; i += 4;
          if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= n && s[i] == '\\' && s[i + 1] == 'u') {
            unsigned lo = (unsigned)strtoul(std::string(s + i + 2, 4).c_str(), nullptr, 16);
            cp = 0x10000 + (cp - 0xD800) * 1024 + (lo - 0xDC00); i += 6;
          }
          utf8(o, cp); break;
        }
        default: o += e;
      }
    }
    i++;
    return true;
  }
  int value() {
    ws();
    if (i >= n) { bad = true; return -1; }
    int id = (int)nodes.size();
    nodes.push_back(JNode{});
    char c = s[i];
    if (c == '{') {
      nodes[id].t = 'o'; i++; ws();
      if (i < n && s[i] == '}') { i++; return id; }
      while (i < n) {
        ws(); std::string k; if (!str(k)) { bad = true; return id; }
        ws(); if (i >= n || s[i] != ':') { bad = true; return id; } i++;
        int v = value(); if (bad) return id;
        nodes[id].kv.emplace_back(k, v);
        ws(); if (i >= n) { bad = true; return id; }
        char d = s[i++];
        if (d == '}') return id;
        if (d != ',') { bad = true; return id; }
      }
    } else if (c == '[') {
      nodes[id].t = 'a'; i++; ws();
      if (i < n && s[i] == ']') { i++; return id; }
      while (i < n) {
        int v = value(); if (bad) return id;
        nodes[id].arr.push_back(v);
        ws(); if (i >= n) { bad = true; return id; }
        char d = s[i++];
        if (d == ']') return id;
        if (d != ',') { bad = true; return id; }
      }
    } else if (c == '"') { nodes[id].t = 's'; std::string o; if (!str(o)) bad = true; nodes[id].s = o; }
    else if (!strncmp(s + i, "true", 4)) { nodes[id].t = 'b'; nodes[id].n = 1; i += 4; }
    else if (!strncmp(s + i, "false", 5)) { nodes[id].t = 'b'; nodes[id].n = 0; i += 5; }
    else if (!strncmp(s + i, "null", 4)) { nodes[id].t = 'z'; i += 4; }
    else { char *e; nodes[id].t = 'n'; nodes[id].n = strtod(s + i, &e); if (e == s + i) bad = true; i = e - s; }
    return id;
  }
  int get(int o, const char *k) const {
    if (o < 0 || nodes[o].t != 'o') return -1;
    for (auto &p : nodes[o].kv) if (p.first == k) return p.second;
    return -1;
  }
  int first(int o) const { return (o >= 0 && nodes[o].t == 'a') ? (nodes[o].arr.empty() ? -1 : nodes[o].arr[0]) : o; }
  double num(int o) const {   // Lua tonumber(): numbers and numeric strings, else NAN
    if (o < 0) return NAN;
    if (nodes[o].t == 'n') return nodes[o].n;
    if (nodes[o].t == 's') { char *e; const char *p = nodes[o].s.c_str(); double v = strtod(p, &e); while (*e == ' ') e++; return (e != p && !*e) ? v : NAN; }
    return NAN;
  }
  std::string text(int o) const {
    if (o < 0) return "";
    if (nodes[o].t == 's') return nodes[o].s;
    if (nodes[o].t == 'n') { char b[32]; snprintf(b, sizeof b, "%.14g", nodes[o].n); return b; }
    if (nodes[o].t == 'a') { std::string r; for (int k : nodes[o].arr) { if (!r.empty()) r += ' '; r += text(k); } return r; }
    return "";
  }
};

static void cp(char *d, size_t n, const std::string &s) { snprintf(d, n, "%s", s.c_str()); }
static double gc_km(double la1, double lo1, double la2, double lo2) {
  if (std::isnan(la1) || std::isnan(lo1) || std::isnan(la2) || std::isnan(lo2)) return NAN;
  double r = M_PI / 180;
  double a = pow(sin((la2 - la1) * r / 2), 2) + cos(la1 * r) * cos(la2 * r) * pow(sin((lo2 - lo1) * r / 2), 2);
  return 6371 * 2 * atan2(sqrt(a), sqrt(1 - a));
}
static void replace_all(std::string &s, const char *a, const char *b) {
  size_t la = strlen(a), lb = strlen(b), p = 0;
  while ((p = s.find(a, p)) != std::string::npos) { s.replace(p, la, b); p += lb; }
}
static std::string strip_html(std::string h) {
  std::string o; o.reserve(h.size());
  for (size_t i = 0; i < h.size(); i++) {
    if (h[i] == '\r') continue;
    if (h[i] == '<') {
      size_t e = h.find('>', i);
      if (e == std::string::npos) break;
      std::string tag = h.substr(i + 1, e - i - 1);
      for (auto &c : tag) if (c >= 'A' && c <= 'Z') c += 32;
      bool nl = !tag.compare(0, 2, "br") || tag == "p" || !tag.compare(0, 2, "p ") || tag == "/p" || tag == "/tr" ||
                ((tag[0] == 'h' || (tag[0] == '/' && tag.size() > 1 && tag[1] == 'h')) && tag.size() >= 2 && isdigit((unsigned char)tag[tag[0] == '/' ? 2 : 1]));
      if (nl) o += '\n';
      i = e;
      continue;
    }
    o += h[i];
  }
  replace_all(o, "&nbsp;", " "); replace_all(o, "&lt;", "<"); replace_all(o, "&gt;", ">");
  replace_all(o, "&quot;", "\""); replace_all(o, "&#39;", "'"); replace_all(o, "&amp;", "&");
  while (o.find("\n\n\n") != std::string::npos) replace_all(o, "\n\n\n", "\n\n");
  return o;
}

static bool parse(JParser &J, int d) {
  SbOfp &o = SB;
  memset(&o, 0, sizeof o);
  int p = J.get(d, "params");
  std::string units = J.text(J.get(p, "units")); if (units.empty()) units = "kgs";
  for (auto &c : units) c = (char)tolower(c);
  double kg = units.find("lb") != std::string::npos ? 0.45359237 : 1;
  int g = J.get(d, "general"), org = J.get(d, "origin"), dst = J.get(d, "destination"), alt = J.first(J.get(d, "alternate"));
  int w = J.get(d, "weights"), f = J.get(d, "fuel"), tm = J.get(d, "times"), wx = J.get(d, "weather"), atc = J.get(d, "atc"), ac = J.get(d, "aircraft");
  bool alt_t = alt >= 0 && J.nodes[alt].t == 'o';
  auto T = [&](int o_, const char *k, const char *def = "") { std::string s = J.text(J.get(o_, k)); return J.get(o_, k) >= 0 && J.nodes[J.get(o_, k)].t != 'z' ? s : std::string(def); };
  cp(o.orig, sizeof o.orig, T(org, "icao_code", "????")); cp(o.dest, sizeof o.dest, T(dst, "icao_code", "????"));
  cp(o.altn, sizeof o.altn, alt_t ? T(alt, "icao_code") : "");
  cp(o.orig_name, sizeof o.orig_name, T(org, "name")); cp(o.dest_name, sizeof o.dest_name, T(dst, "name"));
  cp(o.altn_name, sizeof o.altn_name, alt_t ? T(alt, "name") : "");
  cp(o.orig_rwy, sizeof o.orig_rwy, T(org, "plan_rwy")); cp(o.dest_rwy, sizeof o.dest_rwy, T(dst, "plan_rwy"));
  std::string flt = T(g, "icao_airline") + T(g, "flight_number");
  cp(o.flt, sizeof o.flt, flt);
  std::string fn;
  for (char c : T(g, "flight_number")) { c = (char)toupper((unsigned char)c); if (((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) && fn.size() < 4) fn += c; }
  cp(o.fltno, sizeof o.fltno, fn);
  cp(o.callsign, sizeof o.callsign, J.get(atc, "callsign") >= 0 ? T(atc, "callsign") : flt);
  cp(o.route, sizeof o.route, T(g, "route"));
  o.dist_nm = J.num(J.get(g, "route_distance")); if (std::isnan(o.dist_nm)) o.dist_nm = J.num(J.get(g, "air_distance")); if (std::isnan(o.dist_nm)) o.dist_nm = 0;
  o.crz_ft = J.num(J.get(g, "initial_altitude")); if (std::isnan(o.crz_ft)) o.crz_ft = 0;
  cp(o.ci, sizeof o.ci, T(g, "costindex"));
  std::string acs = T(ac, "icaocode"), reg = T(ac, "reg");
  if (!reg.empty()) acs += " · " + reg;
  cp(o.ac, sizeof o.ac, acs);
  o.ete = J.num(J.get(tm, "est_time_enroute")); if (std::isnan(o.ete)) o.ete = 0;
  o.out = J.num(J.get(tm, "sched_out")); o.inn = J.num(J.get(tm, "sched_in"));
  cp(o.units, sizeof o.units, kg == 1 ? "kg" : "lb>kg");
  auto W = [&](int o_, const char *k) { double v = J.num(J.get(o_, k)); return std::isnan(v) ? NAN : floor(v * kg + 0.5); };
  o.pax = J.num(J.get(w, "pax_count_actual")); if (std::isnan(o.pax)) o.pax = J.num(J.get(w, "pax_count")); if (std::isnan(o.pax)) o.pax = 0;
  o.bags = W(w, "bag_weight"); if (std::isnan(o.bags)) o.bags = 0;
  o.cargo = W(w, "cargo");
  if (std::isnan(o.cargo)) { double fa = W(w, "freight_added"); o.cargo = (std::isnan(fa) ? 0 : fa) + o.bags; }
  o.payload = W(w, "payload"); o.oew = W(w, "oew");
  o.zfw = W(w, "est_zfw"); o.zfw_max = W(w, "max_zfw"); o.tow = W(w, "est_tow"); o.tow_max = W(w, "max_tow");
  o.ldw = W(w, "est_ldw"); o.ldw_max = W(w, "max_ldw");
  o.f_taxi = W(f, "taxi"); o.f_trip = W(f, "enroute_burn"); o.f_cont = W(f, "contingency"); o.f_altn = W(f, "alternate_burn");
  o.f_res = W(f, "reserve"); o.f_extra = W(f, "extra"); o.f_to = W(f, "plan_takeoff"); o.f_block = W(f, "plan_ramp"); o.f_ldg = W(f, "plan_landing");
  cp(o.metar_o, sizeof o.metar_o, J.text(J.get(wx, "orig_metar"))); cp(o.metar_d, sizeof o.metar_d, J.text(J.get(wx, "dest_metar")));
  cp(o.metar_a, sizeof o.metar_a, J.text(J.get(wx, "altn_metar")));
  o.org_lat = J.num(J.get(org, "pos_lat")); o.org_lon = J.num(J.get(org, "pos_long"));
  o.dst_lat = J.num(J.get(dst, "pos_lat")); o.dst_lon = J.num(J.get(dst, "pos_long"));
  o.alt_km = alt_t ? gc_km(o.dst_lat, o.dst_lon, J.num(J.get(alt, "pos_lat")), J.num(J.get(alt, "pos_long"))) : NAN;
  o.alt_fl = alt_t ? J.num(J.get(alt, "cruise_altitude")) : NAN;
  int nl = J.get(J.get(d, "navlog"), "fix");
  if (nl >= 0 && J.nodes[nl].t == 'o') { /* single fix */ }
  std::vector<int> fixes;
  if (nl >= 0) { if (J.nodes[nl].t == 'a') fixes = J.nodes[nl].arr; else if (J.nodes[nl].t == 'o') fixes.push_back(nl); }
  for (int fx : fixes) {
    double la = J.num(J.get(fx, "pos_lat")), lo = J.num(J.get(fx, "pos_long"));
    std::string id = T(fx, "ident"), typ = J.get(fx, "type") >= 0 ? T(fx, "type") : "wpt";
    if (std::isnan(la) || std::isnan(lo) || id == "TOC" || id == "TOD" || typ == "apt" || o.nfix >= 160) continue;
    SbFix &x = o.fix[o.nfix++];
    cp(x.id, sizeof x.id, id); cp(x.typ, sizeof x.typ, typ);
    cp(x.via, sizeof x.via, J.get(fx, "via_airway") >= 0 ? T(fx, "via_airway") : "DCT");
    x.alt = J.num(J.get(fx, "altitude_feet")); if (std::isnan(x.alt)) x.alt = 0;
    x.lat = la; x.lon = lo; x.sidstar = T(fx, "is_sid_star") == "1";
  }
  auto rwy_len = [&](const char *sec, const char *ident, const char *const *keys) {
    int rw = J.get(J.get(J.get(d, "tlr"), sec), "runway");
    std::vector<int> l;
    if (rw >= 0) { if (J.nodes[rw].t == 'a') l = J.nodes[rw].arr; else if (J.nodes[rw].t == 'o') l.push_back(rw); }
    for (int r : l) {
      if (J.text(J.get(r, "identifier")) != ident) continue;
      for (int k = 0; keys[k]; k++) {
        std::string v, raw = J.text(J.get(r, keys[k]));
        for (char c : raw) if (isdigit((unsigned char)c) || c == '.') v += c;
        double x = atof(v.c_str());
        if (x > 0) { if (x > 4500) x *= 0.3048; return floor(x + 0.5); }
      }
    }
    return (double)NAN;
  };
  static const char *const KT[] = {"length_tora", "tora", "length", nullptr}, *const KL[] = {"length_lda", "lda", "length", nullptr};
  o.rwy_len_to = rwy_len("takeoff", o.orig_rwy, KT);
  o.rwy_len_ld = rwy_len("landing", o.dest_rwy, KL);
  int tx = J.get(d, "text");
  gText = strip_html(J.text(J.get(tx, "plan_html")));
  SB_text = gText.c_str();
  return true;
}

static void on_data(const char *data, size_t n, int err) {
  SB_busy = false;
  dirty();
  if (err != 0 || !data || !n) {
    snprintf(SB_err, sizeof SB_err, "%s %d", L(TX_sb_err_net), err);
    toast("SimBrief", SB_err, GL_warn);
    return;
  }
  JParser J; J.s = data; J.i = 0; J.n = n;
  J.nodes.reserve(n / 12 + 16);
  int d = J.value();
  if (J.bad || d < 0 || J.nodes[d].t != 'o') {
    snprintf(SB_err, sizeof SB_err, "%s", L(TX_sb_err_parse)); toast("SimBrief", SB_err, GL_warn); log("efb: SimBrief parse failed"); return;
  }
  int st = J.get(J.get(d, "fetch"), "status");
  if (st >= 0 && J.text(st) != "Success") { snprintf(SB_err, sizeof SB_err, "%s", J.text(st).c_str()); toast("SimBrief", SB_err, GL_warn); return; }
  parse(J, d);
  SB_ok = true;
  SB_gen++;
  SB_err[0] = 0;
  if (SB.fltno[0]) set_flight_number(SB.fltno);
  char m[96];
  snprintf(m, sizeof m, "%s  %s \xE2\x86\x92 %s", SB.callsign, SB.orig, SB.dest);
  toast("SimBrief", m, GL_plane);
}

#if !defined(T154_DESK)
static void net_cb(FsNetworkRequestId id, int err, void *) {
  unsigned char *data = fsNetworkHttpRequestGetData(id);
  unsigned long n = fsNetworkHttpRequestGetDataSize(id);
  int code = fsNetworkHttpRequestGetErrorCode(id);
  on_data((const char *)data, data ? (size_t)n : 0, err != 0 ? err : (code >= 400 ? code : 0));
  if (data) free(data);
}
#endif

bool sb_fetch(bool silent) {
  char id[64];
  const char *s = sb_id();
  while (*s == ' ') s++;
  snprintf(id, sizeof id, "%s", s);
  for (int k = (int)strlen(id) - 1; k >= 0 && id[k] == ' '; k--) id[k] = 0;
  if (!id[0]) { if (!silent) toast("SimBrief", L(TX_sb_need_user), GL_warn); return false; }
  if (SB_busy) return false;
  bool digits = true;
  for (char *p = id; *p; p++) if (*p < '0' || *p > '9') digits = false;
  char url[256];
  int n = snprintf(url, sizeof url, "https://www.simbrief.com/api/xml.fetcher.php?json=1&%s=", digits ? "userid" : "username");
  for (unsigned char *p = (unsigned char *)id; *p && n < (int)sizeof url - 4; p++) {
    if (isalnum(*p) || *p == '-' || *p == '.' || *p == '_' || *p == '~') url[n++] = (char)*p;
    else n += snprintf(url + n, sizeof url - n, "%%%02X", *p);
  }
  url[n] = 0;
  SB_busy = true; SB_err[0] = 0;
  dirty();
#if !defined(T154_DESK)
  FsNetworkHttpRequestParam prm;
  memset(&prm, 0, sizeof prm);
  FsNetworkRequestId rq = fsNetworkHttpRequestGet(url, &prm, net_cb, nullptr);
  if (!rq) { SB_busy = false; snprintf(SB_err, sizeof SB_err, "%s", L(TX_sb_err_net)); log("efb: SimBrief request failed"); return false; }
#else
  // desk twin: T154_SB_JSON = a saved OFP file
  const char *path = getenv("T154_SB_JSON");
  FILE *f = path ? fopen(path, "rb") : nullptr;
  std::string buf;
  if (f) { char b[65536]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) buf.append(b, k); fclose(f); }
  on_data(buf.data(), buf.size(), f ? 0 : -1);
#endif
  return true;
}

// ---- push to the aircraft -------------------------------------------------------------------------------------------------
static D d_zone[5], d_c1, d_c2, d_taxi, d_main_dist, d_main_fl, d_alt_dist, d_alt_fl, d_show_gns;
static bool bound = false;
static void bind() {
  if (bound) return;
  bound = true;
  char b[80];
  for (int i = 0; i < 5; i++) { snprintf(b, sizeof b, "tu154b2/custom/payload/%s", kZoneRef[i]); d_zone[i] = dr(b); }
  d_c1 = dr("tu154b2/custom/payload/cargo_1"); d_c2 = dr("tu154b2/custom/payload/cargo_2"); d_taxi = dr("tu154b2/custom/payload/taxi_fuel");
  d_main_dist = dr("tu154b2/custom/payload/main_dist"); d_main_fl = dr("tu154b2/custom/payload/main_fl");
  d_alt_dist = dr("tu154b2/custom/payload/alt_dist"); d_alt_fl = dr("tu154b2/custom/payload/alt_fl");
  d_show_gns = dr("tu154b2/custom/anim/show_gns");
}
static void fnum0(char *o, size_t n, double v) {   // efb fnum without decimals (thousands separator by language)
  char b[32]; snprintf(b, sizeof b, "%.0f", v);
  char sep = lang() == 1 ? ',' : ' ';
  int len = (int)strlen(b), neg = b[0] == '-', digits = len - neg, k = 0;
  if (neg) o[k++] = '-';
  for (int i = neg; i < len && k < (int)n - 2; i++) { o[k++] = b[i]; int left = len - 1 - i; if (left > 0 && left % 3 == 0) o[k++] = sep; }
  o[k] = 0; (void)digits;
}
void sb_apply_load() {
  if (!SB_ok) return;
  bind();
  int cap = 0; for (int i = 0; i < 5; i++) cap += kZoneSeats[i];
  int pax = (int)fmax(0, fmin(cap, floor(SB.pax)));
  int got[5], rest = pax;
  for (int k = 0; k < 5; k++) { got[k] = pax * kZoneSeats[k] / cap; rest -= got[k]; }
  int k = 1;
  while (rest > 0) { if (got[k] < kZoneSeats[k]) { got[k]++; rest--; } k = (k + 1) % 5; }
  for (int i = 0; i < 5; i++) set(d_zone[i], got[i]);
  double cargo = fmax(0, std::isnan(SB.cargo) ? 0 : SB.cargo);
  double c1 = fmin(12900, floor(cargo * 0.55 / 10) * 10), c2 = fmin(10400, cargo - c1);
  set(d_c1, c1); set(d_c2, fmax(0, c2));
  if (!std::isnan(SB.f_block) && SB.f_block > 0) fuel_request(SB.f_block);
  if (!std::isnan(SB.f_taxi)) set(d_taxi, floor(SB.f_taxi / 10) * 10);
  char a[24], b[24], m[200];
  fnum0(a, sizeof a, cargo); fnum0(b, sizeof b, std::isnan(SB.f_block) ? 0 : SB.f_block);
  snprintf(m, sizeof m, L(TX_sb_load_done), pax, a, b);
  toast("SimBrief", m, GL_check);
}
void sb_apply_calc() {
  if (!SB_ok) return;
  bind();
  set(d_main_dist, floor(SB.dist_nm * 1.852 + 0.5));
  if (SB.crz_ft > 0) set(d_main_fl, floor(SB.crz_ft / 1000 + 0.5) * 10);
  if (!std::isnan(SB.alt_km)) set(d_alt_dist, floor(SB.alt_km + 0.5));
  if (!std::isnan(SB.alt_fl) && SB.alt_fl > 0) set(d_alt_fl, floor(SB.alt_fl / 1000 + 0.5) * 10);
  toast("SimBrief", L(TX_sb_calc_done), GL_check);
}
void sb_export_fms() { toast("SimBrief", L(TX_sb_fms_fail), GL_warn); }   // no X-Plane Output/FMS plans in MSFS
void sb_send_uns() {
  bind();
  if (get(d_show_gns) != 4) { toast("UNS-1", L(TX_sb_uns_absent), GL_warn); return; }
  run_command_name("tu154b2/custom/uns/simbrief_uplink", BEGIN);
  run_command_name("tu154b2/custom/uns/simbrief_uplink", END);
  toast("UNS-1", L(TX_sb_uns_sent), GL_send);
}

}  // namespace efb
}  // namespace t154
