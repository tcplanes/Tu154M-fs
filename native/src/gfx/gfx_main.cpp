#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Render.h>
#include <MSFS/Render/nanovg.h>
#include <MSFS/Legacy/gauges.h>
#include <algorithm>
#include <cstring>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string>
#include "screens.h"
#include "mapview.h"
#include "gfx_swr.h"
#include "../core/sc_hooks.h"
namespace t154 { namespace plat { bool flag(const char *name); } }

namespace t154 {
namespace pmp { bool pm_click(float x, float y, bool down); }
namespace scr {

static std::vector<Screen> &screens() { static std::vector<Screen> v; return v; }
static std::vector<Device> &devices() { static std::vector<Device> v; return v; }
void register_screen(const Screen &s) { screens().push_back(s); }
void register_device(const Device &d) { devices().push_back(d); }
static int gFrames[2];
static int gCur = 0;
double now() { return run_time(); }
int frame_no() { return gFrames[gCur]; }

struct DevRect { const char *dev; int gauge; float x, y, w, h; const Device *d; };
static DevRect kRects[] = {
  {"tu154b2/ils_display_l", PANEL, 3088, 2640, 484, 130, nullptr},
  {"tu154b2/ils_display_r", PANEL, 3588, 2640, 484, 130, nullptr},
  {"tu154b2/dme_display_l", PANEL, 3088, 2484, 430, 140, nullptr},
  {"tu154b2/dme_display_r", PANEL, 3588, 2484, 430, 140, nullptr},
  {"tu154b2/vhf2_display", PANEL, 3088, 2338, 440, 130, nullptr},
  {"tu154b2/efb_paper", PANEL, 3080, 1700, 1008, 604.8f, nullptr},
  {"SRPBZ_CE", PANEL, 3088, 20, 1000, 770, nullptr},
  {"tu154b2/efb_land", EFB, 0, 512, 1536, 1024, nullptr},
  {"tu154b2/efb_port", EFB, 0, 0, 1024, 1536, nullptr},
};
static const int kRectN = sizeof kRects / sizeof kRects[0];

struct Touch { const char *k; const char *dev; float fx, fy, fw, fh; int lx, ly, lc, lh, lu, ld; double last, wu, wd; bool init, held; float px, py; };
static Touch kTouch[] = {
  {"EFB_LAND", "tu154b2/efb_land", 0, 0, 1, 1},
  {"EFB_PORT", "tu154b2/efb_port", 0, 0, 1, 1},
  {"PAPER", "tu154b2/efb_paper", 0, 0, 1.f / 3, 1},
};

static const Device *dev_by_id(const char *id) {
  for (auto &d : devices()) if (!strcmp(d.id, id)) return &d;
  return nullptr;
}
static g::Ref gOrient;
static bool gInit = false;
static void init_all() {
  if (gInit) return;
  gInit = true;
  std::stable_sort(screens().begin(), screens().end(), [](const Screen &a, const Screen &b) { return a.order < b.order; });
  for (auto &s : screens()) if (s.init) s.init();
  for (auto &d : devices()) if (d.init) d.init();
  for (auto &r : kRects) r.d = dev_by_id(r.dev);
  gOrient.bind("tu154b2/custom/efb_win/orient");
  char b[96];
  for (auto &t : kTouch) {
    snprintf(b, sizeof b, "T154_TOUCH_%s_X", t.k); t.lx = t154::lvar_id(b);
    snprintf(b, sizeof b, "T154_TOUCH_%s_Y", t.k); t.ly = t154::lvar_id(b);
    snprintf(b, sizeof b, "T154_TOUCH_%s_CNT", t.k); t.lc = t154::lvar_id(b);
    snprintf(b, sizeof b, "T154_TOUCH_%s_HELD", t.k); t.lh = t154::lvar_id(b);
    snprintf(b, sizeof b, "T154_TOUCH_%s_WUP", t.k); t.lu = t154::lvar_id(b);
    snprintf(b, sizeof b, "T154_TOUCH_%s_WDN", t.k); t.ld = t154::lvar_id(b);
    t.init = false; t.held = false;
  }
  log("gfx: %d screens, %d devices", (int)screens().size(), (int)devices().size());
}

static bool dev_hidden(const DevRect &r) {
  int o = (int)gOrient.v();
  return (!strcmp(r.dev, "tu154b2/efb_land") && o == 1) || (!strcmp(r.dev, "tu154b2/efb_port") && o != 1);
}
static void mouse_dev(const Device *d, int kind, float x, float y, float v) { if (d && d->mouse) d->mouse(kind, x, y, v); }
static int gTouchArea = -1;
static void touch_dev(const Device *d, int kind, float x, float y, float v) {
  if (gTouchArea >= 0 && schook::touch && !schook::touch(gTouchArea, kind, x, y, v)) return;
  mouse_dev(d, kind, x, y, v);
}

static struct { int lx = -1, ly, lc, lh; double last; bool init = false, held = false; } gIpad;
static void ipad_poll() {
  if (gIpad.lx < 0) {
    gIpad.lx = t154::lvar_id("T154_TOUCH_IPAD_OLD_X"); gIpad.ly = t154::lvar_id("T154_TOUCH_IPAD_OLD_Y");
    gIpad.lc = t154::lvar_id("T154_TOUCH_IPAD_OLD_CNT"); gIpad.lh = t154::lvar_id("T154_TOUCH_IPAD_OLD_HELD");
  }
  double n = t154::lvar_get(gIpad.lc);
  if (!gIpad.init) { gIpad.init = true; gIpad.last = n; return; }
  float x = (float)(2057 + clampd(t154::lvar_get(gIpad.lx), 0, 1) * 1013), y = (float)(657 - clampd(t154::lvar_get(gIpad.ly), 0, 1) * 607);
  if (n != gIpad.last) {
    gIpad.last = n;
    if (gIpad.held) pmp::pm_click(x, y, false);
    pmp::pm_click(x, y, true);
    gIpad.held = t154::lvar_get(gIpad.lh) > 0;
    if (!gIpad.held) pmp::pm_click(x, y, false);
  } else if (gIpad.held && !(t154::lvar_get(gIpad.lh) > 0)) { pmp::pm_click(x, y, false); gIpad.held = false; }
}

static void touch_poll() {
  ipad_poll();
  {
    int ar, k; float x, y, v;
    while (schook::touch_remote && schook::touch_remote(&ar, &k, &x, &y, &v))
      if (ar >= 0 && ar < (int)(sizeof kTouch / sizeof kTouch[0])) mouse_dev(dev_by_id(kTouch[ar].dev), k, x, y, v);
  }
  for (auto &t : kTouch) {
    gTouchArea = (int)(&t - kTouch);
    const Device *d = dev_by_id(t.dev);
    if (!d) continue;
    double n = t154::lvar_get(t.lc);
    auto pos = [&](float &x, float &y) {
      double X = clampd(t154::lvar_get(t.lx), 0, 1), Y = clampd(t154::lvar_get(t.ly), 0, 1);
      x = (float)((t.fx + X * t.fw) * d->w); y = (float)((t.fy + (1 - Y) * t.fh) * d->h);
    };
    if (!t.init) { t.init = true; t.last = n; t.wu = t154::lvar_get(t.lu); t.wd = t154::lvar_get(t.ld); continue; }
    if (n != t.last) {
      t.last = n;
      if (t.held) touch_dev(d, UP, t.px, t.py, 0);
      pos(t.px, t.py);
      touch_dev(d, CURSOR, t.px, t.py, 0);
      touch_dev(d, DOWN, t.px, t.py, 0);
      t.held = true;
      if (!(t154::lvar_get(t.lh) > 0)) { touch_dev(d, UP, t.px, t.py, 0); t.held = false; }
    } else if (t.held) {
      if (t154::lvar_get(t.lh) > 0) {
        float x, y; pos(x, y);
        if (x != t.px || y != t.py) { t.px = x; t.py = y; touch_dev(d, DRAG, x, y, 0); }
        touch_dev(d, CURSOR, t.px, t.py, 0);
      } else { touch_dev(d, UP, t.px, t.py, 0); t.held = false; }
    }
    double wu = t154::lvar_get(t.lu), wd = t154::lvar_get(t.ld);
    double dn = (wu - t.wu) - (wd - t.wd);
    if (dn != 0) { float x, y; pos(x, y); touch_dev(d, WHEEL, x, y, (float)dn); }
    t.wu = wu; t.wd = wd;
  }
  gTouchArea = -1;
}

static bool gflag(const char *n) {
#ifdef _MSFS_WASM
  return ::t154::plat::flag(n);
#else
  (void)n; return false;
#endif
}
static int gBg = 0;
struct Ctx { NVGcontext *vg = nullptr; };
static Ctx gCtx[2];
static double gDrawMs[2];
static int gLvMs[2] = {-1, -1};
static double gScrMs[256]; static int gScrN[256];

static double clock_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static double gSegMs[3]; static int gSegN;
void stats(void (*cb)(const char *, double)) {
  if (gSegN) { cb("(clear+bg)", gSegMs[0] / gSegN); cb("(devices)", gSegMs[1] / gSegN); cb("(end)", gSegMs[2] / gSegN); gSegMs[0] = gSegMs[1] = gSegMs[2] = 0; gSegN = 0; }
  for (size_t i = 0; i < screens().size() && i < 256; i++) if (gScrN[i]) { cb(screens()[i].name, gScrMs[i] / gScrN[i]); gScrMs[i] = 0; gScrN[i] = 0; }
}
void draw_gauge(int gauge, NVGcontext *vg, int w, int h) {
  gCur = gauge;
  float LW = gauge == PANEL ? 4096.f : 1536.f, LH = gauge == PANEL ? 3096.f : 1536.f;
  g::begin(vg, gauge, w, h, LW, LH);
  double tA = clock_ms();
  static const bool fEmpty = gflag("drawempty"), fNoClear = gflag("noclear"), fNoBg = gflag("nobg"), fNoScr = gflag("noscr"),
                    fNoDev = gflag("nodev"), fSkip = gflag("skip_");
  if (!fNoClear) {
  nvgSave(vg);
  nvgGlobalCompositeOperation(vg, NVG_COPY);
  nvgBeginPath(vg); nvgRect(vg, 0, 0, LW, LH); nvgFillColor(vg, nvgRGBAf(1, 1, 1, 0)); nvgFill(vg);
  nvgRestore(vg);
  }
  if (fEmpty) { g::end(); gFrames[gauge]++; return; }
  if (gauge == PANEL && !fNoBg) {
    if (!gBg) gBg = g::image("panel_bg.png", g::ASSETS);
    g::tex(gBg, 0, 0, 3072, 2048);
  }
  gSegMs[0] += clock_ms() - tA;
  for (size_t i = 0; i < screens().size(); i++) {
    const Screen &s = screens()[i];
    if (s.gauge != gauge || !s.draw || fNoScr) continue;
    if (fSkip && gflag((std::string("skip_") + s.name + " ").c_str())) continue;
    double t0 = clock_ms();
    if (gFrames[gauge] < 600) t154::crumb("draw%d scr %s", gauge, s.name);
    g::save(); s.draw(); g::restore(); g::unclip();
    gScrMs[i] += clock_ms() - t0; gScrN[i]++;
  }
  double tB = clock_ms();
  for (auto &r : kRects) {
    if (r.gauge != gauge || !r.d || !r.d->draw || dev_hidden(r) || fNoDev) continue;
    if (fSkip && gflag((std::string("skip_") + r.d->id + " ").c_str())) continue;
    const Device &d = *r.d;
    if (gFrames[gauge] < 600) t154::crumb("draw%d dev %s", gauge, d.id);
    g::save();
    g::translate(r.x, r.y);
    g::scale(r.w / d.w, r.h / d.h);
    g::clip(0, 0, d.w, d.h);
    d.draw();
    float b = d.brightness ? (float)clampd(d.brightness(), 0, 1) : 1.f;
    if (b < 0.999f) g::rect(0, 0, d.w, d.h, g::rgba(0, 0, 0, 1 - b));
    g::unclip();
    g::restore();
  }
  double tC = clock_ms();
  g::end();
  gSegMs[1] += tC - tB; gSegMs[2] += clock_ms() - tC; gSegN++;
  gFrames[gauge]++;
}

static GfxCtx gCtxId[2];
static int gCtxGen[2];
GfxCtx gauge_ctx(int g) { return g >= 0 && g < 2 ? gCtxId[g] : 0; }
int gauge_gen(int g) { return g >= 0 && g < 2 ? gCtxGen[g] : 0; }

}
}

using namespace t154;
using namespace t154::scr;

static void gfx_init(int gauge, GfxCtx vctx) {
  FsContext ctx = (FsContext)vctx;
  if (gauge < 0 || gauge > 1) return;
  init_all();
  if (!gCtx[gauge].vg) {
    NVGparams p;
    memset(&p, 0, sizeof p);
    p.userPtr = ctx;
    p.edgeAntiAlias = true;
    gCtx[gauge].vg = nvgCreateInternal(&p);
  }
  if (gLvMs[gauge] < 0) gLvMs[gauge] = t154::lvar_id(gauge ? "T154N_GFX_EFB_MS" : "T154N_GFX_PANEL_MS");
}

static void gfx_draw(int gauge, GfxCtx ctx, void *dd) {
  sGaugeDrawData *d = (sGaugeDrawData *)dd;
  if (gauge < 0 || gauge > 1) return;
  static const bool fNoPanel = gflag("nopanel"), fNoEfb = gflag("noefb");
  if (gauge == 0 ? fNoPanel : fNoEfb) return;
  if (!gCtx[gauge].vg) gfx_init(gauge, ctx);
  NVGcontext *vg = gCtx[gauge].vg;
  if (!vg) return;
  gCtxId[gauge] = ctx;
  double t0 = clock_ms();
  if (gauge == PANEL) touch_poll();
  int w = d && d->winWidth > 0 ? d->winWidth : (gauge ? 1536 : 4096);
  int h = d && d->winHeight > 0 ? d->winHeight : (gauge ? 1536 : 3096);
  draw_gauge(gauge, vg, w, h);
  t154::mapview::end_frame(gauge, vg);
  if (gauge == PANEL) t154::swr::frame();
  gDrawMs[gauge] = clock_ms() - t0;
  t154::lvar_set(gLvMs[gauge], gDrawMs[gauge]);
  { static double pStart[2] = {0, 0}, pLast[2] = {0, 0}, pGap[2] = {0, 0}, pSum[2] = {0, 0}, pMax[2] = {0, 0}; static int pN[2] = {0, 0};
    const double now = clock_ms();
    if (pLast[gauge] > 0) pGap[gauge] = std::fmax(pGap[gauge], now - pLast[gauge]);
    pLast[gauge] = now; pSum[gauge] += gDrawMs[gauge]; pMax[gauge] = std::fmax(pMax[gauge], gDrawMs[gauge]); pN[gauge]++;
    if (pStart[gauge] == 0) pStart[gauge] = now;
    if (now - pStart[gauge] >= 30000 && pN[gauge] > 0) {
      const double secs = (now - pStart[gauge]) / 1000;
      std::string top;
      if (gauge == PANEL) {
        std::vector<std::pair<double, const char *>> v;
        for (size_t i = 0; i < screens().size() && i < 256; i++) if (gScrN[i]) v.push_back({gScrMs[i] / pN[gauge], screens()[i].name});
        std::sort(v.begin(), v.end(), [](const std::pair<double, const char *> &x, const std::pair<double, const char *> &y) { return x.first > y.first; });
        char b[64];
        for (size_t i = 0; i < v.size() && i < 6; i++) { snprintf(b, sizeof b, " %s %.2f", v[i].second, v[i].first); top += b; }
        if (gSegN) { snprintf(b, sizeof b, " | bg %.2f dev %.2f flush %.2f", gSegMs[0] / gSegN, gSegMs[1] / gSegN, gSegMs[2] / gSegN); top += b; }
        for (size_t i = 0; i < 256; i++) { gScrMs[i] = 0; gScrN[i] = 0; }
        gSegMs[0] = gSegMs[1] = gSegMs[2] = 0; gSegN = 0;
      }
      t154::log("PERF gfx%d %.1f fps, worst gap %.0f ms, draw avg %.2f max %.1f ms, mapviews %d%s", gauge, pN[gauge] / secs, pGap[gauge],
                pSum[gauge] / pN[gauge], pMax[gauge], t154::mapview::visible_count(), top.c_str());
      pStart[gauge] = now; pGap[gauge] = pSum[gauge] = pMax[gauge] = 0; pN[gauge] = 0;
    }
  }
}

static void gfx_kill(int gauge, GfxCtx) {
  if (gauge < 0 || gauge > 1 || !gCtx[gauge].vg) return;
  gCtxId[gauge] = 0; gCtxGen[gauge]++;
  t154::mapview::kill_slot(gauge, gCtx[gauge].vg);
  g::forget_slot(gauge);
  nvgDeleteInternal(gCtx[gauge].vg);
  gCtx[gauge].vg = nullptr;
}

static void gfx_mouse(int gauge, GfxCtx, float x, float y, unsigned int flags) {
  if (gauge != EFB) return;
  static const Device *held = nullptr;
  static float hx, hy;
  if (flags & MOUSE_RIGHTSINGLE) { run_command_name("tu154b2/custom/efb_win/rotate", BEGIN); run_command_name("tu154b2/custom/efb_win/rotate", END); return; }
  float py = 1536.f - y;
  const Device *dv = nullptr;
  float dx = 0, dy = 0;
  for (int i = kRectN - 1; i >= 0; i--) {
    const DevRect &r = kRects[i];
    if (r.gauge != EFB || !r.d || dev_hidden(r)) continue;
    if (x >= r.x && x < r.x + r.w && py >= r.y && py < r.y + r.h) { dv = r.d; dx = (x - r.x) * r.d->w / r.w; dy = (py - r.y) * r.d->h / r.h; break; }
  }
  auto press = [&] { held = dv; hx = dx; hy = dy; mouse_dev(dv, CURSOR, dx, dy, 0); mouse_dev(dv, DOWN, dx, dy, 0); };
#ifdef _MSFS_WASM
  static bool down = false;
  if (flags & MOUSE_LEFTSINGLE) return;
  if ((flags & MOUSE_LEFTDRAG) && !down) { down = true; if (dv) press(); return; }
  if (flags & MOUSE_LEFTRELEASE) down = false;
  if (false) {}
#else
  if (flags & MOUSE_LEFTSINGLE) { if (dv) press(); }
#endif
  else if (flags & MOUSE_LEFTRELEASE) { if (held) mouse_dev(held, UP, dv == held ? dx : hx, dv == held ? dy : hy, 0); held = nullptr; }
  else if (flags & (MOUSE_LEFTDRAG | MOUSE_MOVE)) {
    if (held && dv == held) { hx = dx; hy = dy; mouse_dev(held, DRAG, dx, dy, 0); }
    else if (dv) mouse_dev(dv, CURSOR, dx, dy, 0);
  } else if (flags & MOUSE_WHEEL_UP) { if (dv) mouse_dev(dv, WHEEL, dx, dy, 1); }
  else if (flags & MOUSE_WHEEL_DOWN) { if (dv) mouse_dev(dv, WHEEL, dx, dy, -1); }
}

static const GfxHooks kHooks = {gfx_init, gfx_draw, gfx_kill, gfx_mouse};
static struct gfx_reg { gfx_reg() { gfx_register(&kHooks); } } gfx_reg_inst;
