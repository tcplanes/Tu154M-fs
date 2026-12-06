// Tu-154M native GFX: MSFS MapView feeds (see mapview.h).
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
  int id = 0;            // FsTextureId (> 0 valid)
  bool failed = false;   // creation failed once: do not retry every frame
  bool visible = false, used = false;
  // last applied settings (the API is only called on change)
  double range = -1, tilt = -99, gain = -1; int stab = -1; float cone = -1;
};
static View gV[SLOTS][KINDS];

#ifdef T154_MAPVIEW
static FsContext ctx_of(NVGcontext *vg) {
  if (!vg) return 0;
  NVGparams *p = nvgInternalParams(vg);
  return p ? (FsContext)p->userPtr : 0;
}
static FsContext ctx_of_current() { return ctx_of(g::vg()); }
static int cur_slot() { return 0; }   // MapViews are only used on the PANEL gauge
static const double NM = 1852.0, D2R = M_PI / 180;

static FsColor col(float r, float g, float b, float a = 1) { FsColor c; c.r = r; c.g = g; c.b = b; c.a = a; return c; }

static void wx_colors(FsContext ctx, int id, double gain) {
  // KAV palette, stepped levels (each level duplicated so the map does not blend between them); rates in mm/h
  const double k = 1.0 / std::fmax(0.25, std::fmin(4.0, gain));
  const FsColor face = col(0.030f, 0.040f, 0.036f), gr = col(0.05f, 0.80f, 0.20f), ye = col(0.95f, 0.85f, 0.10f),
                rd = col(0.95f, 0.10f, 0.08f), mg = col(0.90f, 0.15f, 0.85f);
  FsRainRateColor c[9] = {{face, 0.0f},           {face, (float)(0.9 * k)}, {gr, (float)(1.0 * k)},
                          {gr, (float)(3.9 * k)}, {ye, (float)(4.0 * k)},   {ye, (float)(11.9 * k)},
                          {rd, (float)(12 * k)},  {rd, (float)(49 * k)},    {mg, (float)(50 * k)}};
  fsMapViewSetWeatherRadarRainColors(ctx, id, c, 9);
}

static void terr_colors(FsContext ctx, int id) {
  // altitude relative to the aircraft over -4000 .. +4000 ft, 32 steps of 250 ft (EGPWS style):
  // < -2000 black, -2000 .. -500 green, -500 .. +2000 amber, > +2000 red
  FsColor c[32];
  for (int i = 0; i < 32; i++) {
    double ft = -4000 + (i + 0.5) * 250;
    if (ft < -2000) c[i] = col(0, 0, 0);
    else if (ft < -500) c[i] = col(0.10f, 0.62f, 0.14f);
    else if (ft < 2000) c[i] = col(0.88f, 0.70f, 0.08f);
    else c[i] = col(0.90f, 0.12f, 0.08f);
  }
  fsMapViewSetAltitudeColorList(ctx, id, c, 32);
}

static View *get(int kind, FsContext ctx) {
  View &v = gV[cur_slot()][kind];
  if (!ctx) return nullptr;
  if (v.id <= 0) {
    if (v.failed) return nullptr;
    unsigned w = kind == WXR ? 512 : 640, h = kind == WXR ? 256 : 640;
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
#ifndef T154_MSFS2020
      fsMapViewSetWeatherRadarV2(ctx, id, true);
      fsMapViewSetWeatherRadarClearColor(ctx, id, col(0.030f, 0.040f, 0.036f));
      fsMapViewSetWeatherRadarScanRate(ctx, id, 12);
#endif
    } else {
      fsMapViewSetViewMode(ctx, id, FS_MAP_VIEW_MODE_ALTITUDE);
      fsMapViewSetWeatherRadarVisibility(ctx, id, false);
      fsMapViewSetAltitudeReference(ctx, id, FS_MAP_VIEW_ALTITUDE_REFERENCE_PLANE);
      fsMapViewSetAltitudeRangeInFeet(ctx, id, -4000, 4000);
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
  if (c.range_nm != v->range) { v->range = c.range_nm; fsMapViewSet2DViewRadiusInMeters(ctx, id, (float)std::fmin(5e6, c.range_nm * NM)); }
  if (c.gain != v->gain) { v->gain = c.gain; wx_colors(ctx, id, c.gain); }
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
  return v->id;
#else
  (void)c;
  return 0;
#endif
}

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

void draw(int id, float cx, float cy, float w, float h, float rot_deg, g::Col c) {
  if (id <= 0) return;
#ifdef T154_MAPVIEW
  NVGcontext *vg = g::vg();
  if (!vg) return;
  nvgSave(vg);
  nvgTranslate(vg, cx, cy);
  g::rotate(rot_deg);
  nvgScale(vg, 1, -1);   // local: y down (texture row 0 at the top)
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

}  // namespace mapview
}  // namespace t154
