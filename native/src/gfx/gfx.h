#pragma once
#include <cstdint>
#include "../core/t154.h"

struct NVGcontext;

namespace t154 {
namespace g {

struct Col { float r, g, b, a; };
static const Col WHITE = {1, 1, 1, 1}, BLACK = {0, 0, 0, 1};
inline Col rgba(float r, float g, float b, float a = 1) { return Col{r, g, b, a}; }

enum Root { XP = 0, CM = 1, ASSETS = 2 };
int image(const char *rel, Root root = CM);
int image_part(int img, float x, float y, float w, float h);
bool tex_size(int img, int &w, int &h);
int font(const char *rel, Root root = CM);

void begin(NVGcontext *vg, int slot, int devW, int devH, float logW, float logH);
void end();
void forget_slot(int slot);
NVGcontext *vg();
static const int SWR_SLOT = 2;
static const unsigned long long kSwrCtx = 0x5357525F54313534ull;
int slot();
int images_loading();

void save();
void restore();
void translate(float x, float y);
void rotate(float deg);
void scale(float sx, float sy);
void clip(float x, float y, float w, float h);
void unclip();
void component(float x, float y, float w, float h, float cw, float ch);

void rect(float x, float y, float w, float h, Col c);
void frame(float x, float y, float w, float h, Col c, float lw = 1);
void line(float x1, float y1, float x2, float y2, Col c, float lw = 1);
void polyline(const float *xy, int n, Col c, float lw = 1, bool closed = false);
void poly(const float *xy, int n, Col c);
void tri(float x1, float y1, float x2, float y2, float x3, float y3, Col c);
void circle(float x, float y, float r, bool filled, Col c, float lw = 1);
void arc(float x, float y, float r0, float r1, float a0, float sweep, Col c);
void arc_line(float x, float y, float r, float a0, float sweep, Col c, float lw = 1);

void tex(int img, float x, float y, float w, float h, Col c = WHITE);
void tex_part(int img, float x, float y, float w, float h, float tx, float ty, float tw, float th, Col c = WHITE);
void tex_rot(int img, float deg, float x, float y, float w, float h, Col c = WHITE);
void tex_rot_c(int img, float deg, float cx, float cy, float x, float y, float w, float h, Col c = WHITE);
void tex_rot_part(int img, float deg, float x, float y, float w, float h, float tx, float ty, float tw, float th, Col c = WHITE);

enum Align { LEFT = 1, CENTER = 2, RIGHT = 3 };
void text(int font, float x, float y, const char *s, float size, Col c, int align = LEFT, bool bold = false, bool italic = false);
void textf(int font, float x, float y, float size, Col c, int align, const char *fmt, ...);
float text_w(int font, const char *s, float size, bool bold = false);

int bfont(const char *rel, Root root = CM);
void btext(int bf, float x, float y, const char *s, Col c = WHITE, int align = 0);
float btext_w(int bf, const char *s);

struct Ref {
  int id = -1, ds = -1, idx = -1;
  const char *simname = nullptr;
  void bind(const char *name);
  double v() const;
  const char *s() const;
  void set(double x) const;
  explicit operator bool() const { return id >= 0 || ds >= 0 || simname; }
};
inline Ref R(const char *name) { Ref r; r.bind(name); return r; }

}
}
