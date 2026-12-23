#include <cmath>
#include <unordered_map>
#include <cstring>
#include <initializer_list>
#include "apps.h"
#include "core/sim_label.h"

namespace t154 {
namespace efbg {

#define CFG(n) EDR("sim/custom/t154cfg/" n)
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline int ri(double v) { return (int)floor(v + 0.5); }

struct Cyc { D id; const char *cmd; int target, left; double t; bool on; };
static Cyc CYC[6];
static void cycle_to(D id, const char *cmd, int target, int n) {
  Cyc *slot = nullptr;
  for (auto &c : CYC) if (c.on && c.id == id) slot = &c;
  if (ri(get(id)) == target) { if (slot) slot->on = false; return; }
  if (!slot) for (auto &c : CYC) if (!c.on) { slot = &c; break; }
  if (!slot) return;
  *slot = {id, cmd, target, n + 1, 0, true};
}
static int cyc_get(D id) {
  for (auto &c : CYC) if (c.on && c.id == id) return c.target;
  return ri(get(id));
}
void settings_update() {
  for (auto &c : CYC) {
    if (!c.on) continue;
    if (ri(get(c.id)) == c.target || c.left <= 0) c.on = false;
    else if (UI_now >= c.t) { cmd_once(c.cmd); c.left--; c.t = UI_now + 0.3; dirty(); }
  }
}

struct Opt { int v; const char *label, *sub, *img; };
typedef void (*SetFn)(int v);
struct SelPop { bool on; uint32_t id; const Opt *opts; int n, cur; SetFn fn; float ax, ay, w, h, s; };
struct InfoPop { bool on; uint32_t key; const char *title, *text, *img; float ax, ay, s; };
static SelPop SELP;
static InfoPop INFO;
static float SET_S = 0;

static int pic(const char *name) {
  if (!name) return 0;
  static int id[4] = {0, 0, 0, 0};
  static const char *N[4] = {"av_kln", "av_gtn", "av_uns", "av_ce"};
  for (int k = 0; k < 4; k++) if (!strcmp(name, N[k])) { if (!id[k]) id[k] = img(fmt("images/%s.png", name)); return id[k] > 0 ? id[k] : 0; }
  return 0;
}

static void select_box(float x, float y, float w, float h, uint32_t id, const Opt *opts, int n, int cur, SetFn fn, bool dis) {
  const char *lab = "\xE2\x80\x94";
  for (int k = 0; k < n; k++) if (opts[k].v == cur) lab = opts[k].label;
  bool open = SELP.on && SELP.id == id;
  rrect(x, y, w, h, 4, dis ? C.btn_off : C.field);
  rframe(x, y, w, h, 4, open ? C.accent : C.field_line, open ? 2 : 1);
  text(x + 14, y + h / 2, fit(lab, 19, false, w - 54), 19, false, TL, dis ? C.text3 : C.text);
  glyph(open ? GL_chev_up : GL_chev_down, x + w - 34, y + (h - 20) / 2, 20, dis ? C.text3 : C.text2);
  if (dis) return;
  static std::unordered_map<uint32_t, SelPop> pend;
  SelPop &p = pend[id];
  p = {true, id, opts, n, cur, fn, x + G.ox, y + G.oy, w, h, SET_S};
  hit(x, y, w, h, [](const Hit &h, float, float) {
    const SelPop &q = *(const SelPop *)h.p;
    if (SELP.on && SELP.id == q.id) SELP.on = false;
    else { SELP = q; INFO.on = false; }
  }, 0, 0, &p);
}
static void info_icon(float x, float y, uint32_t key, const char *title, const char *txt, const char *im) {
  bool on = INFO.on && INFO.key == key;
  glyph(GL_info, x, y, 22, on ? C.accent : C.text3);
  static std::unordered_map<uint32_t, InfoPop> pend;
  InfoPop &p = pend[key];
  p = {true, key, title, txt, im, x + G.ox, y + G.oy, SET_S};
  hit(x - 8, y - 10, 38, 42, [](const Hit &h, float, float) {
    const InfoPop &q = *(const InfoPop *)h.p;
    if (INFO.on && INFO.key == q.key) INFO.on = false;
    else { INFO = q; SELP.on = false; }
  }, 0, 0, &p);
}
static void close_pops(const Hit &, float, float) { SELP.on = false; INFO.on = false; }
static void close_pops_w(const Hit &, float) { SELP.on = false; INFO.on = false; }
static void draw_select_popup(float w, float h) {
  if (!SELP.on) return;
  const SelPop &p = SELP;
  float bx = p.ax - G.ox, by = p.ay - G.oy;
  bool pics = false, subs = false;
  for (int k = 0; k < p.n; k++) { if (p.opts[k].img) pics = true; if (p.opts[k].sub) subs = true; }
  float ih = pics ? 92 : subs ? 66 : 48;
  float pw = fminf(w - 16, fmaxf(p.w, pics ? 500 : subs ? 420 : p.w)), ph = p.n * ih + 8;
  float px = fmaxf(8, fminf(bx + p.w - pw, w - pw - 8)), py = by + p.h + 4;
  if (py + ph > h - 8) py = by - ph - 4;
  if (py < 8) py = fmaxf(8, h - 8 - ph);
  { Hit &b = hit(0, 0, w, h, close_pops); b.nosound = true; b.wheel = close_pops_w; }
  shadow(px, py, pw, ph, 6, 1.6f);
  rrect(px, py, pw, ph, 6, C.panel); rframe(px, py, pw, ph, 6, C.line, 1);
  block(px, py, pw, ph);
  static Lines LL;
  for (int k = 0; k < p.n; k++) {
    const Opt &it = p.opts[k];
    float iy = py + 4 + k * ih;
    bool sel = it.v == p.cur;
    if (sel) { rect(px + 4, iy, pw - 8, ih, alpha(C.accent, 0.13f)); rect(px + 4, iy + 10, 3, ih - 20, C.accent); }
    float tx = px + 20;
    if (pics) {
      int t = pic(it.img);
      if (t) tex(t, px + 16, iy + 8, 134, 76); else rect(px + 16, iy + 8, 134, 76, C.btn);
      tx = px + 166;
    }
    float tw = pw - (tx - px) - 44;
    if (it.sub) {
      text(tx, iy + 24, fit(it.label, 19, sel, tw), 19, sel, TL, C.text);
      wrap(it.sub, 15, false, tw, LL, pics ? 3 : 2);
      for (int n = 0; n < LL.n; n++) text(tx, iy + 28 + (n + 1) * 18, LL.s[n], 15, false, TL, C.text2);
    } else text(tx, iy + ih / 2, fit(it.label, 19, sel, tw), 19, sel, TL, C.text);
    if (sel) glyph(GL_check, px + pw - 36, iy + (ih - 20) / 2, 20, C.accent);
    hit(px + 4, iy, pw - 8, ih, [](const Hit &h, float, float) {
      SetFn fn = SELP.fn; int cur = SELP.cur;
      SELP.on = false;
      if (h.a != cur && fn) fn(h.a);
    }, it.v);
  }
}
static void draw_info(float w, float h) {
  if (!INFO.on) return;
  const InfoPop &p = INFO;
  float bx = p.ax - G.ox, by = p.ay - G.oy;
  float pw = fminf(540, w - 24);
  int t = pic(p.img);
  static Lines LL;
  wrap(p.text ? p.text : "", 17, false, pw - 40, LL);
  float iw = pw - 40, ihh = t ? floorf(iw * 9 / 16) : 0;
  float ph = 58 + LL.n * 24.f + (t ? ihh + 16 : 0) + 16;
  float px = fmaxf(8, fminf(bx - 24, w - pw - 8)), py = by + 34;
  if (py + ph > h - 8) py = by - ph - 10;
  if (py < 8) py = 8;
  { Hit &b = hit(0, 0, w, h, close_pops); b.nosound = true; b.wheel = close_pops_w; }
  shadow(px, py, pw, ph, 8, 1.8f);
  rrect(px, py, pw, ph, 8, C.panel); rframe(px, py, pw, ph, 8, C.line, 1);
  hit(px, py, pw, ph, close_pops).nosound = true;
  glyph(GL_info, px + 18, py + 16, 24, C.accent);
  text(px + 52, py + 28, fit(p.title ? p.title : "", 20, true, pw - 72), 20, true, TL, C.text);
  float yy = py + 58;
  if (t) { rect(px + 19, yy - 1, iw + 2, ihh + 2, C.line); tex(t, px + 20, yy, iw, ihh); yy += ihh + 16; }
  for (int n = 0; n < LL.n; n++) text(px + 20, yy + n * 24 + 10, LL.s[n], 17, false, TL, C.text2);
}

struct RowHead { float h, cx, cy, ctl; };
static RowHead row_head(float x, float y, float w, float ctl, const char *label, const char *desc, const char *info, const char *im, bool dis) {
  float lw = w - ctl - 28;
  const char *lab = fit(label, 20, false, lw - (info ? 36 : 0));
  text(x, y + 24, lab, 20, false, TL, dis ? C.text3 : C.text);
  if (info) info_icon(x + measure(lab, 20, false) + 10, y + 13, hid(label), label, info, im);
  static Lines LL;
  LL.n = 0;
  if (desc) wrap(desc, 15, false, lw, LL);
  for (int n = 0; n < LL.n; n++) text(x, y + 30 + (n + 1) * 19, LL.s[n], 15, false, TL, C.text3);
  float h = fmaxf(66, 46 + LL.n * 19.f + 12);
  rect(x, y + h - 1, w, 1, C.line2);
  return {h, x + w - ctl, y + h / 2, ctl};
}
static float ctl_w(float w) { return fminf(320, floorf(w * 0.44f)); }
static float row_list(float x, float y, float w, const char *label, const char *desc, const char *info, const char *im, const Opt *opts, int n, int cur,
                      SetFn fn, bool dis = false) {
  RowHead r = row_head(x, y, w, ctl_w(w), label, desc, info, im, dis);
  select_box(r.cx, r.cy - 21, r.ctl, 42, hid(label, 7), opts, n, cur, fn, dis);
  return y + r.h;
}
static float row_toggle(float x, float y, float w, const char *label, const char *desc, const char *info, bool on, HitFn fn, int a = 0, int b = 0) {
  RowHead r = row_head(x, y, w, 140, label, desc, info, nullptr, false);
  text(x + w - 66, r.cy, on ? L(TX_on) : L(TX_off), 18, false, TR, C.text2);
  toggle(x + w - 52, r.cy - 12, on, fn, a, b);
  return y + r.h;
}
static float row_stepper(float x, float y, float w, const char *label, const char *desc, const char *info, const char *val, HitFn dec, HitFn inc) {
  RowHead r = row_head(x, y, w, ctl_w(w), label, desc, info, nullptr, false);
  stepper(r.cx, r.cy - 21, r.ctl, val, "", dec, inc, 0, 0, 42);
  return y + r.h;
}
static float row_value(float x, float y, float w, const char *label, const char *desc, const char *info, const char *val) {
  RowHead r = row_head(x, y, w, fminf(260, floorf(w * 0.4f)), label, desc, info, nullptr, false);
  text(x + w, r.cy, fit(val, 20, true, r.ctl), 20, true, TR, C.text);
  return y + r.h;
}
struct TilePick { SetFn fn; };
static float row_tiles(float x, float y, float w, const char *label, const char *desc, const Opt *opts, int n, int cur, SetFn fn) {
  text(x, y + 24, fit(label, 20, false, w), 20, false, TL, C.text);
  static Lines LL;
  LL.n = 0;
  if (desc) wrap(desc, 15, false, w, LL);
  for (int k = 0; k < LL.n; k++) text(x, y + 30 + (k + 1) * 19, LL.s[k], 15, false, TL, C.text3);
  float ty = y + 46 + LL.n * 19.f + 8, tx = x;
  const float th = 38, gap = 8;
  static std::unordered_map<uint32_t, TilePick> pend;
  TilePick &tp = pend[hid(label, 11)];
  tp.fn = fn;
  for (int k = 0; k < n; k++) {
    const float tw = fmaxf(96, measure(opts[k].label, 17, true) + 32);
    if (tx > x && tx + tw > x + w) { tx = x; ty += th + gap; }
    const bool sel = opts[k].v == cur;
    rrect(tx, ty, tw, th, 6, sel ? C.accent : C.field);
    rframe(tx, ty, tw, th, 6, sel ? C.accent : C.field_line, 1);
    text(tx + tw / 2, ty + th / 2, opts[k].label, 17, true, TC, sel ? C.white : C.text);
    hit(tx, ty, tw, th, [](const Hit &h, float, float) {
      const TilePick &q = *(const TilePick *)h.p;
      if (q.fn) { q.fn(h.a); dirty(); }
    }, opts[k].v, 0, &tp);
    tx += tw + gap;
  }
  const float h = ty + th + 14 - y;
  rect(x, y + h - 1, w, 1, C.line2);
  return y + h;
}
static void slider_set(int which, float v) {
  switch (which) {
    case 0: set_brightness(clampf(v, 0.05f, 1)); break;
    case 1: set_volume(clampf(v, 0, 1)); break;
    case 3: set_eng_vol(floor(clampf(v, 0, 1) * 20 + 0.5) / 20); break;
    case 4: set_env_vol(floor(clampf(v, 0, 1) * 20 + 0.5) / 20); break;
    case 5: set_alt_scatter(floor(clampf(v, 0, 1) * 20 + 0.5) / 20); break;
    default: set(EDR("tu154b2/custom/sounds_voulme"), floor(clampf(v, 0, 1) * 20 + 0.5) * 50); break;
  }
}
static void slider(float sx, float cy, float sw, float v, int which, bool tap_on_up) {
  v = clampf(v, 0, 1);
  rrect(sx, cy - 3, sw, 6, 3, C.line); rrect(sx, cy - 3, sw * v, 6, 3, C.accent); circle(sx + sw * v, cy, 11, C.accent);
  Hit &h = hit(sx - 12, cy - 22, sw + 24, 44);
  h.nosound = true; h.a = which; h.b = tap_on_up;
  h.down = [](const Hit &h, float lx, float) { slider_set(h.a, (lx - 12) / (h.w - 24)); };
  h.drag = [](const Hit &h, float, float, float ax, float) { slider_set(h.a, (ax - h.x - 12) / (h.w - 24)); };
  if (tap_on_up) h.up = [](const Hit &) { sound("tap"); };
}
static float row_slider(float x, float y, float w, const char *label, const char *desc, float v, int which) {
  RowHead r = row_head(x, y, w, ctl_w(w), label, desc, nullptr, nullptr, false);
  float sx = r.cx + 6, sw = r.ctl - 76;
  slider(sx, r.cy, sw, v, which, true);
  text(x + w, r.cy, fmt("%d %%", ri(clampf(v, 0, 1) * 100)), 18, false, TR, C.text2);
  return y + r.h;
}
static float sec_title(float x, float y, float w, int key, int sub) {
  text(x, y + 20, L((Tx)key), 30, false, TL, C.text);
  y += 50;
  if (sub >= 0) {
    static Lines LL;
    wrap(L((Tx)sub), 16, false, fminf(w, 760), LL);
    for (int n = 0; n < LL.n; n++) text(x, y + n * 22 + 8, LL.s[n], 16, false, TL, C.text2);
    y += LL.n * 22 + 10;
  }
  return y;
}
static float group(float x, float y, int key) { text(x, y + 30, L((Tx)key), 19, true, TL, C.text2); return y + 50; }
static float picture(float x, float y, float w, const char *name, const char *caption) {
  int t = pic(name);
  if (!t) return y;
  float pw = fminf(w, 520), ph = floorf(pw * 9 / 16);
  y += 12;
  rect(x - 1, y - 1, pw + 2, ph + 2, C.line);
  tex(t, x, y, pw, ph);
  if (caption) { text(x, y + ph + 18, fit(caption, 15, false, pw), 15, false, TL, C.text3); return y + ph + 34; }
  return y + ph + 12;
}
static float livery_save(float x, float y, float w) {
  y += 22;
  float bw = 240;
  static Lines LL;
  wrap(L(TX_se_livery_note), 15, false, fmaxf(200, w - bw - 24), LL);
  for (int n = 0; n < LL.n; n++) text(x, y + n * 19 + 10, LL.s[n], 15, false, TL, C.text3);
  BtnOpt o; o.primary = true; o.glyph = GL_download; o.gs = 20; o.size = 18; o.id = hid("sesave");
  button(x + w - bw, y, bw, 44, L(TX_cg_save), [](const Hit &, float, float) { cmd_once("t154cfg/savecfg"); toast_tx(TX_app_settings, TX_cg_saved, GL_check); }, 0, 0, o);
  return y + fmaxf(44, LL.n * 19.f) + 24;
}
static float hint(float x, float y, float w, int key) {
  static Lines LL;
  wrap(L((Tx)key), 16, false, w, LL);
  for (int n = 0; n < LL.n; n++) text(x, y + (n + 1) * 22, LL.s[n], 16, false, TL, C.text3);
  return LL.n * 22.f;
}
static void radio(float x, float yy, bool on, const char *label, float hw, HitFn fn, int a) {
  ring(x + 14, yy + 20, 12, 2, on ? C.accent : C.text); if (on) circle(x + 14, yy + 20, 6, C.accent);
  text(x + 40, yy + 20, label, 21, false, TL, C.text);
  hit(x, yy, hw, 44, fn, a);
}

static float st_display(float x, float y, float w) {
  text(x, y + 20, L(TX_st_display), 30, false, TL, C.text);
  y += 70;
  text(x, y + 14, L(TX_st_brightness), 19, false, TL, C.text);
  slider(x, y + 49, fminf(w, 460), (float)brightness(), 0, false);
  y += 84;
  toggle(x, y, brightness_auto(), [](const Hit &, float, float) { set_brightness_auto(!brightness_auto()); });
  text(x + 66, y + 12, L(TX_bright_auto), 19, false, TL, C.text);
  y += 56;
  text(x, y + 14, L(TX_st_orientation), 19, false, TL, C.text);
  bool land = G.W > G.H;
  { BtnOpt o; o.bg = land ? &C.accent : &C.btn; o.fg = land ? &C.white : &C.text; o.id = hid("orl");
    button(x, y + 40, 200, 46, L(TX_st_landscape), [](const Hit &, float, float) { if (G.W <= G.H) efb::rotate(); }, 0, 0, o); }
  { BtnOpt o; o.bg = !land ? &C.accent : &C.btn; o.fg = !land ? &C.white : &C.text; o.id = hid("orp");
    button(x + 212, y + 40, 200, 46, L(TX_st_portrait), [](const Hit &, float, float) { if (G.W > G.H) efb::rotate(); }, 0, 0, o); }
  y += 110;
  text(x, y + 14, L(TX_st_in_cockpit), 19, false, TL, C.text);
  bool shown = get(EDR("tu154b2/custom/efb_win/shown")) == 1;
  toggle(x, y + 40, shown, [](const Hit &, float, float) { D d = EDR("tu154b2/custom/efb_win/shown"); set(d, get(d) == 1 ? 0 : 1); });
  text(x + 66, y + 52, shown ? L(TX_on) : L(TX_off), 19, false, TL, C.text);
  return y + 90;
}
static const float ACC_RGB[6][3] = {{0.000f, 0.471f, 0.843f}, {0.063f, 0.486f, 0.063f}, {0.792f, 0.314f, 0.063f},
                                    {0.533f, 0.090f, 0.596f}, {0.761f, 0.224f, 0.702f}, {0.373f, 0.373f, 0.373f}};
static float st_personal(float x, float y, float w) {
  text(x, y + 20, L(TX_st_personal), 30, false, TL, C.text);
  y += 64;
  text(x, y + 14, L(TX_st_background), 19, false, TL, C.text2);
  y += 36;
  int n = wallpaper_count(), cur = wallpaper_index();
  float tw = fminf(200, floorf((w - 3 * 12) / 4)), th = floorf(tw * 0.66f);
  static int TH[32];
  for (int k = 1; k <= n && k <= 32; k++) {
    int col = (k - 1) % 4, rw = (k - 1) / 4;
    float tx = x + col * (tw + 12), ty = y + rw * (th + 40);
    if (!TH[k - 1]) TH[k - 1] = g::image(fmt("efb_win/%s", wallpaper_thumb(k)));
    if (TH[k - 1] > 0) tex(TH[k - 1], tx, ty, tw, th); else rect(tx, ty, tw, th, rgba(0.3f, 0.3f, 0.32f));
    if (k == cur) frame(tx - 3, ty - 3, tw + 6, th + 6, C.accent, 3);
    text(tx + tw / 2, ty + th + 16, fit(wallpaper_title(k), 15, false, tw), 15, false, TC, C.text2);
    hit(tx, ty, tw, th + 30, [](const Hit &h, float, float) { set_wallpaper(h.a); }, k);
  }
  y += ((n + 3) / 4) * (th + 40) + 10;
  text(x, y + 14, L(TX_st_accent), 19, false, TL, C.text2);
  for (int k = 1; k <= 6; k++) {
    float ax = x + (k - 1) * 64;
    rect(ax, y + 40, 52, 52, rgba(ACC_RGB[k - 1][0], ACC_RGB[k - 1][1], ACC_RGB[k - 1][2]));
    if (accent() == k) frame(ax - 3, y + 37, 58, 58, C.text, 2);
    hit(ax, y + 40, 52, 52, [](const Hit &h, float, float) { set_accent(h.a); }, k);
  }
  y += 110;
  text(x, y + 14, L(TX_st_theme), 19, false, TL, C.text2);
  toggle(x, y + 40, C.dark, [](const Hit &, float, float) { set_dark(!efb::dark()); });
  text(x + 66, y + 52, C.dark ? L(TX_dark_mode_on) : L(TX_dark_mode_off), 19, false, TL, C.text);
  return y + 90;
}
static const char *T3(const char *ru, const char *en, const char *pl);
static float st_language(float x, float y, float w) {
  text(x, y + 20, L(TX_st_language), 30, false, TL, C.text);
  y += 70;
  text(x, y + 14, L(TX_st_ui_lang), 19, false, TL, C.text2);
  static const char *names[3] = {"\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", "English", "Polski"};
  for (int k = 0; k < 3; k++) radio(x, y + 36 + k * 52, lang() == k, names[k], 320, [](const Hit &h, float, float) { set_lang(h.a); }, k);
  y += 36 + 3 * 52 + 24;
  text(x, y + 14, L(TX_st_voice_lang), 19, false, TL, C.text2);
  int vl = voice_lang();
  for (int k = 0; k < 4; k++)
    radio(x, y + 36 + k * 52, vl == k, k == 0 ? L(TX_st_voice_auto) : names[k - 1], 420, [](const Hit &h, float, float) { set_voice_lang(h.a); }, k);
  y += 36 + 4 * 52 + 10;
  y += hint(x, y, w, TX_st_voice_hint) + 30;
  text(x, y + 14, T3("\xD0\x93\xD0\xBE\xD0\xBB\xD0\xBE\xD1\x81 GPWS (\xD0\xA1\xD0\xA0\xD0\x9F\xD0\x91\xD0\x97)", "GPWS voice", "G\xC5\x82os GPWS"), 19, false, TL, C.text2);
  const int gl = gpws_lang();
  static const char *GN[3][3] = {{"\xD0\x9A\xD0\xB0\xD0\xBA \xD0\xB3\xD0\xBE\xD0\xBB\xD0\xBE\xD1\x81\xD0\xB0 \xD1\x8D\xD0\xBA\xD0\xB8\xD0\xBF\xD0\xB0\xD0\xB6\xD0\xB0", "Same as crew voices", "Jak g\xC5\x82osy za\xC5\x82ogi"},
                                 {"\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", "Russian", "Rosyjski"}, {"\xD0\x90\xD0\xBD\xD0\xB3\xD0\xBB\xD0\xB8\xD0\xB9\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", "English", "Angielski"}};
  for (int k = 0; k < 3; k++)
    radio(x, y + 36 + k * 52, gl == k, T3(GN[k][0], GN[k][1], GN[k][2]), 420, [](const Hit &h, float, float) { set_gpws_lang(h.a); }, k);
  return y + 36 + 3 * 52 + 30;
}
static float st_sound(float x, float y, float w) {
  text(x, y + 20, L(TX_st_sound), 30, false, TL, C.text);
  y += 70;
  text(x, y + 14, L(TX_st_efb_sounds), 19, false, TL, C.text);
  float v = (float)volume(), sw = fminf(w, 460);
  slider(x, y + 49, sw, v, 1, true);
  text(x + sw + 24, y + 49, fmt("%d %%", ri(v * 100)), 19, false, TL, C.text2);
  y += 80;
  y = group(x, y, TX_se_g_acft_sound);
  bool vo = get(EDR("tu154b2/custom/sounds/enable_crew_vo")) == 1;
  y = row_toggle(x, y, w, L(TX_cg_crew_vo), L(TX_se_crew_vo_desc), nullptr, vo,
                 [](const Hit &, float, float) { D d = EDR("tu154b2/custom/sounds/enable_crew_vo"); set(d, get(d) == 1 ? 0 : 1); });
  y = row_slider(x, y, w, L(TX_cg_volume), L(TX_se_volume_desc), (float)(get(EDR("tu154b2/custom/sounds_voulme")) / 1000), 2);
  y = row_slider(x, y, w, T3("Звук двигателей", "Engine sounds", "Dźwięki silników"),
                 T3("Громкость трёх двигателей и запуска", "Loudness of the three engines and engine starts", "Głośność trzech silników i rozruchu"),
                 (float)eng_vol(), 3);
  y = row_slider(x, y, w, T3("Звуки окружения", "Environment sounds", "Dźwięki otoczenia"),
                 T3("Ветер и шум колёс на ВПП", "Wind and runway roll noise", "Wiatr i szum toczenia po pasie"),
                 (float)env_vol(), 4);
  return y + 20;
}
static char FLT_BUF[8];
static Field SBID = {"sbid_settings", 40, false, false, false, []() -> const char * { return sb_id(); }, [](const char *s) { set_sb_id(s); }, nullptr, "SimBrief", nullptr};
static Field FLTNO = {"fltno_settings", 4, true, false, false, []() -> const char * { flight_number(FLT_BUF); return FLT_BUF; },
                      [](const char *s) { set_flight_number(s); }, nullptr, "FLT", nullptr};
static float st_accounts(float x, float y, float w) {
  text(x, y + 20, L(TX_st_accounts), 30, false, TL, C.text);
  y += 70;
  text(x, y + 14, L(TX_sb_user), 19, false, TL, C.text2);
  field(x, y + 36, fminf(w, 460), &SBID, L(TX_sb_user_hint));
  y += 110 + hint(x, y + 90 - 0, w, TX_sb_user_info) - 0;
  text(x, y + 14, L(TX_sb_fltno), 19, false, TL, C.text2);
  field(x, y + 36, 140, &FLTNO, "2CH");
  return y + 110 + hint(x, y + 90, w, TX_sb_fltno_info);
}
static float st_about(float x, float y, float w) {
  text(x, y + 20, L(TX_st_about), 30, false, TL, C.text);
  y += 70;
  win_logo(x, y, 70, C.accent);
  text(x + 96, y + 20, "Tu System", 26, false, TL, C.text);
  text(x + 96, y + 54, L(TX_st_about_ver), 17, false, TL, C.text2);
  y += 110;
  float rw = fminf(w, 640);
  row(x, y, rw, L(TX_st_aircraft), "Tupolev Tu-154M", ""); y += 44;
  { char sv[48]; snprintf(sv, sizeof sv, "%s native", sim_label()); row(x, y, rw, L(TX_st_ac_version), sv, ""); } y += 44;
  row(x, y, rw, L(TX_st_ac_build), __DATE__, ""); y += 44;
  row(x, y, rw, L(TX_st_ac_base), "Tu154M for X-Plane 12", ""); y += 68;
  row(x, y, rw, L(TX_st_dev_name), "TU154-EFB-01", ""); y += 44;
  row(x, y, rw, L(TX_st_dev_model), L(TX_st_dev_model_v), ""); y += 44;
  row(x, y, rw, L(TX_st_processor), "Intel Core i5-8365U 1.60 GHz", ""); y += 44;
  row(x, y, rw, "RAM", "8,00 GB", ""); y += 44;
  row(x, y, rw, L(TX_st_battery), fmt("%d %%%s", ri(battery()), charging() ? fmt(" \xC2\xB7 %s", L(TX_st_charging)) : ""), ""); y += 44;
  row(x, y, rw, L(TX_st_wp_credits), L(TX_st_wp_credits_v), ""); y += 44;
  return y + 20;
}

static Opt O_SYNC[3], O_NW[2], O_FAIL[4], O_VEH[3];
static void set_list(Opt *o, std::initializer_list<int> keys) { int k = 0; for (int t : keys) { o[k] = {k, L((Tx)t), nullptr, nullptr}; k++; } }
static const char *T3(const char *ru, const char *en, const char *pl) { int l = lang(); return l == 0 ? ru : l == 2 ? pl : en; }
}
namespace avx { int groza_warmup(double *remain); }
namespace efbg {
static const char *groza_warm_text() {
  double rem = 0;
  const int st = avx::groza_warmup(&rem);
  const int sec = (int)ceil(rem), mm = sec / 60, ss = sec % 60;
  switch (st) {
    case 4: return T3("Готова", "Ready", "Gotowy");
    case 2: return fmt(T3("Прогрев: ещё %d:%02d", "Warming up: %d:%02d left", "Nagrzewanie: jeszcze %d:%02d"), mm, ss);
    case 3: return fmt(T3("Ждёт режима «Г» (%d:%02d)", "Waiting for READY mode (%d:%02d)", "Czeka na tryb GOTOWOŚĆ (%d:%02d)"), mm, ss);
    case 1: return T3("Нет питания", "No power", "Brak zasilania");
    default: return fmt(T3("Выключена (прогрев %d:%02d)", "Off (warm-up %d:%02d)", "Wyłączony (nagrzewanie %d:%02d)"), mm, ss);
  }
}
static float layout_cards(float x, float y, float w) {
  struct Card { int v; const char *name, *sub, *img; };
  const Card K[3] = {
    {0, "FMS + KAV-485", L(TX_av_uns_sub), "av_uns"},
    {1, "KLN 90B + GROZA", L(TX_av_kln_sub), "av_kln"},
    {2, T3("KLN 90B + ГРОЗА + КОНТУР", "KLN 90B + GROZA + KONTUR", "KLN 90B + GROZA + KONTUR"),
        T3("Другая центральная панель: плоский индикатор ГРОЗА, дисплей КОНТУР, KLN 90B под ним.",
           "Other centre panel: flat GROZA, KONTUR display, KLN 90B below it.",
           "Inny panel środkowy: płaski wskaźnik GROZA, wyświetlacz KONTUR, KLN 90B pod nim."), "av_ce"},
  };
  const int cur = efb::panel_layout();
  const int nk = efb::experimental() ? 3 : 2;
  const int cols = w >= 420 ? 3 : w >= 280 ? 2 : 1;
  const float gap = 10, cw = fminf(230.f, floorf((w - gap * (cols - 1)) / cols)), iw = cw - 12, ih = floorf(iw * 9 / 16), chh = ih + 74;
  for (int k = 0; k < nk; k++) {
    const float cx = x + (k % cols) * (cw + gap), cy = y + (k / cols) * (chh + gap);
    const bool sel = K[k].v == cur;
    rrect(cx, cy, cw, chh, 6, C.panel);
    rframe(cx, cy, cw, chh, 6, sel ? C.accent : C.line, sel ? 2 : 1);
    if (int t = pic(K[k].img)) tex(t, cx + 6, cy + 6, iw, ih); else rect(cx + 6, cy + 6, iw, ih, C.line);
    text(cx + 8, cy + ih + 24, fit(K[k].name, 14, true, cw - 34), 14, true, TL, C.text);
    static Lines LL;
    wrap(K[k].sub, 11, false, cw - 16, LL, 2);
    for (int n = 0; n < LL.n; n++) text(cx + 8, cy + ih + 42 + n * 14, LL.s[n], 11, false, TL, C.text2);
    if (sel) { circle(cx + cw - 16, cy + ih + 19, 9, C.accent); glyph(GL_check, cx + cw - 23, cy + ih + 12, 14, C.panel); }
    hit(cx, cy, cw, chh, [](const Hit &h, float, float) {
      if (h.a == efb::panel_layout()) return;
      if (h.a == 2 && !efb::experimental()) return;
      efb::set_panel_layout(h.a);
      efb::toast(T3("Панели", "Panels", "Panele"), h.a == 0 ? "FMS + KAV-485" : h.a == 1 ? "KLN 90B + GROZA" : "KLN 90B + GROZA + KONTUR", GL_check);
    }, K[k].v);
  }
  return y + ((nk + cols - 1) / cols) * (chh + gap) + 4;
}
static float sec_avionics(float x, float y, float w) {
  y = sec_title(x, y, w, TX_se_avionics, TX_se_avionics_sub);
  text(x, y + 30, T3("ПАНЕЛИ", "PANELS", "PANELE"), 19, true, TL, C.text2); y += 50;
  y = layout_cards(x, y, w);
  const int pl = efb::panel_layout();
  const bool kln = pl != 0;
  text(x, y + 30, T3("ДОПОЛНИТЕЛЬНЫЕ ОПЦИИ ПАНЕЛИ", "ADDITIONAL PANEL OPTIONS", "DODATKOWE OPCJE PANELU"), 19, true, TL, C.text2);
  rect(x, y + 44, w, 3, C.text); y += 56;
  {
    static Opt O_RAD[4];
    O_RAD[0] = {0, T3("Как в панели", "Layout default", "Domyślny układu"), nullptr, nullptr};
    O_RAD[1] = {1, T3("ГРОЗА-154", "GROZA-154", "GROZA-154"), nullptr, nullptr};
    O_RAD[2] = {2, T3("ГРОЗА-М-154", "GROZA-M-154", "GROZA-M-154"), nullptr, nullptr};
    O_RAD[3] = {3, "WXR-1000", nullptr, nullptr};
    const char *rad_desc = pl == 2
      ? T3("Любая РЛС на месте РЛС в центре приборной доски (по умолчанию ГРОЗА-М-154). В панели КОНТУР пульт РЛС ГРОЗА (питание, режим, масштаб, наклон) стоит на пульте между пилотами, впереди справа от РУД, только с ГРОЗА-М-154; задатчики КУРС (CKN1/VOR1, CKN2/VOR2) тогда - в задней части пульта. С ГРОЗА-154 и WXR-1000 органы управления на самом индикаторе, а на месте пульта ГРОЗА впереди справа от РУД стоят задатчики КУРС 1 / КУРС 2.",
           "Any radar in the radar spot of the centre panel (default GROZA-M-154). In the KONTUR layout the GROZA control panel (power, mode, range, tilt) sits on the pedestal at the front right of the throttles only with GROZA-M-154; the KURS course selectors (CKN1/VOR1, CKN2/VOR2) are then at the aft end of the pedestal. GROZA-154 and WXR-1000 have their controls on the indicator itself, and the KURS 1 / KURS 2 selectors take the place of the GROZA panel at the front right of the throttles.",
           "Dowolny radar w miejscu radaru na środkowej tablicy (domyślnie GROZA-M-154). W układzie KONTUR panel sterowania GROZA (zasilanie, tryb, zakres, pochylenie) jest na pulpicie środkowym, z przodu po prawej od dźwigni gazu, tylko z GROZA-M-154; zadajniki KURS (CKN1/VOR1, CKN2/VOR2) są wtedy w tylnej części pulpitu. GROZA-154 i WXR-1000 mają sterowanie na samym wskaźniku, a w miejscu panelu GROZA z przodu po prawej od dźwigni gazu są zadajniki KURS 1 / KURS 2.")
      : nullptr;
    static char rad_buf[1600];
    if (!rad_desc) {
      const bool ex = efb::experimental();
      snprintf(rad_buf, sizeof rad_buf,
               T3("Любая РЛС на месте РЛС в центре приборной доски (по умолчанию %s). С ГРОЗА-М-154 пульт РЛС (питание, режим, масштаб, наклон) стоит на пульте между пилотами впереди справа от РУД%s, а задатчики КУРС 1 / КУРС 2 переносятся в заднюю часть пульта. У ГРОЗА-154 и WXR-1000 органы управления на самом индикаторе, задатчики КУРС остаются впереди справа от РУД.",
                  "Any radar in the radar spot of the centre panel (default %s). With GROZA-M-154 the GROZA control panel (power, mode, range, tilt) sits on the pedestal at the front right of the throttles%s, and the KURS 1 / KURS 2 course selectors move to the aft end of the pedestal. GROZA-154 and WXR-1000 have their controls on the indicator itself; the KURS selectors stay at the front right of the throttles.",
                  "Dowolny radar w miejscu radaru na środkowej tablicy (domyślnie %s). Z GROZA-M-154 panel sterowania GROZA (zasilanie, tryb, zakres, pochylenie) jest na pulpicie środkowym z przodu po prawej od dźwigni gazu%s, a zadajniki KURS 1 / KURS 2 przechodzą do tylnej części pulpitu. GROZA-154 i WXR-1000 mają regulatory na samym wskaźniku; zadajniki KURS zostają z przodu po prawej od dźwigni gazu."),
               pl == 1 ? T3("ГРОЗА-154", "GROZA-154", "GROZA-154") : "WXR-1000",
               ex ? T3(", как в панели КОНТУР", ", as in the KONTUR layout", ", jak w układzie KONTUR") : "");
      rad_desc = rad_buf;
    }
    y = row_tiles(x, y, w, L(TX_cg_wxr), rad_desc,
                  O_RAD, 4, efb::groza_type(), [](int v) { efb::set_groza_type(v); });
  }
  if (!kln) {
    y = row_toggle(x, y, w, T3("Пульт НВУ на верхнем щитке", "Overhead NVU panel", "Panel NVU na panelu górnym"),
                   T3("Пульт управления НВУ над приборной доской. Выключите для кабины без НВУ (пустая панель).",
                      "The NVU control panel on the overhead. Turn it off for a cockpit without the NVU (blank panel).",
                      "Panel sterowania NVU na panelu górnym. Wyłącz dla kokpitu bez NVU (pusta płyta)."),
                   nullptr, efb::nvu_ovhd_shown(), [](const Hit &, float, float) { efb::set_nvu_ovhd_shown(!efb::nvu_ovhd_shown()); });
  }
  if (efb::radar_eff() != efb::RADAR_WXR) {
    y = row_value(x, y, w, T3("Прогрев РЛС ГРОЗА", "GROZA warm-up", "Nagrzewanie radaru GROZA"),
                  T3("Около 2-2,5 мин: питание РЛС включено, переключатель режимов в положении «Г» (готовность). В режимах погоды прогрев не идёт.",
                     "About 2-2.5 min with the radar power ON and the mode knob at READY (G). It does not warm up in the weather modes.",
                     "Około 2-2,5 min przy włączonym zasilaniu radaru i przełączniku trybów w pozycji GOTOWOŚĆ (G). W trybach pogody nie nagrzewa się."),
                  nullptr, groza_warm_text());
    static double next_tick = 0;
    if (UI_now >= next_tick) { next_tick = UI_now + 1.0; later(1.0, [] { dirty(); }); }
  }
  {
    static Opt O_GEN[3];
    O_GEN[0] = {2, T3("1990-е", "1990s", "Lata 90."), nullptr, nullptr};
    O_GEN[1] = {0, T3("2000-е", "2000s", "Lata 2000."), nullptr, nullptr};
    O_GEN[2] = {1, T3("2010-е", "2010s", "Lata 2010."), nullptr, nullptr};
    static Opt O_ALT[4];
    for (int k = 0; k < 3; k++) O_ALT[k] = O_GEN[k];
    O_ALT[3] = {3, T3("ВБЭ-СМ", "VBE-SM", "VBE-SM"), nullptr, nullptr};
    y = row_tiles(x, y, w, T3("Высотомеры", "Altimeters", "Wysokościomierze"),
                 T3("2010-е: цифровые ВБЭ-2А с круглой шкалой; ВБЭ-СМ: тот же прибор с чёрным экраном; 2000-е: ВБЭ-СВС; 1990-е: старые приборы. Оба пилота.",
                    "2010s: digital VBE-2A with the round LCD scale; VBE-SM: the same unit with a black screen; 2000s: VBE-SVS units; 1990s: older units. Both pilots.",
                    "Lata 2010.: cyfrowe VBE-2A z okrągłą skalą; VBE-SM: ten sam przyrząd z czarnym ekranem; lata 2000.: VBE-SVS; lata 90.: starsze przyrządy. Obaj piloci."),
                 O_ALT, 4, efb::vbe_type(), [](int v) { efb::set_vbe_type(v); });
    y = row_tiles(x, y, w, T3("Вариометры / TCAS", "VSI / TCAS", "Wariometry / TCAS"),
                 T3("2010-е: ЖК-индикаторы вертикальной скорости и TCAS; 2000-е: нынешние; 1990-е: старые приборы. Оба пилота.",
                    "2010s: LCD vertical speed and traffic indicators; 2000s: current units; 1990s: older units. Both pilots.",
                    "Lata 2010.: wskaźniki LCD prędkości pionowej i TCAS; lata 2000.: obecne; lata 90.: starsze przyrządy. Obaj piloci."),
                 O_GEN, 3, efb::vsi_type(), [](int v) { efb::set_vsi_type(v); });
  }
  y = group(x, y, TX_se_g_sync);
  set_list(O_SYNC, {TX_se_sync_off, TX_se_sync_cpt, TX_se_sync_fo});
  y = row_list(x, y, w, L(TX_cg_sync_baro), L(TX_se_baro_desc), L(TX_se_baro_info), nullptr, O_SYNC, 3, cyc_get(CFG("sync_baro")),
               [](int v) { cycle_to(CFG("sync_baro"), "t154cfg/changesyncbaro", v, 3); });
  y = row_list(x, y, w, L(TX_cg_sync_lights), L(TX_se_lights_desc), L(TX_se_lights_info), nullptr, O_SYNC, 3, cyc_get(CFG("sync_lights")),
               [](int v) { cycle_to(CFG("sync_lights"), "t154cfg/changesynclights", v, 3); });
  return livery_save(x, y, w);
}
static void spread_by(float d) { D id = EDR("tu154b2/custom/engines/thro_spread"); set(id, clampf((float)get(id) + d, 0, 1)); }
static float sec_controls(float x, float y, float w) {
  y = sec_title(x, y, w, TX_se_controls, TX_se_controls_sub);
  O_NW[0] = {0, L(TX_se_nw_yaw), nullptr, nullptr};
  O_NW[1] = {1, L(TX_se_nw_tiller), nullptr, nullptr};
  y = row_list(x, y, w, L(TX_cg_nosewheel), L(TX_se_nw_desc), L(TX_se_nw_info), nullptr, O_NW, 2, ri(get(EDR("tu154b2/custom/have_pedals"))),
               [](int v) { set(EDR("tu154b2/custom/have_pedals"), v); });
  y = row_stepper(x, y, w, L(TX_cg_spread), L(TX_se_spread_desc), L(TX_se_spread_info), fmt("%.1f", get(EDR("tu154b2/custom/engines/thro_spread"))),
                  [](const Hit &, float, float) { spread_by(-0.1f); }, [](const Hit &, float, float) { spread_by(0.1f); });
  return y + 20;
}
static float sec_cockpit(float x, float y, float w) {
  y = sec_title(x, y, w, TX_se_cockpit, TX_se_cockpit_sub);
  y = row_value(x, y, w, L(TX_st_cockpit),
                #ifdef T154_MSFS2020
                T3("Кабина задаётся ливреей: бежевая польская кабина - ливрея \"[PL cockpit]\", надписи на английском - ливрея \"[EN cockpit]\" (меню ливрей MSFS).",
                   "The cockpit follows the livery: the beige Polish cockpit is the \"[PL cockpit]\" livery, English panel labels the \"[EN cockpit]\" livery (MSFS livery menu).",
                   "Kokpit zależy od malowania: beżowy polski kokpit to malowanie \"[PL cockpit]\", angielskie napisy to malowanie \"[EN cockpit]\" (menu malowań MSFS)."),
#else
                T3("Кабину выбирают вариантом самолёта (English cockpit / Polish cockpit) или ливреей \"[EN cockpit]\" / \"[PL cockpit]\".",
                   "Choose the cockpit with the aircraft variant (English cockpit / Polish cockpit) or with an \"[EN cockpit]\" / \"[PL cockpit]\" livery.",
                   "Kokpit wybiera się wariantem samolotu (English cockpit / Polish cockpit) albo malowaniem \"[EN cockpit]\" / \"[PL cockpit]\"."),
#endif
                nullptr, ri(get(EDR("tu154b2/custom/cockpit/look"))) == 1 ? L(TX_st_cockpit_beige) : L(TX_st_cockpit_green));
  y = row_toggle(x, y, w, T3("Сохранять состояние самолёта", "Save the aircraft state", "Zapisuj stan samolotu"),
                 T3("Положение ручек, радио, топливо, отказы и износ переходят в следующий полёт. Выключено: каждая загрузка начинается с исправного самолёта и настроек по умолчанию.",
                    "Knobs, radios, fuel, failures and wear carry over to the next flight. Off: every load starts with a serviceable aircraft in its default condition.",
                    "Pokrętła, radia, paliwo, usterki i zużycie przechodzą do następnego lotu. Wyłączone: każde wczytanie zaczyna się od sprawnego samolotu w stanie domyślnym."),
                 nullptr, efb::save_state_on(), [](const Hit &, float, float) { efb::set_save_state_on(!efb::save_state_on()); });
  return livery_save(x, y, w);
}
static float sec_cabin(float x, float y, float w) {
  y = sec_title(x, y, w, TX_se_cabin, TX_se_cabin_sub);
  y = row_toggle(x, y, w, L(TX_st_cabin),
                 T3("Салон за дверью кабины и в окнах. Выключите, если не нужен: меньше нагрузка на видеокарту.",
                    "The passenger cabin behind the cockpit door and through the windows. Turn it off if you don't need it: less load on the graphics card.",
                    "Kabina pasażerska za drzwiami kokpitu i w oknach. Wyłącz, jeśli niepotrzebna: mniejsze obciążenie karty graficznej."),
                 nullptr, efb::cabin_shown(), [](const Hit &, float, float) { efb::set_cabin_shown(!efb::cabin_shown()); });
  y = group(x, y, TX_se_g_cabin_lights);
  y = row_toggle(x, y, w, L(TX_cg_cab_main), nullptr, nullptr, get(EDR("sim/custom/cabin/cent_light_efb")) != 0,
                 [](const Hit &, float, float) { cmd_once("t154/cabin_light_main"); });
  y = row_toggle(x, y, w, L(TX_cg_cab_side), nullptr, nullptr, get(EDR("sim/custom/cabin/side_light_efb")) != 0,
                 [](const Hit &, float, float) { cmd_once("t154/cabin_light_side"); });
  y = row_toggle(x, y, w, L(TX_cg_cab_stby), nullptr, nullptr, get(EDR("sim/custom/cabin/stby_light_efb")) != 0,
                 [](const Hit &, float, float) { cmd_once("t154/cabin_light_stndby"); });
  return y + 20;
}
enum { N_REAL = 3, REAL_ALTIM = 1 };
static const char *const REAL_DR[N_REAL] = {"sim/custom/t154cfg/slow_vario", "sim/custom/t154cfg/ppd_icing", "sim/custom/t154cfg/apu_heat_start"};
static const char *const REAL_CMD[N_REAL] = {"t154cfg/slow_vario", "t154cfg/ppd_icing", "t154cfg/apu_start_heat"};
static const int REAL_LAB[N_REAL] = {TX_cg_vario, TX_cg_altim, TX_cg_airflow};
static const int REAL_DESC[N_REAL] = {TX_se_vario_desc, TX_se_altim_desc, TX_se_airflow_desc};
static float sec_realism(float x, float y, float w) {
  y = sec_title(x, y, w, TX_se_realism, TX_se_realism_sub);
  set_list(O_FAIL, {TX_off, TX_low, TX_medium, TX_high});
  y = row_list(x, y, w, L(TX_cg_failures), L(TX_se_fail_desc), L(TX_se_fail_info), nullptr, O_FAIL, 4, cyc_get(EDR("tu154b2/custom/failures/failures_enabled")),
               [](int v) { cycle_to(EDR("tu154b2/custom/failures/failures_enabled"), "t154_efb/x/failures_cycle", v, 4); });
  static D ids[N_REAL];
  static bool ok = false;
  if (!ok) { for (int k = 0; k < N_REAL; k++) ids[k] = efb::dr(REAL_DR[k]); ok = true; }
  for (int k = 0; k < N_REAL; k++) {
    y = row_toggle(x, y, w, L((Tx)REAL_LAB[k]), L((Tx)REAL_DESC[k]), nullptr, get(ids[k]) != 0, [](const Hit &h, float, float) { cmd_once(REAL_CMD[h.a]); }, k);
    if (k == REAL_ALTIM && get(ids[k]) != 0)
      y = row_slider(x, y, w, T3("Разброс высотомеров", "Altimeter scatter", "Rozrzut wysokościomierzy"),
                     T3("Насколько показания высотомеров расходятся между собой: 0 % — одинаковые, 100 % — полные погрешности приборов.",
                        "How far the altimeters may disagree: 0 % = all the same, 100 % = full instrument errors.",
                        "Jak bardzo wysokościomierze mogą się różnić: 0 % = jednakowo, 100 % = pełne błędy przyrządów."),
                     (float)alt_scatter(), 5);
  }
  return livery_save(x, y, w);
}
static float sec_ground(float x, float y, float w) {
  y = sec_title(x, y, w, TX_se_ground, TX_se_ground_sub);
  y = row_toggle(x, y, w, T3("Модели наземных служб", "Ground service models", "Modele obsługi naziemnej"),
                 T3("Машины, трапы, стремянки и АПА самолёта. Выключите, если используете отдельное дополнение для наземного обслуживания: модели исчезнут, службы продолжат работать. Колодки и заглушки остаются.",
                    "The aircraft's own vehicles, stairs, ladders and GPU cart. Switch off if you use a separate ground services add-on: the models disappear, the services still work. Chocks and covers stay.",
                    "Własne pojazdy, schody, drabinki i agregat GPU samolotu. Wyłącz, jeśli używasz osobnego dodatku obsługi naziemnej: modele znikną, usługi nadal działają. Kliny i osłony zostają."),
                 nullptr, !efb::gse_hidden(), [](const Hit &, float, float) { efb::set_gse_hidden(!efb::gse_hidden()); });
  set_list(O_VEH, {TX_cg_default, TX_cg_civil, TX_cg_military});
  y = row_list(x, y, w, L(TX_cg_gnd_veh), L(TX_se_veh_desc), L(TX_se_veh_info), nullptr, O_VEH, 3, cyc_get(EDR("sim/custom/t154_efb/ground_veh_type")),
               [](int v) { cycle_to(EDR("sim/custom/t154_efb/ground_veh_type"), "t154cfg/changetech", v, 3); });
  y = row_toggle(x, y, w, L(TX_cg_autoladder), L(TX_se_autoladder_desc), nullptr, get(CFG("hide_autoladder")) == 0,
                 [](const Hit &, float, float) { cmd_once("t154cfg/changeautoladder"); });
  y = row_toggle(x, y, w, L(TX_cg_antenna), L(TX_se_antenna_desc), nullptr, get(CFG("hide_antenna")) == 0,
                 [](const Hit &, float, float) { cmd_once("t154cfg/changeantenna"); });
  return livery_save(x, y, w);
}

static const char *exp_title() { return T3("Экспериментальное", "Experimental", "Eksperymentalne"); }
static float sec_experimental(float x, float y, float w) {
  text(x, y + 20, exp_title(), 30, false, TL, C.text);
  y += 50;
  {
    static Lines LL;
    wrap(T3("Функции, которые ещё в разработке. Они могут быть неполными и измениться в следующих версиях.",
            "Features that are still being developed. They may be incomplete and may change in later versions.",
            "Funkcje, które są jeszcze w przygotowaniu. Mogą być niekompletne i zmienić się w kolejnych wersjach."), 16, false, fminf(w, 760), LL);
    for (int n = 0; n < LL.n; n++) text(x, y + n * 22 + 8, LL.s[n], 16, false, TL, C.text2);
    y += LL.n * 22 + 10;
  }
  y = row_toggle(x, y, w, T3("Экспериментальные варианты авионики", "Enable experimental panel avionics options",
                             "Włącz eksperymentalne opcje awioniki panelu"),
                 T3("Открывает компоновку панели КОНТУР (Авионика > Панели). В разработке.",
                    "Unlocks the KONTUR panel layout (Avionics > Panels). Work in progress.",
                    "Odblokowuje układ panelu KONTUR (Awionika > Panele). W przygotowaniu."),
                 nullptr, efb::experimental(), [](const Hit &, float, float) {
                   const bool was_kontur = efb::panel_layout() == 2;
                   efb::set_experimental(!efb::experimental());
                   if (was_kontur && efb::panel_layout() != 2) efb::toast(T3("Панели", "Panels", "Panele"), "KLN 90B + GROZA", GL_check);
                 });
  return y + 20;
}
enum { GL_X_FLASK = -2 };
static void nav_glyph(int gl, float x, float y, float s, Col c) {
  if (gl != GL_X_FLASK) { glyph(gl, x, y, s, c); return; }
  const float t = fmaxf(1.5f, s / 13);
  const float nl = x + s * 0.39f, nr = x + s * 0.61f, nt = y + s * 0.12f, nb = y + s * 0.42f, bl = x + s * 0.12f, br = x + s * 0.88f, bb = y + s * 0.90f;
  line(x + s * 0.30f, nt, x + s * 0.70f, nt, t, c);
  line(nl, nt, nl, nb, t, c); line(nr, nt, nr, nb, t, c);
  line(nl, nb, bl, bb, t, c); line(nr, nb, br, bb, t, c); line(bl - t / 2, bb, br + t / 2, bb, t, c);
  const float ly = y + s * 0.64f, k = (ly - nb) / (bb - nb);
  const float liq[8] = {nl + (bl - nl) * k, ly, nr + (br - nr) * k, ly, br, bb, bl, bb};
  poly(liq, 4, c);
}

typedef float (*PageFn)(float x, float y, float w);
struct Nav { int title, glyph, head; PageFn fn; };
enum { SET_N = 13 };
static const Nav SET_NAV[SET_N] = {
  {TX_st_display, GL_brightness, -1, st_display}, {TX_st_personal, GL_image, -1, st_personal}, {TX_st_language, GL_globe, -1, st_language},
  {TX_st_sound, GL_volume, -1, st_sound}, {TX_st_accounts, GL_user, -1, st_accounts}, {TX_se_avionics, GL_send, TX_se_aircraft, sec_avionics},
  {TX_se_controls, GL_rotate, -1, sec_controls}, {TX_se_cockpit, GL_plane, -1, sec_cockpit}, {TX_se_cabin, GL_g_window, -1, sec_cabin},
  {TX_se_realism, GL_warn, -1, sec_realism}, {TX_se_ground, GL_g_tug, -1, sec_ground}, {-1, GL_X_FLASK, -1, sec_experimental},
  {TX_st_about, GL_info, -1, st_about}};
static const char *nav_title(const Nav &n) { return n.title < 0 ? exp_title() : L((Tx)n.title); }
static const int SET_OLD[6] = {1, 2, 3, 4, 5, SET_N};
static float NAV_H[2] = {0, 0}, PAGE_H[SET_N];
void app_settings(float w, float h, int i) {
  if (SET_PAGE != 0) {
    int k = SET_PAGE > 0 && SET_PAGE <= 6 ? SET_OLD[SET_PAGE - 1] : SET_PAGE < 0 ? -SET_PAGE : 1;
    set_tab(i - 1, k);
    SET_PAGE = 0;
  }
  int sel = get_tab(i - 1);
  if (sel < 1 || sel > SET_N) sel = 1;
  bool narrow = w < 820;
  float navw = narrow ? 70 : 280;
  rect(0, 0, navw, h, C.nav);
  float nh = NAV_H[narrow] > 0 ? NAV_H[narrow] : h, nmax;
  float ns = scroll_area(50, 0, 0, navw, h, nh, &nmax);
  push_clip(0, 0, navw, h);
  push(0, -ns);
  float yy = 14;
  for (int k = 1; k <= SET_N; k++) {
    const Nav &n = SET_NAV[k - 1];
    if (n.head >= 0) {
      if (narrow) { rect(14, yy + 6, navw - 28, 1, C.line); yy += 14; }
      else { text(20, yy + 22, L((Tx)n.head), 14, true, TL, C.text3); yy += 38; }
    } else if (k == 1 && !narrow) { text(20, yy + 22, L(TX_se_laptop), 14, true, TL, C.text3); yy += 38; }
    if (k == sel) { rect(0, yy, navw, 48, rgba(0, 0, 0, 0.06f)); rect(0, yy + 9, 4, 30, C.accent); }
    nav_glyph(n.glyph, 20, yy + 11, 26, C.text);
    if (!narrow) text(62, yy + 24, fit(nav_title(n), 19, k == sel, navw - 72), 19, k == sel, TL, C.text);
    Hit &r = hit(0, yy, navw, 48, [](const Hit &h, float, float) { set_tab(h.b - 1, h.a); SELP.on = false; INFO.on = false; }, k, i);
    if (narrow) r.tip = nav_title(n);
    yy += 50;
  }
  pop(0, -ns);
  pop_clip();
  NAV_H[narrow] = yy + 14;
  scrollbar(navw - 8, 4, h - 8, ns, nmax, h, 50);
  float ch = PAGE_H[sel - 1] > 0 ? PAGE_H[sel - 1] : h, maxs;
  push_clip(navw, 0, w - navw, h);
  float s = scroll_area(50 + sel, navw, 0, w - navw, h, ch, &maxs);
  if ((SELP.on && SELP.s != s) || (INFO.on && INFO.s != s)) { SELP.on = false; INFO.on = false; }
  SET_S = s;
  push(0, -s);
  PAGE_H[sel - 1] = SET_NAV[sel - 1].fn(navw + 36, 20, w - navw - 72) + 20;
  pop(0, -s);
  pop_clip();
  scrollbar(w - 9, 4, h - 8, s, maxs, h, 50 + sel);
  draw_select_popup(w, h);
  draw_info(w, h);
}

}
}
