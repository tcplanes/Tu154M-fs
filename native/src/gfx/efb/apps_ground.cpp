#include <cmath>
#include <initializer_list>
#include "apps.h"
#include "../../sys/misc/covers.h"

namespace t154 {
namespace efbg {

#define SLD(i) ((::t154::D)(-100 - (i)))
static const char *const SLIDER_DR = "sim/cockpit2/switches/custom_slider_on";
static int sld_k(::t154::D id) { return -100 - (int)(int16_t)id; }
static double dg(::t154::D id) { int k = sld_k(id); return (k >= 0 && k < 16) ? ::t154::sim(SLIDER_DR, k) : get(id); }
static void ds(::t154::D id, double v) {
  int k = sld_k(id);
  if (k >= 0 && k < 16) {
    ::t154::efb::door_slider_set(k, v);
    if (k < 2 && v > 0) set(k ? ::t154::D_simc_anim_cockpit_window_right_slide : ::t154::D_simc_anim_cockpit_window_left_slide, 1);
  } else set(id, v);
}
#define ANIM(n) EDR("tu154b2/custom/anim/" n)
#define GND(n) EDR("sim/custom/t154gnd/" n)
#define TEFB(n) EDR("sim/custom/t154_efb/" n)

static const D NOD = (D)-1;
static int LADDER_POP = 0;
static bool ladder_on(int k) {
  if (k == 1) return get(ANIM("ladder_1_call")) > 0 || get(GND("ladd1_call")) > 0 || get(GND("stremya1_call")) > 0;
  return get(ANIM("ladder_2_call")) > 0 || get(GND("ladd2_call")) > 0 || get(GND("autoladd_call")) > 0 || get(GND("stremya2_call")) > 0;
}
struct Svc { int tx; int glyph; float x, y, lx, ly; D id; int ladder; bool deice, push; };
static Svc SVC[17];
static bool svc_ok = false;
static void svc_init() {
  if (svc_ok) return;
  svc_ok = true;
  Svc s[17] = {
    {TX_gs_win_l, GL_g_window, -1.4f, 3.2f, -6.5f, 1.5f, SLD(0), 0, false, false}, {TX_gs_win_r, GL_g_window, 1.4f, 3.2f, 6.5f, 1.5f, SLD(1), 0, false, false},
    {TX_gs_covers, GL_g_cover, 0, 0.6f, 0, -3.2f, ANIM("sensors_caps"), 0, false, false}, {TX_gs_pushback, GL_g_tug, 0, -0.5f, -6, -3.2f, NOD, 0, false, true},
    {TX_gs_gpu, GL_g_plug, 1.9f, 6.5f, 7, 6.0f, ANIM("gpu_present"), 0, false, false}, {TX_gs_door1, GL_g_door, -1.9f, 8.2f, -7.2f, 7.0f, SLD(4), 0, false, false},
    {TX_gs_ladder1, GL_g_stairs, -1.9f, 9.6f, -7.2f, 10.6f, NOD, 1, false, false}, {TX_gs_cargo1, GL_g_cargo, 1.9f, 12.0f, 7.2f, 10.5f, SLD(2), 0, false, false},
    {TX_gs_galley, GL_g_door, 1.9f, 16.0f, 7.2f, 14.5f, SLD(6), 0, false, false}, {TX_gs_catering, GL_g_food, 1.9f, 17.2f, 7.2f, 18.3f, ANIM("catering_call"), 0, false, false},
    {TX_gs_door2, GL_g_door, -1.9f, 17.0f, -7.2f, 15.0f, SLD(5), 0, false, false}, {TX_gs_ladder2, GL_g_stairs, -1.9f, 18.2f, -7.2f, 18.6f, NOD, 2, false, false},
    {TX_gs_tanker, GL_g_fuel, 8, 27.5f, 13.5f, 24.5f, ANIM("fuel_tanker_call"), 0, false, false}, {TX_gs_blocks, GL_g_chock, -5.5f, 27.5f, -13.5f, 24.5f, ANIM("gear_blocks"), 0, false, false},
    {TX_gs_cargo2, GL_g_cargo, 1.9f, 31.0f, 7.2f, 32.5f, SLD(3), 0, false, false}, {TX_gs_eng_covers, GL_g_engine, -2.9f, 39.0f, -8.0f, 39.5f, ANIM("engine_caps"), 0, false, false},
    {TX_gs_deice, GL_g_snow, 2.9f, 39.0f, 8.0f, 39.5f, NOD, 0, true, false}};
  for (int k = 0; k < 17; k++) SVC[k] = s[k];
}
static bool svc_on(const Svc &s) {
  if (s.id != NOD) return dg(s.id) > 0.5;
  if (s.ladder) return ladder_on(s.ladder);
  if (s.deice) return get(GND("ai_started")) > 0 || get(GND("ai_fluid_timeout_set")) > 0;
  return false;
}
static void svc_tap(const Svc &s) {
  if (s.ladder) LADDER_POP = LADDER_POP == s.ladder ? 0 : s.ladder;
  else if (s.deice) set_tab(A_GROUND - 1, 2);
  else if (s.push) toast(L(TX_app_ground), L(TX_gs_push_missing), GL_warn);
  else ds(s.id, svc_on(s) ? 0 : 1);
  dirty();
}
static void svc_hit(const Hit &h, float, float) { svc_tap(SVC[h.a]); }

static int p6_saved, p7_saved;
static const char *ladder_cmd_name = nullptr;
static void ladder_cmd(int door, const char *cmd) {
  p6_saved = (int)get(TEFB("popup_6")); p7_saved = (int)get(TEFB("popup_7"));
  set(TEFB("popup_6"), door == 1 ? 1 : 0); set(TEFB("popup_7"), door == 2 ? 1 : 0);
  ladder_cmd_name = cmd;
  later(0.15, []() { if (ladder_cmd_name) cmd_once(ladder_cmd_name); });
  later(0.45, []() { set(TEFB("popup_6"), p6_saved); set(TEFB("popup_7"), p7_saved); });
}
static void preset(int kind) { ground_preset(kind); }
static void draw_plane(float cx, float top, float k) {
  float q[24];
  auto P = [&](std::initializer_list<float> pts) { int n = 0; for (auto it = pts.begin(); it != pts.end(); it += 2) { q[2 * n] = cx + it[0] * k; q[2 * n + 1] = top + it[1] * k; n++; } return n; };
  Col wing = rgba(0.80f, 0.82f, 0.86f), bodyc = rgba(0.97f, 0.97f, 0.98f), edge = rgba(0.55f, 0.57f, 0.62f);
  int n;
  n = P({-1.9f + 0.6f, 20.6f, -18.1f, 32.1f, -18.1f, 33.9f, -1.3f, 28.6f}); poly(q, n, rgba(0, 0, 0, 0.10f));
  n = P({1.9f + 0.6f, 20.6f, 19.3f, 32.1f, 19.3f, 33.9f, 2.5f, 28.6f}); poly(q, n, rgba(0, 0, 0, 0.10f));
  n = P({-1.9f, 19.5f, -18.7f, 31.2f, -18.7f, 33.2f, -1.9f, 28.0f}); poly(q, n, wing);
  n = P({1.9f, 19.5f, 18.7f, 31.2f, 18.7f, 33.2f, 1.9f, 28.0f}); poly(q, n, wing);
  n = P({-0.6f, 41.0f, -6.7f, 46.0f, -6.7f, 47.4f, -0.6f, 45.6f}); poly(q, n, wing);
  n = P({0.6f, 41.0f, 6.7f, 46.0f, 6.7f, 47.4f, 0.6f, 45.6f}); poly(q, n, wing);
  line(cx - 4 * k, top + 29.6f * k, cx - 15 * k, top + 33.0f * k, 1, edge); line(cx + 4 * k, top + 29.6f * k, cx + 15 * k, top + 33.0f * k, 1, edge);
  n = P({0, 0, 0.9f, 0.4f, 1.5f, 1.4f, 1.85f, 3.0f, 1.9f, 5.5f, -1.9f, 5.5f, -1.85f, 3.0f, -1.5f, 1.4f, -0.9f, 0.4f}); poly(q, n, bodyc);
  rect(cx - 1.9f * k, top + 5.5f * k, 3.8f * k, 31 * k, bodyc);
  n = P({-1.9f, 36.5f, 1.9f, 36.5f, 1.3f, 44.5f, 0.5f, 47.6f, -0.5f, 47.6f, -1.3f, 44.5f}); poly(q, n, bodyc);
  rrect(cx - 3.7f * k, top + 36.2f * k, 1.6f * k, 7.6f * k, 0.7f * k, rgba(0.86f, 0.87f, 0.90f));
  rrect(cx + 2.1f * k, top + 36.2f * k, 1.6f * k, 7.6f * k, 0.7f * k, rgba(0.86f, 0.87f, 0.90f));
  rrect(cx - 0.7f * k, top + 37.0f * k, 1.4f * k, 3.0f * k, 0.6f * k, rgba(0.75f, 0.77f, 0.81f));
  rect(cx - 0.18f * k, top + 6 * k, 0.36f * k, 30 * k, rgba(0.15f, 0.30f, 0.60f, 0.35f));
  n = P({-1.2f, 1.5f, 1.2f, 1.5f, 1.6f, 2.6f, -1.6f, 2.6f}); poly(q, n, rgba(0.18f, 0.22f, 0.30f));
}
struct GRow { int tx; D id; int ladder; };
static void ground_row(float x, float y, float w, const GRow &it) {
  bool on = it.id != NOD ? dg(it.id) > 0.5 : ladder_on(it.ladder);
  rect(x, y + 50, w, 1, C.line2);
  led(x + 14, y + 25, on);
  text(x + 34, y + 25, fit(L((Tx)it.tx), 20, false, w - 130), 20, false, TL, C.text);
  if (it.id != NOD) {
    Hit &h = hit(x + w - 66, y + 5, 62, 40);
    toggle(x + w - 60, y + 13, on, nullptr);
    h.a = (int)it.id; h.b = on;
    h.fn = [](const Hit &h, float, float) { ds((D)h.a, h.b ? 0 : 1); };
  } else {
    BtnOpt o; o.size = 18; o.id = hid("lad", it.ladder);
    button(x + w - 110, y + 6, 110, 38, L(TX_gs_choose), [](const Hit &h, float, float) { LADDER_POP = LADDER_POP == h.a ? 0 : h.a; }, it.ladder, 0, o);
  }
}
static float ground_main(float w) {
  svc_init();
  float y = 14;
  bool wide = w >= 980;
  float hh = 150;
  card(20, y, w - 40, hh, nullptr);
  static int liv = 0;
  if (!liv) liv = g::image("tu154_icon11.png", g::XP);
  int tw, th; float iw = 0;
  if (liv && g::tex_size(liv, tw, th) && th > 0) {
    float ih = hh - 20;
    iw = fminf(floorf(ih * tw / th), floorf((w - 40) * 0.45f));
    ih = floorf(iw * th / tw);
    rrect(30, y + (hh - ih) / 2, iw, ih, 6, rgba(0.92f, 0.93f, 0.95f));
    tex(liv, 30, y + (hh - ih) / 2, iw, ih);
  } else if (liv) tex(liv, 0, 0, 1, 1, rgba(0, 0, 0, 0));
  float tx = 30 + iw + 18;
  text(tx, y + 32, "Tu-154M", 26, true, TL, C.text);
  text(tx, y + 62, fit(fmt("%s: %s", L(TX_gs_livery), L(TX_gs_livery_default)), 18, false, w - tx - 40), 18, false, TL, C.text2);
  int n_on = 0, open_doors = 0;
  for (auto &s : SVC) if (svc_on(s)) n_on++;
  for (D d : {SLD(0), SLD(1), SLD(2), SLD(3), SLD(4), SLD(5), SLD(6)}) if (dg(d) > 0.5) open_doors++;
  struct { const char *s; Col c; } ch[5];
  int nc = 0;
  {
    int hold = open_doors;
    for (D a : {ANIM("gear_blocks"), ANIM("gpu_present"), ANIM("fuel_tanker_call"), ANIM("catering_call"), ANIM("sensors_caps"), ANIM("engine_caps")})
      if (get(a) > 0.5) hold++;
    if (ladder_on(1)) hold++;
    if (ladder_on(2)) hold++;
    if (hold == 0) ch[nc++] = {L(TX_gs_p_depart), C.green};
    else ch[nc++] = {fmt("%s: %d", (lang() == 0 ? "Не готов к буксировке" : lang() == 2 ? "Niegotowy do wypychania" : "Not ready for pushback"), hold), C.amber};
  }
  ch[nc++] = {fmt("%s: %d", L(TX_gs_c_active), n_on), C.accent};
  ch[nc++] = {fmt("%s: %d", L(TX_gs_c_doors), open_doors), open_doors > 0 ? C.amber : C.green};
  if (get(ANIM("gear_blocks")) > 0.5) ch[nc++] = {L(TX_gs_blocks), C.amber};
  if (get(EDR("sim/custom/start_smooth_loading")) == 1) ch[nc++] = {L(TX_ld_boarding_run), C.accent};
  float cxp = tx;
  for (int k = 0; k < nc; k++) {
    float cw = measure(ch[k].s, 16, true) + 24;
    if (cxp + cw > w - 30) break;
    rrect(cxp, y + 92, cw, 32, 16, alpha(ch[k].c, 0.14f));
    text(cxp + 12, y + 108, ch[k].s, 16, true, TL, ch[k].c);
    cxp += cw + 8;
  }
  y += hh + 14;
  float dw = wide ? floorf((w - 60) * 0.62f) : w - 40, dh = floorf(fminf(dw * 1.05f, 700));
  card(20, y, dw, dh, L(TX_gs_diagram));
  float k = fminf((dw - 40) / 36, (dh - 90) / 52), cx = 20 + dw / 2, top = y + 60 + 3.5f * k;
  draw_plane(cx, top, k);
  float pls = 0.5f + 0.5f * (float)sin(UI_now * 4);
  for (int si = 0; si < 17; si++) {
    const Svc &s = SVC[si];
    if (s.push) continue;
    bool on = svc_on(s);
    float px = cx + s.x * k, py = top + s.y * k, lx = cx + s.lx * k, ly = top + s.ly * k;
    Col col = on ? C.green : rgba(0.45f, 0.47f, 0.52f);
    line(px, py, lx, ly, 1.5f, alpha(col, 0.6f));
    circle(px, py, 3.5f, col);
    float r = fmaxf(16, fminf(24, k * 0.9f));
    if (on) circle(lx, ly, r + 3 + 3 * pls, alpha(col, 0.18f));
    circle(lx, ly, r, on ? col : C.panel);
    ring(lx, ly, r, 2, col);
    glyph(s.glyph, lx - r * 0.62f, ly - r * 0.62f, r * 1.24f, on ? C.white : col);
    static char tipbuf[17][96];
    const char *tp = L((Tx)s.tx);
    if (on) { snprintf(tipbuf[si], sizeof tipbuf[si], "%s  \xC2\xB7  %s", L((Tx)s.tx), L(TX_on)); tp = tipbuf[si]; }
    hit(lx - r - 6, ly - r - 6, 2 * r + 12, 2 * r + 12, svc_hit, si).tip = tp;
  }
  text(20 + dw / 2, y + dh - 18, L(TX_gs_tap_hint), 15, false, TC, C.text3);
  float px0 = wide ? 40 + dw : 20, py0 = wide ? y : y + dh + 16, pwid = wide ? w - 60 - dw : w - 40;
  static const int PT[4] = {TX_gs_p_arrive, TX_gs_p_turn, TX_gs_p_depart, TX_gs_p_night};
  static const int PG[4] = {GL_g_chock, GL_g_food, GL_check, GL_moon};
  card(px0, py0, pwid, 70 + 4 * 62.f, L(TX_gs_presets));
  for (int n = 0; n < 4; n++) {
    BtnOpt o; o.glyph = PG[n]; o.gs = 26; o.id = hid("gp", n); o.primary = n == 2;
    button(px0 + 18, py0 + 52 + n * 62, pwid - 36, 52, L((Tx)PT[n]), [](const Hit &h, float, float) { preset(h.a); }, n, 0, o);
  }
  float py1 = py0 + 70 + 4 * 62 + 14;
  card(px0, py1, pwid, 150, L(TX_gs_more));
  { BtnOpt o; o.size = 17; o.id = hid("grv");
    button(px0 + 18, py1 + 52, (pwid - 46) / 2, 40, L(TX_gs_reset_vo), [](const Hit &, float, float) { D d = EDR("tu154b2/custom/sound/reset_crew"); set(d, 1 - get(d)); }, 0, 0, o); }
  { BtnOpt o; o.size = 17; o.id = hid("gsv");
    button(px0 + 28 + (pwid - 46) / 2, py1 + 52, (pwid - 46) / 2, 40, L(TX_gs_service), [](const Hit &, float, float) { D d = EDR("tu154b2/custom/panels/show_fail_panel"); set(d, 1 - get(d)); }, 0, 0, o); }
  { BtnOpt o; o.disabled = get(EDR("sim/custom/payload/remove_all_gnd")) < 1; o.id = hid("gra");
    button(px0 + 18, py1 + 98, pwid - 36, 40, L(TX_gs_remove_all), [](const Hit &, float, float) { cmd_once("t154_efb/x/gnd_remove_all"); }, 0, 0, o); }
  float py2 = py1 + 150 + 14;
  if (get(EDR("sim/custom/start_smooth_loading")) == 1) {
    card(px0, py2, pwid, 150, L(TX_ld_boarding_run));
    const char *bl[3] = {L(TX_sb_pax), L(TX_ld_cargo), L(TX_ld_tab_fuel)};
    double bv[3] = {get(EDR("sim/custom/pax_req")), get(EDR("sim/custom/cargo_req")), get(EDR("sim/custom/fuel_req"))};
    for (int n = 0; n < 3; n++) {
      float by = py2 + 50 + n * 32;
      text(px0 + 18, by + 10, fit(bl[n], 16, false, 110), 16, false, TL, C.text2);
      float fr = (float)fmax(0, fmin(1, bv[n] / 100));
      rrect(px0 + 140, by + 4, pwid - 160, 12, 6, C.line); rrect(px0 + 140, by + 4, (pwid - 160) * fr, 12, 6, C.accent);
    }
    py2 += 164;
  }
  float y3 = fmaxf(y + dh, py2) + 16;
  GRow list[15] = {{TX_gs_win_l, SLD(0), 0}, {TX_gs_door1, SLD(4), 0}, {TX_gs_ladder1, NOD, 1}, {TX_gs_door2, SLD(5), 0}, {TX_gs_ladder2, NOD, 2},
                   {TX_gs_covers, ANIM("sensors_caps"), 0}, {TX_gs_blocks, ANIM("gear_blocks"), 0}, {TX_gs_eng_covers, ANIM("engine_caps"), 0},
                   {TX_gs_win_r, SLD(1), 0}, {TX_gs_gpu, ANIM("gpu_present"), 0}, {TX_gs_tanker, ANIM("fuel_tanker_call"), 0},
                   {TX_gs_catering, ANIM("catering_call"), 0}, {TX_gs_cargo1, SLD(2), 0}, {TX_gs_galley, SLD(6), 0}, {TX_gs_cargo2, SLD(3), 0}};
  int colsn = wide ? 2 : 1, rows = (15 + colsn - 1) / colsn;
  float cw = (w - 40 - (colsn - 1) * 20) / colsn;
  card(20, y3, w - 40, 60 + rows * 52.f, L(TX_gs_all));
  for (int n = 0; n < 15; n++) { int c = n / rows, r = n % rows; ground_row(20 + 18 + c * (cw + 20), y3 + 44 + r * 52, cw - 36, list[n]); }
  float yend = y3 + 60 + rows * 52 + 20;
  if (LADDER_POP > 0) {
    int d = LADDER_POP;
    struct Opt { int tx; D st; int kind; } opts[4];
    int no = 0;
    opts[no++] = {TX_gs_airstair, d == 1 ? ANIM("ladder_1_call") : ANIM("ladder_2_call"), 0};
    opts[no++] = {TX_gs_ladder, d == 1 ? GND("ladd1_call") : GND("ladd2_call"), 1};
    if (d == 2 && get(EDR("sim/custom/t154cfg/hide_autoladder")) == 0) opts[no++] = {TX_gs_autoladder, GND("autoladd_call"), 2};
    opts[no++] = {TX_gs_stepladder, d == 1 ? GND("stremya1_call") : GND("stremya2_call"), 3};
    float pw = 400, ph = 70 + no * 56.f;
    const Svc &sv = SVC[d == 1 ? 6 : 11];
    float ppx = fmaxf(30, fminf(w - pw - 30, cx + sv.lx * k + 40)), ppy = top + sv.ly * k - 20;
    shadow(ppx, ppy, pw, ph, 8, 2); rrect(ppx, ppy, pw, ph, 8, C.panel); rframe(ppx, ppy, pw, ph, 8, C.line, 1);
    block(ppx, ppy, pw, ph);
    text(ppx + 18, ppy + 28, L(d == 1 ? TX_gs_ladder1 : TX_gs_ladder2), 20, true, TL, C.text);
    { BtnOpt o; o.glyph = GL_close; o.gs = 20; o.bg = &C.panel; button(ppx + pw - 50, ppy + 6, 44, 44, "", [](const Hit &, float, float) { LADDER_POP = 0; }, 0, 0, o); }
    for (int n = 0; n < no; n++) {
      float oy = ppy + 56 + n * 56;
      led(ppx + 30, oy + 26, get(opts[n].st) > 0);
      text(ppx + 50, oy + 26, L((Tx)opts[n].tx), 20, false, TL, C.text);
      BtnOpt o; o.size = 18; o.id = hid("lo", n);
      button(ppx + pw - 130, oy + 6, 112, 40, L(TX_gs_call), [](const Hit &h, float, float) {
        int d = h.b;
        switch (h.a) {
          case 0: { D id = d == 1 ? ANIM("ladder_1_call") : ANIM("ladder_2_call"); set(id, 1 - get(id)); break; }
          case 1: ladder_cmd(d, "t154gnd/call_lestnica"); break;
          case 2: ladder_cmd(2, "t154gnd/call_autolest"); break;
          default: ladder_cmd(d, "t154gnd/call_stremyanka"); break;
        }
      }, opts[n].kind, d, o);
    }
  }
  return yend;
}
static float ground_deice(float w) {
  float cw = fminf(w - 40, 900), x = (w - cw) / 2, y = 16;
  bool can = get(ANIM("gear_blocks")) < 0.5 && sim("sim/flightmodel2/position/groundspeed") < 0.5 && sim("sim/flightmodel/failures/onground_all") == 1;
  bool running = get(GND("ai_started")) > 0;
  card(x, y, cw, 200, L(TX_di_fluid));
  static const char *TYPES[5] = {"I", "II", "III", "IV", "I+IV"};
  int sel = (int)get(GND("ai_fluid_type"));
  float bw = (cw - 36 - 4 * 10) / 5;
  for (int k = 0; k < 5; k++) {
    bool on = sel == k;
    BtnOpt o; o.bg = on ? &C.accent : &C.btn; o.fg = on ? &C.white : &C.text; o.id = hid("dft", k); o.disabled = running;
    button(x + 18 + k * (bw + 10), y + 56, bw, 110, fmt("%s %s", L(TX_di_type), TYPES[k]), [](const Hit &h, float, float) {
      if (get(GND("ai_started")) <= 0) set(GND("ai_fluid_type"), h.a);
    }, k, 0, o);
  }
  card(x, y + 216, cw, 200, L(TX_di_status));
  int was = (int)get(GND("ai_fluid_type_was"));
  row(x + 18, y + 268, cw - 36, L(TX_di_treat), running ? fnum(get(GND("ai_time")) / 60, 1) : "\xE2\x80\x94", L(TX_min));
  row(x + 18, y + 312, cw - 36, L(TX_di_holdover), was > 0 ? fnum(get(GND("ai_fluid_timeout_set")) / 60) : "\xE2\x80\x94", L(TX_min));
  row(x + 18, y + 356, cw - 36, L(TX_di_complete),
      was > 0 ? fmt("%02d:%02dZ  (%s %s)", (int)get(GND("ai_started_h")), (int)get(GND("ai_started_m")), L(TX_di_type), (was >= 1 && was <= 5) ? TYPES[was - 1] : "?") : "\xE2\x80\x94",
      "", nullptr, true);
  if (!can) {
    rrect(x, y + 432, cw, 56, 6, C.warn_bg); glyph(GL_warn, x + 14, y + 444, 30, C.amber);
    text(x + 56, y + 460, fit(L(TX_di_cannot), 18, false, cw - 80), 18, false, TL, C.text);
  }
  { BtnOpt o; o.primary = true; o.disabled = !can || running; o.id = hid("dis");
    button(x, y + 500, cw, 56, running ? L(TX_di_running) : L(TX_di_start), [](const Hit &, float, float) { set(GND("ai_started"), 1); }, 0, 0, o); }
  { BtnOpt o; o.id = hid("dib"); button(x, y + 568, cw, 48, L(TX_di_back), [](const Hit &, float, float) { set_tab(A_GROUND - 1, 1); }, 0, 0, o); }
  return y + 640;
}

static const int STATE_NAME[3] = {TX_ss_cold, TX_ss_turn, TX_ss_ready};
static const int STATE_DESC[3] = {TX_ss_cold_d, TX_ss_turn_d, TX_ss_ready_d};
static const int STATE_GLYPH[3] = {GL_power, GL_charge, GL_plane};
static int armed = -1;
static double armed_t = 0;
static void info_row(float x, float y, float w, const char *label, const char *value, Col col) {
  text(x, y + 16, fit(label, 18, false, w * 0.5f), 18, false, TL, C.text2);
  text(x + w, y + 16, fit(value, 18, true, w * 0.5f), 18, true, TR, col);
}
static float state_card(float x, float y, float cw, int kind, float h_min) {
  static Lines LL;
  wrap(L((Tx)STATE_DESC[kind]), 17, false, cw - 36, LL);
  float h = fmaxf(h_min, 74 + LL.n * 23.f + 72);
  bool is_def = startup_default() == kind;
  Col tint = alpha(C.accent, C.dark ? 0.22f : 0.10f);
  card(x, y, cw, h, nullptr, is_def ? &tint : nullptr);
  circle(x + 38, y + 38, 20, C.accent);
  glyph(STATE_GLYPH[kind], x + 25, y + 25, 26, C.white);
  text(x + 70, y + 38, fit(L((Tx)STATE_NAME[kind]), 22, true, cw - 90), 22, true, TL, C.text);
  for (int n = 0; n < LL.n; n++) text(x + 18, y + 70 + n * 23, LL.s[n], 17, false, TL, C.text2);
  float by = y + h - 60;
  bool ok = startup_can_apply(), busy = startup_busy();
  bool arm = armed == kind && UI_now - armed_t < 4;
  if (armed == kind && !arm) armed = -1;
  float bw = (cw - 36 - 12) / 2;
  { BtnOpt o; o.primary = !arm; o.bg = arm ? &C.amber : nullptr; o.fg = arm ? &C.white : nullptr; o.size = 18; o.glyph = arm ? GL_warn : GL_check; o.gs = 20;
    o.disabled = !ok || busy; o.id = hid("ssa", kind);
    button(x + 18, by, bw, 44, arm ? L(TX_ss_confirm) : L(TX_ss_apply), [](const Hit &h, float, float) {
      if (armed == h.a && UI_now - armed_t < 4) { armed = -1; startup_apply(h.a); }
      else { armed = h.a; armed_t = UI_now; }
    }, kind, 0, o); }
  { BtnOpt o; o.size = 18; o.glyph = is_def ? GL_check : -1; o.gs = 20; o.outline = is_def ? &C.accent : nullptr; o.id = hid("ssd", kind);
    button(x + 30 + bw, by, bw, 44, is_def ? L(TX_ss_is_default) : L(TX_ss_set_default), [](const Hit &h, float, float) {
      startup_set_default(startup_default() == h.a ? -1 : h.a);
    }, kind, 0, o); }
  return h;
}
static const char *T3(const char *ru, const char *en, const char *pl) { int l = lang(); return l == 0 ? ru : l == 2 ? pl : en; }
static float covers_card(float x, float y, float cw) {
  namespace cv = ::t154::covers;
  static const char *GN[3][3] = {{"Колодки", "Wheel chocks", "Kliny pod koła"}, {"Заглушки двигателей", "Engine covers", "Osłony silników"},
                                 {"Чехлы ПВД / статики", "Pitot / static covers", "Osłony Pitota / statyki"}};
  const int l = lang() < 0 || lang() > 2 ? 1 : lang(), ni = cv::count();
  const float ch = 42;
  const int cols = (int)fmaxf(1, floorf((cw - 36 + 10) / 270));
  const float chipw = (cw - 36 - (cols - 1) * 10) / cols;
  int n_g[3] = {0, 0, 0};
  for (int i = 0; i < ni; i++) n_g[cv::group(i)]++;
  float h = 60;
  for (int g = 0; g < 3; g++) h += 44 + ((n_g[g] + cols - 1) / cols) * (ch + 8) + 4;
  card(x, y, cw, h, T3("Колодки и заглушки", "Covers & chocks", "Osłony i kliny"));
  const int tot = cv::installed(-1);
  text(x + cw - 18, y + 28, fmt("%s: %d / %d", T3("Установлено", "Installed", "Założone"), tot, ni), 17, true, TR, tot ? C.amber : C.green);
  float yy = y + 54;
  for (int g = 0; g < 3; g++) {
    const int inst = cv::installed(g);
    text(x + 18, yy + 16, fmt("%s  %d/%d", GN[g][l], inst, n_g[g]), 18, true, TL, C.text);
    const float bw = 160;
    { BtnOpt o; o.size = 16; o.id = hid("cvon", g); o.disabled = inst == n_g[g];
      button(x + cw - 18 - 2 * bw - 10, yy, bw, 32, T3("Установить все", "Install all", "Załóż wszystkie"),
             [](const Hit &h, float, float) { ::t154::covers::efb_group(h.a, true); dirty(); }, g, 0, o); }
    { BtnOpt o; o.size = 16; o.id = hid("cvoff", g); o.disabled = inst == 0;
      button(x + cw - 18 - bw, yy, bw, 32, T3("Снять все", "Remove all", "Zdejmij wszystkie"),
             [](const Hit &h, float, float) { ::t154::covers::efb_group(h.a, false); dirty(); }, g, 0, o); }
    yy += 44;
    int j = 0;
    for (int i = 0; i < ni; i++) {
      if (cv::group(i) != g) continue;
      const float cx = x + 18 + (j % cols) * (chipw + 10), cy = yy + (j / cols) * (ch + 8);
      j++;
      const bool o = cv::on(i);
      rrect(cx, cy, chipw, ch, 8, o ? alpha(C.amber, 0.14f) : C.btn);
      rframe(cx, cy, chipw, ch, 8, o ? alpha(C.amber, 0.6f) : C.line, 1);
      led(cx + 16, cy + ch / 2, o);
      const char *st = o ? T3("уст.", "on", "zał.") : T3("снят", "off", "zdj.");
      text(cx + 34, cy + ch / 2, fit(cv::name(i, l), 17, false, chipw - 34 - 60), 17, false, TL, C.text);
      text(cx + chipw - 12, cy + ch / 2, st, 15, true, TR, o ? C.amber : C.green);
      hit(cx, cy, chipw, ch, [](const Hit &h, float, float) { ::t154::covers::toggle(h.a); dirty(); }, i).tip =
          o ? T3("Снять", "Remove", "Zdejmij") : T3("Установить", "Install", "Załóż");
    }
    yy += ((n_g[g] + cols - 1) / cols) * (ch + 8) + 4;
  }
  return h;
}
static float startup_page(float w) {
  float y = 16, cw = w - 40;
  int nr = startup_engines_running();
  bool gnd = startup_on_ground(), stp = startup_stopped(), job = startup_busy();
  double lt; int lstate;
  int lkey = startup_last(lt, lstate);
  bool show_last = !job && lkey >= 0 && UI_now - lt < 20;
  float hs = 50 + 4 * 34 + (job ? 78 : 0) + (show_last ? 34 : 0) + 10;
  card(20, y, cw, hs, L(TX_ss_now));
  float rx = 38, rw = cw - 36, ry = y + 46;
  info_row(rx, ry, rw, L(TX_ss_engines), fmt(L(TX_ss_eng_n), nr), nr == 3 ? C.green : nr > 0 ? C.amber : C.text); ry += 34;
  bool apu = startup_apu_running();
  info_row(rx, ry, rw, L(TX_ss_apu), (apu || startup_apu_n1() > 5) ? L(TX_ss_running) : L(TX_ss_off), apu ? C.green : C.text); ry += 34;
  bool bats = startup_batteries();
  info_row(rx, ry, rw, L(TX_ss_batt), bats ? L(TX_ss_on) : L(TX_ss_offp), bats ? C.green : C.text); ry += 34;
  info_row(rx, ry, rw, L(TX_ss_where), !gnd ? L(TX_ss_air) : stp ? L(TX_ss_ground) : L(TX_ss_moving), (gnd && stp) ? C.text : C.amber); ry += 34;
  if (job) {
    int kind = startup_kind();
    rect(rx, ry + 4, rw, 1, C.line2);
    text(rx, ry + 26, fit(fmt("%s: %s  \xC2\xB7  %s", L(TX_ss_busy), L((Tx)STATE_NAME[kind < 0 ? 0 : kind]), startup_step_text()), 18, true, rw - 150), 18, true, TL, C.accent);
    rrect(rx, ry + 48, rw - 150, 10, 5, C.track); rrect(rx, ry + 48, fmaxf(10, (rw - 150) * startup_progress()), 10, 5, C.accent);
    BtnOpt o; o.size = 18; o.id = hid("ssc");
    button(rx + rw - 130, ry + 14, 130, 42, L(TX_ss_cancel), [](const Hit &, float, float) { startup_cancel(); }, 0, 0, o);
  } else if (show_last) {
    text(rx, ry + 18, fit(fmt("%s: %s", L((Tx)STATE_NAME[lstate < 0 || lstate > 2 ? 0 : lstate]), L((Tx)lkey)), 18, true, rw), 18, true, TL, lkey == TX_ss_done ? C.green : C.amber);
  }
  y += hs + 16;
  if (!(gnd && stp)) {
    rrect(20, y, cw, 50, 6, C.warn_bg); glyph(GL_warn, 32, y + 11, 28, C.amber);
    text(72, y + 25, fit(L(TX_ss_not_ground), 18, false, cw - 70), 18, false, TL, C.text);
    y += 66;
  }
  y += covers_card(20, y, cw) + 16;
  if (w >= 1180) {
    float cwi = (cw - 2 * 16) / 3, hmax = 0;
    static Lines LL;
    for (int k = 0; k < 3; k++) { wrap(L((Tx)STATE_DESC[k]), 17, false, cwi - 36, LL); hmax = fmaxf(hmax, 74 + LL.n * 23.f + 72); }
    for (int k = 0; k < 3; k++) state_card(20 + k * (cwi + 16), y, cwi, k, hmax);
    y += hmax + 16;
  } else for (int k = 0; k < 3; k++) y += state_card(20, y, cw, k, 0) + 16;
  static Lines note, gnote;
  wrap(L(TX_ss_load_note), 16, false, cw - 36, note);
  wrap(L(TX_ss_gyro_note), 16, false, cw - 36, gnote);
  float hd = 50 + 4 * 48 + 10 + (note.n + gnote.n) * 21.f + 20;
  card(20, y, cw, hd, L(TX_ss_load_title));
  for (int n = 0; n < 4; n++) {
    int kv = n - 1;
    float yy = y + 46 + n * 48;
    bool on = startup_default() == kv;
    ring(50, yy + 20, 12, 2, on ? C.accent : C.text); if (on) circle(50, yy + 20, 6, C.accent);
    text(74, yy + 20, fit(kv < 0 ? L(TX_ss_none) : L((Tx)STATE_NAME[kv]), 20, on, cw - 100), 20, on, TL, C.text);
    hit(30, yy, cw - 20, 44, [](const Hit &h, float, float) { startup_set_default(h.a); }, kv);
  }
  float ty = y + 46 + 4 * 48 + 8;
  for (int n = 0; n < note.n; n++) { text(38, ty + 10, note.s[n], 16, false, TL, C.text3); ty += 21; }
  for (int n = 0; n < gnote.n; n++) { text(38, ty + 10, gnote.s[n], 16, false, TL, C.text3); ty += 21; }
  return y + hd + 20;
}

void app_ground(float w, float h, int i) {
  const char *labels[3] = {L(TX_gs_tab_main), L(TX_gs_tab_deice), L(TX_ss_tab)};
  int sel = tabs(i, w, labels, 3);
  body(40 + sel, w, h, 57, sel == 1 ? ground_main : sel == 2 ? ground_deice : startup_page);
}

}
}
