#include <cmath>
#include <cstdint>
#include <cstring>
#include "apps.h"
#if T154_HAS_CHARTS
#include <MSFS/MSFS.h>
#include <MSFS/Render/nanovg.h>
#include <MSFS/MSFS_Charts.h>
#endif

namespace t154 {
namespace scr { GfxCtx gauge_ctx(int g); int gauge_gen(int g); }
namespace efbg {

#if !T154_HAS_CHARTS
void app_charts(float, float, int) {}
#else

enum { S_ICAO, S_LOAD, S_LOADING, S_NONE, S_NET, S_ERR, S_PICK, S_ENTER, S_LIST, S_PAGE, S_FIT, S_ROT, S_RETRY, S_IMG, S_N };
static const char *const ST[S_N][3] = {
  {"ICAO аэродрома", "Airport ICAO", "ICAO lotniska"},
  {"Открыть", "Open", "Otwórz"},
  {"Загрузка\xE2\x80\xA6", "Loading\xE2\x80\xA6", "Wczytywanie\xE2\x80\xA6"},
  {"Нет схем для %s", "No charts for %s", "Brak map dla %s"},
  {"Ошибка сети", "Network error", "Błąd sieci"},
  {"Ошибка сервиса схем", "Chart service error", "Błąd serwisu map"},
  {"Выберите схему", "Select a chart", "Wybierz mapę"},
  {"Введите ICAO аэродрома", "Enter an airport ICAO code", "Wpisz kod ICAO lotniska"},
  {"Список", "List", "Lista"},
  {"Стр. %d / %d", "Page %d / %d", "Str. %d / %d"},
  {"Вписать", "Fit", "Dopasuj"},
  {"Повернуть", "Rotate", "Obróć"},
  {"Повторить", "Retry", "Ponów"},
  {"Изображение недоступно", "Chart image not available", "Obraz mapy niedostępny"},
};
static const char *S(int k) { return ST[k][efb::lang()]; }

enum St { IDLE, LOAD, OK, FAIL };

static char QRY[8];
static char APT[8];
static const char *PROV = "LIDO";
static FsChartIndex *IDX = nullptr;
static St IST = IDLE; static int IERR = 0; static unsigned ISEQ = 0;
static int CAT = 0;
static char CH_GUID[96], CH_NAME[160];
static FsChartPages *PG = nullptr;
static St PST = IDLE; static int PERR = 0; static unsigned PSEQ = 0;
static int PAGE = 0;
static int IMG = 0, IMG_PAGE = -1, IMG_GEN = -1;
static St MST = IDLE; static int MERR = 0; static unsigned MSEQ = 0;
static int DEL[8], DELGEN[8], NDEL = 0;
static float ZOOM = 1, PANX = 0, PANY = 0; static int ROT = 0;
static bool SHOW_LIST = true;
static char RECENT[6][8]; static int NREC = 0;

static void drop_image() {
  if (IMG > 0 && NDEL < 8) { DEL[NDEL] = IMG; DELGEN[NDEL] = IMG_GEN; NDEL++; }
  IMG = 0; IMG_PAGE = -1; MST = IDLE; MSEQ++;
}
static void view_reset() { ZOOM = 1; PANX = PANY = 0; }
static void drop_chart() {
  drop_image();
  if (PG) { fsChartsFreeChartPages(PG); PG = nullptr; }
  PST = IDLE; PSEQ++; PAGE = 0; CH_GUID[0] = CH_NAME[0] = 0;
  view_reset();
}

static void request_index();
static void on_index(FsChartError e, FsChartIndex *ix, void *ud) {
  if ((unsigned)(uintptr_t)ud != ISEQ) { if (ix) fsChartsFreeChartIndex(ix); return; }
  int total = 0;
  if (ix) for (int c = 0; c < ix->numChartCategories; c++) total += ix->chartCategories[c].numCharts;
  if ((e == FsChartError_NotFound || (e == FsChartError_None && total == 0)) && !strcmp(PROV, "LIDO")) {
    if (ix) fsChartsFreeChartIndex(ix);
    PROV = "FAA"; request_index(); return;
  }
  if (e == FsChartError_None && (!ix || ix->numChartCategories <= 0 || !ix->chartCategories || total == 0)) e = FsChartError_NotFound;
  if (e != FsChartError_None || !ix) { IST = FAIL; IERR = e; if (ix) fsChartsFreeChartIndex(ix); t154::log("charts: %s %s error %d", APT, PROV, (int)e); }
  else {
    if (IDX) fsChartsFreeChartIndex(IDX);
    IDX = ix; IST = OK; CAT = 0;
    t154::log("charts: %s %s index, %d categories, %d charts", APT, PROV, ix->numChartCategories, total);
  }
  scroll_set(60, 0);
  efb::dirty();
}
static void request_index() {
  FsIcao icao;
  icao.type = 'A'; icao.region[0] = 0; icao.airport[0] = 0;
  strncpy(icao.ident, APT, sizeof icao.ident - 1); icao.ident[sizeof icao.ident - 1] = 0;
  IST = LOAD; ISEQ++;
  if (!fsChartsGetIndex(icao, PROV, on_index, (void *)(uintptr_t)ISEQ)) { IST = FAIL; IERR = FsChartError_InternalError; }
  efb::dirty();
}
static void open_airport(const char *icao) {
  char a[8]; int n = 0;
  for (const char *p = icao; *p && n < 4; p++) if (*p != ' ') a[n++] = (char)((*p >= 'a' && *p <= 'z') ? *p - 32 : *p);
  a[n] = 0;
  if (n < 3) return;
  strcpy(APT, a); strcpy(QRY, a);
  FOCUS = nullptr;
  drop_chart();
  if (IDX) { fsChartsFreeChartIndex(IDX); IDX = nullptr; }
  PROV = "LIDO";
  SHOW_LIST = true;
  int k = 0; while (k < NREC && strcmp(RECENT[k], a)) k++;
  if (k == NREC && NREC < 6) NREC++;
  if (k >= NREC) k = NREC - 1;
  for (; k > 0; k--) strcpy(RECENT[k], RECENT[k - 1]);
  strcpy(RECENT[0], a);
  request_index();
}

static void on_pages(FsChartError e, FsChartPages *pg, void *ud) {
  if ((unsigned)(uintptr_t)ud != PSEQ) { if (pg) fsChartsFreeChartPages(pg); return; }
  if (e != FsChartError_None || !pg || pg->numPages <= 0 || !pg->pages) { PST = FAIL; PERR = e == FsChartError_None ? FsChartError_NotFound : e; if (pg) fsChartsFreeChartPages(pg); }
  else {
    PG = pg; PST = OK; PAGE = 0;
    const FsChartPage &p = pg->pages[0];
    t154::log("charts: %s %d page(s), %ux%u, %d url(s)%s%s", CH_NAME, pg->numPages, p.width, p.height, p.numUrls,
              p.numUrls > 0 ? ", first " : "", p.numUrls > 0 && p.urls[0].name ? p.urls[0].name : "");
  }
  efb::dirty();
}
static void open_chart(const FsChartMetadata &m) {
  drop_chart();
  strncpy(CH_GUID, m.guid ? m.guid : "", sizeof CH_GUID - 1); CH_GUID[sizeof CH_GUID - 1] = 0;
  strncpy(CH_NAME, m.name ? m.name : "", sizeof CH_NAME - 1); CH_NAME[sizeof CH_NAME - 1] = 0;
  ROT = 0; SHOW_LIST = false;
  PST = LOAD; PSEQ++;
  if (!fsChartsGetPages(CH_GUID, on_pages, (void *)(uintptr_t)PSEQ)) { PST = FAIL; PERR = FsChartError_InternalError; }
  efb::dirty();
}
static void retry_chart() {
  char g[96]; strcpy(g, CH_GUID);
  if (!g[0]) return;
  drop_image();
  if (PG) { fsChartsFreeChartPages(PG); PG = nullptr; }
  PST = LOAD; PSEQ++;
  if (!fsChartsGetPages(CH_GUID, on_pages, (void *)(uintptr_t)PSEQ)) { PST = FAIL; PERR = FsChartError_InternalError; }
}

static void on_image(FsChartError e, int id, void *ud) {
  if ((unsigned)(uintptr_t)ud != MSEQ) { if (e == FsChartError_None && id > 0 && NDEL < 8) { DEL[NDEL] = id; DELGEN[NDEL] = scr::gauge_gen(1); NDEL++; } return; }
  if (e != FsChartError_None || id <= 0) { MST = FAIL; MERR = e == FsChartError_None ? FsChartError_InternalError : e; }
  else { IMG = id; MST = OK; }
  efb::dirty();
}
static const char *pick_url(const FsChartPage &p) {
  if (!p.urls || p.numUrls <= 0) return nullptr;
  int best = -1, bs = -1000;
  for (int k = 0; k < p.numUrls; k++) {
    const char *n = p.urls[k].name ? p.urls[k].name : "";
    char lo[64]; int j = 0;
    for (; n[j] && j < 63; j++) lo[j] = (char)((n[j] >= 'A' && n[j] <= 'Z') ? n[j] + 32 : n[j]);
    lo[j] = 0;
    bool night = strstr(lo, "night") || strstr(lo, "dark");
    int s = 0;
    if (strstr(lo, "png") || strstr(lo, "jpg") || strstr(lo, "jpeg")) s += 4;
    if (strstr(lo, "svg") || strstr(lo, "pdf")) s -= 4;
    if (night == C.dark) s += 2;
    if (s > bs) { bs = s; best = k; }
  }
  return best >= 0 ? p.urls[best].url : nullptr;
}
static void image_frame() {
  if (g::slot() != 1) return;
  int gen = scr::gauge_gen(1);
  NVGcontext *V = g::vg();
  for (int k = 0; k < NDEL; k++) if (DELGEN[k] == gen && V) nvgDeleteImage(V, DEL[k]);
  NDEL = 0;
  if (IMG > 0 && IMG_GEN != gen) { IMG = 0; IMG_PAGE = -1; MST = IDLE; }
  if (PST != OK || !PG || MST == LOAD || MST == FAIL) return;
  if (IMG > 0 && IMG_PAGE == PAGE) return;
  if (IMG > 0) drop_image();
  const char *url = pick_url(PG->pages[PAGE]);
  GfxCtx ctx = scr::gauge_ctx(1);
  if (!url || !ctx) { MST = FAIL; MERR = FsChartError_NotFound; return; }
  MST = LOAD; MSEQ++; IMG_PAGE = PAGE; IMG_GEN = gen;
  if (!fsChartsGetPageImage((FsContext)ctx, url, on_image, (void *)(uintptr_t)MSEQ)) { MST = FAIL; MERR = FsChartError_InternalError; }
}

static const char *err_text(int e) { return e == FsChartError_NetworkError ? S(S_NET) : e == FsChartError_NotFound ? fmt(S(S_NONE), APT) : S(S_ERR); }

static Field Q_FIELD = {"chq", 4, true, false, false, []() -> const char * { return QRY; },
                        [](const char *s) { strncpy(QRY, s, 4); QRY[4] = 0; }, [](const char *s) { open_airport(s); }, "ICAO", nullptr};

static void chip(float &x, float &y, float x0, float x1, const char *label, bool sel, HitFn fn, int a, uint32_t id, float h = 38) {
  float bw = measure(label, 17, true) + 28;
  if (x + bw > x1 && x > x0) { x = x0; y += h + 8; }
  BtnOpt o; o.primary = sel; o.size = 17; o.bold = true; o.id = id;
  button(x, y, bw, h, label, fn, a, 0, o);
  x += bw + 8;
}

static void list_pane(float x0, float y0, float w, float h) {
  rect(x0, y0, w, h, C.panel);
  float x = x0 + 16, y = y0 + 14, fw = w - 32 - 128;
  field(x, y, fw, &Q_FIELD, S(S_ICAO));
  { BtnOpt o; o.primary = true; o.glyph = GL_search; o.gs = 20; o.size = 18; o.id = hid("chgo"); o.disabled = strlen(QRY) < 3;
    button(x + fw + 10, y, 118, 44, S(S_LOAD), [](const Hit &, float, float) { open_airport(QRY); }, 0, 0, o); }
  y += 56;
  float cx = x;
  static const char *const LAB[3] = {"ORIG", "DEST", "ALTN"};
  bool any = false;
  if (SB_ok) {
    const char *ap[3] = {SB.orig, SB.dest, SB.altn};
    for (int k = 0; k < 3; k++) if (ap[k][0]) {
      chip(cx, y, x, x0 + w - 16, fmt("%s %s", LAB[k], ap[k]), !strcmp(ap[k], APT),
           [](const Hit &h, float, float) { const char *a[3] = {SB.orig, SB.dest, SB.altn}; open_airport(a[h.a]); }, k, hid("chsb", k), 36);
      any = true;
    }
  }
  for (int k = 0; k < NREC; k++) {
    bool dup = SB_ok && (!strcmp(RECENT[k], SB.orig) || !strcmp(RECENT[k], SB.dest) || !strcmp(RECENT[k], SB.altn));
    if (dup) continue;
    chip(cx, y, x, x0 + w - 16, RECENT[k], !strcmp(RECENT[k], APT), [](const Hit &h, float, float) { open_airport(RECENT[h.a]); }, k, hid("chrc", k), 36);
    any = true;
  }
  if (any) y += 46;
  rect(x0, y, w, 1, C.line);
  y += 1;
  if (IST == IDLE) {
    icon(IC_charts, x0 + w / 2 - 48, y + 60, 96);
    text(x0 + w / 2, y + 190, fit(S(S_ENTER), 18, false, w - 32), 18, false, TC, C.text2);
    return;
  }
  if (IST == LOAD) { spinner(x0 + w / 2, y + 90, 22, C.accent); text(x0 + w / 2, y + 140, S(S_LOADING), 18, false, TC, C.text2); efb::dirty(); return; }
  if (IST == FAIL || !IDX) {
    glyph(GL_warn, x0 + w / 2 - 20, y + 40, 40, C.amber);
    text(x0 + w / 2, y + 110, fit(err_text(IERR), 18, true, w - 32), 18, true, TC, C.text);
    BtnOpt o; o.glyph = GL_refresh; o.gs = 20; o.id = hid("chri");
    button(x0 + w / 2 - 90, y + 140, 180, 44, S(S_RETRY), [](const Hit &, float, float) { PROV = "LIDO"; request_index(); }, 0, 0, o);
    return;
  }
  y += 10;
  text(x, y + 14, APT, 24, true, TL, C.text);
  text(x0 + w - 16, y + 14, PROV, 15, true, TR, C.text3);
  y += 36;
  int nc = IDX->numChartCategories;
  if (nc <= 0 || !IDX->chartCategories) return;
  if (CAT >= nc || CAT < 0) CAT = 0;
  cx = x;
  for (int c = 0; c < nc; c++) {
    const FsChartIndexCategory &k = IDX->chartCategories[c];
    chip(cx, y, x, x0 + w - 16, fmt("%s %d", k.name ? k.name : "?", k.numCharts), c == CAT,
         [](const Hit &h, float, float) { CAT = h.a; scroll_set(60, 0); }, c, hid("chct", c));
  }
  y += 48;
  rect(x0, y, w, 1, C.line);
  y += 1;
  const FsChartIndexCategory &cat = IDX->chartCategories[CAT];
  const int ncharts = cat.charts ? cat.numCharts : 0;
  const float RH = 62;
  float lh = y0 + h - y, maxs;
  float s = scroll_area(60, x0, y, w, lh, ncharts * RH + 8, &maxs);
  push_clip(x0, y, w, lh);
  for (int i = 0; i < ncharts; i++) {
    float ry = y + 4 + i * RH - s;
    if (ry + RH < y || ry > y + lh) continue;
    const FsChartMetadata &m = cat.charts[i];
    bool sel = m.guid && !strcmp(m.guid, CH_GUID);
    if (sel) rrect(x0 + 8, ry, w - 24, RH - 4, 6, alpha(C.accent, 0.18f));
    text(x0 + 20, ry + 20, fit(m.name ? m.name : "", 18, true, w - 56), 18, true, TL, sel ? C.accent : C.text);
    char sub[160]; sub[0] = 0;
    if (m.type && *m.type) snprintf(sub, sizeof sub, "%s", m.type);
    for (int p = 0; p < m.numProcedures && p < 4; p++) if (m.procedures[p].ident[0]) {
      size_t l = strlen(sub);
      snprintf(sub + l, sizeof sub - l, "%s%s", l ? "  \xC2\xB7  " : "", m.procedures[p].ident);
    }
    text(x0 + 20, ry + 43, fit(sub, 15, false, w - 56), 15, false, TL, C.text3);
    rect(x0 + 16, ry + RH - 3, w - 40, 1, C.line);
    Hit &r = hit(x0, ry, w - 14, RH);
    r.fn = [](const Hit &h, float, float) {
      if (!IDX || !IDX->chartCategories || CAT >= IDX->numChartCategories || !IDX->chartCategories[CAT].charts || h.a >= IDX->chartCategories[CAT].numCharts) return;
      open_chart(IDX->chartCategories[CAT].charts[h.a]);
    };
    r.a = i; r.id = hid("chrow", i);
  }
  pop_clip();
  scrollbar(x0 + w - 9, y + 4, lh - 8, s, maxs, lh, 60);
}

static void zoom_by(float f) {
  float z = fmaxf(0.5f, fminf(8.f, ZOOM * f));
  float r = z / ZOOM;
  PANX *= r; PANY *= r; ZOOM = z;
  efb::dirty();
}
static void chart_pane(float x0, float y0, float w, float h, bool single) {
  const float TB = 60;
  rect(x0, y0, w, TB, C.panel);
  rect(x0, y0 + TB - 1, w, 1, C.line);
  float bx = x0 + w - 12;
  auto tbtn = [&](int gl, HitFn fn, const char *id, bool dis, const char *tip) {
    bx -= 50;
    BtnOpt o; o.glyph = gl; o.gs = 22; o.id = hid(id); o.disabled = dis; o.tip = tip;
    button(bx, y0 + 8, 44, 44, "", fn, 0, 0, o);
  };
  bool have = PST == OK && PG;
  int np = have ? PG->numPages : 0;
  tbtn(GL_rotate, [](const Hit &, float, float) { ROT = (ROT + 1) & 3; PANX = PANY = 0; }, "chrot", !have, S(S_ROT));
  tbtn(GL_plus, [](const Hit &, float, float) { zoom_by(1.25f); }, "chzi", !have, nullptr);
  tbtn(GL_max, [](const Hit &, float, float) { view_reset(); }, "chfit", !have, S(S_FIT));
  tbtn(GL_minus, [](const Hit &, float, float) { zoom_by(0.8f); }, "chzo", !have, nullptr);
  if (np > 1) {
    bx -= 12;
    tbtn(GL_chev_right, [](const Hit &, float, float) { if (PG && PAGE < PG->numPages - 1) { PAGE++; view_reset(); } }, "chpn", PAGE >= np - 1, nullptr);
    const char *pl = fmt(S(S_PAGE), PAGE + 1, np);
    float pw = measure(pl, 16, true) + 16;
    bx -= pw;
    text(bx + pw / 2, y0 + TB / 2, pl, 16, true, TC, C.text2);
    tbtn(GL_chev_left, [](const Hit &, float, float) { if (PAGE > 0) { PAGE--; view_reset(); } }, "chpp", PAGE <= 0, nullptr);
  }
  float lx = x0 + 14;
  if (single) {
    BtnOpt o; o.glyph = GL_back; o.gs = 20; o.size = 17; o.id = hid("chback");
    float lw = measure(S(S_LIST), 17) + 56;
    button(lx, y0 + 8, lw, 44, S(S_LIST), [](const Hit &, float, float) { SHOW_LIST = true; }, 0, 0, o);
    lx += lw + 12;
  }
  if (CH_NAME[0]) text(lx, y0 + TB / 2, fit(CH_NAME, 18, true, bx - lx - 12), 18, true, TL, C.text);
  float ay = y0 + TB, ah = h - TB;
  rect(x0, ay, w, ah, C.dark ? rgba(0.10f, 0.11f, 0.12f) : rgba(0.80f, 0.81f, 0.82f));
  float cx = x0 + w / 2, cy = ay + ah / 2;
  if (!CH_GUID[0]) {
    icon(IC_charts, cx - 48, cy - 80, 96);
    text(cx, cy + 40, S(S_PICK), 20, false, TC, C.text2);
    return;
  }
  if (PST == FAIL || MST == FAIL) {
    glyph(GL_warn, cx - 20, cy - 60, 40, C.amber);
    text(cx, cy, fit(PST == FAIL ? err_text(PERR) : S(S_IMG), 18, true, w - 40), 18, true, TC, C.text);
    BtnOpt o; o.glyph = GL_refresh; o.gs = 20; o.id = hid("chrp");
    button(cx - 90, cy + 30, 180, 44, S(S_RETRY), [](const Hit &, float, float) { retry_chart(); }, 0, 0, o);
    return;
  }
  if (!have || MST != OK || IMG <= 0) { spinner(cx, cy, 24, C.accent); text(cx, cy + 50, S(S_LOADING), 18, false, TC, C.text2); efb::dirty(); return; }
  NVGcontext *V = g::vg();
  const FsChartPage &p = PG->pages[PAGE];
  int iw = (int)p.width, ih = (int)p.height;
  if ((iw <= 0 || ih <= 0) && V) nvgImageSize(V, IMG, &iw, &ih);
  if (iw <= 0 || ih <= 0) return;
  bool side = ROT & 1;
  float rw = side ? (float)ih : (float)iw, rh = side ? (float)iw : (float)ih;
  float k = fminf((w - 16) / rw, (ah - 16) / rh) * ZOOM;
  float mx = fmaxf(0, (rw * k - w) / 2 + w * 0.4f), my = fmaxf(0, (rh * k - ah) / 2 + ah * 0.4f);
  PANX = fmaxf(-mx, fminf(mx, PANX)); PANY = fmaxf(-my, fminf(my, PANY));
  push_clip(x0, ay, w, ah);
  Hit &r = hit(x0, ay, w, ah);
  r.nosound = true;
  r.drag = [](const Hit &, float dx, float dy, float, float) { PANX += dx; PANY += dy; };
  r.wheel = [](const Hit &, float v) { zoom_by(powf(1.15f, v)); };
  if (V) {
    shadow(cx + PANX - rw * k / 2, cy + PANY - rh * k / 2, rw * k, rh * k, 0, 1);
    nvgSave(V);
    nvgTranslate(V, G.ox + cx + PANX, G.oy + cy + PANY);
    nvgRotate(V, ROT * (float)M_PI / 2);
    float dw = iw * k, dh = ih * k;
    NVGpaint pt = nvgImagePattern(V, -dw / 2, -dh / 2, dw, dh, 0, IMG, 1);
    nvgBeginPath(V);
    nvgRect(V, -dw / 2, -dh / 2, dw, dh);
    nvgFillPaint(V, pt);
    nvgFill(V);
    nvgRestore(V);
  }
  pop_clip();
}

void app_charts(float w, float h, int) {
  image_frame();
  bool wide = w >= 900 && w > h * 1.05f;
  if (wide) {
    float lw = fmaxf(340, fminf(460, w * 0.34f));
    list_pane(0, 0, lw, h);
    rect(lw, 0, 1, h, C.line);
    chart_pane(lw + 1, 0, w - lw - 1, h, false);
  } else if (SHOW_LIST || !CH_GUID[0]) list_pane(0, 0, w, h);
  else chart_pane(0, 0, w, h, true);
}

#endif

}
}
