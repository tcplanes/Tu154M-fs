// Tu-154M native EFB: the SimBrief app (efb_sb.lua drawing part): user id + fetch + flight number header, then the
// flight / load sheet / briefing tabs over the OFP parsed by src/sys/efb/simbrief.cpp.
#include <cmath>
#include <cstring>
#include "apps.h"

namespace t154 {
namespace efbg {

static const char *hhmm(double sec) { if (std::isnan(sec)) sec = 0; return fmt("%d:%02d", (int)(sec / 3600), (int)fmod(sec, 3600) / 60); }
static const char *utc(double t) {
  if (std::isnan(t) || t <= 0) return "\xE2\x80\x94";
  long long s = (long long)t % 86400;
  return fmt("%02d:%02dZ", (int)(s / 3600), (int)(s % 3600 / 60));
}
static const char *dash(const char *s) { return s && *s ? s : "\xE2\x80\x94"; }
static char FLT_BUF[8];
static Field SB_FIELD = {"sbid", 40, false, false, false, []() -> const char * { return sb_id(); }, [](const char *s) { set_sb_id(s); },
                         [](const char *) { sb_request(); }, "SimBrief", nullptr};
static Field FN_FIELD = {"fltno", 4, true, false, false, []() -> const char * { flight_number(FLT_BUF); return FLT_BUF; },
                         [](const char *s) { set_flight_number(s); }, [](const char *) { FOCUS = nullptr; }, "FLT", nullptr};

static void sb_header(float w) {
  rect(0, 0, w, 76, C.panel);
  text(20, 38, L(TX_sb_user), 19, false, TL, C.text2);
  float fx = 20 + measure(L(TX_sb_user), 19, false) + 16, lw = measure(L(TX_sb_fltno), 19, false), fnw = 96;
  float fw = fmaxf(160, fminf(360, w - fx - 260 - (lw + fnw + 40)));
  field(fx, 16, fw, &SB_FIELD, L(TX_sb_user_hint));
  BtnOpt o; o.primary = true; o.glyph = GL_download; o.gs = 22; o.disabled = SB_busy; o.id = hid("sbf");
  button(fx + fw + 12, 16, 220, 44, SB_busy ? L(TX_sb_fetching) : L(TX_sb_fetch), [](const Hit &, float, float) { sb_request(); }, 0, 0, o);
  float nx = fx + fw + 12 + 220 + 24;
  if (nx + lw + 12 + fnw <= w - 12) {
    text(nx, 38, L(TX_sb_fltno), 19, false, TL, C.text2);
    field(nx + lw + 12, 16, fnw, &FN_FIELD, "2CH");
  }
  rect(0, 76, w, 1, C.line);
}
static void act_uns(const Hit &, float, float) { sb_send_uns(); }
static void act_fms(const Hit &, float, float) { sb_export_fms(); }
static void act_calc(const Hit &, float, float) { sb_apply_calc(); }
static void act_load(const Hit &, float, float) { sb_apply_load(); }

static float sb_flight(float w) {
  const SbOfp &o = SB;
  float xs[2], cw;
  int nc = cols(w, xs, &cw);
  float y = 16;
  Col banner = rgba(0.0f, 0.32f, 0.58f);
  card(20, y, w - 40, 150, nullptr, &banner);
  Col w85 = rgba(1, 1, 1, 0.85f), w75 = rgba(1, 1, 1, 0.75f);
  text(44, y + 50, o.orig, 44, true, TL, C.white);
  text(w - 44, y + 50, o.dest, 44, true, TR, C.white);
  text(44, y + 96, fit(o.orig_name, 17, false, (w - 120) / 2), 17, false, TL, w85);
  text(w - 44, y + 96, fit(o.dest_name, 17, false, (w - 120) / 2), 17, false, TR, w85);
  glyph(GL_plane, w / 2 - 20, y + 30, 40, C.white);
  text(w / 2, y + 96, fmt("%s  \xC2\xB7  %s", o.callsign, hhmm(o.ete)), 19, true, TC, C.white);
  text(44, y + 126, fmt("RWY %s  \xC2\xB7  %s", o.orig_rwy, utc(o.out)), 16, false, TL, w75);
  text(w - 44, y + 126, fmt("RWY %s  \xC2\xB7  %s", o.dest_rwy, utc(o.inn)), 16, false, TR, w75);
  y += 166;
  card(xs[0], y, cw, 280, L(TX_sb_details));
  float rx = xs[0] + 18, rw = cw - 36;
  row(rx, y + 52, rw, L(TX_sb_altn), std::isnan(o.alt_km) ? dash(o.altn) : fmt("%s  (%s km)", dash(o.altn), fnum(o.alt_km)), "");
  row(rx, y + 96, rw, L(TX_sb_dist), fmt("%s nm \xC2\xB7 %s km", fnum(o.dist_nm), fnum(o.dist_nm * 1.852)), "");
  row(rx, y + 140, rw, L(TX_sb_crz), fmt("FL%d \xC2\xB7 %s m", (int)(o.crz_ft / 100), fnum(floor(o.crz_ft * 0.3048 / 10 + 0.5) * 10)), "");
  row(rx, y + 184, rw, L(TX_sb_ci), o.ci, "");
  row(rx, y + 228, rw, L(TX_sb_ac), o.ac, "", nullptr, true);
  float x2 = xs[nc - 1], y2 = nc > 1 ? y : y + 296;
  card(x2, y2, cw, 280, L(TX_sb_actions));
  { BtnOpt b; b.primary = true; b.glyph = GL_send; b.gs = 22; b.id = hid("sbu"); button(x2 + 18, y2 + 52, cw - 36, 46, L(TX_sb_send_uns), act_uns, 0, 0, b); }
  { BtnOpt b; b.glyph = GL_download; b.gs = 22; b.id = hid("sbx"); button(x2 + 18, y2 + 108, cw - 36, 46, L(TX_sb_save_fms), act_fms, 0, 0, b); }
  { BtnOpt b; b.glyph = GL_check; b.gs = 22; b.id = hid("sbc"); button(x2 + 18, y2 + 164, cw - 36, 46, L(TX_sb_to_calc), act_calc, 0, 0, b); }
  { BtnOpt b; b.glyph = GL_check; b.gs = 22; b.id = hid("sbl"); button(x2 + 18, y2 + 220, cw - 36, 46, L(TX_sb_to_load), act_load, 0, 0, b); }
  float y3 = fmaxf(y + 280, y2 + 280) + 16;
  static Lines LL;
  wrap(o.route, 18, false, w - 76, LL);
  card(20, y3, w - 40, 60 + LL.n * 26.f, L(TX_sb_route));
  for (int n = 0; n < LL.n; n++) text(38, y3 + 34 + (n + 1) * 26, LL.s[n], 18, false, TL, C.text);
  y3 += 60 + LL.n * 26 + 16;
  const char *mets[3] = {o.metar_o, o.metar_d, o.metar_a};
  int total = 0;
  static Lines ML[3];
  for (int k = 0; k < 3; k++) { ML[k].n = 0; if (mets[k][0]) wrap(mets[k], 17, false, w - 76, ML[k], 8); total += ML[k].n; }
  if (total > 0) {
    card(20, y3, w - 40, 60 + total * 24.f, "METAR");
    int n = 0;
    for (int k = 0; k < 3; k++) for (int j = 0; j < ML[k].n; j++, n++) text(38, y3 + 34 + (n + 1) * 24, ML[k].s[j], 17, false, TL, C.text);
    y3 += 60 + total * 24 + 16;
  }
  return y3;
}
static const char *mx(double v, double m) {
  if (std::isnan(v)) return "\xE2\x80\x94";
  return (!std::isnan(m) && m > 0) ? fmt("%s / %s", fnum(v), fnum(m)) : fnum(v);
}
static float sb_sheet(float w) {
  const SbOfp &o = SB;
  float xs[2], cw;
  int nc = cols(w, xs, &cw);
  float y = 16;
  struct R { const char *l, *v, *u; } rows[6] = {
    {L(TX_sb_pax), fnum(o.pax), ""}, {L(TX_sb_cargo), fnum(o.cargo), L(TX_kg)}, {L(TX_sb_payload), mx(o.payload, NAN), L(TX_kg)},
    {"ZFW (est / max)", mx(o.zfw, o.zfw_max), L(TX_kg)}, {"TOW (est / max)", mx(o.tow, o.tow_max), L(TX_kg)}, {"LW (est / max)", mx(o.ldw, o.ldw_max), L(TX_kg)}};
  card(xs[0], y, cw, 64 + 6 * 44.f, L(TX_sb_weights));
  for (int k = 0; k < 6; k++) row(xs[0] + 18, y + 52 + k * 44, cw - 36, rows[k].l, rows[k].v, rows[k].u, nullptr, k == 5);
  struct F { int l; double v; } fr[9] = {{TX_sb_f_taxi, o.f_taxi}, {TX_sb_f_trip, o.f_trip}, {TX_sb_f_cont, o.f_cont}, {TX_sb_f_altn, o.f_altn},
                                       {TX_sb_f_res, o.f_res}, {TX_sb_f_extra, o.f_extra}, {TX_sb_f_to, o.f_to}, {TX_sb_f_block, o.f_block}, {TX_sb_f_ldg, o.f_ldg}};
  float x2 = xs[nc - 1], y2 = nc > 1 ? y : y + 64 + 6 * 44 + 16;
  card(x2, y2, cw, 64 + 9 * 44.f, L(TX_sb_fuel));
  for (int k = 0; k < 9; k++) row(x2 + 18, y2 + 52 + k * 44, cw - 36, L((Tx)fr[k].l), fnum(fr[k].v), L(TX_kg), k == 7 ? &C.accent : nullptr, k == 8);
  float y3 = fmaxf(y + 64 + 6 * 44, y2 + 64 + 9 * 44) + 16;
  card(20, y3, w - 40, 150, L(TX_sb_apply));
  static Lines LL;
  wrap(L(TX_sb_apply_info), 17, false, w - 76, LL, 2);
  for (int n = 0; n < LL.n; n++) text(38, y3 + 30 + (n + 1) * 22, LL.s[n], 17, false, TL, C.text2);
  float bw = (w - 76 - 24) / 3;
  { BtnOpt b; b.primary = true; b.id = hid("sbl2"); button(38, y3 + 90, bw, 46, L(TX_sb_to_load), act_load, 0, 0, b); }
  { BtnOpt b; b.id = hid("sbf2"); button(50 + bw, y3 + 90, bw, 46, L(TX_ld_fast), [](const Hit &, float, float) { pulse(EDR("tu154b2/custom/payload/load_fast_btn")); }, 0, 0, b); }
  { BtnOpt b; b.id = hid("sbs2"); button(62 + 2 * bw, y3 + 90, bw, 46, L(TX_ld_slow), [](const Hit &, float, float) { pulse(EDR("sim/custom/payload/load_slow_btn_new")); }, 0, 0, b); }
  return y3 + 170;
}
// briefing: fixed-width lines cut at cpl characters (byte offsets into SB_text, rebuilt when the text or width changes)
static int BR_OFF[6000], BR_LEN[6000], BR_N = 0;
static const char *BR_SRC = nullptr;
static float BR_W = -1;
static float sb_brief(float w) {
  float size = w < 900 ? 14 : 16;
  if (BR_SRC != SB_text || BR_W != w) {
    BR_SRC = SB_text; BR_W = w; BR_N = 0;
    int cpl = (int)((w - 60) / (size * 0.6f));
    if (cpl < 10) cpl = 10;
    const char *p = SB_text;
    while (*p && BR_N < 6000) {
      const char *e = strchr(p, '\n');
      int len = e ? (int)(e - p) : (int)strlen(p);
      int off = (int)(p - SB_text);
      do {
        // count UTF-8 characters, cut at cpl
        int bytes = 0, chars = 0;
        while (bytes < len && chars < cpl) { unsigned char c = (unsigned char)p[bytes]; bytes += c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; chars++; }
        if (bytes > len) bytes = len;
        BR_OFF[BR_N] = off; BR_LEN[BR_N] = bytes; BR_N++;
        off += bytes; p += bytes; len -= bytes;
      } while (len > 0 && BR_N < 6000);
      if (!e) break;
      p = e + 1;
    }
  }
  float lh = size + 6;
  float s = scroll_get(3);
  int first = (int)fmaxf(0, floorf((s - 20) / lh) - 1), last = (int)fminf((float)BR_N, first + floorf(G.H / lh) + 3);
  rect(10, 10, w - 20, BR_N * lh + 30, C.panel);
  char buf[512];
  for (int n = first; n < last; n++) {
    int l = BR_LEN[n] < 511 ? BR_LEN[n] : 511;
    memcpy(buf, SB_text + BR_OFF[n], l); buf[l] = 0;
    mtext(30, 24 + n * lh + lh / 2, buf, size, C.text);
  }
  return BR_N * lh + 50;
}

void app_simbrief(float w, float h, int i) {
  sb_header(w);
  if (!SB_ok) {
    icon(IC_simbrief, w / 2 - 50, 140, 100);
    const char *msg = SB_busy ? L(TX_sb_fetching) : SB_err[0] ? SB_err : L(TX_sb_empty);
    static Lines LL;
    wrap(msg, 20, false, fminf(w - 60, 640), LL, 10);
    for (int n = 0; n < LL.n; n++) text(w / 2, 260 + (n + 1) * 30, LL.s[n], 20, false, TC, SB_err[0] && !SB_busy ? C.red : C.text2);
    return;
  }
  const char *labels[3] = {L(TX_sb_tab_flight), L(TX_sb_tab_sheet), L(TX_sb_tab_brief)};
  push(0, 77);
  int sel = tabs(i, w, labels, 3);
  pop(0, 77);
  body(sel, w, h, 77 + 57, sel == 1 ? sb_flight : sel == 2 ? sb_sheet : sb_brief);
}

}  // namespace efbg
}  // namespace t154
