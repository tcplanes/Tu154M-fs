// Tu-154M native EFB: Take-off and Landing speeds app (efb_apps.lua APP_IMPL.speeds): V-speed tiles, flap selection,
// runway strip against the available length (entered, or SimBrief TLR), flap speed limit bands. Selections are the
// synced efb_win/sp_* datarefs (one shared tablet).
#include <cmath>
#include "apps.h"

namespace t154 {
namespace efbg {

#define TEFB(n) EDR("sim/custom/t154_efb/" n)
static D d_fto, d_fld, d_rto, d_rld;
static bool sp_ok = false;
static void sp_ids() {
  if (sp_ok) return;
  sp_ok = true;
  d_fto = dr("tu154b2/custom/efb_win/sp_flap_to"); d_fld = dr("tu154b2/custom/efb_win/sp_flap_ld");
  d_rto = dr("tu154b2/custom/efb_win/sp_rwy_to"); d_rld = dr("tu154b2/custom/efb_win/sp_rwy_ld");
}
static D spd(const char *what, int f) { char b[80]; snprintf(b, sizeof b, "tu154b2/custom/speeds/%s_%d", what, f); return dr(b); }
static D tefb(const char *what, int f) { char b[80]; snprintf(b, sizeof b, "sim/custom/t154_efb/%s_%d", what, f); return dr(b); }
// cached ids per flap setting (0, 15, 28, 36, 45)
static int fidx(int f) { return f == 0 ? 0 : f == 15 ? 1 : f == 28 ? 2 : f == 36 ? 3 : 4; }
static D V1[5], VR[5], V2[5], RAZB[5], VAPP[5], PROBEG[5];
static bool ids_ok = false;
static void ids() {
  if (ids_ok) return;
  ids_ok = true;
  static const int F[5] = {0, 15, 28, 36, 45};
  for (int k = 0; k < 5; k++) {
    if (F[k] == 15 || F[k] == 28) { V1[k] = spd("v1", F[k]); VR[k] = spd("vr", F[k]); V2[k] = spd("v2", F[k]); RAZB[k] = tefb("length_razb", F[k]); }
    VAPP[k] = tefb("vapp", F[k]); PROBEG[k] = tefb("probeg", F[k]);
  }
}
static int to_flap() { int v = (int)get(d_fto); return (v == 15 || v == 28) ? v : 0; }
static int ld_flap() { int v = (int)get(d_fld); return (v == 0 || v == 15 || v == 28 || v == 36 || v == 45) ? v : 45; }
static double rwy_manual(bool to) { double v = get(to ? d_rto : d_rld); return v > 0 ? v : 0; }
static double sb_rwy_len(bool to, const char **id) {
  if (!SB_ok) return 0;
  double v = to ? SB.rwy_len_to : SB.rwy_len_ld;
  if (id) *id = to ? SB.orig_rwy : SB.dest_rwy;
  return std::isnan(v) ? 0 : v;
}
static double rwy_avail(bool to, const char **src) {
  *src = nullptr;
  double m = rwy_manual(to);
  if (m > 0) return m;
  const char *id = nullptr;
  double v = sb_rwy_len(to, &id);
  if (v > 0) { *src = id; return v; }
  return 0;
}
static const char *kmh(double v) { return fnum(v); }
static const char *kt(double v) { return fnum(v * 0.539957); }

struct Chip { const char *label, *value, *unit; };
static float chips(float x, float y, float w, const Chip *list, int n) {
  float cx = x, cy = y;
  for (int k = 0; k < n; k++) {
    const Chip &c = list[k];
    float cwid = fmaxf(measure(c.label, 15), measure(fmt("%s %s", c.value, c.unit), 22, true)) + 32;
    if (cx + cwid > x + w && cx > x) { cx = x; cy += 74; }
    rrect(cx, cy, cwid, 64, 8, C.panel); rframe(cx, cy, cwid, 64, 8, C.line, 1);
    text(cx + 16, cy + 20, c.label, 15, false, TL, C.text2);
    text(cx + 16, cy + 45, c.value, 22, true, TL, C.text);
    text(cx + 22 + measure(c.value, 22, true), cy + 47, c.unit, 15, false, TL, C.text3);
    cx += cwid + 10;
  }
  return cy + 74;
}
static void seg(float x, float y, const int *opts, int n, int sel, HitFn fn) {
  float bw = fminf(110, 560.f / n);
  for (int k = 0; k < n; k++) {
    BtnOpt o; o.primary = sel == opts[k]; o.size = 22; o.bold = true; o.id = hid("spf", opts[k] * 1000 + (int)y);
    button(x + k * (bw + 6), y, bw, 48, fmt("%d\xC2\xB0", opts[k]), fn, opts[k], 0, o);
  }
}
static void vtile(float x, float y, float w, float h, const char *name, double v, const char *sub) {
  card(x, y, w, h, nullptr);
  rect(x, y + 10, 5, h - 20, C.accent);
  text(x + 22, y + 30, name, 26, true, TL, C.accent);
  text(x + w - 18, y + 30, fit(sub, 15, false, w - 110), 15, false, TR, C.text3);
  const char *s = kmh(v);
  text(x + 22, y + h / 2 + 18, s, 64, true, TL, C.text);
  text(x + 26 + measure(s, 64, true), y + h / 2 + 30, "km/h", 18, false, TL, C.text2);
  text(x + 22, y + h - 24, fmt("%s %s", kt(v), L(TX_sp_kt)), 20, false, TL, C.text2);
}
struct Mark { double d; const char *label; Col col; };
static float runway(float x, float y, float w, double total, const Mark *marks, int n, const char *title, const char *src) {
  float h = 210;
  card(x, y, w, h, title);
  double maxd = 0;
  for (int k = 0; k < n; k++) maxd = fmax(maxd, marks[k].d);
  double Lr = fmax(fmax(total, maxd * 1.15), 500);
  float rx = x + 24, rw = w - 48, ry = y + 92;
  float tw = rw * (float)((total > 0 ? total : Lr) / Lr);
  rrect(rx, ry, tw, 46, 4, rgba(0.22f, 0.23f, 0.25f));
  for (int k = 0; k <= 3; k++) rect(rx + 8, ry + 6 + k * 9, 26, 5, rgba(0.92f, 0.92f, 0.92f));
  for (float xx = rx + 50; xx <= rx + tw - 40; xx += 46) rect(xx, ry + 21, 24, 4, rgba(0.92f, 0.92f, 0.92f, 0.9f));
  if (total <= 0) text(rx + rw / 2, ry + 23, "?", 22, true, TC, C.white);
  for (int k = 0; k < n; k++) {
    float mx = rx + rw * (float)(marks[k].d / Lr);
    rect(mx - 1.5f, ry - 14, 3, 74, marks[k].col);
    circle(mx, ry - 14, 6, marks[k].col);
    text(mx, ry - 32, marks[k].label, 16, true, TC, marks[k].col);
    text(mx, ry + 76, fmt("%s m", fnum(marks[k].d)), 15, false, TC, C.text2);
  }
  float ty = y + 34;
  if (total > 0) {
    text(x + w - 20, ty - 8, fmt("%s: %s m", L(TX_sp_rwy_avail), fnum(total)), 18, true, TR, C.text);
    text(x + w - 20, ty + 14, src ? src : "", 14, false, TR, C.text3);
    double margin = total - maxd;
    Col col = margin < 0 ? C.red : (maxd / total > 0.75 ? C.amber : C.green);
    text(x + 20, y + h - 18, margin < 0 ? L(TX_sp_short) : fmt("%s: %s m", L(TX_sp_margin), fnum(margin)), 18, true, TL, col);
  } else text(x + w - 20, ty, fmt("%s: \xE2\x80\x94", L(TX_sp_rwy_avail)), 18, true, TR, C.text3);
  return h;
}
static void rwy_step(const Hit &h, float, float) {
  bool to = h.a == 1;
  const char *src;
  double v = rwy_avail(to, &src), cur = v > 0 ? v : 3000;
  double nv = v > 0 ? (h.b < 0 ? fmax(800, cur - 100) : fmin(5000, cur + 100)) : cur;
  set(to ? d_rto : d_rld, floor(nv));
  dirty();
}
static float rwy_controls(float x, float y, float w, bool to) {
  const char *src;
  double v = rwy_avail(to, &src), cur = v > 0 ? v : 3000;
  float sw = fminf(320, w - 40);
  rrect(x, y, sw, 44, 4, C.field); rframe(x, y, sw, 44, 4, C.field_line, 1);
  BtnOpt o; o.glyph = GL_minus; o.gs = 22; o.rep = true; o.bg = &C.btn2; o.id = hid("rwm", to);
  button(x + 2, y + 2, 40, 40, "", rwy_step, to ? 1 : 0, -1, o);
  o.glyph = GL_plus; o.id = hid("rwp", to);
  button(x + sw - 42, y + 2, 40, 40, "", rwy_step, to ? 1 : 0, 1, o);
  text(x + sw / 2, y + 22, fit(v > 0 ? fmt("%s m", fnum(cur)) : "\xE2\x80\x94 m", 22, true, sw - 88), 22, true, TC, C.text);
  const char *sbid = nullptr;
  double sbv = sb_rwy_len(to, &sbid);
  if (sbv > 0) {
    BtnOpt b; b.primary = rwy_manual(to) <= 0; b.size = 16; b.id = hid("sprsb", to);
    button(x + sw + 12, y, fminf(260, w - sw - 12), 44, fmt(L(TX_sp_rwy_sb), sbid ? sbid : ""),
           [](const Hit &h, float, float) { set(h.a ? d_rto : d_rld, 0); dirty(); }, to ? 1 : 0, 0, b);
  } else text(x + sw + 16, y + 22, fit(L(TX_sp_rwy_hint), 15, false, w - sw - 24), 15, false, TL, C.text3);
  return 56;
}
static float spd_takeoff(float w) {
  sp_ids(); ids();
  float y = 16;
  if (!to_flap()) { double fl = sim("sim/flightmodel/controls/flaprqst") * 45; set(d_fto, (fl > 5 && fl < 21) ? 15 : 28); }
  int f = to_flap(), fi = fidx(f);
  Chip ch[4] = {{L(TX_sp_tow), fnum(get(TEFB("takeoff_weight")) / 1000, 1), L(TX_t)},
                {L(TX_sp_weight), fnum(get(EDR("tu154b2/custom/misc/weight_actual")) / 1000, 1), L(TX_t)},
                {L(TX_sp_cg), fnum(get(EDR("tu154b2/custom/misc/cg_pos_actual")), 1), "% MAC"},
                {L(TX_sp_clean), fnum(get(TEFB("clean_speed"))), "km/h"}};
  y = chips(20, y, w - 40, ch, 4);
  text(20, y + 22, L(TX_sp_flaps), 20, true, TL, C.text);
  static const int OPT[2] = {15, 28};
  seg(20 + measure(L(TX_sp_flaps), 20, true) + 20, y, OPT, 2, f, [](const Hit &h, float, float) { set(d_fto, h.a); dirty(); });
  y += 64;
  double v1 = get(V1[fi]), vr = get(VR[fi]), v2 = get(V2[fi]);
  bool wide = w >= 900;
  float tw = wide ? (w - 40 - 2 * 16) / 3 : w - 40, th = 168;
  const char *nm[3] = {"V1", "VR", "V2"};
  double vv[3] = {v1, vr, v2};
  int sub[3] = {TX_sp_v1, TX_sp_vr, TX_sp_v2};
  for (int k = 0; k < 3; k++) vtile(wide ? 20 + k * (tw + 16) : 20, wide ? y : y + k * (th + 12), tw, th, nm[k], vv[k], L((Tx)sub[k]));
  y += wide ? th + 16 : 3 * (th + 12) + 4;
  double run_vr = get(RAZB[fi]), run_v1 = vr > 0 ? run_vr * pow(v1 / vr, 2) : 0;
  const char *src;
  double total = rwy_avail(true, &src);
  const char *stxt = src ? fmt(L(TX_sp_rwy_sb), src) : (rwy_manual(true) > 0 ? L(TX_sp_rwy_manual) : nullptr);
  Mark mk[2] = {{run_v1, "V1", C.amber}, {run_vr, "VR", C.accent}};
  y += runway(20, y, w - 40, total, mk, 2, fmt("%s  \xC2\xB7  %s %s m", L(TX_sp_rwy), L(TX_sp_to_vr), fnum(run_vr)), stxt) + 12;
  y += rwy_controls(20, y, w - 40, true) + 8;
  card(20, y, w - 40, 160, L(TX_sp_all));
  static const float CX[5] = {0.30f, 0.48f, 0.64f, 0.80f, 0.97f};
  const char *hd[4] = {"V1", "VR", "V2", L(TX_sp_torun)};
  for (int k = 0; k < 4; k++) text(20 + (w - 40) * CX[k + 1], y + 56, hd[k], 15, true, TR, C.text3);
  for (int r = 0; r < 2; r++) {
    int ff = OPT[r], k = fidx(ff);
    float yy = y + 86 + r * 38;
    if (ff == f) rect(22, yy - 18, w - 44, 36, alpha(C.accent, 0.12f));
    text(38, yy, fmt("%s %d\xC2\xB0", L(TX_sp_flaps), ff), 18, ff == f, TL, C.text);
    text(20 + (w - 40) * CX[1], yy, kmh(get(V1[k])), 20, true, TR, C.text);
    text(20 + (w - 40) * CX[2], yy, kmh(get(VR[k])), 20, true, TR, C.text);
    text(20 + (w - 40) * CX[3], yy, kmh(get(V2[k])), 20, true, TR, C.text);
    text(20 + (w - 40) * CX[4], yy, fmt("%s m", fnum(get(RAZB[k]))), 20, false, TR, C.text);
  }
  return y + 180;
}
static float spd_landing(float w) {
  sp_ids(); ids();
  float y = 16;
  int f = ld_flap(), fi = fidx(f);
  Chip ch[4] = {{L(TX_sp_ldw), fnum(get(TEFB("landing_weight")) / 1000, 1), L(TX_t)},
                {L(TX_sp_weight), fnum(get(EDR("tu154b2/custom/misc/weight_actual")) / 1000, 1), L(TX_t)},
                {L(TX_sp_cg), fnum(get(EDR("tu154b2/custom/misc/cg_pos_actual")), 1), "% MAC"},
                {L(TX_sp_clean), fnum(get(TEFB("clean_speed"))), "km/h"}};
  y = chips(20, y, w - 40, ch, 4);
  text(20, y + 22, L(TX_sp_flaps), 20, true, TL, C.text);
  static const int OPT[5] = {0, 15, 28, 36, 45};
  seg(20 + measure(L(TX_sp_flaps), 20, true) + 20, y, OPT, 5, f, [](const Hit &h, float, float) { set(d_fld, h.a); dirty(); });
  y += 64;
  double vapp = get(VAPP[fi]), roll = get(PROBEG[fi]);
  bool wide = w >= 900;
  float tw = wide ? (w - 56) / 2 : w - 40;
  vtile(20, y, tw, 168, "Vapp", vapp, L(TX_sp_vapp));
  float rx = wide ? 36 + tw : 20, ry = wide ? y : y + 180;
  card(rx, ry, tw, 168, nullptr);
  rect(rx, ry + 10, 5, 148, C.green);
  text(rx + 22, ry + 30, L(TX_sp_ldrun), 22, true, TL, C.green);
  const char *rs = fnum(roll);
  text(rx + 22, ry + 102, rs, 64, true, TL, C.text);
  text(rx + 26 + measure(rs, 64, true), ry + 114, "m", 18, false, TL, C.text2);
  text(rx + 22, ry + 144, fit(fmt("%s: %s m", L(TX_sp_ld_fact), fnum(roll / 0.6)), 16, false, tw - 40), 16, false, TL, C.text2);
  y += wide ? 184 : 360;
  static const double VMAX[5] = {600, 420, 360, 330, 300};
  double ias = sim("sim/flightmodel/position/indicated_airspeed") * 1.852;
  float rh = 64;
  static Lines note;
  wrap(L(TX_sp_lim_note), 15, false, w - 76, note);
  float chh = 112 + 5 * rh + note.n * 20 + 10;
  card(20, y, w - 40, chh, L(TX_sp_flap_lim));
  const float cfl = 38, cmn = 0.26f, cva = 0.38f, cmx = 0.52f, croll = 0.66f;
  float bx0 = 20 + (w - 40) * 0.70f, bx1 = 20 + (w - 40) - 22;
  const double s0 = 180, s1 = 620;
  auto BX = [&](double v) { return bx0 + (float)((fmax(s0, fmin(s1, v)) - s0) / (s1 - s0)) * (bx1 - bx0); };
  float hy = y + 56;
  text(20 + (w - 40) * cmn, hy, L(TX_sp_min), 15, true, TR, C.text3);
  text(20 + (w - 40) * cva, hy, "Vapp", 15, true, TR, C.text3);
  text(20 + (w - 40) * cmx, hy, L(TX_sp_max), 15, true, TR, C.text3);
  text(20 + (w - 40) * croll, hy, L(TX_sp_ldrun), 15, true, TR, C.text3);
  for (int v = 200; v <= 600; v += 100) textf(BX(v), hy, 13, false, TC, C.text3, "%d", v);
  for (int r = 0; r < 5; r++) {
    int ff = OPT[r];
    float yy = y + 72 + r * rh, cy = yy + rh / 2;
    double va = get(VAPP[r]), vmin = floor(va / 1.3 * 1.2 / 5 + 0.5) * 5, vmax = VMAX[r];
    if (ff == f) rect(22, yy + 2, w - 44, rh - 4, alpha(C.accent, 0.12f));
    hit(22, yy, (w - 40) * 0.68f, rh, [](const Hit &h, float, float) { set(d_fld, h.a); dirty(); }, ff);
    textf(cfl, cy, 24, true, TL, C.text, "%d\xC2\xB0", ff);
    float dx = cfl + measure("45\xC2\xB0", 24, true) + 16;
    if (ias < vmax) circle(dx, cy, 7, C.green); else ring(dx, cy, 7, 2, C.text3);
    text(20 + (w - 40) * cmn, cy, kmh(vmin), 22, true, TR, C.amber);
    text(20 + (w - 40) * cva, cy, kmh(va), 22, true, TR, C.accent);
    text(20 + (w - 40) * cmx, cy, kmh(vmax), 22, true, TR, C.red);
    text(20 + (w - 40) * croll, cy, fmt("%s m", fnum(get(PROBEG[r]))), 18, false, TR, C.text2);
    rrect(bx0, cy - 7, bx1 - bx0, 14, 7, C.track);
    rrect(BX(vmin), cy - 7, BX(vmax) - BX(vmin), 14, 7, rgba(0.13f, 0.70f, 0.30f, 0.85f));
    rect(BX(vmax), cy - 11, 3, 22, C.red); rect(BX(vmin) - 3, cy - 11, 3, 22, C.amber);
    circle(BX(va), cy, 6, C.accent); ring(BX(va), cy, 8, 2, C.white);
    if (r < 4) rect(38, yy + rh - 1, w - 76, 1, C.line2);
  }
  if (ias > s0) {
    float ix = BX(ias);
    rect(ix - 1, y + 70, 2, 5 * rh, C.text);
    rrect(ix - 34, y + 72 + 5 * rh, 68, 24, 5, C.text);
    text(ix, y + 84 + 5 * rh, kmh(ias), 15, true, TC, C.win_bg);
  }
  for (int n = 0; n < note.n; n++) text(38, y + 112 + 5 * rh + n * 20, note.s[n], 15, false, TL, C.text3);
  y += chh + 16;
  const char *src;
  double total = rwy_avail(false, &src);
  const char *stxt = src ? fmt(L(TX_sp_rwy_sb), src) : (rwy_manual(false) > 0 ? L(TX_sp_rwy_manual) : nullptr);
  Mark mk[2] = {{roll, L(TX_sp_ldrun), C.accent}, {roll / 0.6, "LDR", C.amber}};
  y += runway(20, y, w - 40, total, mk, 2, fmt("%s  \xC2\xB7  %s %s m", L(TX_sp_rwy), L(TX_sp_ldrun), fnum(roll)), stxt) + 12;
  y += rwy_controls(20, y, w - 40, false) + 8;
  return y + 12;
}
void app_speeds(float w, float h, int i) {
  const char *labels[2] = {L(TX_sp_tab_to), L(TX_sp_tab_ldg)};
  int sel = tabs(i, w, labels, 2);
  body(30 + sel, w, h, 57, sel == 1 ? spd_takeoff : spd_landing);
}

}  // namespace efbg
}  // namespace t154
