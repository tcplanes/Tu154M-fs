#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "apps.h"
#include "core/sim_label.h"

namespace t154 {
namespace efbg {

using namespace efb;

const App APPS[NAPP + 1] = {
  {"", -1, 0, 0, 0, true},
  {"checklist", IC_X_CHECKLIST, TX_X_CHECKLIST, 560, 640, false},
  {"load", IC_load, TX_app_load, 720, 600, false},
  {"calc", IC_calc, TX_app_calc, 660, 560, false},
  {"speeds", IC_speeds, TX_app_speeds, 620, 520, false},
  {"ground", IC_ground, TX_app_ground, 640, 600, false},
  {"callouts", IC_config, TX_snd_callouts, 560, 560, false},
  {"simbrief", IC_simbrief, TX_app_simbrief, 700, 560, false},
  {"settings", IC_settings, TX_app_settings, 640, 520, false},
  {"fail", IC_fail, TX_app_fail, 700, 560, false},
  {"kneeboard", IC_kneeboard, TX_app_kneeboard, 640, 560, false},
  {"study", IC_thispc, TX_app_study, 760, 520, false},
  {"charts", IC_charts, TX_app_charts, 760, 560, !T154_HAS_CHARTS},
};
static int napp_shown() { int n = 0; for (int i = 1; i <= NAPP; i++) if (!APPS[i].hidden) n++; return n; }

#define ST(i) W_ST[(i) - 1]
#define WZ(i) W_Z[(i) - 1]
#define WM(i) W_MAX[(i) - 1]
#define WR(i, k) W_R[4 * ((i) - 1) + (k)]

struct Sh { bool power_menu, bright_fly, sound_fly, task_view; int desk_sel; bool lang_fly; };
static Sh SH = {};

float desk_h() { return G.H - TASKBAR_H; }

static void win_rect_px(int i, float &x, float &y, float &w, float &h) {
  float W = G.W, H = desk_h();
  if (WM(i) == 1 || G.W < G.H) { x = 0; y = 0; w = W; h = H; return; }
  float rx = WR(i, 0), ry = WR(i, 1), rw = WR(i, 2), rh = WR(i, 3);
  if (rw <= 0.05f || rh <= 0.05f) { rx = 0.08f + 0.03f * i; ry = 0.04f + 0.03f * i; rw = 0.62f; rh = 0.78f; }
  const App &a = APPS[i];
  float pw = fmaxf(a.minw, rw * W), ph = fmaxf(a.minh, rh * H);
  pw = fminf(pw, W); ph = fminf(ph, H);
  x = fmaxf(-pw + 120, fminf(W - 120, rx * W));
  y = fmaxf(0, fminf(H - TITLE_H, ry * H));
  w = pw; h = ph;
}
static int win_order(int out[NAPP]) {
  int n = 0;
  for (int i = 1; i <= NAPP; i++) if (ST(i) == 1 && !APPS[i].hidden) out[n++] = i;
  for (int a = 1; a < n; a++) { int v = out[a], b = a - 1; while (b >= 0 && WZ(out[b]) > WZ(v)) { out[b + 1] = out[b]; b--; } out[b + 1] = v; }
  return n;
}
int win_focused() { int o[NAPP]; int n = win_order(o); return n ? o[n - 1] : 0; }
void win_front(int i) {
  int m = 0;
  for (int k = 1; k <= NAPP; k++) if (WZ(k) > m) m = WZ(k);
  if (WZ(i) != m || m == 0) {
    WZ(i) = m + 1;
    if (m > 200) {
      int l[NAPP];
      for (int k = 0; k < NAPP; k++) l[k] = k + 1;
      for (int a = 1; a < NAPP; a++) { int v = l[a], b = a - 1; while (b >= 0 && WZ(l[b]) > WZ(v)) { l[b + 1] = l[b]; b--; } l[b + 1] = v; }
      for (int n = 0; n < NAPP; n++) WZ(l[n]) = n + 1;
    }
    push_windows();
  }
}
void win_open(int i) {
  if (i < 1 || i > NAPP || APPS[i].hidden) return;
  if (ST(i) != 1) ST(i) = 1;
  if (WR(i, 2) <= 0.05f) {
    int n = 0;
    for (int k = 1; k <= NAPP; k++) if (ST(k) == 1) n++;
    WR(i, 0) = 0.10f + 0.035f * (n % 6); WR(i, 1) = 0.05f + 0.04f * (n % 6); WR(i, 2) = 0.66f; WR(i, 3) = 0.84f;
  }
  set_start_menu(0);
  win_front(i);
  push_windows();
}
void win_close(int i) { ST(i) = 0; WM(i) = 0; push_windows(); }
static void win_min(int i) { ST(i) = 2; push_windows(); }
static void win_toggle_max(int i) { WM(i) = 1 - WM(i); push_windows(); }
static void win_taskbar(int i) {
  if (ST(i) == 1 && win_focused() == i) win_min(i);
  else if (ST(i) == 0) win_open(i);
  else { ST(i) = 1; win_front(i); set_start_menu(0); push_windows(); }
}

static void draw_toasts() {
  float y = desk_h() - 16;
  for (int k = TOAST_N - 1; k >= 0; k--) {
    const Toast &t = TOASTS[k];
    double age = UI_now - t.t;
    if (age >= 6 || age < 0) continue;
    float w = fminf(420, G.W - 32), h = 104;
    float slide = (float)fmin(1, age / 0.25);
    float x = G.W - 16 - w * slide;
    y -= h + 10;
    shadow(x, y, w, h, 2, 1.4f);
    rect(x, y, w, h, rgba(0.17f, 0.17f, 0.18f, 0.97f));
    rrect(x + 16, y + 18, 40, 40, 4, C.accent);
    glyph(t.glyph, x + 22, y + 24, 28, C.white);
    text(x + 72, y + 30, fit(t.title, 21, true, w - 90), 21, true, TL, C.white);
    static Lines L2;
    wrap(t.msg, 18, false, w - 90, L2, 2);
    for (int n = 0; n < L2.n; n++) text(x + 72, y + 34 + (n + 1) * 23, fit(L2.s[n], 18, false, w - 90), 18, false, TL, rgba(0.8f, 0.8f, 0.82f));
    hit(x, y, w, h, [](const Hit &h, float, float) { toast_close(h.a); }, k);
  }
}

void draw_wallpaper(float dim) {
  static int cur_k = -1, cur_img = 0;
  int k = wallpaper_index();
  if (k != cur_k) { cur_k = k; cur_img = g::image(fmt("efb_win/%s", wallpaper_file(k))); }
  int tw, th;
  if (cur_img && g::tex_size(cur_img, tw, th) && tw > 0 && th > 0) {
    float ca = G.W / G.H, cw = (float)tw, ch = tw / ca;
    if (ch > th) { ch = (float)th; cw = th * ca; }
    Col c = dim > 0 ? rgba(dim, dim, dim) : WHITE_;
    texpart(cur_img, 0, 0, G.W, G.H, (tw - cw) / 2, (th - ch) / 2, cw, ch, c);
  } else {
    rect(0, 0, G.W, G.H, rgba(0.0f, 0.28f, 0.50f));
    if (cur_img) texpart(cur_img, 0, 0, G.W, G.H, 0, 0, 1, 1, rgba(0, 0, 0, 0));
  }
}

static void draw_boot() {
  rect(0, 0, G.W, G.H, C.black);
  double t = disp_t();
  if (t < 0.8) return;
  float s = fminf(G.W, G.H) * 0.22f;
  win_logo(G.W / 2 - s / 2, G.H * 0.40f - s / 2, s, rgba(0.0f, 0.47f, 0.84f));
  if (t > 1.6) spinner(G.W / 2, G.H * 0.72f, 22, C.white);
}
static void draw_shutdown() {
  rect(0, 0, G.W, G.H, rgba(0.0f, 0.30f, 0.55f));
  spinner(G.W / 2 - 110, G.H / 2, 18, C.white);
  text(G.W / 2 - 70, G.H / 2, L(TX_shutting_down), 28, false, TL, C.white);
}

struct DeskItem { int icon, title; int kind, app; bool link; float x, y; };
static void desk_tap(const Hit &h, float, float) {
  SH.desk_sel = h.a;
  switch (h.b) {
    case 1: win_open(A_SETTINGS); SET_PAGE = 6; break;
    case 2: toast(L(TX_recycle_bin), L(TX_recycle_empty), GL_info); break;
    case 3: set_dark(!dark()); break;
    default: win_open((int)(intptr_t)h.p); break;
  }
}
static void draw_desktop_icons() {
  const float cell_w = 132, cell_h = 128;
  int rows = (int)fmaxf(1, floorf((desk_h() - 16) / cell_h) - 1);
  DeskItem items[20]; int n = 0;
  items[n++] = {IC_thispc, TX_this_pc, 1, 0, false, -1, 0};
  items[n++] = {IC_recycle, TX_recycle_bin, 2, 0, false, -1, 0};
  for (int i = 1; i <= NAPP; i++) if (i != A_SETTINGS && !APPS[i].hidden) items[n++] = {APPS[i].icon, APPS[i].title, 0, i, true, -1, 0};
  float by = 12 + rows * cell_h;
  items[n++] = {IC_settings, TX_app_settings, 0, A_SETTINGS, true, 10, by};
  items[n++] = {-1, C.dark ? TX_light_mode : TX_dark_mode, 3, 0, false, 10 + cell_w, by};
  for (int k = 1; k <= n; k++) {
    const DeskItem &it = items[k - 1];
    int col = (k - 1) / rows, rw = (k - 1) % rows;
    float x = 10 + col * cell_w, y = 12 + rw * cell_h;
    if (it.x >= 0) { x = it.x; y = it.y; }
    if (SH.desk_sel == k) { rect(x + 4, y, cell_w - 8, cell_h - 6, rgba(0.6f, 0.8f, 1, 0.25f)); frame(x + 4, y, cell_w - 8, cell_h - 6, rgba(0.6f, 0.8f, 1, 0.5f)); }
    if (it.kind == 3) {
      float cx = x + cell_w / 2, cy = y + 42;
      circle(cx, cy, 31, rgba(0.12f, 0.12f, 0.14f)); arc(cx, cy, 0, 31, 90, 180, rgba(0.98f, 0.98f, 0.98f));
      ring(cx, cy, 33, 3, rgba(1, 1, 1, 0.9f));
      glyph(C.dark ? GL_brightness : GL_moon, cx - 1 + (C.dark ? -27 : 3), cy - 12, 24, C.dark ? rgba(0.12f, 0.12f, 0.14f) : C.white);
    } else icon(it.icon, x + (cell_w - 72) / 2, y + 6, 72);
    if (it.link) glyph(GL_shortcut, x + (cell_w - 72) / 2, y + 56, 22);
    static Lines LL;
    wrap(L((Tx)it.title), 18, false, cell_w - 8, LL, 2);
    int nl = LL.n; float tw = 0;
    const char *strs[2] = {"", ""};
    for (int q = 0; q < nl; q++) { strs[q] = fit(LL.s[q], 18, false, cell_w - 6); tw = fmaxf(tw, measure(strs[q], 18)); }
    if (nl > 0) { float pw = fminf(cell_w - 2, tw + 14); rrect(x + (cell_w - pw) / 2, y + 92 - 12, pw, nl * 21 + 3, 6, rgba(0, 0, 0, 0.55f)); }
    for (int q = 0; q < nl; q++) {
      text(x + cell_w / 2 + 1, y + 92 + q * 21 + 1, strs[q], 18, false, TC, rgba(0, 0, 0, 0.75f));
      text(x + cell_w / 2, y + 92 + q * 21, strs[q], 18, false, TC, C.white);
    }
    hit(x, y, cell_w, cell_h - 4, desk_tap, k, it.kind, (void *)(intptr_t)it.app);
  }
}

static void title_drag(const Hit &h, float dx, float dy, float, float) {
  int i = h.a;
  if (h.b) return;
  float W = G.W, H = desk_h();
  float bx = WR(i, 0), by = WR(i, 1);
  if (WR(i, 2) <= 0.05f) { float px, py, pw, ph; win_rect_px(i, px, py, pw, ph); WR(i, 2) = pw / W; WR(i, 3) = ph / H; bx = px / W; by = py / H; }
  WR(i, 0) = fmaxf(-0.4f, fminf(0.92f, bx + dx / W));
  WR(i, 1) = fmaxf(0, fminf(0.92f, by + dy / H));
  push_windows(true);
}
static void grip_drag(const Hit &h, float dx, float dy, float, float) {
  int i = h.a;
  float W = G.W, H = desk_h();
  if (WR(i, 2) <= 0.05f) { float px, py, pw, ph; win_rect_px(i, px, py, pw, ph); WR(i, 0) = px / W; WR(i, 1) = py / H; WR(i, 2) = pw / W; WR(i, 3) = ph / H; }
  WR(i, 2) = fmaxf(APPS[i].minw / W, fminf(1, WR(i, 2) + dx / W));
  WR(i, 3) = fmaxf(APPS[i].minh / H, fminf(1, WR(i, 3) + dy / H));
  push_windows(true);
}
static void front_down(const Hit &h, float, float) { if (win_focused() != h.a) win_front(h.a); }
static void draw_window(int i, bool focused) {
  const App &a = APPS[i];
  float x, y, w, h;
  win_rect_px(i, x, y, w, h);
  bool maxed = WM(i) == 1 || G.W < G.H;
  if (!maxed) shadow(x, y, w, h, 0, focused ? 2.2f : 1.2f);
  rect(x, y, w, h, C.win_bg);
  rect(x, y, w, TITLE_H, focused ? C.title : C.title_in);
  icon(a.icon, x + 12, y + 9, 28);
  Col tcol = focused ? C.text : C.text3;
  text(x + 50, y + TITLE_H / 2, fit(L((Tx)a.title), 20, false, w - 50 - 3 * 58), 20, false, TL, tcol);
  Hit &t = hit(x, y, w - 3 * 58, TITLE_H);
  t.nosound = true; t.a = i; t.b = maxed; t.down = front_down; t.drag = title_drag;
  float bx = x + w - 58;
  auto cap = [&](int gl, HitFn fn, bool close) {
    uint32_t id = hid("cap", gl * 16 + i);
    bool dn = pressed_id(id);
    if (dn) rect(bx, y, 58, TITLE_H, close ? C.red : rgba(0, 0, 0, 0.12f));
    glyph(gl, bx + 17, y + 11, 24, (dn && close) ? C.white : tcol);
    Hit &r = hit(bx, y, 58, TITLE_H, fn, i);
    r.id = id;
    bx -= 58;
  };
  cap(GL_close, [](const Hit &h, float, float) { win_close(h.a); }, true);
  if (G.W > G.H) cap(WM(i) == 1 ? GL_restore : GL_max, [](const Hit &h, float, float) { win_toggle_max(h.a); }, false);
  cap(GL_min, [](const Hit &h, float, float) { win_min(h.a); }, false);
  if (focused && !maxed) frame(x, y, w, h, alpha(C.accent, 0.9f));
  else if (!maxed) frame(x, y, w, h, rgba(0.6f, 0.6f, 0.6f, 0.6f));
  if (!maxed) {
    Hit &gr = hit(x + w - 28, y + h - 28, 28, 28);
    gr.nosound = true; gr.a = i; gr.drag = grip_drag;
    for (int k = 0; k <= 2; k++) { rect(x + w - 8 - k * 6, y + h - 8, 3, 3, C.text3); if (k > 0) rect(x + w - 8, y + h - 8 - k * 6, 3, 3, C.text3); }
  }
  Hit &c = hit(x, y + TITLE_H, w, h - TITLE_H);
  c.nosound = true; c.a = i; c.down = front_down;
  push_clip(x, y + TITLE_H, w, h - TITLE_H);
  push(x, y + TITLE_H);
  app_draw(i, w, h - TITLE_H);
  pop(x, y + TITLE_H);
  pop_clip();
}

static void draw_taskbar() {
  float y = G.H - TASKBAR_H;
  rect(0, y, G.W, TASKBAR_H, C.bar);
  rect(0, y, G.W, 1, rgba(1, 1, 1, 0.06f));
  bool so = start_menu() == 1;
  if (so) rect(0, y, 64, TASKBAR_H, C.bar_sel);
  win_logo(20, y + 18, 24, so ? C.accent : C.white);
  hit(0, y, 64, TASKBAR_H, [](const Hit &, float, float) { set_start_menu(1 - start_menu()); SH.power_menu = false; });
  float sx = 64, sw = G.W > G.H ? 300 : 0;
  if (sw > 0) {
    rect(sx, y + 8, sw, TASKBAR_H - 16, rgba(0.95f, 0.95f, 0.95f, 0.95f));
    glyph(GL_search, sx + 12, y + 18, 24, C.text2);
    text(sx + 46, y + TASKBAR_H / 2, fit(L(TX_search_hint), 19, false, sw - 56), 19, false, TL, C.text2);
    hit(sx, y, sw, TASKBAR_H, [](const Hit &, float, float) { set_start_menu(1); });
  }
  float tvx = sx + sw;
  if (SH.task_view) rect(tvx, y, 54, TASKBAR_H, C.bar_sel);
  glyph(GL_task, tvx + 13, y + 16, 28, C.white);
  hit(tvx, y, 54, TASKBAR_H, [](const Hit &, float, float) { SH.task_view = !SH.task_view; set_start_menu(0); });
  float rx = G.W - 10;
  rect(rx, y, 10, TASKBAR_H, rgba(1, 1, 1, 0.04f)); rect(rx, y + 12, 1, TASKBAR_H - 24, rgba(1, 1, 1, 0.25f));
  hit(rx, y, 10, TASKBAR_H, [](const Hit &, float, float) { for (int i = 1; i <= NAPP; i++) if (ST(i) == 1) ST(i) = 2; push_windows(); });
  rx -= 50;
  glyph(GL_bell, rx + 11, y + 16, 28, C.white);
  hit(rx, y, 50, TASKBAR_H, [](const Hit &, float, float) { toast(L(TX_notif_title), L(TX_notif_none), GL_bell); });
  int hh, mm; char dl[96], ds[32];
  efb::clock(hh, mm, dl, sizeof dl, ds, sizeof ds);
  float cw = 116;
  rx -= cw;
  textf(rx + cw / 2, y + 19, 18, false, TC, C.white, "%d:%02d", hh, mm);
  text(rx + cw / 2, y + 41, ds, 16, false, TC, C.white);
  rx -= 62;
  static const char *LN[3] = {"РУС", "ENG", "POL"};
  if (SH.lang_fly) rect(rx, y, 62, TASKBAR_H, C.bar_sel);
  text(rx + 31, y + TASKBAR_H / 2, LN[lang()], 17, false, TC, C.white);
  hit(rx, y, 62, TASKBAR_H, [](const Hit &, float, float) { SH.lang_fly = !SH.lang_fly; SH.sound_fly = false; SH.bright_fly = false; set_start_menu(0); }).tip = L(TX_st_language);
  rx -= 44;
  if (SH.sound_fly) rect(rx, y, 44, TASKBAR_H, C.bar_sel);
  glyph(GL_volume, rx + 8, y + 16, 28, C.white);
  hit(rx, y, 44, TASKBAR_H, [](const Hit &, float, float) { SH.sound_fly = !SH.sound_fly; SH.bright_fly = false; SH.lang_fly = false; set_start_menu(0); }).tip = L(TX_snd_title);
  rx -= 40;
  int pct = (int)floor(battery() + 0.5);
  glyph(GL_battery, rx + 4, y + 16, 28, C.white);
  rect(rx + 8, y + 26, fmaxf(1, 17.f * pct / 100), 9, pct < 15 ? C.red : C.white);
  if (charging()) glyph(GL_charge, rx + 12, y + 18, 13, C.accent);
  rx -= 44;
  if (SH.bright_fly) rect(rx, y, 44, TASKBAR_H, C.bar_sel);
  glyph(GL_brightness, rx + 8, y + 16, 28, C.white);
  hit(rx, y, 44, TASKBAR_H, [](const Hit &, float, float) { SH.bright_fly = !SH.bright_fly; SH.sound_fly = false; SH.lang_fly = false; set_start_menu(0); }).tip = L(TX_bright_title);
  rx -= 44;
  glyph(GL_rotate, rx + 8, y + 16, 28, C.white);
  hit(rx, y, 44, TASKBAR_H, [](const Hit &, float, float) { efb::rotate(); });
  rx -= 44;
  glyph(GL_keyboard, rx + 8, y + 16, 28, C.white);
  hit(rx, y, 44, TASKBAR_H, [](const Hit &, float, float) { OSK_FORCED = !OSK_FORCED; });
  int foc = win_focused();
  float bx0 = tvx + 54 + 4, bx = bx0;
  int ns = napp_shown();
  for (int i = 1; i <= NAPP; i++) {
    if (APPS[i].hidden) continue;
    int st = ST(i);
    float bw = fminf(62, floorf((rx - bx0 - 4) / ns));
    if (st != 0 && foc == i && st == 1) rect(bx, y, bw, TASKBAR_H, C.bar_sel);
    icon(APPS[i].icon, bx + (bw - 32) / 2, y + 14, 32);
    if (st != 0) rect(bx + 6, y + TASKBAR_H - 4, bw - 12, 3, (foc == i && st == 1) ? C.accent : rgba(0.7f, 0.7f, 0.72f));
    hit(bx, y, bw, TASKBAR_H, [](const Hit &h, float, float) { win_taskbar(h.a); }, i).tip = L((Tx)APPS[i].title);
    bx += bw;
  }
}

static void draw_start() {
  bool portrait = G.W < G.H;
  float w = portrait ? G.W : fminf(720, G.W - 20);
  float h = portrait ? floorf(desk_h() * 0.78f) : fminf(760, desk_h() - 4);
  float x = 0, y = desk_h() - h;
  hit(0, 0, G.W, desk_h(), [](const Hit &, float, float) { set_start_menu(0); SH.power_menu = false; }).nosound = true;
  rect(x, y, w, h, C.start_bg);
  block(x, y, w, h);
  float ry = y + h - 4;
  auto rail = [&](int gl, int ic, HitFn fn) {
    ry -= 56;
    if (ic >= 0) icon(ic, x + 12, ry + 12, 32); else glyph(gl, x + 14, ry + 14, 28, C.white);
    hit(x, ry, 56, 56, fn);
  };
  rail(GL_power, -1, [](const Hit &, float, float) { SH.power_menu = !SH.power_menu; });
  rail(-1, IC_settings, [](const Hit &, float, float) { win_open(A_SETTINGS); });
  rail(GL_image, -1, [](const Hit &, float, float) { win_open(A_SETTINGS); SET_PAGE = 2; });
  rail(GL_user, -1, [](const Hit &, float, float) { win_open(A_SIMBRIEF); });
  float lx = x + 64, ly = y + 18;
  text(lx + 10, ly + 14, L(TX_start_apps), 18, true, TL, C.white);
  ly += 36;
  int sorted[NAPP], n = 0;
  for (int i = 1; i <= NAPP; i++) if (!APPS[i].hidden) sorted[n++] = i;
  for (int a = 1; a < n; a++) { int v = sorted[a], b = a - 1; while (b >= 0 && strcmp(L((Tx)APPS[sorted[b]].title), L((Tx)APPS[v].title)) > 0) { sorted[b + 1] = sorted[b]; b--; } sorted[b + 1] = v; }
  float lw = portrait ? w - 70 : 300;
  char last[8] = "";
  for (int k = 0; k < n; k++) {
    int i = sorted[k];
    const char *t = L((Tx)APPS[i].title);
    char letter[8] = ""; int ln = 1;
    unsigned char c0 = (unsigned char)t[0];
    if (c0 >= 0xC0) { ln = c0 >= 0xF0 ? 4 : c0 >= 0xE0 ? 3 : 2; }
    memcpy(letter, t, ln); letter[ln] = 0;
    if (ln == 1 && letter[0] >= 'a' && letter[0] <= 'z') letter[0] -= 32;
    if (strcmp(letter, last)) { snprintf(last, sizeof last, "%s", letter); text(lx + 16, ly + 18, last, 18, false, TL, C.white); ly += 36; }
    icon(APPS[i].icon, lx + 8, ly + 6, 36);
    text(lx + 56, ly + 24, fit(t, 19, false, lw - 64), 19, false, TL, C.white);
    hit(lx, ly, lw, 48, [](const Hit &h, float, float) { win_open(h.a); }, i);
    ly += 50;
  }
  if (!portrait) {
    float tx0 = x + 64 + lw + 14, ty0 = y + 18;
    text(tx0 + 4, ty0 + 14, L(TX_start_tiles), 18, true, TL, C.white);
    static const int TILES[] = {12, 2, 3, 4, 5, 7, 10, 9, 6, 1, 8};
    float ts = 160, gap = 8;
    int k = 0;
    for (int i : TILES) {
      if (APPS[i].hidden) continue;
      int col = k % 2, rw = k / 2; k++;
      float tx = tx0 + col * (ts + gap), ty = ty0 + 36 + rw * (ts * 0.62f + gap), th = ts * 0.62f;
      if (ty + th < y + h - 8) {
        rect(tx, ty, ts, th, mul(C.accent, 0.85f));
        icon(APPS[i].icon, tx + ts / 2 - 22, ty + 10, 44);
        text(tx + 10, ty + th - 16, fit(L((Tx)APPS[i].title), 16, false, ts - 16), 16, false, TL, C.white);
        hit(tx, ty, ts, th, [](const Hit &h, float, float) { win_open(h.a); }, i);
      }
    }
  }
  if (SH.power_menu) {
    float pw = 250, ph = 4 * 52 + 12, px = x + 8, py = y + h - 60 - ph;
    shadow(px, py, pw, ph, 0, 2);
    rect(px, py, pw, ph, rgba(0.17f, 0.17f, 0.18f));
    static const int G4[4] = {GL_user, GL_moon, GL_power, GL_restart};
    static const int T4[4] = {TX_pw_signout, TX_pw_sleep, TX_pw_shutdown, TX_pw_restart};
    for (int k = 0; k < 4; k++) {
      float iy = py + 6 + k * 52;
      glyph(G4[k], px + 16, iy + 12, 26, C.white);
      text(px + 56, iy + 26, L((Tx)T4[k]), 19, false, TL, C.white);
      hit(px, iy, pw, 52, [](const Hit &h, float, float) {
        SH.power_menu = false; set_start_menu(0);
        switch (h.a) { case 0: efb::signout(); break; case 1: efb::sleep(); break; case 2: efb::shutdown(); break; default: efb::restart(); }
      }, k);
    }
  }
}

static float fly_sx, fly_sw;
static void draw_brightness() {
  hit(0, 0, G.W, desk_h(), [](const Hit &, float, float) { SH.bright_fly = false; }).nosound = true;
  float w = fminf(420, G.W - 20), h = 150 + 2 * 58;
  float x = G.W - w - 10, y = desk_h() - h - 8;
  shadow(x, y, w, h, 0, 2);
  rect(x, y, w, h, rgba(0.15f, 0.15f, 0.16f, 0.98f));
  block(x, y, w, h);
  text(x + 20, y + 30, L(TX_bright_title), 20, false, TL, C.white);
  float b = (float)brightness();
  textf(x + w - 20, y + 30, 20, false, TR, C.white, "%d %%", (int)floor(b * 100 + 0.5));
  glyph(GL_brightness, x + 18, y + 78, 30, C.white);
  float sx = x + 64, sw = w - 90;
  fly_sx = sx; fly_sw = sw;
  rrect(sx, y + 90, sw, 6, 3, rgba(0.5f, 0.5f, 0.52f)); rrect(sx, y + 90, sw * b, 6, 3, C.accent);
  circle(sx + sw * b, y + 93, 12, C.accent); circle(sx + sw * b, y + 93, 5, C.white);
  Hit &r = hit(sx - 16, y + 62, sw + 32, 60);
  r.nosound = true;
  r.down = [](const Hit &h, float px, float) { set_brightness(fmax(0.05, fmin(1, (h.x + px - fly_sx) / fly_sw))); };
  r.drag = [](const Hit &, float, float, float ax, float) { set_brightness(fmax(0.05, fmin(1, (ax - fly_sx) / fly_sw))); };
  auto sw_row = [&](float yy, const char *label, bool on, HitFn fn, int gl) {
    rect(x + 16, yy - 6, w - 32, 1, rgba(1, 1, 1, 0.10f));
    glyph(gl, x + 18, yy + 10, 26, C.white);
    text(x + 58, yy + 23, fit(label, 18, false, w - 150), 18, false, TL, C.white);
    float tx = x + w - 76, ty = yy + 11;
    if (on) { rrect(tx, ty, 50, 24, 12, C.accent); circle(tx + 38, ty + 12, 6, C.white); }
    else { rframe(tx, ty, 50, 24, 12, C.white, 2); circle(tx + 12, ty + 12, 6, C.white); }
    hit(x + 10, yy - 4, w - 20, 54, fn);
  };
  sw_row(y + 142, L(TX_bright_auto), brightness_auto(), [](const Hit &, float, float) { set_brightness_auto(!brightness_auto()); }, GL_brightness);
  sw_row(y + 200, L(TX_dark_mode), dark(), [](const Hit &, float, float) { set_dark(!dark()); }, GL_moon);
}
enum { SND_N = 5 };
static float snd_sx[SND_N], snd_sw;
static float snd_max(int k) { return k == 1 ? 2.f : 1.f; }
static float snd_get(int k) {
  switch (k) {
    case 0: return (float)volume();
    case 1: return (float)callout_vol();
    case 2: return (float)(get(EDR("tu154b2/custom/sounds_voulme")) / 1000);
    case 3: return (float)eng_vol();
    default: return (float)env_vol();
  }
}
static void snd_at(int k, float px) {
  float vmax = snd_max(k);
  float nv = fmaxf(0, fminf(1, (px - snd_sx[k]) / snd_sw)) * vmax;
  if (k == 1 && fabsf(nv - 1) < vmax * 0.025f) nv = 1;
  switch (k) {
    case 0: set_volume(nv); break;
    case 1: set_callout_vol(nv); break;
    case 2: set(EDR("tu154b2/custom/sounds_voulme"), floorf(nv * 20 + 0.5f) * 50); break;
    case 3: set_eng_vol(floorf(nv * 20 + 0.5f) / 20); break;
    default: set_env_vol(floorf(nv * 20 + 0.5f) / 20); break;
  }
  dirty();
}
static const char *snd_label(int k) {
  int l = lang();
  static const char *const N[3][3] = {{"Звуки самолёта", "Aircraft sounds", "Dźwięki samolotu"},
                                      {"Звук двигателей", "Engine sounds", "Dźwięki silników"},
                                      {"Звуки окружения", "Environment sounds", "Dźwięki otoczenia"}};
  if (k == 0) return L(TX_snd_tablet);
  if (k == 1) return L(TX_snd_callouts);
  return N[k - 2][l < 0 || l > 2 ? 1 : l];
}
static void draw_sound() {
  hit(0, 0, G.W, desk_h(), [](const Hit &, float, float) { SH.sound_fly = false; }).nosound = true;
  const float rowh = 64;
  float w = fminf(440, G.W - 20), h = 50 + SND_N * rowh + 2 * 50 + 8;
  float x = G.W - w - 10, y = fmaxf(8, desk_h() - h - 8);
  shadow(x, y, w, h, 0, 2);
  rect(x, y, w, h, rgba(0.15f, 0.15f, 0.16f, 0.98f));
  block(x, y, w, h);
  text(x + 20, y + 30, L(TX_snd_title), 20, false, TL, C.white);
  static const int GLY[SND_N] = {GL_volume, GL_user, GL_plane, GL_g_engine, GL_globe};
  for (int k = 0; k < SND_N; k++) {
    float yy = y + 58 + k * rowh;
    float v = snd_get(k), vmax = snd_max(k);
    text(x + 64, yy, fit(snd_label(k), 17, false, w - 150), 17, false, TL, rgba(0.85f, 0.85f, 0.87f));
    textf(x + w - 20, yy, 17, false, TR, C.white, "%d %%", (int)floor(v * 100 + 0.5));
    glyph(GLY[k], x + 18, yy + 20, 28, C.white);
    float sx = x + 64, sw = w - 90;
    snd_sx[k] = sx; snd_sw = sw;
    float f = fmaxf(0, fminf(1, v / vmax));
    rrect(sx, yy + 32, sw, 6, 3, rgba(0.5f, 0.5f, 0.52f)); rrect(sx, yy + 32, sw * f, 6, 3, C.accent);
    if (k == 1) { float mx = sx + sw * 1 / vmax; rect(mx - 1, yy + 26, 2, 18, rgba(1, 1, 1, 0.55f)); }
    circle(sx + sw * f, yy + 35, 11, C.accent); circle(sx + sw * f, yy + 35, 4.5f, C.white);
    Hit &r = hit(sx - 16, yy + 12, sw + 32, 46);
    r.nosound = true; r.a = k;
    r.down = [](const Hit &h, float px, float) { snd_at(h.a, h.x + px); };
    r.drag = [](const Hit &h, float, float, float ax, float) { snd_at(h.a, ax); };
  }
  float ly = y + h - 108;
  rect(x + 16, ly, w - 32, 1, rgba(1, 1, 1, 0.10f));
  glyph(GL_user, x + 18, ly + 12, 24, C.accent);
  text(x + 52, ly + 26, L(TX_snd_callouts), 17, false, TL, C.accent);
  glyph(GL_chev_right, x + w - 40, ly + 13, 22, C.accent);
  hit(x + 10, ly + 2, w - 20, 48, [](const Hit &, float, float) { SH.sound_fly = false; win_open(A_CONFIG); });
  rect(x + 16, ly + 52, w - 32, 1, rgba(1, 1, 1, 0.10f));
  text(x + 20, ly + 78, L(TX_snd_settings), 17, false, TL, C.accent);
  hit(x + 10, ly + 54, w - 20, 48, [](const Hit &, float, float) { SH.sound_fly = false; win_open(A_SETTINGS); SET_PAGE = 4; });
}

static void draw_lang() {
  hit(0, 0, G.W, desk_h(), [](const Hit &, float, float) { SH.lang_fly = false; }).nosound = true;
  static const char *names[3] = {"\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", "English", "Polski"};
  const float rowh = fmaxf(30, fminf(46, (desk_h() - 272) / 10));   // 12/12: 10 rows with the GPWS voice block
  float w = fminf(400, G.W - 20), h = 50 + 34 + 3 * rowh + 14 + 34 + 4 * rowh + 14 + 34 + 3 * rowh + 8 + 52;
  float x = G.W - w - 10, y = fmaxf(8, desk_h() - h - 8);
  shadow(x, y, w, h, 0, 2);
  rect(x, y, w, h, rgba(0.15f, 0.15f, 0.16f, 0.98f));
  block(x, y, w, h);
  text(x + 20, y + 30, L(TX_st_language), 20, false, TL, C.white);
  auto row = [&](float yy, const char *label, bool on, HitFn fn, int a) {
    if (on) { rrect(x + 10, yy, w - 20, rowh - 4, 6, rgba(1, 1, 1, 0.08f)); rect(x + 10, yy + 10, 3, rowh - 24, C.accent); }
    text(x + 26, yy + (rowh - 4) / 2, fit(label, 18, false, w - 90), 18, false, TL, C.white);
    if (on) glyph(GL_check, x + w - 46, yy + 8, 24, C.accent);
    hit(x + 10, yy, w - 20, rowh - 4, fn, a);
  };
  float yy = y + 58;
  glyph(GL_globe, x + 18, yy, 22, rgba(0.85f, 0.85f, 0.87f));
  text(x + 50, yy + 4, fit(L(TX_st_ui_lang), 16, false, w - 70), 16, false, TL, rgba(0.85f, 0.85f, 0.87f));
  yy += 34;
  for (int k = 0; k < 3; k++, yy += rowh) row(yy, names[k], lang() == k, [](const Hit &h, float, float) { set_lang(h.a); dirty(); }, k);
  yy += 14;
  rect(x + 16, yy - 8, w - 32, 1, rgba(1, 1, 1, 0.10f));
  glyph(GL_user, x + 18, yy, 22, rgba(0.85f, 0.85f, 0.87f));
  text(x + 50, yy + 4, fit(L(TX_st_voice_lang), 16, false, w - 70), 16, false, TL, rgba(0.85f, 0.85f, 0.87f));
  yy += 34;
  const int vl = voice_lang();
  for (int k = 0; k < 4; k++, yy += rowh)
    row(yy, k == 0 ? L(TX_st_voice_auto) : names[k - 1], vl == k, [](const Hit &h, float, float) { set_voice_lang(h.a); dirty(); }, k);
  // 12/12 user: GPWS voice language
  {
    const int ul = lang() < 0 || lang() > 2 ? 1 : lang();
    static const char *GT[3] = {"\xD0\x93\xD0\xBE\xD0\xBB\xD0\xBE\xD1\x81 GPWS", "GPWS voice", "G\xC5\x82os GPWS"};
    static const char *GN[3][3] = {{"\xD0\x9A\xD0\xB0\xD0\xBA \xD0\xB3\xD0\xBE\xD0\xBB\xD0\xBE\xD1\x81\xD0\xB0 \xD1\x8D\xD0\xBA\xD0\xB8\xD0\xBF\xD0\xB0\xD0\xB6\xD0\xB0", "Same as crew voices", "Jak g\xC5\x82osy za\xC5\x82ogi"},
                                   {"\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", "Russian", "Rosyjski"}, {"\xD0\x90\xD0\xBD\xD0\xB3\xD0\xBB\xD0\xB8\xD0\xB9\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", "English", "Angielski"}};
    yy += 14;
    rect(x + 16, yy - 8, w - 32, 1, rgba(1, 1, 1, 0.10f));
    glyph(GL_user, x + 18, yy, 22, rgba(0.85f, 0.85f, 0.87f));
    text(x + 50, yy + 4, fit(GT[ul], 16, false, w - 70), 16, false, TL, rgba(0.85f, 0.85f, 0.87f));
    yy += 34;
    const int gl = gpws_lang();
    for (int k = 0; k < 3; k++, yy += rowh) row(yy, GN[k][ul], gl == k, [](const Hit &h, float, float) { set_gpws_lang(h.a); dirty(); }, k);
  }
  yy += 8;
  rect(x + 16, yy, w - 32, 1, rgba(1, 1, 1, 0.10f));
  static const char *const LS[3] = {"\xD0\x9D\xD0\xB0\xD1\x81\xD1\x82\xD1\x80\xD0\xBE\xD0\xB9\xD0\xBA\xD0\xB8 \xD1\x8F\xD0\xB7\xD1\x8B\xD0\xBA\xD0\xB0", "Language settings", "Ustawienia j\xC4\x99zyka"};
  const int l = lang();
  text(x + 20, yy + 26, LS[l < 0 || l > 2 ? 1 : l], 17, false, TL, C.accent);
  hit(x + 10, yy + 2, w - 20, 48, [](const Hit &, float, float) { SH.lang_fly = false; win_open(A_SETTINGS); SET_PAGE = 3; });
}

static void draw_task_view() {
  rect(0, 0, G.W, desk_h(), rgba(0.05f, 0.05f, 0.06f, 0.72f));
  hit(0, 0, G.W, desk_h(), [](const Hit &, float, float) { SH.task_view = false; }).nosound = true;
  int list[NAPP], n = 0;
  for (int i = 1; i <= NAPP; i++) if (ST(i) != 0 && !APPS[i].hidden) list[n++] = i;
  if (!n) { text(G.W / 2, desk_h() / 2, L(TX_tv_none), 24, false, TC, C.white); return; }
  int cols_ = G.W > G.H ? (n < 4 ? n : 4) : (n < 2 ? n : 2);
  float cw = fminf(330, (G.W - 80) / cols_ - 24), ch = cw * 0.66f;
  int rows = (n + cols_ - 1) / cols_;
  float y0 = fmaxf(40, (desk_h() - rows * (ch + 70)) / 2);
  for (int k = 0; k < n; k++) {
    int i = list[k], col = k % cols_, rw = k / cols_;
    float x = (G.W - cols_ * (cw + 24)) / 2 + 12 + col * (cw + 24), y = y0 + rw * (ch + 70);
    icon(APPS[i].icon, x, y, 30);
    text(x + 40, y + 15, fit(L((Tx)APPS[i].title), 19, false, cw - 80), 19, false, TL, C.white);
    shadow(x, y + 40, cw, ch, 0, 2);
    rect(x, y + 40, cw, ch, C.win_bg);
    rect(x, y + 40, cw, 26, C.title);
    icon(APPS[i].icon, x + cw / 2 - ch * 0.22f, y + 40 + ch * 0.25f, ch * 0.44f);
    hit(x, y, cw, ch + 40, [](const Hit &h, float, float) { SH.task_view = false; ST(h.a) = 1; win_front(h.a); push_windows(); }, i);
    glyph(GL_close, x + cw - 34, y + 2, 28, C.white);
    hit(x + cw - 40, y, 40, 34, [](const Hit &h, float, float) { win_close(h.a); }, i);
  }
}

enum { K_BS = 100, K_SH, K_OK, K_HIDE, K_PASTE, K_SPACE, K_CLR };
static const int KB[5][11] = {{'1', '2', '3', '4', '5', '6', '7', '8', '9', '0', K_BS}, {'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '-'},
                              {'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', '_', K_OK}, {K_SH, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '.', '@', K_HIDE},
                              {K_SPACE, K_CLR, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
void osk_key(int k) {
  Field *f = FOCUS;
  if (k == K_HIDE) { FOCUS = nullptr; OSK_FORCED = false; dirty(); return; }
  if (!f) return;
  char s[256];
  snprintf(s, sizeof s, "%s", f->get ? f->get() : "");
  size_t n = strlen(s);
  if (k == K_BS) { if (n) { n--; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--; s[n] = 0; } }
  else if (k == K_CLR) s[0] = 0;
  else if (k == K_OK) { FOCUS = nullptr; if (f->enter) f->enter(s); dirty(); return; }
  else if (k == K_SH) { KB_SHIFT = !KB_SHIFT; return; }
  else if (k == K_SPACE) { if (n < sizeof s - 2) { s[n] = ' '; s[n + 1] = 0; } }
  else {
    char ch = (char)k;
    if (!f->upper && !KB_SHIFT && ch >= 'A' && ch <= 'Z') ch += 32;
    if (n < sizeof s - 2) { s[n] = ch; s[n + 1] = 0; }
    KB_SHIFT = false;
  }
  if (f->max > 0 && (int)strlen(s) > f->max) s[f->max] = 0;
  if (f->upper) for (char *p = s; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
  if (f->set) f->set(s);
  dirty();
}
static float kw_units(int k) { return k == K_SPACE ? 8.5f : k == K_CLR ? 2.5f : k >= K_BS ? 1.5f : 1; }
static void draw_osk() {
  float h = osk_height(), y0 = desk_h() - h;
  rect(0, y0 - 52, G.W, h + 52, rgba(0.16f, 0.16f, 0.17f, 0.98f));
  block(0, y0 - 52, G.W, h + 52);
  if (FOCUS) {
    char s[256];
    snprintf(s, sizeof s, "%s", FOCUS->get ? FOCUS->get() : "");
    if (FOCUS->mask) { int n = (int)strlen(s); s[0] = 0; for (int i = 0; i < n && i < 80; i++) strcat(s, "\xE2\x80\xA2"); }
    rect(8, y0 - 46, G.W - 16, 40, rgba(1, 1, 1, 0.95f));
    const char *shown = fit(s, 22, false, G.W - 60);
    Col ink = rgba(0.11f, 0.11f, 0.11f);
    text(20, y0 - 26, shown, 22, false, TL, ink);
    if (((int)floor(UI_now * 2)) % 2 == 0) rect(21 + measure(shown, 22), y0 - 38, 2, 24, ink);
    if (FOCUS->label) text(G.W - 20, y0 - 26, FOCUS->label, 18, false, TR, rgba(0.45f, 0.45f, 0.47f));
  }
  float kh = (h - 16) / 5;
  for (int r = 0; r < 5; r++) {
    float units = 0;
    for (int k : KB[r]) if (k) units += kw_units(k);
    float uw = (G.W - 16) / units, kx = 8;
    for (int k : KB[r]) {
      if (!k) continue;
      float kw = kw_units(k) * uw, ky = y0 + 8 + r * kh;
      bool special = k >= K_BS;
      uint32_t id = hid("kb", k);
      bool dn = pressed_id(id);
      rect(kx + 3, ky + 3, kw - 6, kh - 6, dn ? C.accent : (special ? rgba(0.24f, 0.24f, 0.25f) : rgba(0.30f, 0.30f, 0.31f)));
      int gl = k == K_BS ? GL_back : k == K_SH ? GL_chev_up : k == K_OK ? GL_check : k == K_HIDE ? GL_keyboard : -1;
      if (gl >= 0) glyph(gl, kx + kw / 2 - 16, ky + kh / 2 - 16, 32, (k == K_SH && KB_SHIFT) ? C.accent : C.white);
      else {
        char lab[4] = {(char)k, 0};
        const char *ls = lab;
        if (k == K_SPACE) ls = "";
        else if (k == K_CLR) ls = L(TX_kb_clear);
        else if (!KB_SHIFT && !(FOCUS && FOCUS->upper) && lab[0] >= 'A' && lab[0] <= 'Z') lab[0] += 32;
        text(kx + kw / 2, ky + kh / 2, ls, special ? 20 : 24, false, TC, C.white);
      }
      Hit &hh = hit(kx, ky, kw, kh, [](const Hit &h, float, float) { sound("key"); osk_key(h.a); }, k);
      hh.id = id; hh.nosound = true;
      kx += kw;
    }
  }
}

static char lg_user[40], lg_pass[40];
static bool lg_err = false, lg_menu = false;
static double lg_welcome = -1;
static void login_try(const char * = nullptr);
static Field LF_PASS;
static Field LF_USER = {"lg_user", 32, false, false, false, []() -> const char * { return lg_user; },
                        [](const char *s) { snprintf(lg_user, sizeof lg_user, "%s", s); }, [](const char *) { focus(&LF_PASS); }, nullptr, nullptr};
static Field LF_PASS_INIT = {"lg_pass", 32, false, true, false, []() -> const char * { return lg_pass; },
                             [](const char *s) { snprintf(lg_pass, sizeof lg_pass, "%s", s); }, login_try, nullptr, nullptr};
static void login_try(const char *) {
  char u[40]; int n = 0;
  for (const char *p = lg_user; *p && n < 39; p++) if (*p != ' ' && *p != '\t') u[n++] = (char)((*p >= 'A' && *p <= 'Z') ? *p + 32 : *p);
  u[n] = 0;
  char pw[40]; n = 0;
  for (const char *p = lg_pass; *p && n < 39; p++) pw[n++] = (char)((*p >= 'A' && *p <= 'Z') ? *p + 32 : *p);
  pw[n] = 0;
  if (!strcmp(u, "pilot") && !strcmp(pw, "pilot")) { lg_welcome = UI_now; FOCUS = nullptr; }
  else { lg_err = true; lg_pass[0] = 0; FOCUS = nullptr; sound("error"); }
  dirty();
}
static void login_field(float x, float y, float w, Field *f, const char *placeholder, bool arrow) {
  bool foc = FOCUS == f;
  rect(x, y, w, 48, rgba(1, 1, 1, foc ? 0.97f : 0.80f));
  frame(x, y, w, 48, foc ? C.accent : rgba(1, 1, 1, 0.55f), 2);
  const char *s = f->get();
  float tw = w - (arrow ? 64 : 20);
  Col ink = rgba(0.11f, 0.11f, 0.11f);
  if (!*s && !foc) text(x + 14, y + 24, placeholder, 21, false, TL, rgba(0.35f, 0.35f, 0.38f));
  else {
    char m[256];
    if (f->mask) { m[0] = 0; int n = (int)strlen(s); for (int i = 0; i < n && i < 80; i++) strcat(m, "\xE2\x80\xA2"); }
    else snprintf(m, sizeof m, "%s", s);
    const char *shown = fit(m, 22, false, tw);
    text(x + 14, y + 24, shown, 22, false, TL, ink);
    if (foc && ((int)floor(UI_now * 2)) % 2 == 0) rect(x + 15 + measure(shown, 22), y + 11, 2, 26, ink);
  }
  hit(x, y, w - (arrow ? 50 : 0), 48, [](const Hit &h, float, float) { focus((Field *)h.p); }, 0, 0, f);
  if (arrow) {
    rect(x + w - 48, y + 2, 46, 44, rgba(0.20f, 0.20f, 0.22f, 0.85f));
    glyph(GL_chev_right, x + w - 41, y + 8, 32, C.white);
    hit(x + w - 50, y, 50, 48, [](const Hit &, float, float) { lg_err = false; lg_welcome = UI_now; FOCUS = nullptr; dirty(); });
  }
}
static void draw_login() {
  if (!LF_PASS.key) { LF_PASS = LF_PASS_INIT; LF_USER.next = &LF_PASS; LF_PASS.next = &LF_USER; }
  draw_wallpaper(0.55f);
  rect(0, 0, G.W, G.H, rgba(0.0f, 0.04f, 0.10f, 0.30f));
  float cx = G.W / 2;
  float cy = osk_visible() ? floorf(G.H * 0.17f) : floorf(G.H * (G.W > G.H ? 0.30f : 0.28f));
  hit(0, 0, G.W, G.H, [](const Hit &, float, float) { lg_menu = false; if (!lg_err && !FOCUS) focus(&LF_USER); }).nosound = true;
  circle(cx, cy, 92, rgba(0.86f, 0.87f, 0.89f));
  glyph(GL_user, cx - 54, cy - 56, 108, rgba(0.55f, 0.56f, 0.60f));
  if (lg_welcome >= 0) {
    text(cx, cy + 140, L(TX_lg_welcome), 40, false, TC, C.white);
    spinner(cx, cy + 230, 24, C.white);
    if (UI_now - lg_welcome > 1.8) { lg_welcome = -1; lg_user[0] = 0; lg_pass[0] = 0; efb::unlock(); }
    dirty();
    return;
  }
  text(cx, cy + 136, L(TX_lg_other), 36, false, TC, C.white);
  float fw = fminf(380, G.W - 60);
  if (lg_err) {
    static Lines LB_;
    wrap(L(TX_lg_bad), 21, false, fw + 60, LB_, 6);
    for (int n = 0; n < LB_.n; n++) text(cx, cy + 180 + (n + 1) * 28, LB_.s[n], 21, false, TC, C.white);
    float by = cy + 200 + LB_.n * 28;
    rect(cx - 90, by, 180, 46, rgba(1, 1, 1, 0.22f)); frame(cx - 90, by, 180, 46, rgba(1, 1, 1, 0.6f), 2);
    text(cx, by + 23, "OK", 21, false, TC, C.white);
    hit(cx - 90, by, 180, 46, [](const Hit &, float, float) { lg_err = false; focus(&LF_PASS); });
  } else {
    login_field(cx - fw / 2, cy + 184, fw, &LF_USER, L(TX_lg_user), false);
    login_field(cx - fw / 2, cy + 244, fw, &LF_PASS, L(TX_lg_pass), true);
    text(cx, cy + 326, L(TX_lg_options), 19, false, TC, rgba(1, 1, 1, 0.85f));
  }
  if (!osk_visible()) {
    float ty = G.H - 86;
    rect(24, ty, 260, 64, rgba(1, 1, 1, 0.18f));
    circle(56, ty + 32, 22, rgba(0.86f, 0.87f, 0.89f)); glyph(GL_user, 41, ty + 17, 30, rgba(0.55f, 0.56f, 0.60f));
    text(92, ty + 32, L(TX_lg_other), 20, false, TL, C.white);
    {
      float ay = ty - 52, bs = 24;
      bool on = efb::auto_login();
      float bx = 34, by = ay + (44 - bs) / 2;
      if (on) rect(bx, by, bs, bs, C.accent);
      else { rect(bx, by, bs, bs, rgba(0, 0, 0, 0.25f)); frame(bx, by, bs, bs, rgba(1, 1, 1, 0.85f), 2); }
      if (on) glyph(GL_check, bx + 1, by + 1, bs - 2, C.white);
      text(bx + bs + 12, ay + 22, "Auto-Login", 19, false, TL, C.white);
      hit(24, ay, 200, 44, [](const Hit &, float, float) { efb::set_auto_login(!efb::auto_login()); });
    }
    { char sl[48]; snprintf(sl, sizeof sl, "Tu-154M  \xC2\xB7  %s", sim_label()); text(G.W / 2, G.H - 34, sl, 17, false, TC, rgba(1, 1, 1, 0.70f)); }
    static const char *LN[3] = {"РУС", "ENG", "POL"};
    text(G.W - 150, G.H - 46, LN[lang()], 19, false, TC, C.white);
    hit(G.W - 180, G.H - 76, 60, 60, [](const Hit &, float, float) { set_lang((lang() + 1) % 3); });
    glyph(GL_power, G.W - 82, G.H - 66, 40, C.white);
    hit(G.W - 96, G.H - 80, 70, 70, [](const Hit &, float, float) { lg_menu = !lg_menu; });
    if (lg_menu) {
      float mw = 230, mh = 2 * 52 + 12, mx = G.W - mw - 20, my = G.H - 92 - mh;
      shadow(mx, my, mw, mh, 0, 2); rect(mx, my, mw, mh, rgba(0.17f, 0.17f, 0.18f));
      for (int k = 0; k < 2; k++) {
        float iy = my + 6 + k * 52;
        glyph(k == 0 ? GL_power : GL_restart, mx + 16, iy + 12, 26, C.white);
        text(mx + 56, iy + 26, L(k == 0 ? TX_pw_shutdown : TX_pw_restart), 19, false, TL, C.white);
        hit(mx, iy, mw, 52, [](const Hit &h, float, float) { lg_menu = false; if (h.a == 0) efb::shutdown(); else efb::restart(); }, k);
      }
    }
  }
  if (osk_visible()) draw_osk();
}

double off_hover_age();
void shell_draw() {
  reset_hits();
  UI_now = now();
  DispState pw = disp_state();
  if (pw == DS_OFF) {
    rect(0, 0, G.W, G.H, C.black);
    if (off_hover_age() < 2.5) {
      static const char *const kHint[3] = {"Выключен - нажмите на экран или кнопку питания",
                                            "Switched off - click the screen or the power button",
                                            "Wyłączony - kliknij ekran lub przycisk zasilania"};
      const int l = efb::lang();
      text(G.W / 2, G.H / 2, kHint[l < 0 || l > 2 ? 1 : l], fminf(G.W, G.H) * 0.032f, false, TC, rgba(0.55f, 0.55f, 0.55f));
    }
    return;
  }
  if (pw == DS_BOOT) { draw_boot(); return; }
  if (pw == DS_SHUTDOWN) { draw_shutdown(); return; }
  if (pw == DS_LOCK) { draw_login(); return; }
  int order[NAPP];
  int n = win_order(order);
  int foc = n ? order[n - 1] : 0;
  int first = -1;
  for (int k = n - 1; k >= 0; k--) if (WM(order[k]) == 1 || G.W < G.H) { first = k; break; }
  if (first < 0) {
    draw_wallpaper();
    hit(0, 0, G.W, desk_h(), [](const Hit &, float, float) { SH.desk_sel = 0; }).nosound = true;
    draw_desktop_icons();
    first = 0;
  }
  for (int k = first; k < n; k++) draw_window(order[k], order[k] == foc && start_menu() != 1);
  if (osk_visible()) draw_osk();
  if (SH.task_view) draw_task_view();
  if (start_menu() == 1) draw_start();
  if (SH.bright_fly) draw_brightness();
#if defined(T154_DESK)
  { static bool once = false; if (!once && getenv("T154_DESK_SNDFLY")) { once = true; SH.sound_fly = true; } }
  { static bool once2 = false; if (!once2 && getenv("T154_DESK_LANGFLY")) { once2 = true; SH.lang_fly = true; } }
#endif
  if (SH.sound_fly) draw_sound();
  if (SH.lang_fly) draw_lang();
  draw_taskbar();
  draw_toasts();
  draw_tooltip();
}

}
}
