#pragma once
#include <cstdint>
#include <cstring>

namespace t154 {
namespace crewav {

constexpr int SEATS = 4;
constexpr int DW = 64, DH = 64;
constexpr int LOOKS = 4;
constexpr int AX = 2048, AY = 0, CELL = 256, TAG_Y = 256, TAG_H = 64;

struct Seat {
  bool on = false;
  bool tag = false;
  int look = 0, skin = 0, hair = 0;
  uint8_t tag_rgb[3] = {40, 168, 237};
  char name[24] = {0};
  uint8_t pal[15][3] = {};
  uint8_t px[DW * DH] = {};
  float yaw = 0, pitch = 0;
};

inline Seat g_seat[SEATS];
inline uint32_t g_gen = 1;

inline const uint8_t kDefaultPal[15][3] = {{255, 255, 255}, {190, 196, 204}, {96, 102, 112}, {20, 22, 26}, {214, 40, 40},
                                           {245, 128, 32},  {250, 206, 40},  {60, 170, 70},  {24, 96, 52}, {90, 170, 235},
                                           {30, 80, 200},   {20, 32, 80},    {130, 60, 170}, {240, 120, 170}, {120, 76, 40}};

inline void base_rgb(int look, int x, int y, uint8_t out[3]) {
  bool sweater = look == 0 || look == 1;
  int lx = x % 32;
  if (y >= 57) { out[0] = 22; out[1] = 22; out[2] = 24; return; }
  if (y >= 31) { out[0] = 38; out[1] = 42; out[2] = 52; return; }
  if (sweater) {
    bool collar = x < 32 && y >= 3 && y <= 7 && lx >= 12 && lx <= 19 && (y - 3) >= (lx < 16 ? 15 - lx : lx - 16) - 1;
    if (collar) { out[0] = 236; out[1] = 238; out[2] = 242; return; }
    out[0] = 34; out[1] = 52; out[2] = 92; return;
  }
  bool tie = x < 32 && y >= 4 && y <= 22 && lx >= 15 && lx <= 16;
  if (tie) { out[0] = 28; out[1] = 34; out[2] = 70; return; }
  out[0] = 214; out[1] = 228; out[2] = 244;
}

}
}
