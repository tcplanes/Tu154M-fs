// Tu-154M native GFX: radio frequency / distance readouts.
//  panel (main_panel/radio/radio.lua, position 0,0 size 2048): radio_display VHF1/VHF2 inside vhf {13,658} / {13,556}
//  (radio_display {35,20}), DME distance radio_display {1700,1400} / {1700,1300} (fmt_dist, colour 1,0.3,0.2).
//  devices: ils_display_l/r (ils_freq_text, digital7_space.fnt), dme_display_l/r (dme_dist_text, digital7.ttf cells),
//  vhf2_display (vhf2_freq_text). Day/night brightness from the sun pitch as the Lua build.
#include "screens.h"
#include "../sys/inst/inst_display.h"
#include <cmath>
#include <cstdio>
#include <cstring>
namespace t154 { namespace misc { namespace radio_msfs { double com_name_unit(int unit, double real_khz); double com_real(double name_khz); void com_tuned(int unit, double name_khz); } } }

namespace t154 {
namespace scr_radio {

static int digital7, nav_font;
static g::Ref sun_pitch, nav_hz[2], dme_nm[2], mile_km[2], sd67[2], bus36, bus115, dme_bright[2], lamp_mile[2], lamp_km[2],
    vhf2_hz, vhf2_on, bus27r, vhf2_fast;

static void init() {
  digital7 = g::font("t154_seg7.ttf");
  nav_font = g::bfont("digital7_space.fnt");
  sun_pitch.bind("sim/graphics/scenery/sun_pitch_degrees");
  nav_hz[0].bind("sim/cockpit2/radios/actuators/nav1_frequency_hz");
  nav_hz[1].bind("sim/cockpit2/radios/actuators/nav2_frequency_hz");
  dme_nm[0].bind("sim/cockpit2/radios/indicators/nav1_dme_distance_nm");
  dme_nm[1].bind("sim/cockpit2/radios/indicators/nav2_dme_distance_nm");
  mile_km[0].bind("tu154b2/custom/switchers/nav_1_mile_km");
  mile_km[1].bind("tu154b2/custom/switchers/nav_2_mile_km");
  sd67[0].bind("tu154b2/custom/switchers/ovhd/sd75_1_on");
  sd67[1].bind("tu154b2/custom/switchers/ovhd/sd75_2_on");
  bus36.bind("tu154b2/custom/elec/bus36_volt_pts250_2");
  bus115.bind("tu154b2/custom/elec/bus115_1_volt");
  dme_bright[0].bind("tu154b2/custom/lights/dme_bright_l");
  dme_bright[1].bind("tu154b2/custom/lights/dme_bright_r");
  lamp_mile[0].bind("tu154b2/custom/lights/small/dme_mile_left");
  lamp_km[0].bind("tu154b2/custom/lights/small/dme_km_left");
  lamp_mile[1].bind("tu154b2/custom/lights/small/dme_mile_right");
  lamp_km[1].bind("tu154b2/custom/lights/small/dme_km_right");
  vhf2_hz.bind("sim/cockpit2/radios/actuators/com2_frequency_hz_833");
  vhf2_on.bind("tu154b2/custom/switchers/ovhd/vhf_2_on");
  bus27r.bind("tu154b2/custom/elec/bus27_volt_right");
  vhf2_fast.bind("sim/custom/radios/vhf2_100mode");
}
static bool inited;
static void ensure() { if (!inited) { inited = true; init(); } }

// ---- shared --------------------------------------------------------------------------------------------------------
[[maybe_unused]] static float day_night(float night, float day) {
  double p = sun_pitch.v();
  if (p <= -6) return night;
  if (p >= 15) return day;
  return (float)(night + (p + 6) / 21 * (day - night));
}
static float unlit_k(bool powered, double level, double powered_night) {
  double t = scr::clampd((sun_pitch.v() + 6) / 16, 0, 1);
  t = t * t * (3 - 2 * t);
  if (powered && powered_night > t) t = powered_night;
  return (float)(level * t);
}
static bool sd_power(int i) { return sd67[i].v() == 1 && bus36.v() > 30 && bus115.v() > 100; }

// radio_display.lua: 7 chars at fixed x, digital7 65 (4th 66), bold italic, y 0
static void radio_display(float x, float y, const char *s, g::Col c) {
  static const float X[7] = {0, 62, 124, 165, 188, 246, 304};
  char ch[2] = {0, 0};
  for (int i = 0; i < 7 && s[i]; i++) {
    ch[0] = s[i];
    g::text(digital7, x + X[i], y, ch, i == 3 ? 66.f : 65.f, c, g::LEFT, true, true);
  }
}

// ---- panel ---------------------------------------------------------------------------------------------------------
static void panel_init() { ensure(); }
static void panel_draw() {
  // vhf {13,658,420,93} / {13,556,420,93}, size 420 x 90 -> radio_display {35,20}
  static const float VY[2] = {658, 556};
  for (int i = 0; i < 2; i++) {
    const inst::VhfDisplay &v = inst::vhf_display(i);
    if (!v.power) continue;
    g::save(); g::component(13, VY[i], 420, 93, 420, 90);
    radio_display(35, 20, v.freq_show, g::rgba(0.2f, 1, 0.2f));
    g::restore();
  }
  // DME distance (radio.lua fmt_dist), visible always
  static const float DY[2] = {1400, 1300};
  char b[16];
  for (int i = 0; i < 2; i++) {
    double d = dme_nm[i].v();
    if (d <= 0) strcpy(b, "---.-"); else snprintf(b, sizeof b, "%.1f", d);
    radio_display(1700, DY[i], b, g::rgba(1, 0.3f, 0.2f));
  }
}
T154_SCREEN(radio, scr::PANEL, 140, panel_init, panel_draw)

// ---- ILS frequency devices (484 x 130) -----------------------------------------------------------------------------
static void ils_draw(int i) {
  ensure();
  g::rect(0, 0, 484, 130, g::BLACK);
  bool pw = sd_power(i);
  const float RES = 2, SCALE = 59.f / 62 * RES, FIELD_ADV = 6 * 44 + 3, GLYPH_H = 37;
  g::save();
  g::translate(129 * RES - FIELD_ADV * SCALE / 2, 33 * RES - GLYPH_H * SCALE / 2);
  g::scale(SCALE, SCALE);
  const g::Col D = g::rgba(0.99f, 0.24f, 0.09f);
  float k = unlit_k(pw, 0.33, 0.5);
  if (k > 0.02f) g::btext(nav_font, 0, 0, "888.888", g::rgba(D.r * k, D.g * k, D.b * k));
  if (pw) {
    long hz = (long)std::floor(nav_hz[i].v() + 0.5);
    long mhz = (long)std::floor(hz / 100.0);
    char b[24];
    snprintf(b, sizeof b, "%3ld.%03ld", mhz, (hz - mhz * 100) * 10);
    g::btext(nav_font, 0, 0, b, D);
  }
  g::restore();
}
static void ils_l() { ils_draw(0); }
static void ils_r() { ils_draw(1); }
// MSFS: these screens show through emissive only and L:T154_SCREEN_EMI already dims them at night (0.45);
// the X-Plane LIT night factor (0.2) on top left ~9 % (03/12: DME-VOR frequency invisible, UKF-2 too dim).
static float bright_ils() { return 1.0f; }
T154_DEVICE(ils_l, "tu154b2/ils_display_l", 484, 130, nullptr, ils_l, nullptr, bright_ils)
T154_DEVICE(ils_r, "tu154b2/ils_display_r", 484, 130, nullptr, ils_r, nullptr, bright_ils)

// ---- DME distance devices (430 x 140) ------------------------------------------------------------------------------
namespace dme {
const float RES = 2, FS = 67 * RES, CX = 100 * RES, CY = 35 * RES, GAP = 21 * RES, PEXTRA = 8 * RES, px = FS / 2048;
const float INK_W = 782 * px, ADV_R = 123 * px, INK_H = 1434 * px, BASE = CY - INK_H / 2;
const float PITCH = INK_W + GAP, FIELD_W = 3 * PITCH + PEXTRA + INK_W;
const float L1 = CX - FIELD_W / 2, L[6] = {0, L1, L1 + PITCH, L1 + 2 * PITCH, 0, L1 + 3 * PITCH + PEXTRA};
const float POINT_X = (L[3] + INK_W + L[5]) / 2;
static const int ADV[10] = {1028, 376, 1028, 931, 1028, 1028, 1028, 931, 1028, 1028};
static void chr(int i, char c, g::Col col) {
  char s[2] = {c, 0};
  if (c == ' ') return;
  if (c == '.') g::text(digital7, POINT_X, BASE, s, FS, col, g::CENTER, true, true);
  else if (c == '-') g::text(digital7, L[i] + INK_W / 2, BASE, s, FS, col, g::CENTER, true, true);
  else {
    float adv = (c >= '0' && c <= '9' ? ADV[c - '0'] : 1028) * px;
    g::text(digital7, L[i] + INK_W + ADV_R - adv, BASE, s, FS, col, g::LEFT, true, true);
  }
}
}  // namespace dme

static void dme_draw(int i) {
  ensure();
  g::rect(0, 0, 430, 140, g::BLACK);
  bool pw = sd_power(i);
  int mode = (int)mile_km[i].v();
  lamp_mile[i].set(pw && mode == 0 ? 1 : 0);   // dme_display.lua powered_1/2 side effect (Lua build: draw time)
  lamp_km[i].set(pw && mode == 1 ? 1 : 0);
  const g::Col D = g::rgba(0.89f, 0.23f, 0.17f);
  float k = unlit_k(pw, 0.33, 0.25);
  if (k > 0.02f) {
    const char *gh = "888.8";
    for (int c = 0; c < 5; c++) dme::chr(c + 1, gh[c], g::rgba(D.r * k, D.g * k, D.b * k));
  }
  if (!pw) return;
  double d = dme_nm[i].v();
  if (mode == 1) d *= 1.852;
  double b = scr::clampd(dme_bright[i].v(), 0, 1), kk = 0.5 + 0.5 * b;
  g::Col lit = g::rgba((float)(D.r * kk), (float)(D.g * kk), (float)(D.b * kk));
  double shown = std::floor((d + 0.03) * 10) / 10;
  char s[16];
  if (shown <= 0) strcpy(s, "---.-");
  else snprintf(s, sizeof s, "%5.1f", shown > 999.9 ? 999.9 : shown);
  for (int c = 0; c < 5 && s[c]; c++) dme::chr(c + 1, s[c], lit);
}
static void dme_l() { dme_draw(0); }
static void dme_r() { dme_draw(1); }
T154_DEVICE(dme_l, "tu154b2/dme_display_l", 430, 140, nullptr, dme_l, nullptr, bright_ils)
T154_DEVICE(dme_r, "tu154b2/dme_display_r", 430, 140, nullptr, dme_r, nullptr, bright_ils)

// ---- VHF2 device (440 x 130) ---------------------------------------------------------------------------------------
static void vhf2_chars(const char *s, g::Col c) {
  static const float X[7] = {30.0f, 89.0f, 148.0f, 197.0f, 218.8f, 287.8f, 356.8f};
  char ch[2] = {0, 0};
  for (int i = 0; i < 7 && s[i]; i++) {
    if (s[i] == ' ') continue;
    ch[0] = s[i];
    g::text(digital7, X[i], 24, ch, 80, c, g::LEFT, true, true);
  }
}
static void vhf2_draw() {
  ensure();
  bool pw = vhf2_on.v() == 1 && bus27r.v() > 13;
  float k = unlit_k(pw, 0.60, 0.5);
  if (k > 0.02f) vhf2_chars("888.888", g::rgba(0.14f * k, 0.14f * k, 0.14f * k));
  if (!pw) return;
  char s[24];
  // 05/12 user: "121.508 and weird increments": MSFS holds the REAL 8.33 frequency (121.51 = 121.50833) - show the channel name
  snprintf(s, sizeof s, "%.3f", t154::misc::radio_msfs::com_name_unit(1, vhf2_hz.v()) / 1000);
  size_t n = strlen(s);
  while (n < 7) s[n++] = ' ';
  s[n] = 0;
  vhf2_chars(s, g::rgba(0.2f, 1, 0.2f));
}
static float bright_vhf2() { return 1.0f; }
T154_DEVICE(vhf2, "tu154b2/vhf2_display", 440, 130, nullptr, vhf2_draw, nullptr, bright_vhf2)

}  // namespace scr_radio
}  // namespace t154
