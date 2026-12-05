// Tu-154M native GFX: main_panel/tcas (tcas.lua tree): so72_panel code text {23,1046}, tcas_logic -> tcas_draw targets
// on both gauges, tcas_gau x2 ({11,11,482,530} left, {518,11,482,530} right: scales, flags, VSI needle, FL text,
// brightness). State: avx::tcas_screen() (AVX) + datarefs.
#include "screens.h"
#include "widgets.h"
#include "../sys/avx/avx_screens.h"

namespace t154 {
namespace scr_tcas {

static int non_intr, prox_trf, ta_trf, ra_trf, blu_dn, yel_dn, red_dn, blu_up, yel_up, red_up;
static int scale_img, needle_img, scale_40, scale_15, scale_10, scale_5, scale_3, mc_img, stby_img, fail_img, ta_img, test_img,
    range_img[5], above_img, below_img, vsi_img, sc_climb, sc_climb10, sc_desc, sc_desc10, sc_maint;
static int verdana, digital7;
static g::Ref range_set, xpdr_mode, vvi_fail, cas_fail;

static void init() {
  const char *M = "main_panel/tcas/tcas_marks.png";
  auto mk = [&](float x, float y, float w, float h) { return g::image_part(g::image(M), x, y, w, h); };
  non_intr = mk(333, 493, 18, 18); prox_trf = mk(358, 493, 18, 18); ta_trf = mk(384, 493, 18, 18); ra_trf = mk(407, 493, 18, 18);
  blu_dn = mk(433, 493, 9, 18); yel_dn = mk(445, 493, 9, 18); red_dn = mk(457, 493, 9, 18);
  blu_up = mk(470, 493, 9, 18); yel_up = mk(482, 493, 9, 18); red_up = mk(494, 493, 9, 18);
  scale_40 = mk(35, 391, 38, 38); scale_15 = mk(18, 377, 72, 72); scale_10 = mk(123, 343, 102, 102); scale_5 = mk(276, 256, 194, 194);
  scale_3 = mk(18, 48, 268, 174); mc_img = mk(0, 488, 53, 24); stby_img = mk(10, 322, 100, 49); fail_img = mk(8, 275, 110, 46);
  ta_img = mk(144, 275, 83, 46); test_img = mk(64, 488, 78, 24);
  range_img[4] = mk(372, 227, 112, 24); range_img[3] = mk(372, 90, 112, 24); range_img[2] = mk(372, 126, 112, 24);
  range_img[1] = mk(372, 160, 112, 24); range_img[0] = mk(372, 196, 112, 24);
  above_img = mk(372, 56, 113, 22); below_img = mk(371, 25, 115, 22); vsi_img = mk(252, 488, 52, 24);
  scale_img = g::image_part(g::image("main_panel/tcas/tcas_scale.png"), 14, 47, 482, 482);
  needle_img = g::image_part(g::image("main_panel/tcas/tcas_scale.png"), 2, 0, 346, 37);
  sc_climb = g::image_part(g::image("main_panel/tcas/tcas_scale_climb.png"), 14, 47, 482, 482);
  sc_climb10 = g::image_part(g::image("main_panel/tcas/tcas_scale_climb_10.png"), 14, 47, 482, 482);
  sc_desc = g::image_part(g::image("main_panel/tcas/tcas_scale_descend.png"), 14, 47, 482, 482);
  sc_desc10 = g::image_part(g::image("main_panel/tcas/tcas_scale_descend_10.png"), 14, 47, 482, 482);
  sc_maint = g::image_part(g::image("main_panel/tcas/tcas_scale_maintain_lvl.png"), 14, 47, 482, 482);
  verdana = g::font("efb_win/fonts/Inter.ttf");
  digital7 = g::font("t154_seg7.ttf");
  range_set.bind("tu154b2/custom/tcas/range_set");
  xpdr_mode.bind("tu154b2/custom/tcas/xpdr_int_mode");
  vvi_fail.bind("sim/operation/failures/rel_ss_vvi");
  cas_fail.bind("tu154b2/custom/tcas/tcas_fail");
}

// tcas_draw.lua (482 x 530 component)
static void targets(const avx::TcasScreen &S) {
  double xm = xpdr_mode.v();
  if (!(xm > 5 || xm == 4)) return;
  int rs = (int)range_set.v();
  double rc = rs == 1 ? 0.6 : rs == 2 ? 0.3 : rs == 3 ? 0.2 : rs == 4 ? 0.09 : 1;
  for (int i = 1; i < 20; i++) {   // Lua 2..20
    const avx::TcasTarget &t = S.targets[i];
    double mark = t.mark;
    if (mark == -1) continue;
    int img = mark == 1 ? prox_trf : mark == 2 ? ta_trf : mark > 2 ? ra_trf : non_intr;
    float x = (float)(t.x * 0.042 * rc + 230.5), y = (float)(t.y * 0.042 * rc + 187.5);
    if (!(x > 30 && x < 482 - 30 && y > 70 && y < 530 - 50)) continue;
    g::tex(img, x, y, 26, 26);
    float above = t.z > 0 ? 1.f : t.z < 0 ? -1.f : 0.f;
    g::Col c = mark < 2 ? g::WHITE : mark == 2 ? g::rgba(1, 1, 0) : g::rgba(1, 0, 0);
    int dn = mark < 2 ? blu_dn : mark == 2 ? yel_dn : red_dn, up = mark < 2 ? blu_up : mark == 2 ? yel_up : red_up;
    g::text(verdana, x - 10, y + above * 27 + 2, t.text, 20, c);
    if (t.rate == -1) g::tex(dn, x + 24, y, 18, 26);
    else if (t.rate == 1) g::tex(up, x + 24, y, 18, 26);
  }
}

// tcas_gau.lua components
static void gau(const avx::TcasGauge &G) {
  int ms = G.mode_show, rs = G.range_show, ra = G.ra_mode;
  bool pw = G.tcas_power, nta = G.ta_select < 1, cf = cas_fail.v() != 0;
  bool scl = ms > 2 && pw && nta;
  if (scl && rs == 4) g::tex(scale_40, 222, 182, 38, 38);
  if (scl && rs == 3) g::tex(scale_15, 205, 165, 72, 72);
  if (((ms > 2 && rs == 2) || ms == -1) && pw && nta) g::tex(scale_10, 191, 151, 102, 102);
  if (scl && rs == 1) g::tex(scale_5, 144, 105, 194, 194);
  if (scl && rs == 0) g::tex(scale_3, 106, 182, 268, 174);
  if ((ms <= 2 && ms != -1) || !nta) g::tex(mc_img, 213, 320, 53, 22);
  g::tex(scale_img, 0, 60, 482, 482);
  if (pw && (ra == 1 || ra == 2)) g::tex(sc_climb, 0, 60, 482, 482);
  if (pw && (ra == 3 || ra == 4)) g::tex(sc_climb10, 0, 60, 482, 482);
  if (pw && (ra == 6 || ra == 7)) g::tex(sc_desc, 0, 60, 482, 482);
  if (pw && (ra == 8 || ra == 9)) g::tex(sc_desc10, 0, 60, 482, 482);
  if (pw && ra == 13) g::tex(sc_maint, 0, 60, 482, 482);
  if (vvi_fail.v() > 0) g::tex(vsi_img, 360, 95, 54, 26);
  if (scl && rs >= 0 && rs <= 4) g::tex(range_img[rs], 350, 450, 114, 26);
  if (ms >= 0 && ms <= 2 && pw && nta && !cf) g::tex(stby_img, 30, 95, 110, 48);
  if (ms >= 0 && cf) g::tex(fail_img, 50, 95, 112, 48);
  if (ms == 3 && pw && nta) g::tex(ta_img, 50, 95, 85, 48);
  if (ms == -1 && pw) g::tex(test_img, 53, 95, 80, 24);
  if (G.level == 1 && pw && nta && !cf) g::tex(above_img, 30, 455, 117, 24);
  if (G.level == -1 && pw && nta && ms > -1 && !cf) g::tex(below_img, 30, 455, 117, 24);
  w::needle(needle_img, (float)G.vvi_ang_act, 68, 97, 346, 346);
  g::text(digital7, 10, 154, G.fl_text, 15, g::rgba(0.2f, 0.8f, 0.86f), g::LEFT, true);   // tcas_text
  g::rect(0, 0, 482, 530, g::rgba(0, 0, 0, (float)(1 - G.brightness)));
}

static void draw() {
  const avx::TcasScreen &S = avx::tcas_screen();
  if (S.so72_code_pwr) {   // so72_panel text_draw {20,41} inside {23,1046}
    g::text(digital7, 23 + 20, 1046 + 41, S.so72_code_show, 102, g::rgba(1, 0.3f, 0.2f));
  }
  static const float X[2] = {11, 518};
  for (int i = 0; i < 2; i++) { g::save(); g::translate(X[i], 11); targets(S); g::restore(); }
  for (int i = 0; i < 2; i++) { g::save(); g::translate(X[i], 11); gau(S.gau[i]); g::restore(); }
}

T154_SCREEN(tcas, scr::PANEL, 120, init, draw)

}  // namespace scr_tcas
}  // namespace t154
