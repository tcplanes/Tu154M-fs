// Tu-154M native, AVX: navigation database (see navdb.h). PRIVATE nav data: read at run time from the package,
// nothing of it is compiled in or logged.
#include "navdb.h"
#include "avx.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace t154 {
namespace avx {
namespace navdb {

// ------------------------------------------------------------------ storage
static std::vector<Rec> R;                 // airports / navaids / fixes (load order: fixes, navaids, airports)
static std::vector<int32_t> idNext;        // ident chain (append order)
static const int IDB = 1 << 19;
static std::vector<int32_t> idHead, idTail;
static std::vector<int32_t> gNext;         // 1-degree grid chain
static const int GB = 1 << 16;
static std::vector<int32_t> gHead;
static std::vector<int32_t> fNext;         // frequency chain (navaids)
static const int FB = 1 << 14;
static std::vector<int32_t> fHead;
static int firstOf[11], lastOf[11];
static int nIdents = 0;
static bool sIdx = false, sAwy = false, sHold = false, sXplm = false;
static char sCycle[16] = "----", sEff[64] = "";

// string pool (chunks never move)
static std::vector<char *> pool;
static size_t poolUsed = 0;
static const size_t POOL_CHUNK = 1 << 20;
static const char *pstr(const char *s, size_t n) {
  if (pool.empty() || poolUsed + n + 1 > POOL_CHUNK) { pool.push_back((char *)malloc(POOL_CHUNK)); poolUsed = 0; }
  char *d = pool.back() + poolUsed;
  memcpy(d, s, n); d[n] = 0; poolUsed += n + 1;
  return d;
}

static uint32_t fnv(const char *s, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) { h ^= (uint8_t)s[i]; h *= 16777619u; }
  return h;
}
static uint32_t fnvs(const char *s) { return fnv(s, strlen(s)); }
static int bit_index(int t) { int i = 0; while (t > 1) { t >>= 1; i++; } return i; }
static int gkey(double lat, double lon) { return (int)std::floor(lat) * 1000 + (int)std::floor(lon); }
static uint32_t gbucket(int k) { return ((uint32_t)k * 2654435761u) >> 16; }

static void add(const Rec &r, bool in_idx) {
  int n = (int)R.size();
  R.push_back(r);
  idNext.push_back(-1); gNext.push_back(-1); fNext.push_back(-1);
  uint32_t b = fnvs(r.id) & (IDB - 1);
  // ident chain keeps file order; UNS count of idents = first record of a new ident
  bool seen = false;
  for (int i = idHead[b]; i >= 0; i = idNext[i]) if (strcmp(R[i].id, r.id) == 0) { seen = true; break; }
  if (in_idx && !seen) nIdents++;
  if (idTail[b] >= 0) idNext[idTail[b]] = n; else idHead[b] = n;
  idTail[b] = n;
  uint32_t g = gbucket(gkey(r.lat, r.lon));
  gNext[n] = gHead[g]; gHead[g] = n;
  if (r.freq != 0) { uint32_t f = (uint32_t)r.freq & (FB - 1); fNext[n] = fHead[f]; fHead[f] = n; }
  int bi = bit_index(r.type);
  if (firstOf[bi] < 0) firstOf[bi] = n;
  lastOf[bi] = n;
}

// ------------------------------------------------------------------ line tokenizer
struct Tok { const char *p; int n; };
static int tokens(const char *s, const char *e, Tok *t, int max, const char **rest_after /* after token max-1 */) {
  int k = 0;
  while (s < e && k < max) {
    while (s < e && (*s == ' ' || *s == '\t')) s++;
    if (s >= e) break;
    const char *b = s;
    while (s < e && *s != ' ' && *s != '\t') s++;
    t[k].p = b; t[k].n = (int)(s - b); k++;
  }
  if (rest_after) { while (s < e && (*s == ' ' || *s == '\t')) s++; *rest_after = s; }
  return k;
}
static bool isnum(const Tok &t, bool allow_minus = true, bool allow_dot = true) {   // Lua %-?[%d%.]+ / %d+
  int i = 0;
  if (t.n == 0) return false;
  if (allow_minus && t.p[0] == '-') i = 1;
  if (i >= t.n) return false;
  for (; i < t.n; i++) { char c = t.p[i]; if (!((c >= '0' && c <= '9') || (allow_dot && c == '.'))) return false; }
  return true;
}
static double tnum(const Tok &t) { char b[48]; int n = t.n < 47 ? t.n : 47; memcpy(b, t.p, n); b[n] = 0; return atof(b); }
static void tcpy(char *d, int dn, const Tok &t) { int n = t.n < dn - 1 ? t.n : dn - 1; memcpy(d, t.p, n); d[n] = 0; }

// ------------------------------------------------------------------ loader (one file at a time, parsed in tick())
// the aircraft files (mag_dec, rsbn) come before holds / airways: with the simulator nav data (bridge nav_sc.cpp) those two
// are built in the background after the fixes and navaids, and the NVU must not wait for them
enum Job { J_CYCLE, J_FIX, J_NAV, J_APT, J_MAG, J_RSBN, J_HOLD, J_AWY, J_DONE };
static const char *JOB_FILE[] = {"cycle_info.txt", "earth_fix.dat", "earth_nav.dat", "earth_aptmeta.dat", "mag_dec.dat", "rsbn.dat",
                                 "earth_hold.dat", "earth_awy.dat"};
static bool is_xp_job(int j) { return j == J_MAG || j == J_RSBN; }
static int job = -1, tryset = 0;
static bool waiting = false;
static char *buf = nullptr;
static size_t bufLen = 0, bufPos = 0;
static bool haveBuf = false;

static void next_job();
static void on_file(const char *path, const char *data, unsigned len, void *) {
  (void)path;
  waiting = false;
  if (!data) {
    bool navfile = !is_xp_job(job);
    if (navfile && tryset == 0) { tryset = 1; char p[128]; snprintf(p, sizeof p, "nav/Resources/default data/%s", JOB_FILE[job]); waiting = true; read_file(p, on_file, nullptr); return; }
    haveBuf = false;   // missing: job finishes empty
    bufLen = bufPos = 0;
  } else {
    buf = (char *)malloc(len + 1);
    memcpy(buf, data, len); buf[len] = 0;
    bufLen = len; bufPos = 0; haveBuf = true;
  }
}
static void request(int j) {
  job = j; tryset = 0; haveBuf = false; bufLen = bufPos = 0;
  if (j >= J_DONE) return;
  char p[128];
  if (is_xp_job(j)) snprintf(p, sizeof p, "xp/%s", JOB_FILE[j]);
  else snprintf(p, sizeof p, "nav/Custom Data/%s", JOB_FILE[j]);
  waiting = true;
  read_file(p, on_file, nullptr);
}

// ---- per-line parsers
static void line_fix(const char *s, const char *e) {
  Tok t[6];
  if (tokens(s, e, t, 5, nullptr) < 5) return;
  if (!isnum(t[0]) || !isnum(t[1])) return;
  Rec r{};
  r.lat = tnum(t[0]); r.lon = tnum(t[1]);
  tcpy(r.id, sizeof r.id, t[2]);
  if (!(t[3].n == 4 && memcmp(t[3].p, "ENRT", 4) == 0)) tcpy(r.apt, sizeof r.apt, t[3]);
  tcpy(r.region, sizeof r.region, t[4]);
  r.type = T_FIX; r.kind = K_FIX; r.name = "";
  add(r, true);
}
static void line_nav(const char *s, const char *e) {
  Tok t[11];
  const char *rest;
  int k = tokens(s, e, t, 10, &rest);
  if (k < 10 || !isnum(t[0], false, false)) return;
  int code = atoi(std::string(t[0].p, t[0].n).c_str());
  int ty = 0, kind = K_OTHER;
  switch (code) {
    case 2: ty = T_NDB; kind = K_NDB; break;
    case 3: ty = T_VOR; kind = K_VOR; break;
    case 4: ty = T_ILS; break;
    case 5: ty = T_LOC; break;
    case 6: ty = T_GS; break;
    case 7: ty = T_OM; break;
    case 8: ty = T_MM; break;
    case 9: ty = T_IM; break;
    case 12: ty = T_DME; break;
    case 13: ty = T_DME; kind = K_DME; break;
    default: return;
  }
  if (!isnum(t[1]) || !isnum(t[2])) return;
  Rec r{};
  r.lat = tnum(t[1]); r.lon = tnum(t[2]);
  r.elev_m = (float)(tnum(t[3]) * 0.3048);
  r.freq = (int32_t)tnum(t[4]);
  r.hdg = (float)tnum(t[6]);
  tcpy(r.id, sizeof r.id, t[7]); tcpy(r.apt, sizeof r.apt, t[8]); tcpy(r.region, sizeof r.region, t[9]);
  // name: rest of the line (UNS replaces , and ; by spaces; trailing blanks trimmed as the host XPLM did)
  const char *ne = e;
  while (ne > rest && (ne[-1] == ' ' || ne[-1] == '\t' || ne[-1] == '\r')) ne--;
  std::string nm(rest, ne - rest);
  for (char &c : nm) if (c == ',' || c == ';') c = ' ';
  r.name = pstr(nm.c_str(), nm.size());
  r.type = (uint16_t)ty; r.row = (uint8_t)code; r.kind = (uint8_t)kind;
  add(r, kind != K_OTHER);
}
static void line_apt(const char *s, const char *e) {
  Tok t[6];
  if (tokens(s, e, t, 5, nullptr) < 5) return;
  if (!isnum(t[2]) || !isnum(t[3]) || !isnum(t[4], true, false)) return;
  Rec r{};
  tcpy(r.id, sizeof r.id, t[0]);
  r.lat = tnum(t[2]); r.lon = tnum(t[3]); r.elev_m = (float)(tnum(t[4]) * 0.3048);
  r.type = T_AIRPORT; r.kind = K_APT; r.name = pstr(r.id, strlen(r.id));
  add(r, false);
}
static std::vector<Hold> H;
static std::unordered_map<std::string, std::vector<int>> Hidx;
static void line_hold(const char *s, const char *e) {
  Tok t[12];
  if (tokens(s, e, t, 11, nullptr) < 11) return;
  for (int i = 4; i <= 6; i++) if (!isnum(t[i], false, true)) return;
  if (!(t[7].n >= 1 && (t[7].p[0] == 'L' || t[7].p[0] == 'R'))) return;
  for (int i = 8; i <= 10; i++) if (!isnum(t[i], false, false)) return;
  Hold h{};
  tcpy(h.id, sizeof h.id, t[0]); tcpy(h.region, sizeof h.region, t[1]); tcpy(h.apt, sizeof h.apt, t[2]);
  h.inbd = tnum(t[4]); h.leg_min = tnum(t[5]); h.leg_nm = tnum(t[6]); h.turn = t[7].p[0];
  h.mina = tnum(t[8]); h.maxa = tnum(t[9]); h.spd = tnum(t[10]);
  Hidx[h.id].push_back((int)H.size());
  H.push_back(h);
}
// airways
static std::vector<AwySeg> A;
struct AwyList { std::vector<int> segs; };
static std::unordered_map<std::string, AwyList> Aname;
static std::unordered_map<std::string, std::vector<const char *>> Aat;   // fix -> airway names (dedup, insertion order)
static void at_add(const std::string &fx, const char *nm) {
  auto &v = Aat[fx];
  for (const char *x : v) if (strcmp(x, nm) == 0) return;
  v.push_back(nm);
}
static void line_awy(const char *s, const char *e) {
  Tok t[12];
  if (tokens(s, e, t, 11, nullptr) < 11) return;
  if (!(t[6].n >= 1 && (t[6].p[0] == 'N' || t[6].p[0] == 'F' || t[6].p[0] == 'B'))) return;
  AwySeg g{};
  tcpy(g.a, sizeof g.a, t[0]); tcpy(g.ra, sizeof g.ra, t[1]); tcpy(g.b, sizeof g.b, t[3]); tcpy(g.rb, sizeof g.rb, t[4]); g.dir = t[6].p[0];
  int si = (int)A.size();
  A.push_back(g);
  const char *p = t[10].p, *pe = t[10].p + t[10].n;
  while (p < pe) {
    const char *q = p;
    while (q < pe && *q != '-') q++;
    if (q > p) {
      std::string nm(p, q - p);
      auto it = Aname.find(nm);
      if (it == Aname.end()) it = Aname.emplace(nm, AwyList{}).first;
      it->second.segs.push_back(si);
      const char *pn = it->first.c_str();
      at_add(g.a, pn); at_add(g.b, pn);
    }
    p = q + 1;
  }
}
static std::unordered_map<std::string, double> MAG;
static bool magLoaded = false;
static void line_mag(const char *s, const char *e) {
  // %d+,(%-?%d+),(%-?%d+),%d+,(%-?[%d%.]+)
  std::string l(s, e - s);
  int a, la, lo, b; double v;
  if (sscanf(l.c_str(), "%d,%d,%d,%d,%lf", &a, &la, &lo, &b, &v) == 5 && a >= 0 && b >= 0) {
    char k[32]; snprintf(k, sizeof k, "%d,%d", la, lo); MAG[k] = v;
  }
}
static std::vector<Rsbn> RS;
static void line_rsbn(const char *s, const char *e) {
  std::string l(s, e - s);
  if (!l.empty() && l.back() == '\r') l.pop_back();
  std::vector<std::string> f;
  size_t a = 0;
  while (true) { size_t b = l.find('|', a); if (b == std::string::npos) { f.push_back(l.substr(a)); break; } f.push_back(l.substr(a, b - a)); a = b + 1; }
  if (f.size() < 7) return;
  char *ep;
  double ch = strtod(f[0].c_str(), &ep); if (f[0].empty() || *ep) return;
  double la = strtod(f[4].c_str(), &ep); if (f[4].empty() || *ep) return;
  double lo = strtod(f[5].c_str(), &ep); if (f[5].empty() || *ep) return;
  Rsbn r{};
  r.chan = (int)ch; snprintf(r.name, sizeof r.name, "%s", f[1].c_str()); snprintf(r.id, sizeof r.id, "%s", f[2].c_str());
  r.freq = atof(f[3].c_str()); r.lat = la; r.lon = lo; r.elev = atof(f[6].c_str());
  RS.push_back(r);
}
static void parse_cycle() {
  if (!haveBuf) return;
  const char *p = strstr(buf, "AIRAC cycle");
  if (p) {
    p += 11; while (*p == ' ' || *p == '\t') p++;
    if (*p == ':') { p++; while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; int n = 0; while (p[n] >= '0' && p[n] <= '9' && n < 15) n++; if (n) { memcpy(sCycle, p, n); sCycle[n] = 0; } }
  }
  const char *v = strstr(buf, "Valid (from/to)");
  if (v) {
    v += 15; while (*v == ' ' || *v == '\t') v++;
    if (*v == ':') { v++; while (*v == ' ' || *v == '\t') v++; int n = 0; while (v[n] && v[n] != '\r' && v[n] != '\n' && n < 63) n++; memcpy(sEff, v, n); sEff[n] = 0; }
  }
}

static void finish_job() {
  if (buf) { free(buf); buf = nullptr; }
  haveBuf = false;
  if (job == J_NAV) sIdx = true;
  if (job == J_APT) sXplm = true;
  if (job == J_HOLD) sHold = true;
  if (job == J_AWY) sAwy = true;
  if (job == J_MAG) magLoaded = !MAG.empty();
  next_job();
}
static void next_job() { request(job + 1); }

void start() {
  if (job >= 0) return;
  idHead.assign(IDB, -1); idTail.assign(IDB, -1); gHead.assign(GB, -1); fHead.assign(FB, -1);
  for (int i = 0; i < 11; i++) firstOf[i] = lastOf[i] = -1;
  R.reserve(320000); idNext.reserve(320000); gNext.reserve(320000); fNext.reserve(320000);
  request(J_CYCLE);
}

static bool reloadWanted = false;
static void do_reload();
void tick() {
  if (reloadWanted && !waiting && job >= 0) do_reload();
  if (job < 0 || job >= J_DONE || waiting) return;
  if (!haveBuf) { finish_job(); return; }
  if (job == J_CYCLE) { parse_cycle(); finish_job(); return; }
  // time budget (TEST 02/12: 8000 lines = ~15 ms in optimized wasm): the clock every 256 lines, stop after 2 ms
  int budget = 8000;    // hard cap of lines per frame
  const auto t0 = std::chrono::steady_clock::now();
  int chk = 0;
  while (bufPos < bufLen && budget-- > 0) {
    if (++chk == 256) {
      chk = 0;
      if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() > 2.0) break;
    }
    const char *s = buf + bufPos;
    const char *nl = (const char *)memchr(s, '\n', bufLen - bufPos);
    const char *e = nl ? nl : buf + bufLen;
    bufPos = (size_t)(e - buf) + (nl ? 1 : 0);
    const char *le = e;
    if (le > s && le[-1] == '\r') le--;
    switch (job) {
      case J_FIX: line_fix(s, le); break;
      case J_NAV: line_nav(s, le); break;
      case J_APT: line_apt(s, le); break;
      case J_HOLD: line_hold(s, le); break;
      case J_AWY: line_awy(s, le); break;
      case J_MAG: line_mag(s, le); break;
      case J_RSBN: line_rsbn(s, le); break;
    }
  }
  if (bufPos >= bufLen) finish_job();
}

bool all_loaded() { return job >= J_DONE; }
bool idx_ready() { return sIdx; }
static int sAwyBusy = 0, sAwyVer = 0;
bool awy_ready() { return sAwy && sAwyBusy <= 0; }
bool hold_ready() { return sHold; }
bool xplm_ready() { return sXplm; }
const char *cycle() { return sCycle; }
const char *eff() { return sEff; }
int n_idents() { return nIdents; }
int n_airways() { return (int)Aname.size(); }

// ------------------------------------------------------------------ XPLM API
int count() { return (int)R.size(); }
const Rec *rec(int ref) { return (ref >= 0 && ref < (int)R.size()) ? &R[ref] : nullptr; }
const char *navaid_name(int ref) { const Rec *r = rec(ref); return r ? r->id : ""; }
int first_of_type(int t) { return firstOf[bit_index(t)]; }
int last_of_type(int t) { return lastOf[bit_index(t)]; }

static bool contains_ci(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  if (n == 0) return true;
  for (const char *h = hay; *h; h++) {
    size_t i = 0;
    while (i < n && h[i] && toupper((unsigned char)h[i]) == toupper((unsigned char)needle[i])) i++;
    if (i == n) return true;
  }
  return false;
}
static double dist2(int i, double lat, double lon) {
  double dl = (R[i].lon - lon) * std::cos(lat * M_PI / 180);
  double da = R[i].lat - lat;
  return da * da + dl * dl;
}
int find(const char *name, const char *id, const double *lat, const double *lon, const int *freq, int tmask) {
  if (tmask == 0) tmask = 0xFFFF;
  char uid[16] = {0}, uname[64] = {0};
  if (id) { snprintf(uid, sizeof uid, "%s", id); for (char *c = uid; *c; c++) *c = (char)toupper((unsigned char)*c); }
  if (name) { snprintf(uname, sizeof uname, "%s", name); }
  // XPLM: a fix's name is its ident (getNavAidInfo outName); fixes store name "" here, so the name fragment matches the id
  auto ok = [&](int i) {
    const Rec &r = R[i];
    return (r.type & tmask) && (!id || strstr(r.id, uid)) && (!name || contains_ci((r.type == T_FIX && !r.name[0]) ? r.id : r.name, uname)) && (!freq || r.freq == *freq);
  };
  int best = -1; double bd = 0;
  bool exact = false;
  if (id) {
    uint32_t b = fnvs(uid) & (IDB - 1);
    // XPLM order: airports, navaids, fixes
    static const int GROUP[3] = {T_AIRPORT, ~(T_AIRPORT | T_FIX), T_FIX};
    for (int gi = 0; gi < 3 && !(best >= 0 && !(lat && lon)); gi++) {
      for (int i = idHead[b]; i >= 0; i = idNext[i]) {
        if (strcmp(R[i].id, uid) != 0) continue;
        exact = true;
        if (!(R[i].type & GROUP[gi])) continue;
        if (!ok(i)) continue;
        if (lat && lon) { double d = dist2(i, *lat, *lon); if (best < 0 || d < bd) { best = i; bd = d; } }
        else { best = i; break; }
      }
    }
    if (best >= 0) return best;
  } else if (freq) {
    for (int i = fHead[(uint32_t)*freq & (FB - 1)]; i >= 0; i = fNext[i]) {
      if (!ok(i)) continue;
      if (lat && lon) { double d = dist2(i, *lat, *lon); if (best < 0 || d < bd) { best = i; bd = d; } }
      else { best = i; break; }
    }
    if (best >= 0) return best;
  }
  if (!id && !name && lat && lon) {
    // nearest by the 1-degree grid: expanding rings, stop one ring after the first hit
    int la0 = (int)std::floor(*lat), lo0 = (int)std::floor(*lon);
    int hitRing = -1;
    for (int r = 0; r <= 60; r++) {
      for (int dla = -r; dla <= r; dla++) {
        int la = la0 + dla;
        if (la < -90 || la >= 90) continue;
        int step = (dla == -r || dla == r || r == 0) ? 1 : 2 * r;
        for (int dlo = -r; dlo <= r; dlo += step) {
          int lo = lo0 + dlo;
          if (lo < -180) lo += 360; else if (lo >= 180) lo -= 360;
          int k = la * 1000 + lo;
          for (int i = gHead[gbucket(k)]; i >= 0; i = gNext[i]) {
            if (gkey(R[i].lat, R[i].lon) != k || !ok(i)) continue;
            double d = dist2(i, *lat, *lon);
            if (best < 0 || d < bd) { best = i; bd = d; }
          }
        }
      }
      if (best >= 0 && hitRing < 0) hitRing = r;
      if (hitRing >= 0 && r >= hitRing + 1) break;
    }
    return best;
  }
  if (!exact && (id || name)) {
    // fragment search: linear scan
    for (int i = 0; i < (int)R.size(); i++) {
      if (!ok(i)) continue;
      if (lat && lon) { double d = dist2(i, *lat, *lon); if (best < 0 || d < bd) { best = i; bd = d; } }
      else { best = i; break; }
    }
  }
  return best;
}

// ------------------------------------------------------------------ UNS index
int lookup(const char *id, const Rec **out, int max) {
  if (!sIdx || !id) return 0;
  int n = 0;
  uint32_t b = fnvs(id) & (IDB - 1);
  for (int i = idHead[b]; i >= 0 && n < max; i = idNext[i]) {
    const Rec &r = R[i];
    if (r.kind > K_DME || strcmp(r.id, id) != 0) continue;
    out[n++] = &r;
  }
  return n;
}

const Hold *published_hold(const char *id, const char *region) {
  want_fix(id, region ? region : "");
  auto it = Hidx.find(id);
  if (it == Hidx.end() || it->second.empty()) return nullptr;
  for (int i : it->second) if (!region || strcmp(H[i].region, region) == 0) return &H[i];
  return &H[it->second[0]];
}

// ---- on-demand provider (see navdb.h)
static const Provider *PROV = nullptr;
static std::unordered_map<std::string, char> wantFix, wantAwy;
static std::unordered_map<std::string, char> segKey, holdKey;
void set_provider(const Provider *p) { PROV = p; }
void want_fix(const char *id, const char *region) {
  if (!PROV || !id || !id[0]) return;
  std::string k = std::string(id) + "|" + (region ? region : "");
  if (wantFix.count(k)) return;
  wantFix[k] = 1;
  PROV->fix_routes(id, region ? region : "");
}
void want_airway(const char *name, const char *id, const char *region) {
  if (!PROV || !name || !name[0] || !id || !id[0]) return;
  std::string k = std::string(name) + "|" + id + "|" + (region ? region : "");
  if (wantAwy.count(k)) return;
  wantAwy[k] = 1;
  PROV->airway_walk(name, id, region ? region : "");
}
void add_awy_seg(const AwySeg &g, const char *name) {
  std::string k = std::string(g.a) + "|" + g.ra + "|" + g.b + "|" + g.rb + "|" + name;
  std::string k2 = std::string(g.b) + "|" + g.rb + "|" + g.a + "|" + g.ra + "|" + name;
  if (segKey.count(k) || segKey.count(k2)) return;
  segKey[k] = 1;
  int si = (int)A.size();
  A.push_back(g);
  auto it = Aname.find(name);
  if (it == Aname.end()) it = Aname.emplace(name, AwyList{}).first;
  it->second.segs.push_back(si);
  const char *pn = it->first.c_str();
  at_add(g.a, pn); at_add(g.b, pn);
  sAwyVer++;
}
void add_hold(const Hold &h) {
  char k[64]; snprintf(k, sizeof k, "%s|%s|%.0f|%c", h.id, h.region, h.inbd, h.turn);
  if (holdKey.count(k)) return;
  holdKey[k] = 1;
  Hidx[h.id].push_back((int)H.size());
  H.push_back(h);
}
void awy_busy(int d) { sAwyBusy += d; if (sAwyBusy < 0) sAwyBusy = 0; }
int awy_version() { return sAwyVer; }

int airway_segments(const char *name, const AwySeg **out, int max) {
  auto it = Aname.find(name);
  if (it == Aname.end()) return 0;
  int n = 0;
  for (int s : it->second.segs) { if (n >= max) break; out[n++] = &A[s]; }
  return n;
}
bool airway_exists(const char *name) { return Aname.find(name) != Aname.end(); }
int airways_at(const char *id, const char **out, int max) {
  want_fix(id, "");
  auto it = Aat.find(id);
  if (it == Aat.end()) return 0;
  int n = 0;
  for (const char *x : it->second) { if (n >= max) break; out[n++] = x; }
  std::sort(out, out + n, [](const char *a, const char *b) { return strcmp(a, b) < 0; });
  return n;
}

// ------------------------------------------------------------------ CIFP
struct CifpOwn {
  Cifp pub{};
  std::vector<CifpLeg *> legs;                     // owned
  struct TransB { std::string name; std::vector<const CifpLeg *> legs; };
  struct ProcB { std::string name; std::vector<TransB> trans; };
  std::vector<ProcB> procs[3];
  std::vector<CifpTrans> transArr[3];             // flattened per kind
  std::vector<CifpProc> procArr[3];
  std::vector<CifpRwy> rwy;
};
struct CifpEntry { CifpState st; CifpOwn *own; };
static std::unordered_map<std::string, CifpEntry> CI;

static std::string trim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && isspace((unsigned char)s[a])) a++;
  while (b > a && isspace((unsigned char)s[b - 1])) b--;
  return s.substr(a, b - a);
}
static bool lua_tonumber(const std::string &s0, double *v) {
  std::string s = trim(s0);
  if (s.empty()) return false;
  char *ep;
  double d = strtod(s.c_str(), &ep);
  if (*ep) return false;
  *v = d;
  return true;
}
static double num_or_nan(const std::string &s) { double v; return lua_tonumber(s, &v) ? v : NAN; }
static double cifp_alt(const std::string &s0) {
  std::string s = trim(s0);
  if (s.empty()) return NAN;
  if (s.size() > 2 && s[0] == 'F' && s[1] == 'L') {
    bool dig = true; for (size_t i = 2; i < s.size(); i++) if (!isdigit((unsigned char)s[i])) dig = false;
    if (dig) return atof(s.c_str() + 2) * 100;
  }
  return num_or_nan(s);
}
static double dms(const std::string &s) {
  char h = s[0];
  std::string body = s.substr(1);
  int dd = (h == 'N' || h == 'S') ? 2 : 3;
  double d = atof(body.substr(0, dd).c_str()), m = atof(body.substr(dd, 2).c_str()), sec = atof(body.substr(dd + 2).c_str()) / 100;
  double v = d + m / 60 + sec / 3600;
  if (h == 'S' || h == 'W') v = -v;
  return v;
}
static void scpy(char *d, size_t dn, const std::string &s) { snprintf(d, dn, "%s", s.c_str()); }
static bool all_digits(const std::string &s, size_t a) { if (a >= s.size()) return false; for (size_t i = a; i < s.size(); i++) if (!isdigit((unsigned char)s[i])) return false; return true; }

static void cifp_parse(CifpOwn *P, const char *data, unsigned len) {
  const char *p = data, *end = data + len;
  while (p < end) {
    const char *nl = (const char *)memchr(p, '\n', end - p);
    const char *e = nl ? nl : end;
    std::string line(p, e - p);
    p = nl ? nl + 1 : end;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t c = line.find(':');
    if (c == std::string::npos || c == 0) continue;
    std::string sect = line.substr(0, c), rest = line.substr(c + 1);
    bool up = true; for (char ch : sect) if (!(ch >= 'A' && ch <= 'Z')) up = false;
    if (!up) continue;
    if (sect == "RWY") {
      // ^(RW%w+)%s*,[^;]*;([NS]%d+),([EW]%d+)
      size_t i = 0;
      if (rest.compare(0, 2, "RW") != 0) continue;
      i = 2; while (i < rest.size() && isalnum((unsigned char)rest[i])) i++;
      if (i == 2) continue;
      std::string id = rest.substr(0, i);
      size_t j = i; while (j < rest.size() && isspace((unsigned char)rest[j])) j++;
      if (j >= rest.size() || rest[j] != ',') continue;
      size_t sc = rest.find(';', j);
      if (sc == std::string::npos) continue;
      size_t a0 = sc + 1;
      if (a0 >= rest.size() || (rest[a0] != 'N' && rest[a0] != 'S')) continue;
      size_t a1 = a0 + 1; while (a1 < rest.size() && isdigit((unsigned char)rest[a1])) a1++;
      if (a1 == a0 + 1 || a1 >= rest.size() || rest[a1] != ',') continue;
      size_t b0 = a1 + 1;
      if (b0 >= rest.size() || (rest[b0] != 'E' && rest[b0] != 'W')) continue;
      size_t b1 = b0 + 1; while (b1 < rest.size() && isdigit((unsigned char)rest[b1])) b1++;
      if (b1 == b0 + 1) continue;
      CifpRwy r{};
      scpy(r.id, sizeof r.id, id);
      r.lat = dms(rest.substr(a0, a1 - a0)); r.lon = dms(rest.substr(b0, b1 - b0));
      // elev: ^RW%w+%s*,[^,]*,[^,]*,(%d+)
      r.elev = 0;
      size_t f1 = rest.find(',', j + 1);
      if (f1 != std::string::npos) {
        size_t f2 = rest.find(',', f1 + 1);
        if (f2 != std::string::npos) {
          size_t d0 = f2 + 1, d1 = d0; while (d1 < rest.size() && isdigit((unsigned char)rest[d1])) d1++;
          // [^,]* fields must not contain ';' constraints? Lua [^,]* allows anything but ','
          if (d1 > d0) r.elev = atof(rest.substr(d0, d1 - d0).c_str());
        }
      }
      bool dup = false;
      for (auto &x : P->rwy) if (strcmp(x.id, r.id) == 0) { x = r; dup = true; }
      if (!dup) P->rwy.push_back(r);
    } else if (sect == "SID" || sect == "STAR" || sect == "APPCH") {
      int kind = sect == "SID" ? CIFP_SID : (sect == "STAR" ? CIFP_STAR : CIFP_APPCH);
      // gsub(";%s*$", "")
      size_t k = rest.size();
      while (k > 0 && isspace((unsigned char)rest[k - 1])) k--;
      if (k > 0 && rest[k - 1] == ';') rest = rest.substr(0, k - 1);
      std::vector<std::string> f;
      f.push_back("");   // 1-based
      size_t a = 0;
      while (true) { size_t b = rest.find(',', a); if (b == std::string::npos) { f.push_back(rest.substr(a)); break; } f.push_back(rest.substr(a, b - a)); a = b + 1; }
      auto F = [&](size_t i) -> std::string { return i < f.size() ? f[i] : std::string(); };
      std::string proc = trim(F(3)), trans = trim(F(4));
      CifpLeg *L = new CifpLeg{};
      double sq; L->seq = lua_tonumber(F(1), &sq) ? (int)sq : 0;
      scpy(L->rtype, sizeof L->rtype, trim(F(2))); scpy(L->fix, sizeof L->fix, trim(F(5))); scpy(L->region, sizeof L->region, trim(F(6)));
      scpy(L->sect, sizeof L->sect, trim(F(7))); scpy(L->desc, sizeof L->desc, F(9)); scpy(L->turn, sizeof L->turn, trim(F(10)));
      scpy(L->pt, sizeof L->pt, trim(F(12))); scpy(L->nav, sizeof L->nav, trim(F(14))); scpy(L->nav_region, sizeof L->nav_region, trim(F(15)));
      L->arc_r = num_or_nan(F(18)); L->theta = num_or_nan(F(19)); L->rho = num_or_nan(F(20)); L->crs = num_or_nan(F(21));
      std::string dist = trim(F(22));
      scpy(L->altd, sizeof L->altd, trim(F(23)));
      L->alt1 = cifp_alt(F(24)); L->alt2 = cifp_alt(F(25));
      L->spd = num_or_nan(F(28));
      scpy(L->center, sizeof L->center, trim(F(31))); scpy(L->center_region, sizeof L->center_region, trim(F(32)));
      if (!std::isnan(L->crs)) L->crs /= 10;
      if (!std::isnan(L->theta)) L->theta /= 10;
      if (!std::isnan(L->rho)) L->rho /= 10;
      if (!std::isnan(L->arc_r)) L->arc_r /= 1000;
      if (!dist.empty() && dist[0] == 'T') { double v; L->time = (lua_tonumber(dist.substr(1), &v) ? v : 0) / 10; L->dist = NAN; }
      else { double v; L->dist = (lua_tonumber(dist, &v) ? v : 0) / 10; L->time = NAN; }
      (void)all_digits;
      P->legs.push_back(L);
      auto &procs = P->procs[kind];
      CifpOwn::ProcB *pr = nullptr;
      for (auto &x : procs) if (x.name == proc) { pr = &x; break; }
      if (!pr) { procs.push_back(CifpOwn::ProcB{proc, {}}); pr = &procs.back(); }
      std::string key = trans;
      if (kind == CIFP_APPCH && strcmp(L->rtype, "A") != 0) key = "";
      CifpOwn::TransB *tb = nullptr;
      for (auto &x : pr->trans) if (x.name == key) { tb = &x; break; }
      if (!tb) { pr->trans.push_back(CifpOwn::TransB{key, {}}); tb = &pr->trans.back(); }
      tb->legs.push_back(L);
    }
  }
  // freeze into the public arrays
  for (int k = 0; k < 3; k++) {
    size_t nt = 0;
    for (auto &pr : P->procs[k]) nt += pr.trans.size();
    P->transArr[k].reserve(nt);
    P->procArr[k].reserve(P->procs[k].size());
    for (auto &pr : P->procs[k]) {
      CifpProc cp{};
      scpy(cp.name, sizeof cp.name, pr.name);
      cp.n_trans = (int)pr.trans.size();
      cp.trans = P->transArr[k].data() + P->transArr[k].size();
      for (auto &tb : pr.trans) {
        CifpTrans ct{};
        scpy(ct.name, sizeof ct.name, tb.name);
        ct.n = (int)tb.legs.size();
        ct.legs = tb.legs.data();
        P->transArr[k].push_back(ct);
      }
      P->procArr[k].push_back(cp);
    }
    P->pub.n_proc[k] = (int)P->procArr[k].size();
    P->pub.proc[k] = P->procArr[k].data();
  }
  std::sort(P->rwy.begin(), P->rwy.end(), [](const CifpRwy &a, const CifpRwy &b) { return strcmp(a.id, b.id) < 0; });
  P->pub.n_rwy = (int)P->rwy.size();
  P->pub.rwy = P->rwy.data();
}
struct CifpReq { std::string icao; int set; };
static void on_cifp(const char *path, const char *data, unsigned len, void *ud) {
  (void)path;
  CifpReq *rq = (CifpReq *)ud;
  auto &e = CI[rq->icao];
  if (!data) {
    if (rq->set == 0) {
      rq->set = 1;
      char p[128]; snprintf(p, sizeof p, "nav/Resources/default data/CIFP/%s.dat", rq->icao.c_str());
      read_file(p, on_cifp, rq);
      return;
    }
    e.st = CIFP_MISSING; e.own = nullptr;
    delete rq;
    return;
  }
  CifpOwn *P = new CifpOwn();
  cifp_parse(P, data, len);
  e.st = CIFP_READY; e.own = P;
  delete rq;
}
const Cifp *cifp(const char *icao, CifpState *state) {
  auto it = CI.find(icao);
  if (it == CI.end()) {
    CI[icao] = CifpEntry{CIFP_PENDING, nullptr};
    CifpReq *rq = new CifpReq{icao, 0};
    char p[128]; snprintf(p, sizeof p, "nav/Custom Data/CIFP/%s.dat", icao);
    read_file(p, on_cifp, rq);   // a synchronous reader completes here already
    it = CI.find(icao);
  }
  if (state) *state = it->second.st;
  return it->second.st == CIFP_READY ? &it->second.own->pub : nullptr;
}
// 05/12 user (shared cockpit: guest showed other approaches than the host): the parsed data stays allocated (screens may
// still hold pointers from this frame); pending reads stay, they complete into their entry
void cifp_drop_all() {
  static std::vector<CifpOwn *> grave;
  for (auto it = CI.begin(); it != CI.end();) {
    if (it->second.st == CIFP_PENDING) { ++it; continue; }
    if (it->second.own) grave.push_back(it->second.own);
    it = CI.erase(it);
  }
}
// 05/12 user ("all navdata should be validated against the host"): a shared cockpit guest reads the host's nav files; the
// UNS / MFD state comes from the host with record refs into ITS database, so the guest must hold exactly the same records.
// The string pool and the parsed procedures stay allocated (pointers handed out this frame stay valid).
void reload() { reloadWanted = true; }
static void do_reload() {
  reloadWanted = false;
  if (buf) { free(buf); buf = nullptr; }
  haveBuf = false; bufLen = bufPos = 0;
  R.clear(); idNext.clear(); gNext.clear(); fNext.clear();
  nIdents = 0; sIdx = sAwy = sHold = sXplm = false;
  snprintf(sCycle, sizeof sCycle, "----"); sEff[0] = 0;
  H.clear(); Hidx.clear(); A.clear(); Aname.clear(); Aat.clear();
  wantFix.clear(); wantAwy.clear(); segKey.clear(); holdKey.clear();
  MAG.clear(); magLoaded = false; RS.clear();
  sAwyBusy = 0; sAwyVer++;
  cifp_drop_all();
  job = -1;
  start();
}
const CifpProc *cifp_proc(const Cifp *P, int kind, const char *name) {
  if (!P) return nullptr;
  for (int i = 0; i < P->n_proc[kind]; i++) if (strcmp(P->proc[kind][i].name, name) == 0) return &P->proc[kind][i];
  return nullptr;
}
const CifpTrans *cifp_trans(const CifpProc *p, const char *name) {
  if (!p) return nullptr;
  for (int i = 0; i < p->n_trans; i++) if (strcmp(p->trans[i].name, name) == 0) return &p->trans[i];
  return nullptr;
}
CifpRwy *cifp_rwy(const Cifp *P, const char *id) {
  if (!P) return nullptr;
  for (int i = 0; i < P->n_rwy; i++) if (strcmp(P->rwy[i].id, id) == 0) return &P->rwy[i];
  return nullptr;
}

// ------------------------------------------------------------------ magvar / rsbn
bool magvar(double lat, double lon, double *var) {
  if (!magLoaded) return false;
  if (lat > 89) lat = 89; else if (lat < -89) lat = -89;
  int la0 = (int)std::floor(lat), lo0 = (int)(std::floor(lon / 5) * 5);
  double fa = lat - la0, fo = (lon - lo0) / 5;
  auto g = [](int a, int o) {
    if (o >= 180) o -= 360;
    char k[32];
    snprintf(k, sizeof k, "%d,%d", a, o);
    auto it = MAG.find(k);
    if (it != MAG.end()) return it->second;
    snprintf(k, sizeof k, "%d,%d", a > 89 ? 89 : a, o);
    it = MAG.find(k);
    return it != MAG.end() ? it->second : 0.0;
  };
  int la1 = la0 + 1 > 89 ? 89 : la0 + 1;
  double v00 = g(la0, lo0), v01 = g(la0, lo0 + 5), v10 = g(la1, lo0), v11 = g(la1, lo0 + 5);
  *var = (v00 * (1 - fo) + v01 * fo) * (1 - fa) + (v10 * (1 - fo) + v11 * fo) * fa;
  return true;
}
int rsbn_count() { return (int)RS.size(); }
const Rsbn *rsbn(int i) { return (i >= 0 && i < (int)RS.size()) ? &RS[i] : nullptr; }

}  // namespace navdb
}  // namespace avx
}  // namespace t154

// own system just before uns_logic: starts the async loads, parses a budget of lines per frame while loading
T154_SYSTEM(navdb, ::t154::avx::ORD_NAVDB, ::t154::avx::navdb::start, ::t154::avx::navdb::tick)
