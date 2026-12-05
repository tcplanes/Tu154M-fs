// Tu-154M native, AVX -> GFX: UNS-1 CDU screen model (uns_draw.lua V_new / V_put) - a 24 x 11 character grid plus
// vector lines and a few special drawings. Built by the UNS system every frame (build_cdu_view), drawn by GFX.
// Self-contained (no UNS state macros): included by uns.h and by avx_screens.h. Contract: native/status/AVX.md.
#pragma once
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdint>

namespace t154 {
namespace avx {
namespace uns {

template <int N> struct Str {
  char s[N];
  Str() { s[0] = 0; }
  Str(const char *x) { set(x); }
  void set(const char *x) {
    int i = 0;
    if (x) for (; x[i] && i < N - 1; i++) s[i] = x[i];
    s[i] = 0;
  }
  Str &operator=(const char *x) { set(x); return *this; }
  template <int M> Str &operator=(const Str<M> &o) { set(o.s); return *this; }
  bool operator==(const char *x) const { return std::strcmp(s, x ? x : "") == 0; }
  bool operator!=(const char *x) const { return !(*this == x); }
  template <int M> bool operator==(const Str<M> &o) const { return std::strcmp(s, o.s) == 0; }
  template <int M> bool operator!=(const Str<M> &o) const { return std::strcmp(s, o.s) != 0; }
  bool empty() const { return !s[0]; }
  int len() const { return (int)std::strlen(s); }
  const char *c() const { return s; }
  Str &operator+=(const char *x) { int l = len(); if (x) for (int i = 0; x[i] && l < N - 1; i++) s[l++] = x[i]; s[l] = 0; return *this; }
  void fmt(const char *f, ...) {
    va_list a; va_start(a, f); std::vsnprintf(s, N, f, a); va_end(a);
  }
  void cat(const char *x) { int l = len(); int i = 0; for (; x && x[i] && l < N - 1; i++) s[l++] = x[i]; s[l] = 0; }
};
typedef Str<8> S8;
typedef Str<16> S16;
typedef Str<32> S32;
typedef Str<64> S64;

// ---------------------------------------------------------------- CDU view (uns_draw.lua V_new / V_put): GFX draws it
enum Col : uint8_t { C_NONE, C_G, C_C, C_W, C_Y, C_M, C_A, C_R, C_D, C_O, C_GR, C_DIMY, C_LA, C_BR, C_DIMW };   // LA BR GR: SCN 1002 label / frame / unavailable; DIMW: 1002 MSG off phase
struct Cell { char ch = 0; uint8_t col = 0; bool small = false, inv = false; };
struct VLine { float c1, r1, c2, r2, w; uint8_t col; };
// V_fn drawings: VS_HOLD = HOLDING page racetrack picture (sp[0] = 1 left turns), the others see uns_sw*.lua
// VS_XFILL_UNITS: X FILL picture (lab[0] sending unit, lab[1] receiving); VS_SW_BAR: S/W load bar (sp[0] 0..1, sp[1] Col);
// VS_SW_FILL: static test colour fields (sp[0] pattern 3 = 8 colour bars W Y C G M R A LA, 6 = full white field);
// VS_BUS_FAIL: "CDU DATA BUS FAIL" dark red, larger, a quarter down (uns_sw.lua 358)
enum VSpecial { VS_NONE, VS_XFILL_UNITS, VS_SW_BAR, VS_SW_FILL, VS_BUS_FAIL, VS_HOLD };
struct View {
  Cell cells[12][25];         // [row 1..11][col 1..24]
  int ngfx = 0; VLine gfx[48];
  int special = VS_NONE; double sp[8];   // V_fn drawings (kind + parameters)
  S32 title; int n = 1; bool nopage = false, notitle = false; int sub_override = 0; uint8_t title_col = 0; int mbox = 0;
  bool overlay = false; double ov_c0 = 0, ov_r0 = 0, ov_r1 = 0; Cell ov_cells[12][25];
  // whole screen (build_cdu_view): on = powered (else a dark screen), err = scratch / error line below row 11 (yellow),
  // disp_off = 1002 DISPLAY shift in rows (up +), lab = VS_XFILL_UNITS labels; 1002 title: tgap spaces before the page
  // number, pgfmt its format ("%d/%d"), tcol fixed column (0 = centred), tleft text at column 2
  bool on = false; Str<32> err; float disp_off = 0; Str<8> lab[2];
  int tgap = 0; Str<8> pgfmt; int tcol = 0; Str<8> tleft; uint8_t tleft_col = 0;
  void clear();
};
// special glyphs (uns_draw.lua ARR_R ...)
static const char ARR_R = 26, ARR_L = 27, ARR_U = 24, ARR_D = 25, DEG = 31;
void V_put(View &v, int r, int c, const char *s, int col, bool small = false, bool inv = false);
void V_line(View &v, double c1, double r1, double c2, double r2, int col, double w = 2);

}  // namespace uns
}  // namespace avx
}  // namespace t154
