// Tu-154M native EFB: the Kneeboard app and the printed sheets of the pedestal document holder (efb_kneeboard.lua drawing:
// kb_draw_sheet, the efb_paper device = three 720 x 1296 columns: stack | turning sheet front | turning sheet back, and the
// app page). Logic in src/sys/efb/kneeboard.cpp. MSFS: no chart images, so the Charts document is shown disabled.
#include <cmath>
#include <cstring>
#include "apps.h"

namespace t154 {
namespace efbg {

static const Col INK = {0.13f, 0.13f, 0.15f, 1}, PAPER = {0.93f, 0.925f, 0.90f, 1};
static int nbuttons() { return 3; }
static float btn_x0() { return KB_PW / 2 - (nbuttons() * 120 - 30) / 2.f; }
static const char *doc_name(int doc) { return L(doc == 1 ? TX_kb_doc_ofp : doc == 2 ? TX_kb_doc_sum : TX_kb_doc_charts); }

static void draw_sheet(float x, float y, float k, int doc, int n, bool buttons, bool back) {
  const char *lines[KB_LINES];
  int nl = kb_page_lines(doc, n, lines), np = kb_npages(doc);
  rect(x, y, KB_PW * k, KB_PH * k, PAPER);
  rect(x, y, KB_PW * k, 3 * k, rgba(0.86f, 0.85f, 0.82f)); rect(x, y + KB_PH * k - 3 * k, KB_PW * k, 3 * k, rgba(0.88f, 0.87f, 0.84f));
  if (back) {   // back of a printed sheet: blank, the print shows through faintly
    for (int i = 0; i < nl; i++) {
      float w = (float)strlen(lines[i]) * 15.4f * 0.6f * k;
      if (w > 0) rect(x + KB_PW * k - 22 * k - w, y + (64 + i * 18.5f + 5) * k, w, 7 * k, rgba(0, 0, 0, 0.035f));
    }
    return;
  }
  if (nl == 0) { text(x + KB_PW * k / 2, y + KB_PH * k / 2, "\xE2\x80\x94", 30 * k, false, TC, rgba(0.6f, 0.6f, 0.6f)); return; }
  text(x + 22 * k, y + 30 * k, doc == 1 ? "SIMBRIEF OFP" : "FLIGHT SUMMARY", 17 * k, true, TL, INK);
  if (SB_ok) text(x + KB_PW * k - 22 * k, y + 30 * k, fmt("%s  %s-%s", SB.callsign, SB.orig, SB.dest), 17 * k, true, TR, INK);
  rect(x + 22 * k, y + 48 * k, KB_PW * k - 44 * k, fmaxf(1, 1.5f * k), INK);
  for (int i = 0; i < nl; i++) if (lines[i][0]) mtext(x + 22 * k, y + (64 + i * 18.5f + 9) * k, lines[i], 15.4f * k, INK);
  rect(x + 22 * k, y + 1186 * k, KB_PW * k - 44 * k, fmaxf(1, k), rgba(0.4f, 0.4f, 0.42f));
  text(x + KB_PW * k / 2, y + 1202 * k, fmt("- %d / %d -", n, np), 15 * k, false, TC, rgba(0.35f, 0.35f, 0.37f));
  if (buttons) {
    static const int GLS[3] = {GL_chev_left, GL_chev_right, GL_close};
    for (int b = 0; b < nbuttons(); b++) {
      float bx = x + (btn_x0() + b * 120) * k;
      rrect(bx, y + 1222 * k, 90 * k, 60 * k, 12 * k, rgba(0.20f, 0.21f, 0.24f, 0.88f));
      glyph(GLS[b], bx + 27 * k, y + 1234 * k, 36 * k, C.white);
    }
  }
}

// 3D paper device (2160 x 1296)
void kneeboard_paper_draw() {
  int doc = kb_doc();
  rect(0, 0, 3 * KB_PW, KB_PH, PAPER);
  draw_sheet(0, 0, 1, doc, kb_base(), true, false);
  draw_sheet(KB_PW, 0, 1, doc, kb_front(), false, false);
  draw_sheet(2 * KB_PW, 0, 1, doc, kb_front(), false, true);
  float f = (float)kb_paper_factor();
  if (f < 0.999f) rect(0, 0, 3 * KB_PW, KB_PH, rgba(0, 0, 0, 1 - f));
}
void kneeboard_paper_down(float x, float cy) {   // device px, y down
  if (x > KB_PW || cy <= 1210) return;
  int b = (int)floorf((x - btn_x0()) / 120);
  float bx = btn_x0() + b * 120;
  if (b < 0 || b >= nbuttons() || x < bx || x > bx + 90) return;
  if (b == 0) kb_turn(-1); else if (b == 1) kb_turn(1); else kb_unpin();
}

// ---- the app --------------------------------------------------------------------------------------------------------------------
static int SEL_DOC = 0, PREV_PAGE = 1;
static float kb_body(float w) {
  bool have = SB_ok;
  float y = 16;
  bool pinned = kb_pinned();
  if (SEL_DOC < 1 || SEL_DOC > 2) SEL_DOC = kb_doc() == 2 ? 2 : 1;
  int doc = SEL_DOC;
  bool follow = pinned && kb_doc() == doc;
  int np = kb_npages(doc);
  card(20, y, w - 40, 128, L(TX_kb_document));
  float bw = fminf(200, (w - 92) / 3);
  for (int k = 1; k <= 3; k++) {
    BtnOpt o; o.primary = doc == k; o.size = 18; o.id = hid("kbd", k); o.disabled = k == 3;
    if (k == 3) o.tip = "MSFS: chart images are not available";
    button(38 + (k - 1) * (bw + 8), y + 52, bw, 44, doc_name(k), [](const Hit &h, float, float) { SEL_DOC = h.a; PREV_PAGE = 1; }, k, 0, o);
  }
  if (!have) text(38, y + 116, fit(L(TX_kb_no_ofp), 16, false, w - 80), 16, false, TL, C.text2);
  else {
    text(w - 38, y + 26, fmt("%s  %s \xE2\x86\x92 %s", SB.callsign, SB.orig, SB.dest), 19, true, TR, C.text);
    text(38, y + 116, fmt(L(TX_kb_page), np < PREV_PAGE ? np : PREV_PAGE, np), 16, false, TL, C.text3);
  }
  y += 144;
  bool wide = w >= 900;
  float pvw = wide ? fminf(420, (w - 60) * 0.45f) : fminf(w - 40, 420);
  float k = (pvw - 36) / KB_PW, pvh = KB_PH * k + 120, px = 20;
  card(px, y, pvw, pvh, L(TX_kb_preview));
  if (PREV_PAGE > (np > 1 ? np : 1)) PREV_PAGE = np > 1 ? np : 1;
  if (PREV_PAGE < 1) PREV_PAGE = 1;
  if (follow) PREV_PAGE = kb_page();
  shadow(px + 18, y + 48, KB_PW * k, KB_PH * k, 0, 1);
  if (have) draw_sheet(px + 18, y + 48, k, doc, PREV_PAGE, false, false);
  else { rect(px + 18, y + 48, KB_PW * k, KB_PH * k, PAPER); icon(IC_simbrief, px + pvw / 2 - 40, y + 48 + KB_PH * k / 2 - 40, 80); }
  float ny = y + 48 + KB_PH * k + 14;
  { BtnOpt o; o.glyph = GL_chev_left; o.gs = 22; o.disabled = PREV_PAGE <= 1; o.id = hid("kbp");
    button(px + 18, ny, 64, 44, "", [](const Hit &h, float, float) { if (h.a) kb_turn(-1); else PREV_PAGE--; }, follow, 0, o); }
  { BtnOpt o; o.glyph = GL_chev_right; o.gs = 22; o.disabled = PREV_PAGE >= np; o.id = hid("kbn");
    button(px + pvw - 82, ny, 64, 44, "", [](const Hit &h, float, float) { if (h.a) kb_turn(1); else PREV_PAGE++; }, follow, 0, o); }
  text(px + pvw / 2, ny + 22, fmt(L(TX_kb_page), np > 0 ? PREV_PAGE : 0, np), 19, true, TC, C.text);
  // holder
  float hx = wide ? px + pvw + 20 : 20, hy = wide ? y : y + pvh + 16, hw = wide ? w - 60 - pvw : w - 40;
  bool ok = kb_holder_ok();
  static Lines LL;
  wrap(ok ? L(TX_kb_hint) : L(TX_kb_no_holder), 17, false, hw - 36, LL);
  float hh = 230 + LL.n * 22.f;
  card(hx, hy, hw, hh, L(TX_kb_holder));
  double t0, t1; int pn;
  bool printing = kb_printing(t0, t1, pn);
  const char *st;
  if (printing) { int cur = 1 + (int)floor((UI_now - t0) / 0.35); st = fmt(L(TX_kb_printing), cur < pn ? cur : pn, pn); }
  else if (pinned) st = fmt(L(TX_kb_pinned), doc_name(kb_doc()), kb_page(), kb_npages(kb_doc()));
  else st = L(TX_kb_empty);
  glyph(pinned ? GL_check : GL_info, hx + 18, hy + 56, 26, pinned ? C.green : C.text3);
  text(hx + 54, hy + 69, fit(st, 19, true, hw - 72), 19, true, TL, C.text);
  if (printing) {
    float f = (float)((UI_now - t0) / (t1 - t0));
    rrect(hx + 18, hy + 96, hw - 36, 8, 4, C.line); rrect(hx + 18, hy + 96, fmaxf(8, (hw - 36) * fminf(1, f)), 8, 4, C.accent);
    dirty();
  }
  float by = hy + 118, b2 = (hw - 36 - 12) / 2;
  bool can = ok && np > 0 && have;
  { BtnOpt o; o.primary = true; o.glyph = GL_download; o.gs = 20; o.disabled = !can || printing; o.id = hid("kbpin");
    button(hx + 18, by, b2, 46, L(TX_kb_pin), [](const Hit &h, float, float) { kb_print(h.a, PREV_PAGE); }, doc, 0, o); }
  { BtnOpt o; o.glyph = GL_close; o.gs = 20; o.disabled = !pinned; o.id = hid("kbun");
    button(hx + 30 + b2, by, b2, 46, L(TX_kb_unpin), [](const Hit &, float, float) { kb_unpin(); }, 0, 0, o); }
  if (!have) {
    BtnOpt o; o.id = hid("kbget");
    button(hx + 18, by + 56, hw - 36, 44, L(TX_kb_get), [](const Hit &, float, float) { if (sb_id()[0]) sb_request(); win_open(A_SIMBRIEF); }, 0, 0, o);
  }
  for (int n = 0; n < LL.n; n++) text(hx + 18, hy + hh - 24 - (LL.n - 1 - n) * 22, LL.s[n], 17, false, TL, ok ? C.text2 : C.amber);
  return fmaxf(y + pvh, hy + hh) + 24;
}
void app_kneeboard(float w, float h, int) { body(9, w, h, 0, kb_body); }

}  // namespace efbg
}  // namespace t154
