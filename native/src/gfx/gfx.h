// Tu-154M native GFX stream: SASL-like 2D drawing on the MSFS NanoVG (src/gfx). Every xp154 SASL draw() is ported
// against this header. Coordinates as SASL: units of the current target (panel px for TU154_PANEL, device px inside a
// device rect), y UP, angles in degrees, positive = clockwise for rotations of textures / the transform.
// Colours: r, g, b, a 0..1. Textures: tint multiplies (SASL), alpha 1 default.
#pragma once
#include <cstdint>
#include "../core/t154.h"

struct NVGcontext;

namespace t154 {
namespace g {

struct Col { float r, g, b, a; };
static const Col WHITE = {1, 1, 1, 1}, BLACK = {0, 0, 0, 1};
inline Col rgba(float r, float g, float b, float a = 1) { return Col{r, g, b, a}; }

// ---- resources (lazy: load on the first draw that uses them, a few per frame; 0 = none) ----------------------------
enum Root { XP = 0, CM = 1, ASSETS = 2 };   // xp154 aircraft dir, SASL "Custom Module" dir, package assets dir
int image(const char *rel, Root root = CM);
int image_part(int img, float x, float y, float w, float h);   // SASL loadImage(file, x, y, w, h) (y up from bottom)
bool tex_size(int img, int &w, int &h);    // false until loaded
int font(const char *rel, Root root = CM);

// ---- frame ---------------------------------------------------------------------------------------------------------
// begin a frame on context slot `slot` (gauge 0/1); device w,h = framebuffer; logical w,h = SASL units (y up)
void begin(NVGcontext *vg, int slot, int devW, int devH, float logW, float logH);
void end();
void forget_slot(int slot);                // drop every NanoVG image / font id of that context (before deleting it)
NVGcontext *vg();
int images_loading();                      // loads deferred this frame (0 = everything resident)

// ---- state ---------------------------------------------------------------------------------------------------------
void save();
void restore();
void translate(float x, float y);
void rotate(float deg);                    // clockwise
void scale(float sx, float sy);
void clip(float x, float y, float w, float h);   // replaces the clip (SASL setClipArea), in current units
void unclip();
// map a rect of `w x h` units at (x, y) to a component of `cw x ch` own units (SASL component position/size)
void component(float x, float y, float w, float h, float cw, float ch);

// ---- primitives ----------------------------------------------------------------------------------------------------
void rect(float x, float y, float w, float h, Col c);
void frame(float x, float y, float w, float h, Col c, float lw = 1);
void line(float x1, float y1, float x2, float y2, Col c, float lw = 1);
void polyline(const float *xy, int n, Col c, float lw = 1, bool closed = false);
void poly(const float *xy, int n, Col c);   // filled
void tri(float x1, float y1, float x2, float y2, float x3, float y3, Col c);
void circle(float x, float y, float r, bool filled, Col c, float lw = 1);
void arc(float x, float y, float r0, float r1, float a0, float sweep, Col c);   // SASL drawArc: deg from +x, CCW
void arc_line(float x, float y, float r, float a0, float sweep, Col c, float lw = 1);

// ---- textures ------------------------------------------------------------------------------------------------------
void tex(int img, float x, float y, float w, float h, Col c = WHITE);
void tex_part(int img, float x, float y, float w, float h, float tx, float ty, float tw, float th, Col c = WHITE);
void tex_rot(int img, float deg, float x, float y, float w, float h, Col c = WHITE);              // about the rect centre
void tex_rot_c(int img, float deg, float cx, float cy, float x, float y, float w, float h, Col c = WHITE);   // about cx,cy
void tex_rot_part(int img, float deg, float x, float y, float w, float h, float tx, float ty, float tw, float th, Col c = WHITE);

// ---- text ----------------------------------------------------------------------------------------------------------
enum Align { LEFT = 1, CENTER = 2, RIGHT = 3 };   // SASL TEXT_ALIGN_*; y = baseline
void text(int font, float x, float y, const char *s, float size, Col c, int align = LEFT, bool bold = false, bool italic = false);
void textf(int font, float x, float y, float size, Col c, int align, const char *fmt, ...);
float text_w(int font, const char *s, float size, bool bold = false);

// ---- old-style bitmap fonts (AngelCode BMFont text .fnt, SASL loadBitmapFont / drawBitmapText) -----------------------
// origin = x at the left (by align), y = bottom of the line box (base - yoffset - h as the Lua build)
int bfont(const char *rel, Root root = CM);
void btext(int bf, float x, float y, const char *s, Col c = WHITE, int align = 0);   // align 0 left, CENTER, RIGHT
float btext_w(int bf, const char *s);

// ---- data access for screens (bound once; read per frame, no string lookups) ----------------------------------------
// custom datarefs (tu154b2/custom/..., sim/custom/...) -> state id; X-Plane sim/... -> t154::sim(); strings -> DS.
struct Ref {
  int id = -1, ds = -1, idx = -1;
  const char *simname = nullptr;
  void bind(const char *name);
  double v() const;
  const char *s() const;                   // string datarefs ("" otherwise)
  void set(double x) const;
  explicit operator bool() const { return id >= 0 || ds >= 0 || simname; }
};
inline Ref R(const char *name) { Ref r; r.bind(name); return r; }

}  // namespace g
}  // namespace t154
