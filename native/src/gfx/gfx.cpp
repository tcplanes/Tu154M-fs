// Tu-154M native GFX: SASL-like drawing layer on the SDK NanoVG (see gfx.h). The NanoVG transform carries the SASL
// state: begin() sets device = logical units with y up, so save/restore/translate/rotate/scale/clip map 1:1 to nvg*.
// Images and fonts are per NanoVG context (one context per gauge), loaded lazily with a per-frame budget.
#include "gfx.h"
#include <MSFS/Render/nanovg.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
namespace t154 { namespace plat { bool flag(const char *name); } }

namespace t154 {
namespace g {

static const int SLOTS = 2;
static const int LOADS_PER_FRAME = 6;   // NanoVG images created per frame (decode cost)
static const int MAX_INFLIGHT = 8;      // image reads outstanding + undecoded buffers held at once (heap)
// Assets: path below html_ui/Pages/VCockpit/Instruments/TU154M/SASL/. The bytes come from t154::read_file (async
// fsIO in the wasm, no synchronous file I/O: STREAMS.md); the NanoVG image / font is created from memory once they
// are there, per context slot. Nothing is drawn for an asset until then. Reads start on first draw, never at init.
enum { A_NONE = 0, A_READING, A_READY, A_FAILED };
struct Img { std::string path; int parent = 0; float px = 0, py = 0, pw = 0, ph = 0; int nv[SLOTS] = {0, 0}; int w = 0, h = 0;
             bool failed[SLOTS] = {false, false}; int st = A_NONE; std::vector<unsigned char> data; };
struct Fnt { std::string path; int nv[SLOTS] = {-1, -1}; float em = 1; bool failed[SLOTS] = {false, false}; int st = A_NONE;
             std::vector<unsigned char> data; };
static std::vector<Img> &imgs() { static std::vector<Img> v(1); return v; }
static std::vector<Fnt> &fnts() { static std::vector<Fnt> v(1); return v; }
static NVGcontext *gVg = nullptr;
static int gSlot = 0, gLoads = 0, gDeferred = 0, gInflight = 0;

static std::string full(const char *rel, Root root) {
  if (root == XP) return std::string("xp/Aircraft/tu154m/") + rel;
  if (root == CM) return std::string("xp/Aircraft/tu154m/plugins/sasl/data/modules/Custom Module/") + rel;
  return std::string("assets/") + rel;
}

// ---- images ----------------------------------------------------------------------------------------------------------
int image(const char *rel, Root root) {
  std::string p = full(rel, root);
  auto &v = imgs();
  for (size_t i = 1; i < v.size(); i++) if (!v[i].parent && v[i].path == p) return (int)i;
  Img m; m.path = p;
  v.push_back(std::move(m));
  return (int)v.size() - 1;
}
int image_part(int img, float x, float y, float w, float h) {
  auto &v = imgs();
  if (img <= 0 || img >= (int)v.size()) return 0;
  if (v[img].parent) { x += v[img].px; y += v[img].py; img = v[img].parent; }
  Img m; m.parent = img; m.px = x; m.py = y; m.pw = w; m.ph = h; m.w = (int)w; m.h = (int)h;
  v.push_back(std::move(m));
  return (int)v.size() - 1;
}
static void img_done(const char *, const char *data, size_t len, void *ud) {
  int i = (int)(intptr_t)ud;
  auto &v = imgs();
  if (i <= 0 || i >= (int)v.size() || v[i].st != A_READING) return;
  Img &m = v[i];
  if (!data || !len) { m.st = A_FAILED; if (gInflight > 0) gInflight--; log("gfx: image missing %s", m.path.c_str()); return; }
  m.data.assign((const unsigned char *)data, (const unsigned char *)data + len);   // still counted in gInflight
  m.st = A_READY;
}
// resident NanoVG image of `img` for the current context; 0 = not (yet) available
static int nvimg(int img, int &w, int &h) {
  auto &v = imgs();
  if (img <= 0 || img >= (int)v.size() || !gVg) return 0;
  if (v[img].nv[gSlot]) { w = v[img].w; h = v[img].h; return v[img].nv[gSlot]; }
  if (v[img].failed[gSlot]) return 0;
  if (v[img].st == A_FAILED) { v[img].failed[gSlot] = true; return 0; }
  if (v[img].st == A_NONE) {
    if (gInflight >= MAX_INFLIGHT) { gDeferred++; return 0; }
    v[img].st = A_READING; gInflight++;
    std::string p = v[img].path;   // the desk calls back at once
    read_file(p.c_str(), img_done, (void *)(intptr_t)img);
  }
  Img &m = v[img];
  if (m.st != A_READY) { gDeferred++; return 0; }
  if (gLoads >= LOADS_PER_FRAME) { gDeferred++; return 0; }
  gLoads++;
  int id = nvgCreateImageMem(gVg, 0, m.data.data(), (int)m.data.size());
  std::vector<unsigned char>().swap(m.data);   // the other context re-reads it if it ever needs it
  m.st = A_NONE;
  if (gInflight > 0) gInflight--;
  if (!id) { m.failed[gSlot] = true; log("gfx: image undecodable %s", m.path.c_str()); return 0; }
  nvgImageSize(gVg, id, &m.w, &m.h);
  m.nv[gSlot] = id;
  t154::log("gfx: tex slot %d id %d %dx%d %s", gSlot, id, m.w, m.h, m.path.c_str()); t154::crumb("tex slot%d id%d %dx%d", gSlot, id, m.w, m.h);
  w = m.w; h = m.h;
  return id;
}
bool tex_size(int img, int &w, int &h) {
  auto &v = imgs();
  if (img <= 0 || img >= (int)v.size()) return false;
  if (v[img].parent) { w = (int)v[img].pw; h = (int)v[img].ph; return true; }
  if (!v[img].w) { int a, b; if (!nvimg(img, a, b)) return false; }
  w = v[img].w; h = v[img].h;
  return true;
}

// ---- TTF fonts -------------------------------------------------------------------------------------------------------
// TTF vertical metrics: SASL size = em size; NanoVG size = ascender - descender height (fontstash pixel height scale)
static float em_scale(const unsigned char *d, size_t len) {
  auto u16 = [&](size_t o) -> int { return o + 2 <= len ? (d[o] << 8) | d[o + 1] : 0; };
  auto u32 = [&](size_t o) -> long { return o + 4 <= len ? ((long)d[o] << 24) | (d[o + 1] << 16) | (d[o + 2] << 8) | d[o + 3] : 0; };
  if (len < 12) return 1;
  int n = u16(4);
  long head = 0, hhea = 0;
  for (int i = 0; i < n; i++) {
    size_t e = 12 + (size_t)i * 16;
    if (e + 16 > len) break;
    if (!memcmp(d + e, "head", 4)) head = u32(e + 8); else if (!memcmp(d + e, "hhea", 4)) hhea = u32(e + 8);
  }
  int upem = head ? u16(head + 18) : 0;
  int asc = hhea ? (int16_t)u16(hhea + 4) : 0, desc = hhea ? (int16_t)u16(hhea + 6) : 0;
  return upem > 0 && asc - desc > 0 ? (float)(asc - desc) / upem : 1;
}
int font(const char *rel, Root root) {
  std::string p = full(rel, root);
  auto &v = fnts();
  for (size_t i = 1; i < v.size(); i++) if (v[i].path == p) return (int)i;
  Fnt m; m.path = p;
  v.push_back(std::move(m));
  return (int)v.size() - 1;
}
static void fnt_done(const char *, const char *data, size_t len, void *ud) {
  int i = (int)(intptr_t)ud;
  auto &v = fnts();
  if (i <= 0 || i >= (int)v.size() || v[i].st != A_READING) return;
  Fnt &m = v[i];
  if (!data || !len) { m.st = A_FAILED; log("gfx: font missing %s", m.path.c_str()); return; }
  m.data.assign((const unsigned char *)data, (const unsigned char *)data + len);
  m.em = em_scale(m.data.data(), m.data.size());
  m.st = A_READY;
}
static int nvfont(int f) {
  auto &v = fnts();
  if (f <= 0 || f >= (int)v.size() || !gVg) return -1;
  if (v[f].nv[gSlot] >= 0) return v[f].nv[gSlot];
  if (v[f].failed[gSlot]) return -1;
  if (v[f].st == A_FAILED) { v[f].failed[gSlot] = true; return -1; }
  if (v[f].st == A_NONE) {
    v[f].st = A_READING;
    std::string p = v[f].path;
    read_file(p.c_str(), fnt_done, (void *)(intptr_t)f);
  }
  Fnt &m = v[f];
  if (m.st != A_READY) { gDeferred++; return -1; }
  // fontstash keeps the buffer it is given: each context gets its own malloc'd copy that is NEVER freed (a few TTFs).
  // freeData must be 0 in MSFS: NanoVG runs in the simulator, freeData = 1 made it free() a block of wasm memory with
  // its own heap -> heap corruption, sim crash on a render / worker thread a few frames later (05/12 tu154m-fs-native).
  unsigned char *copy = (unsigned char *)malloc(m.data.size());
  if (!copy) return -1;
  memcpy(copy, m.data.data(), m.data.size());
  char name[16];
  snprintf(name, sizeof name, "f%d", f);
  int id = nvgCreateFontMem(gVg, name, copy, (int)m.data.size(), 0);
  if (id < 0) { m.failed[gSlot] = true; log("gfx: font undecodable %s", m.path.c_str()); return -1; }
  m.nv[gSlot] = id;
  t154::log("gfx: font slot %d id %d %s", gSlot, id, m.path.c_str()); t154::crumb("font slot%d id%d", gSlot, id);
  return id;
}

// ---- frame -----------------------------------------------------------------------------------------------------------
void begin(NVGcontext *vg, int slot, int devW, int devH, float logW, float logH) {
  gVg = vg; gSlot = slot < 0 || slot >= SLOTS ? 0 : slot; gLoads = 0; gDeferred = 0;
  nvgBeginFrame(vg, (float)devW, (float)devH, 1.0f);
  nvgResetTransform(vg);
  nvgTranslate(vg, 0, (float)devH);
  nvgScale(vg, devW / logW, -devH / logH);
}
void end() { if (gVg) nvgEndFrame(gVg); }
// 02/12 18:05 sim crash in RenderThreadProc after "ready to fly": MSFS killed and re-created the gauge; the new NanoVG
// context drew with image / font ids of the deleted one (their textures already freed). Call before nvgDeleteInternal.
void forget_slot(int slot) {
  if (slot < 0 || slot >= SLOTS) return;
  t154::log("gfx: forget slot %d (context deleted)", slot); t154::crumb("forget slot%d", slot);
  for (auto &m : imgs()) { m.nv[slot] = 0; m.failed[slot] = false; }
  for (auto &m : fnts()) { m.nv[slot] = -1; m.failed[slot] = false; }
  if (gSlot == slot) gVg = nullptr;
}
NVGcontext *vg() { return gVg; }
int images_loading() { return gDeferred; }

void save() { nvgSave(gVg); }
void restore() { nvgRestore(gVg); }
void translate(float x, float y) { nvgTranslate(gVg, x, y); }
void rotate(float deg) { nvgRotate(gVg, -deg * (float)M_PI / 180.f); }
void scale(float sx, float sy) { nvgScale(gVg, sx, sy); }
void clip(float x, float y, float w, float h) {
  if (w < 0) { x += w; w = -w; }
  if (h < 0) { y += h; h = -h; }
  nvgScissor(gVg, x, y, w, h);
}
void unclip() { nvgResetScissor(gVg); }
void component(float x, float y, float w, float h, float cw, float ch) {
  nvgTranslate(gVg, x, y);
  if (cw > 0 && ch > 0 && (cw != w || ch != h)) nvgScale(gVg, w / cw, h / ch);
}

static inline NVGcolor C(Col c) { return nvgRGBAf(c.r, c.g, c.b, c.a); }
void rect(float x, float y, float w, float h, Col c) {
  if (c.a <= 0) return;
  nvgBeginPath(gVg); nvgRect(gVg, x, y, w, h); nvgFillColor(gVg, C(c)); nvgFill(gVg);
}
void frame(float x, float y, float w, float h, Col c, float lw) {
  if (c.a <= 0) return;
  nvgBeginPath(gVg); nvgRect(gVg, x, y, w, h); nvgStrokeWidth(gVg, lw); nvgStrokeColor(gVg, C(c)); nvgStroke(gVg);
}
void line(float x1, float y1, float x2, float y2, Col c, float lw) {
  if (c.a <= 0) return;
  nvgBeginPath(gVg); nvgMoveTo(gVg, x1, y1); nvgLineTo(gVg, x2, y2);
  nvgStrokeWidth(gVg, lw); nvgStrokeColor(gVg, C(c)); nvgStroke(gVg);
}
void polyline(const float *p, int n, Col c, float lw, bool closed) {
  if (c.a <= 0 || n < 2) return;
  nvgBeginPath(gVg); nvgMoveTo(gVg, p[0], p[1]);
  for (int i = 1; i < n; i++) nvgLineTo(gVg, p[2 * i], p[2 * i + 1]);
  if (closed) nvgClosePath(gVg);
  nvgLineJoin(gVg, NVG_BEVEL);   // SASL drawWidePolyLine: segment quads, no miter spikes
  nvgStrokeWidth(gVg, lw); nvgStrokeColor(gVg, C(c)); nvgStroke(gVg);
}
void poly(const float *p, int n, Col c) {
  if (c.a <= 0 || n < 3) return;
  nvgBeginPath(gVg); nvgMoveTo(gVg, p[0], p[1]);
  for (int i = 1; i < n; i++) nvgLineTo(gVg, p[2 * i], p[2 * i + 1]);
  nvgClosePath(gVg); nvgFillColor(gVg, C(c)); nvgFill(gVg);
}
void tri(float x1, float y1, float x2, float y2, float x3, float y3, Col c) { float p[6] = {x1, y1, x2, y2, x3, y3}; poly(p, 3, c); }
void circle(float x, float y, float r, bool filled, Col c, float lw) {
  if (c.a <= 0) return;
  nvgBeginPath(gVg); nvgCircle(gVg, x, y, r);
  if (filled) { nvgFillColor(gVg, C(c)); nvgFill(gVg); }
  else { nvgStrokeWidth(gVg, lw); nvgStrokeColor(gVg, C(c)); nvgStroke(gVg); }
}
void arc(float x, float y, float r0, float r1, float a0, float sweep, Col c) {
  if (c.a <= 0 || sweep == 0) return;
  float s = a0 * (float)M_PI / 180.f, e = (a0 + sweep) * (float)M_PI / 180.f;
  // y-up space: NanoVG NVG_CW = increasing angle = counter-clockwise on the y-up target
  int dir = sweep > 0 ? NVG_CW : NVG_CCW;
  nvgBeginPath(gVg);
  nvgArc(gVg, x, y, r1, s, e, dir);
  if (r0 > 0) nvgArc(gVg, x, y, r0, e, s, dir == NVG_CW ? NVG_CCW : NVG_CW);
  else nvgLineTo(gVg, x, y);
  nvgClosePath(gVg);
  nvgFillColor(gVg, C(c)); nvgFill(gVg);
}
void arc_line(float x, float y, float r, float a0, float sweep, Col c, float lw) {
  if (c.a <= 0 || sweep == 0) return;
  float s = a0 * (float)M_PI / 180.f, e = (a0 + sweep) * (float)M_PI / 180.f;
  nvgBeginPath(gVg);
  nvgArc(gVg, x, y, r, s, e, sweep > 0 ? NVG_CW : NVG_CCW);
  nvgStrokeWidth(gVg, lw); nvgStrokeColor(gVg, C(c)); nvgStroke(gVg);
}

// 05/12 sim-crash bisect: words in \work\native_flags.txt (wasm only)
static bool gflag(const char *n) {
#ifdef _MSFS_WASM
  return ::t154::plat::flag(n);
#else
  (void)n; return false;
#endif
}
// ---- textures ----------------------------------------------------------------------------------------------------------
// draw texture part (tx, ty, tw, th: texture px, y up from the bottom) into x, y, w, h of the current space
static void blit(int img, float x, float y, float w, float h, const float *sub, Col c) {
  static const bool fNoImg = gflag("noimg");
  if (fNoImg || c.a <= 0 || w == 0 || h == 0) return;
  auto &v = imgs();
  if (img <= 0 || img >= (int)v.size()) return;
  float s[4];
  if (v[img].parent) {
    const Img &m = v[img];
    if (sub) { s[0] = m.px + sub[0]; s[1] = m.py + sub[1]; s[2] = sub[2]; s[3] = sub[3]; }
    else { s[0] = m.px; s[1] = m.py; s[2] = m.pw; s[3] = m.ph; }
    sub = s; img = m.parent;
  }
  int IW, IH;
  int id = nvimg(img, IW, IH);
  if (!id || IW <= 0 || IH <= 0) return;
  float tx = 0, ty = 0, tw = (float)IW, th = (float)IH;
  if (sub) { tx = sub[0]; ty = sub[1]; tw = sub[2]; th = sub[3]; }
  if (tw <= 0 || th <= 0) return;
  float tyTop = IH - ty - th;            // image space (y down)
  float kx = w / tw, ky = h / th;
  nvgSave(gVg);
  nvgTranslate(gVg, x, y + h);
  nvgScale(gVg, 1, -1);                  // local: y down from the rect's top-left
  NVGpaint p = nvgImagePattern(gVg, -tx * kx, -tyTop * ky, IW * kx, IH * ky, 0, id, c.a);
  p.innerColor = nvgRGBAf(c.r, c.g, c.b, c.a);
  nvgBeginPath(gVg);
  nvgRect(gVg, 0, 0, w, h);
  nvgFillPaint(gVg, p);
  nvgFill(gVg);
  nvgRestore(gVg);
}
void tex(int img, float x, float y, float w, float h, Col c) { blit(img, x, y, w, h, nullptr, c); }
void tex_part(int img, float x, float y, float w, float h, float tx, float ty, float tw, float th, Col c) {
  float s[4] = {tx, ty, tw, th};
  blit(img, x, y, w, h, s, c);
}
void tex_rot(int img, float deg, float x, float y, float w, float h, Col c) {
  if (deg == 0) { blit(img, x, y, w, h, nullptr, c); return; }
  nvgSave(gVg);
  nvgTranslate(gVg, x + w / 2, y + h / 2);
  rotate(deg);
  blit(img, -w / 2, -h / 2, w, h, nullptr, c);
  nvgRestore(gVg);
}
void tex_rot_c(int img, float deg, float cx, float cy, float x, float y, float w, float h, Col c) {
  nvgSave(gVg);
  nvgTranslate(gVg, cx, cy);
  rotate(deg);
  blit(img, x - cx, y - cy, w, h, nullptr, c);
  nvgRestore(gVg);
}
void tex_rot_part(int img, float deg, float x, float y, float w, float h, float tx, float ty, float tw, float th, Col c) {
  float s[4] = {tx, ty, tw, th};
  nvgSave(gVg);
  nvgTranslate(gVg, x + w / 2, y + h / 2);
  rotate(deg);
  blit(img, -w / 2, -h / 2, w, h, s, c);
  nvgRestore(gVg);
}

// ---- text ----------------------------------------------------------------------------------------------------------------
static bool face(int f, float size) {
  int id = nvfont(f);
  if (id < 0) return false;
  nvgFontFaceId(gVg, id);
  nvgFontSize(gVg, size * fnts()[f].em);
  nvgTextLetterSpacing(gVg, 0);
  return true;
}
void text(int f, float x, float y, const char *s, float size, Col c, int align, bool bold, bool italic) {
  static const bool fNoText = gflag("notext");
  if (fNoText || !s || !*s || c.a <= 0 || size <= 0 || size > 400) return;
  nvgSave(gVg);
  if (!face(f, size)) { nvgRestore(gVg); return; }
  nvgTranslate(gVg, x, y);
  nvgScale(gVg, 1, -1);
  if (italic) nvgSkewX(gVg, -0.2f);
  nvgTextAlign(gVg, (align == CENTER ? NVG_ALIGN_CENTER : align == RIGHT ? NVG_ALIGN_RIGHT : NVG_ALIGN_LEFT) | NVG_ALIGN_BASELINE);
  nvgFillColor(gVg, C(c));
  nvgText(gVg, 0, 0, s, nullptr);
  if (bold) nvgText(gVg, size * 0.035f, 0, s, nullptr);
  nvgRestore(gVg);
}
void textf(int f, float x, float y, float size, Col c, int align, const char *fmt, ...) {
  char b[256];
  va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  text(f, x, y, b, size, c, align);
}
float text_w(int f, const char *s, float size, bool bold) {
  if (!s || !*s || !gVg) return 0;
  nvgSave(gVg);
  float w = 0;
  if (face(f, size)) { nvgTextAlign(gVg, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE); w = nvgTextBounds(gVg, 0, 0, s, nullptr, nullptr); }
  nvgRestore(gVg);
  if (bold && w > 0) w += size * 0.035f;
  return w;
}

// ---- bitmap fonts -----------------------------------------------------------------------------------------------------------
// BMFont text (.fnt) read through t154::read_file on first use; its page PNGs are images (loaded like any other).
struct BChar { short x, y, w, h, xo, yo, adv, page; bool ok; };
struct BFont { std::string path; int st = A_NONE; int base = 0, lh = 0, sw = 256, sh = 256; int pages[4] = {0, 0, 0, 0}; BChar ch[256]; };
static std::vector<BFont *> &bfonts() { static std::vector<BFont *> v(1, nullptr); return v; }
static int kv(const char *line, const char *key) {
  const char *p = strstr(line, key);
  return p ? atoi(p + strlen(key)) : 0;
}
int bfont(const char *rel, Root root) {
  std::string p = full(rel, root);
  auto &v = bfonts();
  for (size_t i = 1; i < v.size(); i++) if (v[i]->path == p) return (int)i;
  BFont *F = new BFont();
  memset(F->ch, 0, sizeof F->ch);
  F->path = p;
  v.push_back(F);
  return (int)v.size() - 1;
}
static void bf_done(const char *, const char *data, size_t len, void *ud) {
  int i = (int)(intptr_t)ud;
  auto &v = bfonts();
  if (i <= 0 || i >= (int)v.size() || v[i]->st != A_READING) return;
  BFont *F = v[i];
  if (!data || !len) { F->st = A_FAILED; log("gfx: bitmap font missing %s", F->path.c_str()); return; }
  std::string dir = F->path.substr(0, F->path.find_last_of("/\\") + 1);
  char line[512];
  for (size_t o = 0; o < len;) {
    size_t e = o;
    while (e < len && data[e] != '\n') e++;
    size_t n = e - o < sizeof line - 1 ? e - o : sizeof line - 1;
    memcpy(line, data + o, n);
    line[n] = 0;
    o = e + 1;
    if (!strncmp(line, "common ", 7)) { F->lh = kv(line, "lineHeight="); F->base = kv(line, "base="); F->sw = kv(line, "scaleW="); F->sh = kv(line, "scaleH="); }
    else if (!strncmp(line, "page ", 5)) {
      int id = kv(line, "id=");
      const char *q = strstr(line, "file=\"");
      if (q && id >= 0 && id < 4) {
        q += 6;
        const char *qe = strchr(q, '"');
        std::string fn(q, qe ? qe - q : strlen(q));
        Img m; m.path = dir + fn;
        imgs().push_back(std::move(m));
        F->pages[id] = (int)imgs().size() - 1;
      }
    } else if (!strncmp(line, "char ", 5)) {
      int id = kv(line, "id=");
      if (id < 0 || id > 255) continue;
      BChar &c = F->ch[id];
      c.x = (short)kv(line, " x="); c.y = (short)kv(line, " y="); c.w = (short)kv(line, "width="); c.h = (short)kv(line, "height=");
      c.xo = (short)kv(line, "xoffset="); c.yo = (short)kv(line, "yoffset="); c.adv = (short)kv(line, "xadvance="); c.page = (short)kv(line, "page=");
      c.ok = true;
    }
  }
  F->st = A_READY;
}
// parsed bitmap font or null (starts the read on first use)
static const BFont *bf_get(int bf) {
  auto &v = bfonts();
  if (bf <= 0 || bf >= (int)v.size()) return nullptr;
  BFont *F = v[bf];
  if (F->st == A_READY) return F;
  if (F->st == A_NONE) {
    F->st = A_READING;
    std::string p = F->path;
    read_file(p.c_str(), bf_done, (void *)(intptr_t)bf);
    if (F->st == A_READY) return F;
  }
  if (F->st == A_READING) gDeferred++;
  return nullptr;
}
float btext_w(int bf, const char *s) {
  const BFont *F = bf_get(bf);
  if (!F || !s) return 0;
  float w = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) if (F->ch[*p].ok) w += F->ch[*p].adv;
  return w;
}
void btext(int bf, float x, float y, const char *s, Col c, int align) {
  static const bool fNoText = gflag("notext");
  if (fNoText || !s || c.a <= 0) return;
  const BFont *Fp = bf_get(bf);
  if (!Fp) return;
  const BFont &F = *Fp;
  if (align == CENTER) x -= btext_w(bf, s) / 2; else if (align == RIGHT) x -= btext_w(bf, s);
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    const BChar &ch = F.ch[*p];
    if (!ch.ok) continue;
    if (ch.w > 0 && ch.h > 0) {
      int pg = F.pages[ch.page >= 0 && ch.page < 4 ? ch.page : 0];
      if (!pg) pg = F.pages[0];
      tex_part(pg, x + ch.xo, (float)(y + F.base - ch.yo - ch.h), ch.w, ch.h, ch.x, (float)(F.sh - ch.y - ch.h), ch.w, ch.h, c);
    }
    x += ch.adv;
  }
}

// ---- refs ------------------------------------------------------------------------------------------------------------------
void Ref::bind(const char *name) {
  id = ds = idx = -1; simname = nullptr;
  if (!name || !*name) return;
  for (int i = 0; i < DS_COUNT; i++) if (!strcmp(kDS[i], name)) { ds = i; return; }
  bool xp = !strncmp(name, "sim/", 4) && strncmp(name, "sim/custom/", 11);
  if (xp) {
    std::string n(name);
    size_t b = n.rfind('[');
    if (b != std::string::npos && n.back() == ']') { idx = atoi(n.c_str() + b + 1); n.resize(b); }
    static std::vector<char *> names;   // stable storage for the sim() name (bound at init only)
    for (char *s : names) if (n == s) { simname = s; return; }
    char *c = (char *)malloc(n.size() + 1);
    memcpy(c, n.c_str(), n.size() + 1);
    names.push_back(c);
    simname = c;
    return;
  }
  id = dyn(name, 'f');
}
double Ref::v() const {
  if (id >= 0) return get((D)id);
  if (simname) return sim(simname, idx);
  if (ds >= 0) return atof(gets((DS)ds));
  return 0;
}
const char *Ref::s() const { return ds >= 0 ? gets((DS)ds) : ""; }
void Ref::set(double x) const {
  if (id >= 0) t154::set((D)id, x);
  else if (simname) sim_set(simname, x, idx);
}

}  // namespace g
}  // namespace t154
