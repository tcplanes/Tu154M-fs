// Tu-154M native GFX: screen / device registry (src/gfx). A screen draws in TU154_PANEL panel px (y up, 4096 x 3096) or
// TU154_EFB px (1536 x 1536); a device draws in its own px (y up) and is placed into its texture rect by gfx_main.cpp
// (contract/panel_rects.csv, as the Lua build's avionics.lua). Order = draw order inside the gauge.
#pragma once
#include "gfx.h"

namespace t154 {
namespace scr {

enum Gauge { PANEL = 0, EFB = 1 };
struct Screen { const char *name; int gauge; int order; void (*init)(); void (*draw)(); };
void register_screen(const Screen &s);
#define T154_SCREEN(NAME, GAUGE, ORDER, INIT, DRAW) \
  static struct NAME##_scr { NAME##_scr() { ::t154::scr::register_screen({#NAME, GAUGE, ORDER, INIT, DRAW}); } } NAME##_scr_inst;

// device mouse phases (SASL avionics screenMouseClick: 1 down, 2 drag, 3 up); kind WHEEL / CURSOR use v / nothing
enum MouseKind { DOWN = 1, DRAG = 2, UP = 3, WHEEL = 4, CURSOR = 5 };
struct Device {
  const char *id;                          // xp154 avionics device id, e.g. "tu154b2/ils_display_l"
  float w, h;                              // device px
  void (*init)();
  void (*draw)();                          // device px, y up, clipped to w x h
  void (*mouse)(int kind, float x, float y, float v);
  float (*brightness)();                   // 0..1 (nullptr = 1): black overlay 1 - b, as X-Plane
};
void register_device(const Device &d);
#define T154_DEVICE(NAME, ID, W, H, INIT, DRAW, MOUSE, BRIGHT) \
  static struct NAME##_dev { NAME##_dev() { ::t154::scr::register_device({ID, W, H, INIT, DRAW, MOUSE, BRIGHT}); } } NAME##_dev_inst;

// Kontur ND flight plan source (X-Plane sasl.countFMSEntries / getFMSEntryInfo): set by whoever owns the MSFS flight
// plan (requests_CORE_GFX.md GFX-2); entry i 0-based, false = no position. Not set = approach points only.
struct NdFms { int (*count)(); bool (*entry)(int i, double *lat, double *lon, const char **name); };
void set_nd_fms(const NdFms *f);

// common helpers
inline double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
double now();                              // run time s (blinkers)
int frame_no();                            // drawn frames of the current gauge

}  // namespace scr
}  // namespace t154
