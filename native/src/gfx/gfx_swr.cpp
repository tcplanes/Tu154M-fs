#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Render.h>
#include <MSFS/Render/nanovg.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "gfx.h"
#include "gfx_swr.h"
#if !defined(_MSFS_WASM)
#include "desk_render.h"
#else
const uint8_t *stub_fb_premul();
int stub_width();
int stub_height();
#endif

namespace t154 {
namespace scr_uns_cdu { void draw_sw(int unit); bool fitted(); }
namespace scr_uns_mfd { void draw_sw(); }

namespace swr {

struct Scr { bool full = true, more = false, live = false; double last = -1e9, off = -1e9; std::vector<uint64_t> hash; };
static Scr gS[4];
static int gWant = 0;
static double gWantT = -1e9;
static int gRR = 0;
static unsigned gSeq = 0;
static NVGcontext *gVg = nullptr;
static std::string gOut;
static volatile int gReady = 0;
static const size_t kBudget = 60000;

void request(int mask, bool full) {
  mask &= M_CDU1 | M_CDU2 | M_MFD;
  gWant = mask;
  gWantT = run_time();
  if (full) for (int s = CDU1; s <= MFD; s++) if (mask & (1 << (s - 1))) gS[s].full = true;
}
bool take(std::string &out) {
  if (!gReady) return false;
  out.swap(gOut);
  gOut.clear();
  gReady = 0;
  return true;
}

namespace {
struct Bits {
  std::vector<uint8_t> &o; uint32_t acc = 0; int n = 0;
  explicit Bits(std::vector<uint8_t> &out) : o(out) {}
  void put(uint32_t v, int len) { acc |= v << n; n += len; while (n >= 8) { o.push_back((uint8_t)acc); acc >>= 8; n -= 8; } }
  void code(uint32_t c, int len) { uint32_t r = 0; for (int i = 0; i < len; i++) r |= ((c >> i) & 1) << (len - 1 - i); put(r, len); }
  void flush() { if (n > 0) { o.push_back((uint8_t)acc); acc = 0; n = 0; } }
};
void lit(Bits &b, int v) {
  if (v <= 143) b.code(0x30 + v, 8);
  else if (v <= 255) b.code(0x190 + v - 144, 9);
  else if (v <= 279) b.code(v - 256, 7);
  else b.code(0xC0 + v - 280, 8);
}
const int LBASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const int LEXT[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
void match(Bits &b, int len) {
  int c = 28;
  while (LBASE[c] > len) c--;
  lit(b, 257 + c);
  if (LEXT[c]) b.put(len - LBASE[c], LEXT[c]);
  b.code(0, 5);
}
uint32_t crcT[256];
bool crcOk = false;
uint32_t crc(const uint8_t *p, size_t n, uint32_t c) { for (size_t i = 0; i < n; i++) c = crcT[(c ^ p[i]) & 0xff] ^ (c >> 8); return c; }
void be32(std::vector<uint8_t> &v, uint32_t x) { v.push_back(x >> 24); v.push_back(x >> 16); v.push_back(x >> 8); v.push_back(x); }
void chunk(std::vector<uint8_t> &f, const char *type, const std::vector<uint8_t> &data) {
  be32(f, (uint32_t)data.size());
  size_t s = f.size();
  f.insert(f.end(), type, type + 4);
  f.insert(f.end(), data.begin(), data.end());
  be32(f, crc(&f[s], f.size() - s, 0xffffffffu) ^ 0xffffffffu);
}
void png_tile(std::vector<uint8_t> &png, const uint32_t *fb, int W, int x0, int y0, int w, int h) {
  if (!crcOk) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crcT[i] = c; } crcOk = true; }
  static std::vector<uint8_t> raw, z;
  raw.clear(); z.clear();
  for (int y = 0; y < h; y++) {
    const uint32_t *r = fb + (size_t)(y0 + y) * W + x0;
    raw.push_back(1);
    uint8_t p0 = 0, p1 = 0, p2 = 0;
    for (int x = 0; x < w; x++) {
      uint32_t c = r[x];
      uint8_t cr = (uint8_t)c, cg = (uint8_t)(c >> 8), cb = (uint8_t)(c >> 16);
      raw.push_back((uint8_t)(cr - p0)); raw.push_back((uint8_t)(cg - p1)); raw.push_back((uint8_t)(cb - p2));
      p0 = cr; p1 = cg; p2 = cb;
    }
  }
  Bits b(z);
  z.push_back(0x78); z.push_back(0x01);
  b.put(1, 1); b.put(1, 2);
  const size_t n = raw.size();
  for (size_t i = 0; i < n;) {
    if (i > 0) {
      uint8_t p = raw[i - 1]; size_t j = i;
      while (j < n && j - i < 258 && raw[j] == p) j++;
      if (j - i >= 3) { match(b, (int)(j - i)); i = j; continue; }
    }
    lit(b, raw[i]); i++;
  }
  lit(b, 256);
  b.flush();
  uint32_t s1 = 1, s2 = 0;
  for (size_t i = 0; i < n; i++) { s1 = (s1 + raw[i]) % 65521; s2 = (s2 + s1) % 65521; }
  be32(z, (s2 << 16) | s1);
  png.clear();
  const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  png.insert(png.end(), sig, sig + 8);
  std::vector<uint8_t> ih;
  be32(ih, (uint32_t)w); be32(ih, (uint32_t)h); ih.push_back(8); ih.push_back(2); ih.push_back(0); ih.push_back(0); ih.push_back(0);
  chunk(png, "IHDR", ih);
  chunk(png, "IDAT", z);
  chunk(png, "IEND", std::vector<uint8_t>());
}
void b64(std::string &o, const std::vector<uint8_t> &d) {
  static const char *A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t i = 0;
  for (; i + 2 < d.size(); i += 3) {
    uint32_t v = d[i] << 16 | d[i + 1] << 8 | d[i + 2];
    o += A[v >> 18]; o += A[(v >> 12) & 63]; o += A[(v >> 6) & 63]; o += A[v & 63];
  }
  if (i < d.size()) {
    uint32_t v = d[i] << 16 | (i + 1 < d.size() ? d[i + 1] << 8 : 0);
    o += A[v >> 18]; o += A[(v >> 12) & 63];
    o += i + 1 < d.size() ? A[(v >> 6) & 63] : '=';
    o += '=';
  }
}
}

static bool ensure_ctx() {
  if (gVg) return true;
  NVGparams p;
  memset(&p, 0, sizeof p);
  p.userPtr = g::kSwrCtx;
  p.edgeAntiAlias = true;
  gVg = nvgCreateInternal(&p);
  t154::log("swr: software context %s", gVg ? "created" : "FAILED");
  return gVg != nullptr;
}

void kill() {
  if (!gVg) return;
  g::forget_slot(g::SWR_SLOT);
  nvgDeleteInternal(gVg);
  gVg = nullptr;
  for (auto &x : gS) x.live = false;
}

void frame() {
#if !defined(_MSFS_WASM)
  static const bool desk_on = getenv("T154_SWR_DUMP") != nullptr;
  if (!desk_on) return;
  if (const char *w = getenv("T154_SWR_WANT")) request(atoi(w), false);
#endif
  const double t = run_time();
  if (gWant == 0 || t - gWantT > 2.5) { for (auto &x : gS) x.live = false; return; }
  if (gReady) return;
  int which = NONE;
  for (int k = 1; k <= 3 && which == NONE; k++) {
    const int s = (gRR + k - 1) % 3 + 1;
    if (!(gWant & (1 << (s - 1)))) { gS[s].live = false; continue; }
    const Scr &x = gS[s];
    const double period = s == MFD ? 1.0 / 3 : 1.0 / 5;
    if (!scr_uns_cdu::fitted()) { if (t - x.off >= 1) which = s; continue; }
    if (!x.live || x.full || x.more || t - x.last >= period) which = s;
  }
  if (which == NONE) return;
  gRR = which;
  Scr &S = gS[which];
  if (!scr_uns_cdu::fitted()) {
    S.off = t;
    char b[64];
    snprintf(b, sizeof b, "{\"v\":1,\"s\":%d,\"off\":1}", which);
    gOut = b; gReady = 1; S.live = false;
    return;
  }
  const bool sw = !S.live;
  if (!ensure_ctx()) return;
  S.last = t;
  const int W = which == MFD ? 768 : 640, H = which == MFD ? 576 : 400, T = which == MFD ? 96 : 80;
  const int nx = W / T, ny = H / T;
  if (sw || S.full) { S.hash.assign((size_t)nx * ny, 0); S.full = false; }
  S.live = true;
  std::vector<uint64_t> &gHash = S.hash;
#if !defined(_MSFS_WASM)
  const int pw = stub_width(), ph = stub_height();
#endif
  g::begin(gVg, g::SWR_SLOT, W, H, (float)W, (float)H);
  if (which == MFD) scr_uns_mfd::draw_sw(); else scr_uns_cdu::draw_sw(which);
  g::end();
  const uint32_t *fb = (const uint32_t *)stub_fb_premul();
  const bool fb_ok = fb && stub_width() == W && stub_height() == H;
  if (!fb_ok) t154::log("swr: framebuffer %dx%d, wanted %dx%d", stub_width(), stub_height(), W, H);
  struct Restore { ~Restore() {
#if !defined(_MSFS_WASM)
    stub_set_size(pw_, ph_);
#endif
  } int pw_, ph_; } restore_{
#if !defined(_MSFS_WASM)
    pw, ph
#else
    0, 0
#endif
  };
  if (!fb_ok) return;
  std::string &o = gOut;
  o.clear();
  char hd[160];
  snprintf(hd, sizeof hd, "{\"v\":1,\"s\":%d,\"w\":%d,\"h\":%d,\"tw\":%d,\"th\":%d,\"n\":%u,\"t\":[", which, W, H, T, T, ++gSeq);
  o += hd;
  static std::vector<uint8_t> png;
  bool first = true;
  size_t used = 0;
  S.more = false;
  for (int ty = 0; ty < ny; ty++)
    for (int tx = 0; tx < nx; tx++) {
      const int k = ty * nx + tx;
      uint64_t h = 0xcbf29ce484222325ull;
      const uint32_t c0 = fb[(size_t)(ty * T) * W + tx * T];
      bool solid = true;
      for (int y = 0; y < T; y++) {
        const uint32_t *r = fb + (size_t)(ty * T + y) * W + tx * T;
        for (int x = 0; x < T; x++) { h = (h ^ (r[x] | 0xFF000000u)) * 0x100000001b3ull; solid = solid && ((r[x] ^ c0) & 0xFFFFFF) == 0; }
      }
      if (h == 0) h = 1;
      if (gHash[k] == h) continue;
      char e[40];
      if (solid) {
        snprintf(e, sizeof e, "%s[%d,0,\"%02x%02x%02x\"]", first ? "" : ",", k, c0 & 255, (c0 >> 8) & 255, (c0 >> 16) & 255);
        o += e; first = false; gHash[k] = h;
        continue;
      }
      if (used > kBudget) { S.more = true; continue; }
      png_tile(png, fb, W, tx * T, ty * T, T, T);
      snprintf(e, sizeof e, "%s[%d,1,\"", first ? "" : ",", k);
      o += e;
      const size_t before = o.size();
      b64(o, png);
      used += o.size() - before;
      o += "\"]";
      first = false; gHash[k] = h;
    }
  o += "]}";
  if (first && !sw) { o.clear(); return; }
  gReady = 1;
#if !defined(_MSFS_WASM)
  if (const char *dp = getenv("T154_SWR_DUMP")) {
    if (FILE *f = fopen(dp, "ab")) { fwrite(o.data(), 1, o.size(), f); fputc('\n', f); fclose(f); }
  }
#endif
}

}
}

#if defined(_MSFS_WASM)
extern "C" {
FsTextureId swr_fsRenderCreate(FsContext);
FsTextureId swr_fsRenderCreateTexture(FsContext, int, int, int, FsRenderImageFlags, const unsigned char *, const char *);
FsTextureId swr_fsRenderDeleteTexture(FsContext, int);
FsTextureId swr_fsRenderUpdateTexture(FsContext, int, int, int, int, int, const unsigned char *);
int swr_fsRenderGetTextureSize(FsContext, int, int *, int *);
void swr_fsRenderViewport(FsContext, float, float, float);
void swr_fsRenderCancel(FsContext);
void swr_fsRenderFlush(FsContext);
void swr_fsRenderFill(FsContext, FsPaint *, FsCompositeOperationState, FsScissor *, float, const float *, const FsPath *, int);
void swr_fsRenderStroke(FsContext, FsPaint *, FsCompositeOperationState, FsScissor *, float, float, const FsPath *, int);
void swr_fsRenderTriangles(FsContext, FsPaint *, FsCompositeOperationState, FsScissor *, const FsVertex *, int);
void swr_fsRenderClearStencil(FsContext);
void swr_fsRenderDelete(FsContext);

#define SW(c) ((c) == (FsContext)t154::g::kSwrCtx)
FsTextureId t154_rd_Create(FsContext c) { return SW(c) ? swr_fsRenderCreate(c) : fsRenderCreate(c); }
FsTextureId t154_rd_CreateTexture(FsContext c, int type, int w, int h, FsRenderImageFlags f, const unsigned char *d, const char *n) {
  return SW(c) ? swr_fsRenderCreateTexture(c, type, w, h, f, d, n) : fsRenderCreateTexture(c, type, w, h, f, d, n);
}
FsTextureId t154_rd_DeleteTexture(FsContext c, int i) { return SW(c) ? swr_fsRenderDeleteTexture(c, i) : fsRenderDeleteTexture(c, i); }
FsTextureId t154_rd_UpdateTexture(FsContext c, int i, int x, int y, int w, int h, const unsigned char *d) {
  return SW(c) ? swr_fsRenderUpdateTexture(c, i, x, y, w, h, d) : fsRenderUpdateTexture(c, i, x, y, w, h, d);
}
int t154_rd_GetTextureSize(FsContext c, int i, int *w, int *h) { return SW(c) ? swr_fsRenderGetTextureSize(c, i, w, h) : fsRenderGetTextureSize(c, i, w, h); }
void t154_rd_Viewport(FsContext c, float w, float h, float r) { if (SW(c)) swr_fsRenderViewport(c, w, h, r); else fsRenderViewport(c, w, h, r); }
void t154_rd_Cancel(FsContext c) { if (SW(c)) swr_fsRenderCancel(c); else fsRenderCancel(c); }
void t154_rd_Flush(FsContext c) { if (SW(c)) swr_fsRenderFlush(c); else fsRenderFlush(c); }
void t154_rd_Fill(FsContext c, FsPaint *p, FsCompositeOperationState o, FsScissor *s, float f, const float *b, const FsPath *pa, int n) {
  if (SW(c)) swr_fsRenderFill(c, p, o, s, f, b, pa, n); else fsRenderFill(c, p, o, s, f, b, pa, n);
}
void t154_rd_Stroke(FsContext c, FsPaint *p, FsCompositeOperationState o, FsScissor *s, float f, float w, const FsPath *pa, int n) {
  if (SW(c)) swr_fsRenderStroke(c, p, o, s, f, w, pa, n); else fsRenderStroke(c, p, o, s, f, w, pa, n);
}
void t154_rd_Triangles(FsContext c, FsPaint *p, FsCompositeOperationState o, FsScissor *s, const FsVertex *v, int n) {
  if (SW(c)) swr_fsRenderTriangles(c, p, o, s, v, n); else fsRenderTriangles(c, p, o, s, v, n);
}
void t154_rd_ClearStencil(FsContext c) { if (SW(c)) swr_fsRenderClearStencil(c); else fsRenderClearStencil(c); }
void t154_rd_Delete(FsContext c) { if (SW(c)) swr_fsRenderDelete(c); else fsRenderDelete(c); }
}
#endif
