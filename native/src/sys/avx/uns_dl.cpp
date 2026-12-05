// Tu-154M native, AVX: UNS-1 uns_datalink.lua - Hoppie ACARS / CPDLC datalink and the SimBrief route uplink.
// Network: avx::http_request (AVX-8); without a provider the requests are not sent (status stays 1 = enabled, no link),
// as xp154 without sasl.net. The Hoppie logon code is never logged. uns1_hoppie.txt (logon code file) is read through
// the work-file reader (AVX-4 "work/uns1_hoppie.txt").
#include "uns.h"
#include "uns_ctx.h"
#include <cstdlib>

namespace t154 {
namespace avx {
namespace uns {

Dl DL;
Sb SB;
static const double CPDLC_LOGON_TIMEOUT = 300;
static const char *URL = "https://www.hoppie.nl/acars/system/connect.html";

static void hoppie_file(const char *, const char *data, unsigned len, void *) {
  if (!data || !DL.logon.empty()) return;
  char line[64]; unsigned i = 0;
  for (; i < len && i < 63 && data[i] != '\n' && data[i] != '\r'; i++) line[i] = data[i];
  line[i] = 0;
  char t[64]; trim(line, t, sizeof t);
  DL.logon = t;
}
void dl_init() {
  DL.logon = SETTINGS.hoppie_logon;
  if (DL.logon.empty()) read_file("work/uns1_hoppie.txt", hoppie_file, nullptr);
  DL.callsign = SETTINGS.callsign;
  DL.enabled = SETTINGS.dl_enabled;
}

static DlMsg *new_msg(const char *from, const char *typ, const char *text, const char *dir) {
  if (DL.ninbox >= 40) DL.ninbox = 39;
  for (int i = DL.ninbox; i > 0; i--) DL.inbox[i] = DL.inbox[i - 1];
  DL.ninbox++;
  static int dl_seq = 0;
  DlMsg &m = DL.inbox[0]; m = DlMsg(); m.seq = ++dl_seq;
  m.from = from; m.type = typ; m.text = text; m.time = POS.zulu; m.dir = dir ? dir : "UP"; m.new_ = !(dir && !std::strcmp(dir, "DN"));
  if (!(dir && !std::strcmp(dir, "DN"))) {
    DL.unread++;
    dl_msg_all((!std::strcmp(typ, "cpdlc") && SW_NEW()) ? "CPDLC MSG RCVD" : "UNILINK MSG RCVD", 1);
  }
  return &m;
}

bool dl_send(const char *kind, const char *to, const char *packet, int cb) {
  if (DL.logon.empty()) { msg_add("NO LOGON CODE", 1); return false; }
  if (DL.callsign.empty()) { msg_add("NO FLT ID", 1); return false; }
  if (DL.nq >= 16) { for (int i = 0; i < 15; i++) DL.queue[i] = DL.queue[i + 1]; DL.nq = 15; }
  DlReq &r = DL.queue[DL.nq++]; r.kind = kind; r.to = to; r.packet = packet ? packet : ""; r.cb = cb;
  dlog(1, "DL queue %s to %s: %s", kind, to, !std::strcmp(kind, "poll") ? "" : (packet ? packet : ""));
  return true;
}

// "ok {FROM type {packet}} {FROM type {packet}}"
struct Pk { char from[16], type[12]; const char *pk; int pklen; const char *raw; int rawlen; bool parsed; };
static int parse_reply(const char *s, int L, char *status, Pk *out, int max) {
  int i = 0;
  while (i < L && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
  int k = 0;
  while (i < L && ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z')) && k < 15) status[k++] = s[i++];
  status[k] = 0;
  int n = 0; int pos = 0;
  while (n < max) {
    int a = -1;
    for (int j = pos; j < L; j++) if (s[j] == '{') { a = j; break; }
    if (a < 0) break;
    int depth = 0, j = a;
    while (j < L) {
      if (s[j] == '{') depth++;
      else if (s[j] == '}') { depth--; if (depth == 0) break; }
      j++;
    }
    const char *body = s + a + 1; int bl = j - a - 1; if (bl < 0) bl = 0;
    Pk &p = out[n++]; p.parsed = false; p.raw = body; p.rawlen = bl;
    // ^(%S+)%s+(%S+)%s+{(.*)}%s*$
    int q = 0;
    auto sp = [&](int x) { return x < bl && (body[x] == ' ' || body[x] == '\t' || body[x] == '\n' || body[x] == '\r'); };
    int f0 = q; while (q < bl && !sp(q)) q++; int f1 = q;
    if (f1 > f0 && sp(q)) {
      while (sp(q)) q++;
      int t0 = q; while (q < bl && !sp(q)) q++; int t1 = q;
      if (t1 > t0 && sp(q)) {
        while (sp(q)) q++;
        int e = bl - 1; while (e >= 0 && sp(e)) e--;
        if (q < bl && body[q] == '{' && e > q && body[e] == '}') {
          std::snprintf(p.from, 16, "%.*s", f1 - f0, body + f0);
          std::snprintf(p.type, 12, "%.*s", t1 - t0, body + t0);
          p.pk = body + q + 1; p.pklen = e - q - 1;
          p.parsed = true;
        }
      }
    }
    pos = j + 1;
  }
  return n;
}
static bool cpdlc_parse(const char *pk, DlCp *cp, char *text, int tn) {
  // ^/data2/(%d*)/(%d*)/(%a*)/(.*)$
  if (std::strncmp(pk, "/data2/", 7)) return false;
  const char *p = pk + 7;
  const char *q = p; while (*q >= '0' && *q <= '9') q++;
  if (*q != '/') return false;
  char mn[16]; std::snprintf(mn, sizeof mn, "%.*s", (int)(q - p), p);
  p = q + 1; q = p; while (*q >= '0' && *q <= '9') q++;
  if (*q != '/') return false;
  char mr[16]; std::snprintf(mr, sizeof mr, "%.*s", (int)(q - p), p);
  p = q + 1; q = p; while ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z')) q++;
  if (*q != '/') return false;
  char ra[8]; std::snprintf(ra, sizeof ra, "%.*s", (int)(q - p), p);
  for (char *c = ra; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
  const char *t = q + 1;
  // "@_@" -> " ", drop "@", collapse whitespace, trim
  char b[512]; int k = 0;
  for (int i = 0; t[i] && k < 510; i++) {
    if (t[i] == '@' && t[i + 1] == '_' && t[i + 2] == '@') { b[k++] = ' '; i += 2; continue; }
    if (t[i] == '@') continue;
    char c = t[i];
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    if (c == ' ' && k > 0 && b[k - 1] == ' ') continue;
    b[k++] = c;
  }
  b[k] = 0;
  trim(b, text, tn);
  cp->min = mn[0] ? std::atoi(mn) : -1; cp->mrn = mr[0] ? std::atoi(mr) : -1; cp->ra = ra; cp->has = true;
  return true;
}

DlMsg *cpdlc_downlink(const char *text, const char *ra, int mrn) {
  if (DL.cpdlc.empty()) { msg_add("CPDLC NOT CONNECTED", 1); return nullptr; }
  int min = DL.min;
  char pk[256];
  if (mrn >= 0) std::snprintf(pk, sizeof pk, "/data2/%d/%d/%s/%s", min, mrn, ra ? ra : "N", text);
  else std::snprintf(pk, sizeof pk, "/data2/%d//%s/%s", min, ra ? ra : "N", text);
  DL.min++;
  if (!dl_send("cpdlc", DL.cpdlc.c(), pk)) return nullptr;
  DlMsg *m = new_msg(DL.cpdlc.c(), "cpdlc", text, "DN");
  m->cp.min = min; m->cp.mrn = mrn; m->cp.ra = ra ? ra : "N"; m->cp.has = true;
  return m;
}
bool cpdlc_logon(const char *station) {
  char pk[64]; std::snprintf(pk, sizeof pk, "/data2/%d//Y/REQUEST LOGON", DL.min);
  if (!dl_send("cpdlc", station, pk)) return false;
  DL.min++;
  if (!DL.cpdlc.empty() && DL.cpdlc != station) DL.cpdlc_next = station; else DL.cpdlc_state = "LOGON SENT";
  DL.cpdlc_pending = station;
  DL.cpdlc_wait = 0;
  dlog(1, "CPDLC logon request to %s", station);
  return true;
}
void cpdlc_logoff() {
  if (!DL.cpdlc.empty()) {
    char pk[64]; std::snprintf(pk, sizeof pk, "/data2/%d//N/LOGOFF", DL.min); DL.min++;
    dl_send("cpdlc", DL.cpdlc.c(), pk);
    dlog(1, "CPDLC logoff %s", DL.cpdlc.c());
  }
  DL.cpdlc = ""; DL.cpdlc_state = "OFF"; DL.cpdlc_pending = ""; DL.cpdlc_next = ""; DL.cpdlc_name = "";
}
void cpdlc_respond(DlMsg &m, const char *answer) {
  if (!m.cp.has) return;
  int idx = (int)(&m - DL.inbox);
  int mn = m.cp.min;
  if (!cpdlc_downlink(answer, "N", mn)) return;
  DlMsg &mm = DL.inbox[(idx >= 0 && idx < 39) ? idx + 1 : 0];   // the new downlink went to the front
  if (std::strcmp(answer, "STANDBY")) mm.answered = answer; else mm.standby = true;
  dlog(1, "CPDLC response %s to #%d", answer, mn);
}
bool cpdlc_open(const DlMsg &m) {
  return m.type == "cpdlc" && !(m.dir == "DN") && m.cp.has && m.answered.empty() &&
         (m.cp.ra == "WU" || m.cp.ra == "AN" || m.cp.ra == "R" || m.cp.ra == "Y");
}

static void upcase(const char *s, char *o, int n) { int k = 0; for (; s[k] && k < n - 1; k++) o[k] = (char)((s[k] >= 'a' && s[k] <= 'z') ? s[k] - 32 : s[k]); o[k] = 0; }
static const char *word_after(const char *up, const char *key) {
  // "KEY%s+(%w+)"
  static char w[24];
  const char *p = std::strstr(up, key);
  if (!p) return nullptr;
  p += std::strlen(key);
  if (*p != ' ' && *p != '\t') return nullptr;
  while (*p == ' ' || *p == '\t') p++;
  int k = 0;
  while (((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z')) && k < 23) w[k++] = *p++;
  w[k] = 0;
  return k ? w : nullptr;
}
static void handle_packet(const Pk &p) {
  char pk[600]; std::snprintf(pk, sizeof pk, "%.*s", p.parsed ? p.pklen : p.rawlen, p.parsed ? p.pk : p.raw);
  if (!p.parsed) { dlog(1, "DL unparsed: %s", pk); return; }
  if (!std::strcmp(p.type, "cpdlc")) {
    DlCp cp; char text[300];
    if (!cpdlc_parse(pk, &cp, text, sizeof text)) { new_msg(p.from, "cpdlc", pk, nullptr); return; }
    char up[300]; upcase(text, up, sizeof up);
    if (std::strstr(up, "LOGON ACCEPTED")) {
      DL.cpdlc = p.from; DL.cpdlc_state = "CONNECTED"; DL.cpdlc_pending = ""; DL.cpdlc_name = "";
      if (DL.cpdlc_next == p.from) DL.cpdlc_next = "";
      dl_msg_all(F("CPDLC CONNECTED %s", p.from), 1);
      dlog(1, "CPDLC connected to %s", p.from);
      return;
    } else if (starts(up, "CURRENT ATC UNIT")) {
      const char *q = up + 16;
      if (*q == ' ' || *q == '\t') {
        while (*q == ' ' || *q == '\t') q++;
        char id[24]; int k = 0;
        while (((*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9')) && k < 23) id[k++] = *q++;
        id[k] = 0;
        while (*q == ' ' || *q == '\t') q++;
        if (k && (DL.cpdlc == id || DL.cpdlc == p.from)) { char nm[64]; trim(q, nm, sizeof nm); nm[24] = 0; DL.cpdlc_name = nm; }
        dlog(1, "CPDLC current ATC unit %s %s", id, q);
      }
      return;
    } else if (std::strstr(up, "LOGOFF") || std::strstr(up, "LOGON REJECTED") || (std::strstr(up, "UNABLE") && DL.cpdlc_pending == p.from && !(DL.cpdlc == p.from))) {
      if (DL.cpdlc == p.from) {
        DL.cpdlc = ""; DL.cpdlc_name = "";
        DL.cpdlc_state = DL.cpdlc_pending.empty() ? "OFF" : "LOGON SENT";
      } else if (DL.cpdlc_pending == p.from) {
        DL.cpdlc_pending = "";
        if (DL.cpdlc_next == p.from) DL.cpdlc_next = "";
        if (DL.cpdlc.empty()) DL.cpdlc_state = "OFF";
      }
      new_msg(p.from, "cpdlc", text, nullptr);
      return;
    }
    DlMsg *m = new_msg(p.from, "cpdlc", text, nullptr);
    m->cp = cp;
    if (cp.mrn >= 0) {
      for (int i = 0; i < DL.ninbox; i++) {
        DlMsg &d = DL.inbox[i];
        if (d.dir == "DN" && d.cp.has && d.cp.min == cp.mrn && d.type == "cpdlc") {
          char w[24]; int k = 0; while (up[k] && up[k] != ' ' && k < 23) { w[k] = up[k]; k++; } w[k] = 0;
          d.reply = k ? w : up;
          break;
        }
      }
    }
    const char *ho = word_after(up, "HANDOVER");
    if (!ho) ho = word_after(up, "NEXT DATA AUTHORITY");
    if (ho && !(DL.cpdlc == ho)) {
      char h[24]; std::snprintf(h, sizeof h, "%s", ho);
      dlog(1, "CPDLC handover to %s", h);
      DL.cpdlc_next = h;
      if (std::strstr(up, "HANDOVER")) cpdlc_logon(h);
    }
  } else new_msg(p.from, p.type, pk, nullptr);
}

static DlReq cur_req;
static void on_reply(bool ok, const char *body, unsigned len, const char *err, void *) {
  DL.busy = false;
  FmsWith w(1);
  if (!ok || !body) { DL.status = -1; DL.last_result.fmt("HTTP %s", err ? err : "nil"); dlog(1, "DL %s failed: %s", cur_req.kind.c(), err ? err : "nil"); return; }
  char status[16];
  static Pk pk[32];
  int n = parse_reply(body, (int)len, status, pk, 32);
  DL.last_result = status[0] ? status : "?";
  if (std::strcmp(status, "ok")) {
    DL.status = -1;
    dlog(1, "DL %s error reply: %.200s", cur_req.kind.c(), body);
    dl_msg_all("DATALINK ERROR", 1);
    return;
  }
  DL.status = DL.cpdlc.empty() ? 2 : 3;
  if (!(cur_req.kind == "poll")) dlog(1, "DL %s ok (%d packets)", cur_req.kind.c(), n);
  for (int i = 0; i < n; i++) {
    const Pk &p = pk[i];
    if (cur_req.kind == "inforeq" && p.parsed && !std::strcmp(p.from, "server")) {
      // req.packet "^%S+%s+(%S+)"
      char a[32] = "", b[32] = "";
      std::sscanf(cur_req.packet.c(), "%31s %31s", a, b);
      char t[600]; std::snprintf(t, sizeof t, "%.*s", p.pklen, p.pk);
      new_msg(b[0] ? b : "INFO", "info", t, nullptr);
    } else handle_packet(p);
  }
}

static void urlenc(const char *s, char *o, int n) {
  int k = 0;
  for (int i = 0; s[i] && k < n - 4; i++) {
    unsigned char c = (unsigned char)s[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') o[k++] = (char)c;
    else k += std::snprintf(o + k, n - k, "%%%02X", c);
  }
  o[k] = 0;
}
static unsigned rnd_state = 12345;
static double rnd() { rnd_state = rnd_state * 1103515245u + 12345u; return ((rnd_state >> 8) & 0xffff) / 65536.0; }

void dl_update(double dt) {
  if (!DL.enabled || DL.logon.empty() || DL.callsign.empty()) {
    DL.status = DL.enabled ? 1 : 0;
    set(D_uns_dl_status, DL.status); set(D_uns_dl_msgs, DL.unread); dbg_set(17, DL.status);
    return;
  }
  if (DL.status < 1) DL.status = 1;
  if (!DL.cpdlc_pending.empty()) {
    DL.cpdlc_wait += dt;
    if (DL.cpdlc_wait > CPDLC_LOGON_TIMEOUT) {
      dlog(1, "CPDLC logon to %s: no answer", DL.cpdlc_pending.c());
      if (DL.cpdlc_next == DL.cpdlc_pending) DL.cpdlc_next = "";
      DL.cpdlc_pending = "";
      if (DL.cpdlc.empty()) DL.cpdlc_state = "OFF";
      dl_msg_all("CPDLC LOGON TIMEOUT", 1);
    }
  }
  DL.poll_t -= dt;
  if (DL.poll_t <= 0) {
    DL.poll_t = 45 + rnd() * 30;
    if (DL.nq < 16) { DlReq &r = DL.queue[DL.nq++]; r.kind = "poll"; r.to = "SERVER"; r.packet = ""; r.cb = CB_NONE; }
  }
  if (DL.busy) {
    DL.busy_t += dt;
    if (DL.busy_t > 30) { DL.busy = false; dlog(1, "DL request timed out"); }
  } else if (DL.nq > 0) {
    cur_req = DL.queue[0];
    for (int i = 0; i < DL.nq - 1; i++) DL.queue[i] = DL.queue[i + 1];
    DL.nq--;
    static char url[1400];
    char lo[64], cs[64], to[64], pk[800];
    urlenc(DL.logon.c(), lo, sizeof lo); urlenc(DL.callsign.c(), cs, sizeof cs); urlenc(cur_req.to.c(), to, sizeof to); urlenc(cur_req.packet.c(), pk, sizeof pk);
    std::snprintf(url, sizeof url, "%s?logon=%s&from=%s&to=%s&type=%s&packet=%s", URL, lo, cs, to, cur_req.kind.c(), pk);
    DL.busy = true; DL.busy_t = 0;
    if (!http_request(url, nullptr, on_reply, nullptr)) { DL.busy = false; dlog(0, "datalink: no HTTP provider (AVX-8)"); DL.enabled = false; return; }
  }
  set(D_uns_dl_status, DL.status); set(D_uns_dl_msgs, DL.unread); dbg_set(17, DL.status);
}

void dl_pdc(const char *station, const char *stand, const char *atis) {
  char t[256];
  std::snprintf(t, sizeof t, "REQUEST PREDEP CLEARANCE %s T154 TO %s AT %s STAND %s ATIS %s", DL.callsign.c(), FPL.has_dest ? FPL.dest.id.c() : "----",
                FPL.has_orig ? FPL.orig.id.c() : "----", stand && stand[0] ? stand : "----", atis && atis[0] ? atis : "-");
  if (dl_send("telex", station, t)) { new_msg(station, "telex", t, "DN"); dlog(1, "PDC request to %s", station); }
}
void dl_info(const char *kind, const char *icao) {
  char pk[64]; std::snprintf(pk, sizeof pk, "%s%s", !std::strcmp(kind, "ATIS") ? "VATATIS " : F("%s ", kind), icao);
  dl_send("inforeq", "SERVER", pk);
}
void dl_telex(const char *to, const char *text) { if (dl_send("telex", to, text)) new_msg(to, "telex", text, "DN"); }

// ---------------------------------------------------------------- SimBrief
// <name>(.-)</name> inside [s, s+L): returns the content span
static bool xtag(const char *s, int L, const char *name, const char **o, int *ol) {
  if (!s) return false;
  char open[40], close[40];
  std::snprintf(open, sizeof open, "<%s>", name); std::snprintf(close, sizeof close, "</%s>", name);
  int lo = (int)std::strlen(open), lc = (int)std::strlen(close);
  for (int i = 0; i + lo <= L; i++) {
    if (std::memcmp(s + i, open, lo)) continue;
    int a = i + lo;
    for (int j = a; j + lc <= L; j++) if (!std::memcmp(s + j, close, lc)) { *o = s + a; *ol = j - a; return true; }
    return false;
  }
  return false;
}
static void xunesc(const char *s, int L, char *o, int n) {
  int k = 0;
  for (int i = 0; i < L && k < n - 1; i++) {
    if (s[i] == '&') {
      struct E { const char *e; char c; } E5[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
      bool hit = false;
      for (auto &e : E5) { int l = (int)std::strlen(e.e); if (i + l <= L && !std::memcmp(s + i, e.e, l)) { o[k++] = e.c; i += l - 1; hit = true; break; } }
      if (hit) continue;
    }
    o[k++] = s[i];
  }
  o[k] = 0;
}
static void sb_reply(bool ok, const char *c, unsigned len, const char *e, void *) {
  SB.busy = false;
  FmsWith w(1);
  if (!ok || !c || !len) { SB.err = "NO REPLY"; dlog(1, "SimBrief: no reply (%s)", e ? e : "nil"); return; }
  int L = (int)len;
  const char *fe, *st; int fl, sl;
  if (xtag(c, L, "fetch", &fe, &fl) && xtag(fe, fl, "status", &st, &sl) && !(sl == 7 && !std::memcmp(st, "Success", 7))) {
    char t[64]; xunesc(st, sl, t, sizeof t);
    char u[64]; upcase(t, u, sizeof u); u[22] = 0;
    SB.err = u; dlog(1, "SimBrief: %s", t); return;
  }
  const char *og, *ds, *oi, *di; int ogl, dsl, oil = 0, dil = 0;
  bool ho = xtag(c, L, "origin", &og, &ogl) && xtag(og, ogl, "icao_code", &oi, &oil);
  bool hd = xtag(c, L, "destination", &ds, &dsl) && xtag(ds, dsl, "icao_code", &di, &dil);
  const char *gen = ""; int gl = 0; xtag(c, L, "general", &gen, &gl);
  static SbOfp o; o = SbOfp();
  const char *nl; int nll = 0;
  if (xtag(c, L, "navlog", &nl, &nll)) {
    int p = 0;
    while (p < nll && o.n < 250) {
      const char *fx; int fxl;
      if (!xtag(nl + p, nll - p, "fix", &fx, &fxl)) break;
      const char *v; int vl;
      char id[24] = "", typ[12] = "", la[24] = "", lo[24] = "", ss[8] = "", via[24] = "";
      if (xtag(fx, fxl, "ident", &v, &vl)) xunesc(v, vl, id, sizeof id);
      if (xtag(fx, fxl, "type", &v, &vl)) std::snprintf(typ, sizeof typ, "%.*s", vl, v);
      if (xtag(fx, fxl, "pos_lat", &v, &vl)) std::snprintf(la, sizeof la, "%.*s", vl, v);
      if (xtag(fx, fxl, "pos_long", &v, &vl)) std::snprintf(lo, sizeof lo, "%.*s", vl, v);
      if (xtag(fx, fxl, "is_sid_star", &v, &vl)) std::snprintf(ss, sizeof ss, "%.*s", vl, v);
      if (xtag(fx, fxl, "via_airway", &v, &vl)) std::snprintf(via, sizeof via, "%.*s", vl, v);
      double dla = tonum(la), dlo = tonum(lo);
      if (id[0] && has(dla) && has(dlo) && std::strcmp(ss, "1") && std::strcmp(typ, "apt") && std::strcmp(id, "TOC") && std::strcmp(id, "TOD")) {
        SbFix &f = o.fixes[o.n++];
        char u[24]; upcase(id, u, sizeof u);
        f.id = u; f.lat = dla; f.lon = dlo; f.via = via; f.typ = typ;
      }
      p = (int)(fx - nl) + fxl + 6;
    }
  }
  if (!ho || !hd) { SB.err = "NO OFP DATA"; return; }
  o.orig.fmt("%.*s", oil, oi); o.dest.fmt("%.*s", dil, di);
  const char *v; int vl;
  if (xtag(gen, gl, "route", &v, &vl)) { char t[400]; xunesc(v, vl, t, sizeof t); o.route = t; }
  char al[16] = "", fn[16] = "";
  if (xtag(gen, gl, "icao_airline", &v, &vl)) std::snprintf(al, sizeof al, "%.*s", vl, v);
  if (xtag(gen, gl, "flight_number", &v, &vl)) std::snprintf(fn, sizeof fn, "%.*s", vl, v);
  o.flt.fmt("%s%s", al, fn);
  if (xtag(gen, gl, "initial_altitude", &v, &vl)) { char t[16]; std::snprintf(t, sizeof t, "%.*s", vl, v); o.crz = tonum(t); }
  const char *atc; int atl;
  if (xtag(c, L, "atc", &atc, &atl) && xtag(atc, atl, "callsign", &v, &vl)) {
    char t[32]; xunesc(v, vl, t, sizeof t); char u[32]; upper_nospace(t, u, sizeof u); o.cs = u;
  }
  o.cpt_time = POS.zulu;
  SB.ofp = o; SB.has_ofp = true;
  SB.err = "";
  dlog(1, "SimBrief OFP %s-%s, %d enroute fixes, route: %s", o.orig.c(), o.dest.c(), o.n, o.route.c());
  dl_msg_all("UNILINK ROUTE RCVD", 1);
}
bool sb_fetch() {
  char id[40]; trim(SETTINGS.simbrief_id.c(), id, sizeof id);
  if (!id[0]) { flash("NO SIMBRIEF ID"); return false; }
  if (SB.busy) { flash("REQUEST IN PROGRESS"); return false; }
  bool digits = true; for (int i = 0; id[i]; i++) if (id[i] < '0' || id[i] > '9') digits = false;
  const char *key = digits ? "userid" : "username";
  char e[100]; urlenc(id, e, sizeof e);
  static char url[256]; std::snprintf(url, sizeof url, "https://www.simbrief.com/api/xml.fetcher.php?%s=%s", key, e);
  SB.busy = true; SB.err = ""; SB.has_ofp = false; SB.t = 0;
  if (!http_request(url, nullptr, sb_reply, nullptr)) { SB.busy = false; SB.err = "REQUEST FAILED"; dlog(0, "SimBrief request failed: no HTTP provider (AVX-8)"); return false; }
  dlog(1, "SimBrief OFP requested (%s)", key);
  return true;
}
bool sb_load(const char **err) {
  if (!SB.has_ofp) { *err = "NO UPLINK"; return false; }
  const SbOfp &o = SB.ofp;
  Wpt a, b;
  if (!get_airport(o.orig.c(), &a) || !get_airport(o.dest.c(), &b)) { *err = "AIRPORT NOT IN DATA BASE"; return false; }
  fpl_clear(); lnav_set_leg_item(0, 0, "simbrief load");
  set_origin(a);
  int unknown = 0;
  static Wpt c[32];
  for (int i = 0; i < o.n; i++) {
    const SbFix &x = o.fixes[i];
    double la = x.lat, lo = x.lon;
    int nc = lookup_ident(x.id.c(), &la, &lo, nullptr, c, 32);
    Wpt w; bool found = false;
    for (int k = 0; k < nc; k++) if (c[k].d_ < 2) { w = c[k]; found = true; break; }
    if (!found) { w = Wpt(); w.id.fmt("%.7s", x.id.c()); w.lat = x.lat; w.lon = x.lon; w.kind = "FIX"; unknown++; }
    Item it = item_wpt(w);
    it.via = (!x.via.empty() && !(x.via == "DCT")) ? x.via.c() : "DIR";
    fpl_insert(FPL.n + 1, it);
  }
  set_dest(b);
  if (has(o.crz) && o.crz > 0) FPL.crz = o.crz;
  char cs[16]; std::snprintf(cs, sizeof cs, "%s", !o.cs.empty() ? o.cs.c() : o.flt.c());
  for (char *p = cs; *p; p++) if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
  cs[8] = 0;
  if (cs[0]) {
    FPL.flt_id = cs;
    if (FMS2_ON) { FmsWith ww(FMS_ID == 1 ? 2 : 1); FPL.flt_id = cs; }
    SETTINGS.callsign = cs;
    if (!DL.cpdlc.empty() && !DL.callsign.empty() && !(DL.callsign == cs)) dlog(1, "SimBrief FLT ID %s: datalink keeps %s while CPDLC is connected", cs, DL.callsign.c());
    else DL.callsign = cs;
    save_request();
  }
  fpl_changed(F("simbrief route %s-%s (%d fixes, %d by position)", o.orig.c(), o.dest.c(), o.n, unknown));
  lnav_autolink("simbrief");
  return true;
}

}  // namespace uns
}  // namespace avx
}  // namespace t154
