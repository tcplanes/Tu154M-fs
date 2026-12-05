// Tu-154M native EFB: kneeboard logic (efb_kneeboard.lua): the printed SimBrief OFP / flight summary pages, the pedestal
// document holder state (kb_pinned / kb_page / kb_doc, synced in xp154), the timed "print", the page-turn animation
// (kb_flip / kb_bend / kb_vis, local) and the holder commands tu154b2/custom/efb_win/kb/*. Drawing: src/gfx/efb.
// MSFS: no chart images (xp154 reads PNG / JPG files from efb_win/charts and Tablet's folder): the Charts document is off.
#include <cmath>
#include <cstdarg>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include "efb.h"

namespace t154 {
namespace efb {

static D d_pinned, d_page, d_doc, d_vis, d_flip, d_bend, d_gns;
static const double FLIP_MAX = 150, FLIP_T = 0.75, FLIP_CUT = 0.6;

// ---- pages ----------------------------------------------------------------------------------------------------------------
enum { MAXL_OFP = 4000, MAXL_SUM = 400 };
static char L_OFP[MAXL_OFP][KB_COLS + 1], L_SUM[MAXL_SUM][KB_COLS + 1];
static const char *P_OFP[MAXL_OFP], *P_SUM[MAXL_SUM];
static int N_OFP = 0, N_SUM = 0, built_gen = -1;

static void add(char (*buf)[KB_COLS + 1], const char **ptr, int &n, int maxn, const char *s, int len) {
  if (n >= maxn) return;
  if (len > KB_COLS) len = KB_COLS;
  memcpy(buf[n], s, len); buf[n][len] = 0;
  ptr[n] = buf[n]; n++;
}
// split at \n, expand tabs, drop \r, cut at KB_COLS bytes (xp154 cuts at #line bytes too)
static void wrap_into(char (*buf)[KB_COLS + 1], const char **ptr, int &n, int maxn, const char *s) {
  if (!s) return;
  char line[1024];
  while (n < maxn) {
    int k = 0;
    while (*s && *s != '\n' && k < 1000) {
      if (*s == '\t') { for (int j = 0; j < 4 && k < 1000; j++) line[k++] = ' '; }
      else if (*s != '\r') line[k++] = *s;
      s++;
    }
    int off = 0;
    while (k - off > KB_COLS && n < maxn) { add(buf, ptr, n, maxn, line + off, KB_COLS); off += KB_COLS; }
    add(buf, ptr, n, maxn, line + off, k - off);
    if (!*s) break;
    if (*s == '\n') s++;
  }
}
static void sum_line(const char *f, ...) {
  char t[512];
  va_list ap; va_start(ap, f); vsnprintf(t, sizeof t, f, ap); va_end(ap);
  wrap_into(L_SUM, P_SUM, N_SUM, MAXL_SUM, t);
}
static void kv(const char *a, const char *b) { sum_line("%-16s%s", a, b && *b ? b : "-"); }
static const char *zt(double t, char *b) {
  if (std::isnan(t) || t <= 0) return strcpy(b, "----Z");
  long long s = (long long)t % 86400; snprintf(b, 8, "%02d%02dZ", (int)(s / 3600), (int)(s % 3600 / 60)); return b;
}
static void rule(const char *title) {
  char t[KB_COLS + 1]; int n = snprintf(t, sizeof t, "%s", title);
  while (n < KB_COLS) t[n++] = title[0] ? '-' : '=';
  t[KB_COLS] = 0;
  sum_line("%s", t);
}
static void fk(const char *a, double v) { char b[24]; if (std::isnan(v)) snprintf(b, sizeof b, "      -"); else snprintf(b, sizeof b, "%7d", (int)v); char k[24]; snprintf(k, sizeof k, "  %s", a); kv(k, b); }
static void wk(const char *a, double v, double m) {
  char b[48], k[24];
  int n = std::isnan(v) ? snprintf(b, sizeof b, "      -") : snprintf(b, sizeof b, "%7d", (int)v);
  if (!std::isnan(m) && m > 0) snprintf(b + n, sizeof b - n, "   MAX %7d", (int)m);
  snprintf(k, sizeof k, "  %s", a); kv(k, b);
}
static void trim_tail(const char **ptr, int &n) {
  while (n > 0) { const char *p = ptr[n - 1]; while (*p == ' ') p++; if (*p) break; n--; }
}
static void build() {
  built_gen = SB_gen;
  N_OFP = N_SUM = 0;
  if (!SB_ok) return;
  wrap_into(L_OFP, P_OFP, N_OFP, MAXL_OFP, SB_text);
  trim_tail(P_OFP, N_OFP);
  const SbOfp &o = SB;
  char b1[8], b2[8], t[256];
  sum_line("%s   %s-%s   ALTN %s", o.callsign, o.orig, o.dest, o.altn[0] ? o.altn : "-");
  rule("");
  kv("AIRCRAFT", o.ac);
  snprintf(t, sizeof t, "%s  RWY %s", o.orig_name, o.orig_rwy); kv("DEPARTURE", t);
  snprintf(t, sizeof t, "%s  RWY %s", o.dest_name, o.dest_rwy); kv("ARRIVAL", t);
  kv("ALTERNATE", o.altn_name);
  snprintf(t, sizeof t, "%s / %s", zt(o.out, b1), zt(o.inn, b2)); kv("OUT / IN", t);
  snprintf(t, sizeof t, "%d:%02d", (int)(o.ete / 3600), (int)fmod(o.ete, 3600) / 60); kv("ETE", t);
  snprintf(t, sizeof t, "%d NM", (int)o.dist_nm); kv("DISTANCE", t);
  snprintf(t, sizeof t, "FL%03d", (int)(o.crz_ft / 100)); kv("INIT ALT", t);
  kv("COST INDEX", o.ci);
  sum_line(""); rule("FUEL (KG)");
  fk("TAXI", o.f_taxi); fk("TRIP", o.f_trip); fk("CONTINGENCY", o.f_cont); fk("ALTERNATE", o.f_altn); fk("RESERVE", o.f_res);
  fk("EXTRA", o.f_extra); fk("TAKEOFF", o.f_to); fk("BLOCK", o.f_block); fk("LANDING", o.f_ldg);
  sum_line(""); rule("WEIGHTS (KG)");
  snprintf(t, sizeof t, "%d", (int)o.pax); kv("  PAX", t);
  wk("CARGO", o.cargo, NAN); wk("PAYLOAD", o.payload, NAN); wk("ZFW", o.zfw, o.zfw_max); wk("TOW", o.tow, o.tow_max); wk("LDW", o.ldw, o.ldw_max);
  sum_line(""); rule("ROUTE");
  wrap_into(L_SUM, P_SUM, N_SUM, MAXL_SUM, o.route);
  sum_line(""); rule("WEATHER");
  for (const char *m : {o.metar_o, o.metar_d, o.metar_a}) if (m[0]) wrap_into(L_SUM, P_SUM, N_SUM, MAXL_SUM, m);
  trim_tail(P_SUM, N_SUM);
}
static void ensure() { if (built_gen != SB_gen) build(); }
int kb_npages(int doc) {
  ensure();
  int n = doc == KB_DOC_OFP ? N_OFP : doc == KB_DOC_SUM ? N_SUM : 0;
  return (n + KB_LINES - 1) / KB_LINES;
}
int kb_page_lines(int doc, int page, const char **lines) {
  ensure();
  const char **p = doc == KB_DOC_OFP ? P_OFP : P_SUM;
  int n = doc == KB_DOC_OFP ? N_OFP : doc == KB_DOC_SUM ? N_SUM : 0;
  int a = (page - 1) * KB_LINES;
  if (page < 1 || a >= n) return 0;
  int c = n - a < KB_LINES ? n - a : KB_LINES;
  for (int k = 0; k < c; k++) lines[k] = p[a + k];
  return c;
}

// ---- holder ---------------------------------------------------------------------------------------------------------------
bool kb_holder_ok() { return get(d_gns) == 4; }   // the holder is part of the FMS2 (UNS-1) pedestal of the Tu-154M
bool kb_pinned() { return get(d_pinned) == 1; }
int kb_page() { return (int)get(d_page); }
int kb_doc() { return (int)get(d_doc); }
void kb_turn(int d) {
  if (get(d_pinned) != 1) return;
  int np = kb_npages(kb_doc()), cur = kb_page();
  int n = cur + d; if (n > np) n = np; if (n < 1) n = 1;
  if (n != cur) { set(d_page, n); sound("tap"); }
}
void kb_unpin() { set(d_pinned, 0); }
static struct { bool on; double t0, t1; int n, doc, page; } PR;
void kb_print(int doc, int page) {
  int n = kb_npages(doc);
  PR = {true, now(), now() + fmin(4, 0.8 + n * 0.35), n, doc, page};
  sound("notify");
}
bool kb_printing(double &t0, double &t1, int &n) { t0 = PR.t0; t1 = PR.t1; n = PR.n; return PR.on; }
static void pin(int doc, int page) {
  set(d_doc, doc); set(d_page, page); set(d_pinned, 1);
  toast(L(TX_app_kneeboard), L(TX_kb_pinned_toast), GL_check);
}
double kb_paper_factor() { return sqrt(fmax(0.003, 0.42 - 0.417 * sim("sim/graphics/scenery/percent_lights_on"))); }

// ---- page-turn animation --------------------------------------------------------------------------------------------------
static int base = 1, front = 1, last_pinned = 0, last_page = 1, last_doc = 1;
static struct { bool on, away; double t; int after; } A;   // after: 0 none, 1 vis on, 2 base = page
int kb_base() { return base; }
int kb_front() { return front; }
static void start(bool away, int b, int f, int after) { A = {true, away, 0, after}; base = b; front = f; }
static double ease(double t) { return t * t * (3 - 2 * t); }

static void cmd_next(Phase ph, void *) { if (ph == BEGIN) kb_turn(1); }
static void cmd_prev(Phase ph, void *) { if (ph == BEGIN) kb_turn(-1); }
static void cmd_rot(Phase, void *) {}
static void cmd_rem(Phase ph, void *) { if (ph == BEGIN) kb_unpin(); }

static void init() {
  const char *P = "tu154b2/custom/efb_win/";
  char n[96];
  auto d = [&](const char *s) { snprintf(n, sizeof n, "%s%s", P, s); return dr(n); };
  d_pinned = d("kb_pinned"); d_page = d("kb_page"); d_doc = d("kb_doc"); d_vis = d("kb_vis"); d_flip = d("kb_flip"); d_bend = d("kb_bend");
  d_gns = dr("tu154b2/custom/anim/show_gns");
  if (get(d_page) < 1) set(d_page, 1);
  if (get(d_doc) < 1) set(d_doc, 1);
  on_command_name("tu154b2/custom/efb_win/kb/next", cmd_next);
  on_command_name("tu154b2/custom/efb_win/kb/prev", cmd_prev);
  on_command_name("tu154b2/custom/efb_win/kb/rotate", cmd_rot);
  on_command_name("tu154b2/custom/efb_win/kb/remove", cmd_rem);
}
static void update() {
  int pinned = (int)get(d_pinned), page = (int)get(d_page), doc = (int)get(d_doc);
  if (doc == KB_DOC_CHARTS) { set(d_doc, KB_DOC_OFP); doc = KB_DOC_OFP; }
  if (pinned != last_pinned || (pinned == 1 && doc != last_doc)) {
    set(d_vis, 0);
    if (pinned == 1) start(false, page, page, 1); else start(true, base, base, 0);
    last_pinned = pinned; last_doc = doc; last_page = page;
    dirty();
  } else if (pinned == 1 && page != last_page) {
    if (page > last_page) start(true, page, last_page, 0); else start(false, last_page, page, 2);
    last_page = page;
    dirty();
  }
  if (A.on) {
    A.t = fmin(1, A.t + frame_dt() / (FLIP_T * FLIP_CUT));
    double t = (A.away ? A.t : 1 - A.t) * FLIP_CUT;
    set(d_flip, fmax(0.6, FLIP_MAX * ease(t)));
    set(d_bend, -38 * sin(3.14159265358979 * t) * (A.away ? 1 : 0.7));
    if (A.t >= 1) {
      A.on = false;
      set(d_flip, 0); set(d_bend, 0);
      if (A.after == 1) set(d_vis, 1); else if (A.after == 2) base = (int)get(d_page);
      dirty();
    }
  }
  if (PR.on && now() > PR.t1) { PR.on = false; pin(PR.doc, PR.page); }
}

}  // namespace efb
}  // namespace t154

T154_SYSTEM(efb_kneeboard, 283, ::t154::efb::init, ::t154::efb::update)
