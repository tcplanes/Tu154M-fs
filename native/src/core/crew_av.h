// Tu-154M shared cockpit avatars (04/12) - the seam between the session (bridge/share_link.cpp, writer) and the panel
// texture painter (src/gfx/scr_crew.cpp, reader). Header only: one copy of the data for the whole exe (C++17 inline).
//
// Seats = the four cockpit stations the figures sit in (tools/port_avatars.js builds one own figure per seat):
//   0 captain (left), 1 first officer (right), 2 navigator (centre, behind), 3 flight engineer (right side, facing the panel).
// Design = the X-Plane shared cockpit format (tsd1): 64 x 64 palette indices, columns 0..31 the front, 32..63 the back as
// seen from behind, rows from 3 rows above the collar down to the shoes; 0 = not painted, 1..15 = the design's palette.
// The painter draws each seat's clothing into the free TU154_PANEL area (2048..3072, 0..512 px, y down): per seat a
// 256 x 256 cell (4 px per design pixel) with the look's base colours where nothing is painted, and a 256 x 64 name tag.
#pragma once
#include <cstdint>
#include <cstring>

namespace t154 {
namespace crewav {

constexpr int SEATS = 4;
constexpr int DW = 64, DH = 64;          // design pixels (front 0..31 | back 32..63)
constexpr int LOOKS = 4;                 // 0 moustache+sweater, 1 beard+sweater, 2 moustache+shirt, 3 beard+shirt
// texture atlas (TU154_PANEL px, y down)
constexpr int AX = 2048, AY = 0, CELL = 256, TAG_Y = 256, TAG_H = 64;

struct Seat {
  bool on = false;                       // a figure sits here
  bool tag = false;                      // draw the name tag
  int look = 0, skin = 0, hair = 0;
  uint8_t tag_rgb[3] = {40, 168, 237};
  char name[24] = {0};
  uint8_t pal[15][3] = {};
  uint8_t px[DW * DH] = {};
  float yaw = 0, pitch = 0;              // head, degrees (+yaw = to the figure's left, +pitch = up)
};

inline Seat g_seat[SEATS];
inline uint32_t g_gen = 1;               // bumped by the writer on every change the painter must see

inline const uint8_t kDefaultPal[15][3] = {{255, 255, 255}, {190, 196, 204}, {96, 102, 112}, {20, 22, 26}, {214, 40, 40},
                                           {245, 128, 32},  {250, 206, 40},  {60, 170, 70},  {24, 96, 52}, {90, 170, 235},
                                           {30, 80, 200},   {20, 32, 80},    {130, 60, 170}, {240, 120, 170}, {120, 76, 40}};

// base clothing colour of design pixel (x, y) when it is not painted (rows: 0..2 above the collar = transparent/skin,
// 3..30 upper body, 31..56 trousers, 57..63 shoes). Same rows on the front and the back.
inline void base_rgb(int look, int x, int y, uint8_t out[3]) {
  bool sweater = look == 0 || look == 1;
  int lx = x % 32;
  if (y >= 57) { out[0] = 22; out[1] = 22; out[2] = 24; return; }                       // shoes
  if (y >= 31) { out[0] = 38; out[1] = 42; out[2] = 52; return; }                       // trousers
  if (sweater) {
    bool collar = x < 32 && y >= 3 && y <= 7 && lx >= 12 && lx <= 19 && (y - 3) >= (lx < 16 ? 15 - lx : lx - 16) - 1;
    if (collar) { out[0] = 236; out[1] = 238; out[2] = 242; return; }                  // shirt in the V neck
    out[0] = 34; out[1] = 52; out[2] = 92; return;                                      // navy sweater
  }
  bool tie = x < 32 && y >= 4 && y <= 22 && lx >= 15 && lx <= 16;
  if (tie) { out[0] = 28; out[1] = 34; out[2] = 70; return; }
  out[0] = 214; out[1] = 228; out[2] = 244;                                              // light blue shirt
}

}  // namespace crewav
}  // namespace t154
