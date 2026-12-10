#include <cmath>
#include <cstdio>
#include "apps.h"
#include "../../sys/efb/checklist.h"

namespace t154 {
namespace efbg {
using namespace efb;

static const char *T3(const char *ru, const char *en, const char *pl) { int l = lang(); return l == 0 ? ru : l == 2 ? pl : en; }

static int tex_card() {
  static int t[3] = {0, 0, 0};
  if (!t[0]) {
    t[0] = g::image("panels_2d/checklist_tex_RUS.png");
    t[1] = g::image("panels_2d/checklist_tex.png");
    t[2] = g::image("panels_2d/checklist_tex_PL.png");
  }
  int l = lang();
  return t[l < 0 || l > 2 ? 1 : l];
}
static int tex_en() { static int t = g::image("panels_2d/checklist_tex.png"); return t; }

static float CX, CY, CS;
static inline float cy_of(float y, float h) { return CY + (850 - y - h) * CS; }
static const float ROW_Y[chk::NROW + 1] = {0, 758, 720, 684, 646, 608, 570, 533, 495, 457, 418,
                                           379, 342, 305, 267, 229, 193, 154, 117, 80, 44};

static void draw_card(float x, float y, float s) {
  CX = x; CY = y; CS = s;
  const int side = chk::side(), sel = chk::selected();
  shadow(x, y, 240 * s, 850 * s, 18 * s, 1);
  texpart(tex_card(), x, y, 240 * s, 850 * s, side ? 249.f : 0.f, 178, 240, 850);
  for (int r = 1; r <= chk::NROW; r++) {
    const float ry = cy_of(ROW_Y[r], 25);
    texpart(tex_en(), x + 35 * s, ry, 166 * s, 25 * s, 0, chk::slider(r) ? 112.f : 141.f, 166, 25);
    hit(x + 35 * s, ry, 166 * s, 25 * s, [](const Hit &h, float, float) { chk::toggle(h.a); }, r).tip =
        T3("Передвинуть фишку", "Move the slider", "Przesuń suwak");
  }
  for (int n = 1; n <= chk::NSEC; n++) {
    const chk::Section &c = chk::SEC[n];
    if (c.side != side) continue;
    const float bx = x + c.bx * s, by = y + c.by * s, bw = c.bw * s, bh = c.bh * s;
    if (n == sel) rframe(bx - 2, by - 2, bw + 4, bh + 4, 4, chk::completed(n) ? C.green : C.accent, 3);
    hit(bx, by, bw, bh, [](const Hit &h, float, float) { chk::choose(h.a); }, n).tip = chk::section_name(n, lang());
  }
  hit(x + 58 * s, cy_of(788, 15) - 6 * s, 122 * s, 27 * s, [](const Hit &, float, float) { chk::set_side(1 - chk::side()); }).tip =
      T3("Перевернуть карту", "Turn the card over", "Odwróć kartę");
}

static void side_tabs(float x, float y, float w) {
  const int side = chk::side();
  const float bw = w / 2;
  rrect(x, y, w, 40, 8, C.field);
  for (int s = 0; s < 2; s++) {
    if (s == side) rrect(x + s * bw + 3, y + 3, bw - 6, 34, 6, C.accent);
    text(x + s * bw + bw / 2, y + 20, fit(chk::side_name(s, lang()), 17, s == side, bw - 16), 17, s == side, TC, s == side ? C.white : C.text);
    hit(x + s * bw, y, bw, 40, [](const Hit &h, float, float) { chk::set_side(h.a); }, s);
  }
}

static void side_panel(float x, float y, float w, float h) {
  const int side = chk::side(), sel = chk::selected(), l = lang();
  static Lines LL;
  for (int n = 1; n <= chk::NSEC; n++) {
    if (chk::SEC[n].side != side) continue;
    const bool reading = n == sel && !chk::completed(n), done = chk::completed(n);
    LL.n = 0;
    wrap(chk::section_name(n, l), 18, true, w - 110, LL, 2);
    const float rh = 30 + LL.n * 22;
    rrect(x, y, w, rh, 8, n == sel ? alpha(C.accent, 0.16f) : C.panel);
    if (n == sel) rframe(x, y, w, rh, 8, C.accent, 2);
    for (int k = 0; k < LL.n; k++) text(x + 14, y + 22 + k * 22, LL.s[k], 18, true, TL, C.text);
    const int d = chk::done_items(n), t = chk::total_items(n);
    if (chk::started(n)) textf(x + w - 14, y + 22, 17, true, TR, done ? C.green : C.text2, "%d / %d", d, t);
    const char *st = done ? T3("выполнена", "complete", "wykonana") : reading ? T3("читается", "being read", "czytana") : "";
    if (*st) text(x + w - 14, y + rh - 14, st, 14, false, TR, done ? C.green : C.accent);
    hit(x, y, w, rh, [](const Hit &h, float, float) { chk::choose(h.a); }, n).tip =
        T3("Начать чтение этой карты", "Start reading this checklist", "Rozpocznij czytanie tej listy");
    y += rh + 8;
  }
  if (sel) {
    const char *s = T3("Прекратить чтение", "Stop reading", "Zatrzymaj czytanie");
    rframe(x, y + 4, w, 40, 8, C.line, 1.5f);
    text(x + w / 2, y + 24, s, 17, false, TC, C.text);
    hit(x, y + 4, w, 40, [](const Hit &, float, float) { chk::stop(); });
    y += 56;
  }
  const bool vo = get(EDR("tu154b2/custom/sounds/enable_crew_vo")) == 1;
  LL.n = 0;
  wrap(T3("Нажмите цветную полосу на карте или карту в списке: экипаж читает её и сдвигает фишку, когда пункт действительно "
          "выполнен. Фишку можно сдвинуть и вручную. Заголовок карты переворачивает её.",
          "Tap a coloured strip on the card or a checklist in this list: the crew reads it and moves each slider when the item "
          "is really done. Sliders can also be moved by hand. The card title turns the card over.",
          "Dotknij kolorowego paska na karcie lub listy powyżej: załoga ją czyta i przesuwa suwak, gdy punkt jest naprawdę "
          "wykonany. Suwaki można też przesuwać ręcznie. Tytuł karty ją odwraca."),
       15, false, w, LL, 8);
  for (int k = 0; k < LL.n && y + k * 20 < h; k++) text(x, y + 12 + k * 20, LL.s[k], 15, false, TL, C.text3);
  y += LL.n * 20 + 14;
  if (!vo && y < h) {
    LL.n = 0;
    wrap(T3("Голоса экипажа выключены (Настройки > Звук): карта не читается вслух.",
            "Crew voices are off (Settings > Sound): the checklist is not read aloud.",
            "Głosy załogi są wyłączone (Ustawienia > Dźwięk): lista nie jest czytana na głos."),
         15, true, w, LL, 3);
    for (int k = 0; k < LL.n; k++) text(x, y + 12 + k * 20, LL.s[k], 15, true, TL, C.amber);
  }
}

void app_checklist(float w, float h, int) {
  rect(0, 0, w, h, C.win_bg);
  const float pad = 14, top = 64;
  side_tabs(pad, 12, fminf(w - 2 * pad, 420));
  const float avail_h = h - top - pad;
  float s = avail_h / 850;
  const bool wide = w >= 240 * s + 3 * pad + 260;
  if (!wide) s = fminf(s, (w - 2 * pad) / 240);
  const float cw = 240 * s;
  const float cx = wide ? pad : (w - cw) / 2;
  draw_card(cx, top, s);
  if (wide) side_panel(cx + cw + 2 * pad, top, w - cw - 4 * pad, h - top);
}

}
}
