#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "apps.h"
#include "../../sys/sounds/callouts.h"

namespace t154 {
namespace efbg {
using namespace efb;
namespace co = ::t154::snd::callouts;

static const char *T3(const char *ru, const char *en, const char *pl) { int l = lang(); return l == 0 ? ru : l == 2 ? pl : en; }
static float vol_sx, vol_sw;
static void vol_at(float ax) {
  double v = fmax(0, fmin(1, (ax - vol_sx) / vol_sw)) * 2;
  if (fabs(v - 1) < 0.05) v = 1;
  set_callout_vol(floor(v * 20 + 0.5) / 20);
  dirty();
}
static float co_body(float w) {
  const int ul = lang(), vl = co::voice_lang();
  float x = 20, y = 8, cw = w - 40;
  D dvo = EDR("tu154b2/custom/sounds/enable_crew_vo");
  bool vo = get(dvo) == 1;
  text(x, y + 26, L(TX_cg_crew_vo), 20, true, TL, C.text);
  text(x + cw - 66, y + 26, vo ? L(TX_on) : L(TX_off), 18, false, TR, C.text2);
  toggle(x + cw - 52, y + 14, vo, [](const Hit &, float, float) { D d = EDR("tu154b2/custom/sounds/enable_crew_vo"); set(d, get(d) == 1 ? 0 : 1); });
  y += 52;
  text(x, y + 22, L(TX_snd_callouts), 18, false, TL, C.text2);
  float v = (float)callout_vol();
  textf(x + cw, y + 22, 18, false, TR, C.text, "%d %%", (int)floor(v * 100 + 0.5));
  float sx = x, sw = cw;
  vol_sx = sx; vol_sw = sw;
  float f = fmaxf(0, fminf(1, v / 2));
  rrect(sx, y + 46, sw, 6, 3, C.line); rrect(sx, y + 46, sw * f, 6, 3, C.accent);
  rect(sx + sw * 0.5f - 1, y + 40, 2, 18, C.text3);
  circle(sx + sw * f, y + 49, 11, C.accent);
  { Hit &r = hit(sx - 12, y + 28, sw + 24, 44); r.nosound = true;
    r.down = [](const Hit &h, float lx, float) { vol_at(h.x + lx); };
    r.drag = [](const Hit &, float, float, float ax, float) { vol_at(ax); }; }
  y += 74;
  static const char *const VL[3][3] = {{"русский", "Russian", "rosyjski"}, {"английский", "English", "angielski"}, {"польский", "Polish", "polski"}};
  static Lines LL;
  LL.n = 0;
  wrap(fmt("%s: %s. %s", T3("Язык голосов экипажа", "Crew voice language", "Język głosów załogi"), VL[vl - 1][ul < 0 || ul > 2 ? 1 : ul],
           T3("Серые пункты не записаны на этом языке (новые высоты есть только на польском). Наведите курсор на пункт, чтобы узнать, когда он звучит.",
              "Grey items have no recording in this language (the new heights are Polish only). Hover over an item to see when it is said.",
              "Szare pozycje nie są nagrane w tym języku (nowe wysokości są tylko po polsku). Najedź na pozycję, aby zobaczyć, kiedy jest wypowiadana.")),
       15, false, cw, LL);
  for (int n = 0; n < LL.n; n++) text(x, y + 10 + n * 20, LL.s[n], 15, false, TL, C.text3);
  y += LL.n * 20 + 16;
  static char tipbuf[64][360];
  const int N = co::count();
  for (int g = 0; g < co::G_N; g++) {
    y += 10;
    text(x, y + 26, co::group_name(g, ul), 19, true, TL, C.text2);
    const char *on_s = T3("Все", "All on", "Wszystkie"), *off_s = T3("Ни одного", "All off", "Żadne");
    float bw = measure(off_s, 15) + 20, bw2 = measure(on_s, 15) + 20;
    rframe(x + cw - bw, y + 12, bw, 28, 6, C.line); text(x + cw - bw / 2, y + 26, off_s, 15, false, TC, C.text2);
    hit(x + cw - bw, y + 8, bw, 36, [](const Hit &h, float, float) { co::set_group(h.a, false); dirty(); }, g);
    rframe(x + cw - bw - 8 - bw2, y + 12, bw2, 28, 6, C.line); text(x + cw - bw - 8 - bw2 / 2, y + 26, on_s, 15, false, TC, C.text2);
    hit(x + cw - bw - 8 - bw2, y + 8, bw2, 36, [](const Hit &h, float, float) { co::set_group(h.a, true); dirty(); }, g);
    y += 50;
    for (int i = 0; i < N; i++) {
      if (co::group(i) != g) continue;
      const bool av = co::available(i), on = co::enabled(i) && av;
      rect(x, y, cw, 1, C.line2);
      { const Col pc = av ? C.accent : C.text3;
        rframe(x + 4, y + 11, 28, 28, 14, pc, 2);
        const float pt[6] = {x + 14, y + 18, x + 26, y + 25, x + 14, y + 32}; poly(pt, 3, pc); }
      text(x + 42, y + 25, fit(co::name(i, ul), 19, false, cw - 198), 19, false, TL, av ? C.text : C.text3);
      if (!av) {
        const char *tag = T3("нет записи", "not recorded", "brak nagrania");
        text(x + cw - 66, y + 25, tag, 15, false, TR, C.text3);
        rframe(x + cw - 52, y + 13, 50, 24, 12, C.text3, 2); circle(x + cw - 40, y + 25, 6, C.text3);
      } else {
        text(x + cw - 66, y + 25, on ? L(TX_on) : L(TX_off), 17, false, TR, C.text2);
        toggle(x + cw - 52, y + 13, on, nullptr);
      }
      if (i < 64) {
        if (av) snprintf(tipbuf[i], sizeof tipbuf[i], "%s", co::desc(i, ul));
        else snprintf(tipbuf[i], sizeof tipbuf[i], "%s %s", co::desc(i, ul),
                      T3("Есть только на польском (Настройки > Язык > Голоса экипажа).", "Polish crew voices only (Settings > Language > Crew voices).",
                         "Tylko z polskimi głosami załogi (Ustawienia > Język > Głosy załogi)."));
      }
      Hit &r = hit(x, y, cw, 50);
      r.tip = i < 64 ? tipbuf[i] : nullptr;
      if (av) { r.fn = [](const Hit &h, float, float) { co::set_enabled(h.a, !co::enabled(h.a)); dirty(); }; r.a = i; }
      else r.nosound = true;
      if (av) { Hit &p = hit(x, y, 38, 50); p.fn = [](const Hit &h, float, float) { co::preview(h.a); }; p.a = i;
        p.tip = T3("Прослушать", "Play", "Odtwórz"); }
      y += 50;
    }
  }
  return y + 30;
}
void app_callouts(float w, float h, int) {
#if defined(T154_DESK)
  { const char *e = getenv("T154_DESK_COSCROLL"); if (e) scroll_set(50, (float)atof(e)); }
#endif
  body(50, w, h, 0, co_body);
}

}
}
