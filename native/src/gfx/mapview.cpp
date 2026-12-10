#include "mapview.h"
#include <cmath>
#include <cstring>
#ifdef _MSFS_WASM
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Render.h>
#include <MSFS/MSFS_MapView.h>
#include <MSFS/Render/nanovg.h>
#define T154_MAPVIEW 1
#endif

namespace t154 {
namespace mapview {

enum { WXR = 0, TERR = 1, KINDS = 2, SLOTS = 2 };
struct View {
  int id = 0;
  bool failed = false;
  bool visible = false, used = false;
  double range = -1, tilt = -99, gain = -1; int stab = -1; float cone = -1; int pal = -1, v2 = -1;
  double band_ft = -1e9;
  int calls = 0;
};
static View gV[SLOTS][KINDS];

#ifdef T154_MAPVIEW
static FsContext ctx_of(NVGcontext *vg) {
  if (!vg) return 0;
  NVGparams *p = nvgInternalParams(vg);
  return p ? (FsContext)p->userPtr : 0;
}
static FsContext ctx_of_current() { return g::slot() == g::SWR_SLOT ? 0 : ctx_of(g::vg()); }
static int cur_slot() { return 0; }
static const double NM = 1852.0, D2R = M_PI / 180;

static FsColor col(float r, float g, float b, float a = 1) { FsColor c; c.r = r; c.g = g; c.b = b; c.a = a; return c; }

static void wx_base_black(FsContext ctx, int id) {
  FsColor blk[32]; for (FsColor &c : blk) c = col(0.012f, 0.016f, 0.014f);
  fsMapViewSetAltitudeColorList(ctx, id, blk, 32);
}
static void wx_colors(FsContext ctx, int id, double gain) {
  const double k = 1.0 / std::fmax(0.25, std::fmin(4.0, gain));
  const FsColor face = col(0.012f, 0.016f, 0.014f), gr = col(0.02f, 0.50f, 0.10f), ye = col(0.78f, 0.66f, 0.04f),
                rd = col(0.78f, 0.07f, 0.04f), mg = col(0.70f, 0.08f, 0.62f);
  FsRainRateColor c[9] = {{face, 0.0f},           {face, (float)(0.9 * k)}, {gr, (float)(1.0 * k)},
                          {gr, (float)(3.9 * k)}, {ye, (float)(4.0 * k)},   {ye, (float)(11.9 * k)},
                          {rd, (float)(12 * k)},  {rd, (float)(49 * k)},    {mg, (float)(50 * k)}};
  fsMapViewSetWeatherRadarRainColors(ctx, id, c, 9);
}

static void groza_colors(FsContext ctx, int id, double gain, bool kontur) {
  const double k = 1.0 / std::fmax(0.25, std::fmin(4.0, gain));
  const FsColor face = col(0.012f, 0.016f, 0.014f), l1 = col(0.05f, 0.05f, 0.05f), l2 = col(0.38f, 0.38f, 0.38f),
                l3 = kontur ? face : col(1, 1, 1);
  FsRainRateColor c[9] = {{face, 0.0f},           {face, (float)(0.9 * k)}, {l1, (float)(1.0 * k)},
                          {l1, (float)(3.9 * k)}, {l2, (float)(4.0 * k)},   {l2, (float)(11.9 * k)},
                          {l3, (float)(12 * k)},  {l3, (float)(49 * k)},    {l3, (float)(50 * k)}};
  fsMapViewSetWeatherRadarRainColors(ctx, id, c, 9);
}
static void terr_colors(FsContext ctx, int id) {
  FsColor c[32];
  for (int i = 0; i < 32; i++) {
    double ft = -4000 + (i + 0.5) * 250;
    if (ft < -2000) c[i] = col(0, 0, 0);
    else if (ft < -1000) c[i] = col(0.02f, 0.34f, 0.06f);
    else if (ft < -500) c[i] = col(0.05f, 0.62f, 0.12f);
    else if (ft < 1000) c[i] = col(0.52f, 0.42f, 0.03f);
    else if (ft < 2000) c[i] = col(0.86f, 0.70f, 0.05f);
    else c[i] = col(0.86f, 0.09f, 0.05f);
  }
  fsMapViewSetAltitudeColorList(ctx, id, c, 32);
}

static View *get(int kind, FsContext ctx) {
  View &v = gV[cur_slot()][kind];
  if (!ctx) return nullptr;
  if (v.id <= 0) {
    if (v.failed) return nullptr;
    unsigned w = kind == WXR ? 512 : 640, h = kind == WXR ? 512 : 640;
    int id = (int)fsMapViewCreate(ctx, w, h, 0);
    if (id <= 0) { v.failed = true; t154::log("mapview: create %s failed (%d)", kind == WXR ? "wxr" : "terr", id); return nullptr; }
    v = View(); v.id = id;
    t154::log("mapview: %s view %d created %ux%u", kind == WXR ? "wxr" : "terr", id, w, h);
    fsMapViewSet3D(ctx, id, false);
    fsMapViewSet2DViewFollowMode(ctx, id, true);
    fsMapViewSetBackgroundColor(ctx, id, col(0, 0, 0));
    if (kind == WXR) {
      fsMapViewSetViewMode(ctx, id, FS_MAP_VIEW_MODE_ALTITUDE);
      fsMapViewSetWeatherRadarVisibility(ctx, id, true);
      fsMapViewSetWeatherRadarMode(ctx, id, FS_MAP_VIEW_WEATHER_RADAR_MODE_HORIZONTAL);
      wx_base_black(ctx, id);
      fsMapViewSetMapIsolinesVisibility(ctx, id, false);
#ifndef T154_MSFS2020
      fsMapViewSetMapHillShadeStrength(ctx, id, 0);
      fsMapViewShowAirportLayer(ctx, id, false);
      fsMapViewSetWeatherRadarV2(ctx, id, true);
      fsMapViewSetWeatherRadarClearColor(ctx, id, col(0.012f, 0.016f, 0.014f));
      fsMapViewSetWeatherRadarScanRate(ctx, id, 12);
#endif
    } else {
      fsMapViewSetViewMode(ctx, id, FS_MAP_VIEW_MODE_ALTITUDE);
      fsMapViewSetWeatherRadarVisibility(ctx, id, false);
      fsMapViewSetAltitudeReference(ctx, id, FS_MAP_VIEW_ALTITUDE_REFERENCE_GEOID);
      fsMapViewSetMapIsolinesVisibility(ctx, id, false);
      terr_colors(ctx, id);
#ifndef T154_MSFS2020
      fsMapViewShowAirportLayer(ctx, id, false);
      fsMapViewSetMapHillShadeStrength(ctx, id, 0);
#endif
    }
  }
  if (!v.visible) { fsMapViewSetVisibility(ctx, v.id, true); v.visible = true; }
  v.used = true;
  return &v;
}
#endif

int wxr(const WxCfg &c) {
#ifdef T154_MAPVIEW
  FsContext ctx = ctx_of_current();
  View *v = get(WXR, ctx);
  if (!v) return 0;
  const int id = v->id;
  if (++v->calls >= 90) { v->calls = 0; wx_base_black(ctx, id); }
  if (c.range_nm != v->range) { v->range = c.range_nm; fsMapViewSet2DViewRadiusInMeters(ctx, id, (float)std::fmin(5e6, c.range_nm * NM)); }
#ifndef T154_MSFS2020
  if ((int)c.v2 != v->v2) { v->v2 = (int)c.v2; fsMapViewSetWeatherRadarV2(ctx, id, c.v2); v->tilt = -99; v->stab = -1; v->gain = -1; }
#endif
  if (c.gain != v->gain || c.palette != v->pal) {
    v->gain = c.gain; v->pal = c.palette;
    if (c.palette) groza_colors(ctx, id, c.gain, c.palette == 2); else wx_colors(ctx, id, c.gain);
  }
  if (c.cone_deg != v->cone) { v->cone = c.cone_deg; fsMapViewSetWeatherRadarConeAngleInRadians(ctx, id, (float)(c.cone_deg * D2R)); }
#ifndef T154_MSFS2020
  if (c.tilt_deg != v->tilt) { v->tilt = c.tilt_deg; fsMapViewSetWeatherRadarTiltInRadians(ctx, id, c.tilt_deg * D2R, 0, 0); }
  if ((int)c.stab != v->stab) { v->stab = (int)c.stab; fsMapViewSetWeatherRadarStabilization(ctx, id, c.stab, c.stab); }
#endif
  return id;
#else
  (void)c;
  return 0;
#endif
}

int terr(const TerrCfg &c) {
#ifdef T154_MAPVIEW
  FsContext ctx = ctx_of_current();
  View *v = get(TERR, ctx);
  if (!v) return 0;
  if (c.range_nm != v->range) { v->range = c.range_nm; fsMapViewSet2DViewRadiusInMeters(ctx, v->id, (float)std::fmin(5e6, c.range_nm * NM)); }
  if (std::isfinite(c.acf_ft) && std::fabs(c.acf_ft - v->band_ft) >= 100) {
    v->band_ft = c.acf_ft;
    fsMapViewSetAltitudeRangeInFeet(ctx, v->id, c.acf_ft - 4000, c.acf_ft + 4000);
  }
  return v->id;
#else
  (void)c;
  return 0;
#endif
}

int visible_count() { int n = 0; for (auto &s : gV) for (View &v : s) n += v.id > 0 && v.visible; return n; }
void end_frame(int slot, NVGcontext *vg) {
  if (slot < 0 || slot >= SLOTS) return;
#ifdef T154_MAPVIEW
  FsContext ctx = ctx_of(vg);
  for (View &v : gV[slot]) {
    if (v.id > 0 && v.visible && !v.used && ctx) { fsMapViewSetVisibility(ctx, v.id, false); v.visible = false; }
    v.used = false;
  }
#else
  (void)vg;
#endif
}

void kill_slot(int slot, NVGcontext *vg) {
  if (slot < 0 || slot >= SLOTS) return;
#ifdef T154_MAPVIEW
  FsContext ctx = ctx_of(vg);
  for (View &v : gV[slot]) {
    if (v.id > 0 && ctx) fsMapViewDelete(ctx, v.id);
    v = View();
  }
#else
  (void)vg;
  for (View &v : gV[slot]) v = View();
#endif
}

void dot_mask(float x, float y, float w, float h, float pitch, float alpha) {
#ifdef T154_MAPVIEW
  NVGcontext *vg = g::vg();
  if (!vg || w <= 0 || h <= 0) return;
  static NVGcontext *owner = nullptr; static int img = 0;
  if (owner != vg || img <= 0) {
    unsigned char px[4 * 4 * 4];
    for (int j = 0; j < 4; j++)
      for (int i = 0; i < 4; i++) { unsigned char *p = px + 4 * (j * 4 + i); p[0] = p[1] = p[2] = 0; p[3] = (i < 2 && j < 2) ? 0 : 255; }
    img = nvgCreateImageRGBA(vg, 4, 4, NVG_IMAGE_REPEATX | NVG_IMAGE_REPEATY | NVG_IMAGE_NEAREST, px);
    owner = vg;
  }
  if (img <= 0) return;
  NVGpaint p = nvgImagePattern(vg, 0, 0, pitch, pitch, 0, img, alpha);
  nvgBeginPath(vg);
  nvgRect(vg, x, y, w, h);
  nvgFillPaint(vg, p);
  nvgFill(vg);
#else
  (void)x; (void)y; (void)w; (void)h; (void)pitch; (void)alpha;
#endif
}

void draw(int id, float cx, float cy, float w, float h, float rot_deg, g::Col c) {
  if (id <= 0) return;
#ifdef T154_MAPVIEW
  NVGcontext *vg = g::vg();
  if (!vg) return;
  nvgSave(vg);
  nvgTranslate(vg, cx, cy);
  g::rotate(rot_deg);
  nvgScale(vg, 1, -1);
  NVGpaint p = nvgImagePattern(vg, -w / 2, -h / 2, w, h, 0, id, c.a);
  p.innerColor = p.outerColor = nvgRGBAf(c.r, c.g, c.b, c.a);
  nvgBeginPath(vg);
  nvgRect(vg, -w / 2, -h / 2, w, h);
  nvgFillPaint(vg, p);
  nvgFill(vg);
  nvgRestore(vg);
#else
  (void)cx; (void)cy; (void)w; (void)h; (void)rot_deg; (void)c;
#endif
}

void draw_wedge(int id, float cx, float cy, float w, float h, float px, float py, float r, float a0, float sweep, g::Col c) {
  if (id <= 0 || c.a <= 0.003f) return;
#ifdef T154_MAPVIEW
  NVGcontext *vg = g::vg();
  if (!vg) return;
  nvgSave(vg);
  nvgTranslate(vg, cx, cy);
  nvgScale(vg, 1, -1);
  NVGpaint p = nvgImagePattern(vg, -w / 2, -h / 2, w, h, 0, id, c.a);
  p.innerColor = p.outerColor = nvgRGBAf(c.r, c.g, c.b, c.a);
  const float ax = px - cx, ay = -(py - cy), A0 = a0 * (float)D2R, A1 = (a0 + sweep) * (float)D2R;
  nvgBeginPath(vg);
  nvgMoveTo(vg, ax, ay);
  nvgLineTo(vg, ax + r * std::cos(A0), ay - r * std::sin(A0));
  nvgLineTo(vg, ax + r * std::cos(A1), ay - r * std::sin(A1));
  nvgClosePath(vg);
  nvgFillPaint(vg, p);
  nvgFill(vg);
  nvgRestore(vg);
#else
  (void)cx; (void)cy; (void)w; (void)h; (void)px; (void)py; (void)r; (void)a0; (void)sweep; (void)c;
#endif
}

}
}
