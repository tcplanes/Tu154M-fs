// Tu-154M native GFX: MSFS MapView feeds (06/12 user: "native FS2024 weather radar into our WXR" + "terrain radar in
// the MFD"). One map view per use, owned by the PANEL gauge context, drawn as a NanoVG image under our own symbology.
// Only the sim build has the MapView API (MSFS 2024 full set, MSFS 2020 the base set: no tilt / stab / V2 / clear
// colour); the desk twin and the smoke host get 0 = "no picture" and the screens keep their old drawing.
#pragma once
#include "gfx.h"

namespace t154 {
namespace mapview {

// weather radar, HORIZONTAL mode: aircraft at the bottom centre of a 2:1 texture, radius = texture height
struct WxCfg {
  double range_nm = 40;   // display range (rain is rendered out to 250 km at most)
  double tilt_deg = 0;    // antenna tilt, + up
  double gain = 1;        // 1 = calibrated; > 1 lowers the rain-rate thresholds
  bool stab = true;       // pitch / bank stabilisation
  float cone_deg = 120;   // scan sector
};
// terrain, 2D ALTITUDE mode relative to the aircraft (EGPWS colours), north up, aircraft at the centre of a square
// texture, radius = half the texture width
struct TerrCfg {
  double range_nm = 40;
};

int wxr(const WxCfg &c);      // NanoVG image id of the radar picture this frame, 0 = none
int terr(const TerrCfg &c);   // same for the terrain picture
void end_frame(int slot, NVGcontext *vg);     // hides the views no screen asked for this frame (they cost GPU while visible)
void kill_slot(int slot, NVGcontext *vg);     // the gauge context is going away: delete its views

// draw image `id` centred on (cx, cy), w x h panel units, rotated clockwise by rot_deg about the centre
void draw(int id, float cx, float cy, float w, float h, float rot_deg, g::Col c = g::WHITE);

}  // namespace mapview
}  // namespace t154
