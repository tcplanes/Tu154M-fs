#pragma once
#include "gfx.h"

namespace t154 {
namespace mapview {

struct WxCfg {
  double range_nm = 40;
  double tilt_deg = 0;
  double gain = 1;
  bool stab = true;
  float cone_deg = 120;
  bool v2 = true;
  int palette = 0;
};
struct TerrCfg {
  double range_nm = 40;
  double acf_ft = 0;
};

int wxr(const WxCfg &c);
int terr(const TerrCfg &c);
int visible_count();
void end_frame(int slot, NVGcontext *vg);
void kill_slot(int slot, NVGcontext *vg);

void draw(int id, float cx, float cy, float w, float h, float rot_deg, g::Col c = g::WHITE);
void draw_wedge(int id, float cx, float cy, float w, float h, float px, float py, float r, float a0, float sweep, g::Col c);
void dot_mask(float x, float y, float w, float h, float pitch = 4, float alpha = 0.88f);

}
}
