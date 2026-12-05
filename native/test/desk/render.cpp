// TEST stream - desktop twin: offline screen render to PNG. Calls the module's own gauge draw exports
// (tu154_panel_gauge_draw / tu154_efb_gauge_draw, i.e. the GFX stream's NanoVG code) into the GFX stream's software
// fsRender backend (src/gfx/desk_render.cpp, T154_DESK only) and writes the framebuffer with its png_write.
// Used by SC.shot() in scenarios (world.cpp) and `t154n render`.
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Core.h>
#include <MSFS/MSFS_GaugeContext.h>
#include "gfx/desk_render.h"
#include "gfx/gfx.h"
#include <cstdint>
#include <string>
#include <vector>

extern "C" bool tu154_panel_gauge_draw(FsContext, sGaugeDrawData *);
extern "C" bool tu154_efb_gauge_draw(FsContext, sGaugeDrawData *);

namespace desk {

// gauge 0 = panel (4096 x 3096), 1 = EFB (1536 x 1536). Crop (x, y, w, h) in image pixels, origin top left; w <= 0 = all.
bool render_png(int gauge, const std::string &file, double t, int x, int y, int w, int h, std::string &err) {
  const int GW = gauge ? 1536 : 4096, GH = gauge ? 1536 : 3096;
  stub_set_size(GW, GH);
  stub_clear(0, 0, 0, 0);
  sGaugeDrawData d{};
  d.t = t;
  d.dt = 1.0 / 30.0;
  d.winWidth = d.fbWidth = GW;
  d.winHeight = d.fbHeight = GH;
  // GFX loads assets lazily (first draw starts the reads, at most a few images created per draw, nothing drawn until
  // resident): redraw the same instant until nothing is deferred, so the PNG is the steady frame, the same one the
  // bridge exe streams after its own warm-up. Cap: 300 draws.
  int calls = 0;
  for (int i = 0; i < 300; i++) {
    stub_clear(0, 0, 0, 0);
    int f0 = g_stub.fills + g_stub.strokes + g_stub.triangles;
    if (gauge) tu154_efb_gauge_draw((FsContext)2, &d); else tu154_panel_gauge_draw((FsContext)1, &d);
    calls = g_stub.fills + g_stub.strokes + g_stub.triangles - f0;
    if (t154::g::images_loading() == 0) break;
  }
  std::vector<uint8_t> px;
  stub_read_rgba8(px);
  if (w <= 0 || h <= 0) { x = 0; y = 0; w = GW; h = GH; }
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x + w > GW) w = GW - x;
  if (y + h > GH) h = GH - y;
  if (w <= 0 || h <= 0) { err = "crop outside the gauge"; return false; }
  std::vector<uint8_t> c((size_t)w * h * 4);
  for (int r = 0; r < h; r++) memcpy(&c[(size_t)r * w * 4], &px[((size_t)(y + r) * GW + x) * 4], (size_t)w * 4);
  if (!png_write(file.c_str(), w, h, c.data())) { err = "cannot write " + file; return false; }
  if (calls == 0) err = "no draw calls (GFX hooks not registered or module not booted)";
  return true;
}

}  // namespace desk
