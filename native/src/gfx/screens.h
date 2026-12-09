#pragma once
#include "gfx.h"

namespace t154 {
namespace scr {

enum Gauge { PANEL = 0, EFB = 1 };
struct Screen { const char *name; int gauge; int order; void (*init)(); void (*draw)(); };
void register_screen(const Screen &s);
#define T154_SCREEN(NAME, GAUGE, ORDER, INIT, DRAW) \
  static struct NAME##_scr { NAME##_scr() { ::t154::scr::register_screen({#NAME, GAUGE, ORDER, INIT, DRAW}); } } NAME##_scr_inst;

enum MouseKind { DOWN = 1, DRAG = 2, UP = 3, WHEEL = 4, CURSOR = 5 };
struct Device {
  const char *id;
  float w, h;
  void (*init)();
  void (*draw)();
  void (*mouse)(int kind, float x, float y, float v);
  float (*brightness)();
};
void register_device(const Device &d);
#define T154_DEVICE(NAME, ID, W, H, INIT, DRAW, MOUSE, BRIGHT) \
  static struct NAME##_dev { NAME##_dev() { ::t154::scr::register_device({ID, W, H, INIT, DRAW, MOUSE, BRIGHT}); } } NAME##_dev_inst;

struct NdFms { int (*count)(); bool (*entry)(int i, double *lat, double *lon, const char **name); };
void set_nd_fms(const NdFms *f);

inline double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
double now();
int frame_no();

}
}
