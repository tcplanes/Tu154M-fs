// Tu-154M systems bridge, BR-VIEW: the display stream (view.h). Each gauge frame is cut into 64x64 tiles; a tile whose
// 64-bit content hash changed gets a new generation number. Every client remembers the generation it last received
// per tile and is sent the tiles that differ, encoded from the CURRENT frame (QOI, solid colour or raw), so a slow
// client gets fewer frames but never stale pixels. A backlogged client (> TX_HIGH bytes queued) skips frames.
// Encoded tiles are cached per generation and shared by all clients. Input: the GFX software framebuffer
// (premultiplied, detected by pointer = stub_fb_premul()) or any straight-alpha RGBA8 buffer; the wire carries
// straight alpha (canvas ImageData). Clients that ask for it (FULL flags bit0 = the MSFS gauge: Coherent GT ignores
// putImageData) get PNG / SOLID tiles from a second per-generation cache instead. Format: PROTOCOL_VIEW.md.
#include "view.h"
#include "view_int.h"
#include "gfx/desk_render.h"
#include "simlink.h"   // host_crumb
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <cstring>
#include <vector>

namespace t154 {
namespace bridge {
namespace view {

namespace {
struct Gauge {
  int w = 0, h = 0, nx = 0, ny = 0;
  uint32_t frame = 0, next_gen = 1;
  std::vector<uint64_t> hash;
  std::vector<uint32_t> gen, enc_gen, encp_gen;
  std::vector<std::vector<uint8_t>> enc, encp;   // QOI/RAW/SOLID records, PNG/SOLID records
  Stats st;
  bool hint_ok = false;   // hash[] matches the last frame given to view_frame_rows (row hints usable)
};
Gauge g_g[MAX_GAUGES];
std::atomic<int> g_take_tiles{0};
std::atomic<long long> g_take_bytes{0};   // view_take_stats
// PERF 03/12: view_frame may run on the render thread while the systems thread polls the sockets: g_vlk guards the
// transport (clients, queues) and the stream state; view_poll only try-locks (a busy render thread = poll next loop);
// client counts are cached atomically so view_clients() never waits.
std::mutex g_vlk;
std::atomic<int> g_ncl[MAX_GAUGES];
void count_clients() { for (int g = 0; g < MAX_GAUGES; g++) g_ncl[g] = ws_count(g); }
const int DEF_W[MAX_GAUGES] = {4096, 1536}, DEF_H[MAX_GAUGES] = {3096, 1536};

struct Mouse { int gauge; float x, y; unsigned flags; };
Mouse g_mq[256];
unsigned g_mh = 0, g_mt = 0;

inline double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline void put16(std::vector<uint8_t> &b, uint32_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
inline void put32(std::vector<uint8_t> &b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (8 * i))); }

// ---- tile hashing: 4 independent multiply-rotate lanes per tile, rows walked in memory order -----------------------
inline uint64_t mix(uint64_t h, uint64_t v) { h ^= v; h = (h << 29) | (h >> 35); return h * 0x9E3779B97F4A7C15ull; }
void hash_band(const uint8_t *rgba, int stride, int y0, int y1, int w, int nx, uint64_t *out /* nx */) {
  thread_local std::vector<uint64_t> L;
  L.assign((size_t)nx * 4, 0);
  for (int t = 0; t < nx; t++) for (int k = 0; k < 4; k++) L[t * 4 + k] = 0x243F6A8885A308D3ull * (k + 1);
  for (int y = y0; y < y1; y++) {
    const uint8_t *row = rgba + (size_t)y * stride;
    for (int t = 0; t < nx; t++) {
      int x0 = t * TILE, tw = std::min(TILE, w - x0);
      const uint8_t *p = row + (size_t)x0 * 4;
      size_t nb = (size_t)tw * 4, i = 0;
      uint64_t a = L[t * 4], b = L[t * 4 + 1], c = L[t * 4 + 2], d = L[t * 4 + 3];
      for (; i + 32 <= nb; i += 32) {
        uint64_t v0, v1, v2, v3;
        memcpy(&v0, p + i, 8); memcpy(&v1, p + i + 8, 8); memcpy(&v2, p + i + 16, 8); memcpy(&v3, p + i + 24, 8);
        a = mix(a, v0); b = mix(b, v1); c = mix(c, v2); d = mix(d, v3);
      }
      for (; i + 4 <= nb; i += 4) { uint32_t v; memcpy(&v, p + i, 4); a = mix(a, v); }
      L[t * 4] = a; L[t * 4 + 1] = b; L[t * 4 + 2] = c; L[t * 4 + 3] = d;
    }
  }
  for (int t = 0; t < nx; t++) out[t] = mix(mix(mix(L[t * 4], L[t * 4 + 1]), L[t * 4 + 2]), L[t * 4 + 3]) | 1;   // 0 = never
}

// ---- tile encoding -------------------------------------------------------------------------------------------------
enum Enc : uint8_t { RAW = 0, QOI = 1, SOLID = 2, PNG = 3 };
void qoi(const uint32_t *px, int n, std::vector<uint8_t> &o) {   // headerless QOI chunk stream (no end marker)
  uint32_t idx[64] = {0}, prev = 0xFF000000u;
  int run = 0;
  for (int i = 0; i < n; i++) {
    uint32_t c = px[i];
    if (c == prev) {
      if (++run == 62) { o.push_back((uint8_t)(0xC0 | 61)); run = 0; }
      continue;
    }
    if (run) { o.push_back((uint8_t)(0xC0 | (run - 1))); run = 0; }
    int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255, a = c >> 24;
    int h = (r * 3 + g * 5 + b * 7 + a * 11) & 63;
    if (idx[h] == c) o.push_back((uint8_t)h);
    else {
      idx[h] = c;
      if ((prev >> 24) == (uint32_t)a) {
        int8_t vr = (int8_t)(r - (int)(prev & 255)), vg = (int8_t)(g - (int)((prev >> 8) & 255)), vb = (int8_t)(b - (int)((prev >> 16) & 255));
        int vgr = vr - vg, vgb = vb - vg;
        if (vr > -3 && vr < 2 && vg > -3 && vg < 2 && vb > -3 && vb < 2) o.push_back((uint8_t)(0x40 | (vr + 2) << 4 | (vg + 2) << 2 | (vb + 2)));
        else if (vgr > -9 && vgr < 8 && vg > -33 && vg < 32 && vgb > -9 && vgb < 8) { o.push_back((uint8_t)(0x80 | (vg + 32))); o.push_back((uint8_t)((vgr + 8) << 4 | (vgb + 8))); }
        else { o.push_back(0xFE); o.push_back((uint8_t)r); o.push_back((uint8_t)g); o.push_back((uint8_t)b); }
      } else { o.push_back(0xFF); o.push_back((uint8_t)r); o.push_back((uint8_t)g); o.push_back((uint8_t)b); o.push_back((uint8_t)a); }
    }
    prev = c;
  }
  if (run) o.push_back((uint8_t)(0xC0 | (run - 1)));
}
// ---- PNG tile (enc 3) for Coherent GT, whose canvas ignores putImageData: RGBA8 straight alpha, filter 0, one
// fixed-Huffman deflate block whose only matches are "same as the previous pixel" (distance 4) and "same as the row
// above" (distance row + 1), greedy. Decodes with any inflate; cheap to encode (~0.1 ms per 64x64 tile).
struct Bits {
  std::vector<uint8_t> &o;
  uint32_t acc = 0; int n = 0;
  explicit Bits(std::vector<uint8_t> &v) : o(v) {}
  void put(uint32_t v, int k) { acc |= v << n; n += k; while (n >= 8) { o.push_back((uint8_t)acc); acc >>= 8; n -= 8; } }
  void huff(uint32_t code, int len) { uint32_t r = 0; for (int i = 0; i < len; i++) r |= ((code >> i) & 1) << (len - 1 - i); put(r, len); }
  void lit(int v) {
    if (v < 144) huff(0x30 + v, 8); else if (v < 256) huff(0x190 + v - 144, 9);
    else if (v < 280) huff(v - 256, 7); else huff(0xC0 + v - 280, 8);
  }
  void flush() { if (n) { o.push_back((uint8_t)acc); acc = 0; n = 0; } }
};
const uint16_t LBASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t LEXT[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t DBASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t DEXT[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
void deflate_match(Bits &b, int len, int dist) {
  int c = 28;
  while (LBASE[c] > len) c--;
  b.lit(257 + c);
  if (LEXT[c]) b.put(len - LBASE[c], LEXT[c]);
  int d = 29;
  while (DBASE[d] > dist) d--;
  b.huff(d, 5);
  if (DEXT[d]) b.put(dist - DBASE[d], DEXT[d]);
}
uint32_t crc32(const uint8_t *p, size_t n, uint32_t c = 0) {
  static uint32_t T[256];
  static bool init = [] { for (uint32_t i = 0; i < 256; i++) { uint32_t v = i; for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; T[i] = v; } return true; }();
  (void)init;
  c = ~c;
  for (size_t i = 0; i < n; i++) c = T[(c ^ p[i]) & 255] ^ (c >> 8);
  return ~c;
}
inline void be32(std::vector<uint8_t> &o, uint32_t v) { for (int i = 3; i >= 0; i--) o.push_back((uint8_t)(v >> (8 * i))); }
void png_chunk(std::vector<uint8_t> &o, const char *type, const uint8_t *d, size_t n) {
  be32(o, (uint32_t)n);
  size_t s = o.size();
  o.insert(o.end(), type, type + 4);
  if (n) o.insert(o.end(), d, d + n);
  be32(o, crc32(o.data() + s, n + 4));
}
void png(const uint32_t *px, int w, int h, std::vector<uint8_t> &o) {
  thread_local std::vector<uint8_t> raw, z;
  const int row = w * 4 + 1;
  raw.resize((size_t)row * h);
  for (int y = 0; y < h; y++) { raw[(size_t)y * row] = 0; memcpy(&raw[(size_t)y * row + 1], px + (size_t)y * w, (size_t)w * 4); }
  z.clear();
  z.push_back(0x78); z.push_back(0x01);
  {
    Bits b(z);
    b.put(1, 1); b.put(1, 2);   // BFINAL, fixed Huffman
    const int n = (int)raw.size();
    const uint8_t *r = raw.data();
    for (int i = 0; i < n;) {
      int best = 0, bd = 0;
      const int ds[2] = {4, row};
      for (int k = 0; k < 2; k++) {
        int d = ds[k];
        if (i < d) continue;
        int m = 0, lim = std::min(258, n - i);
        while (m < lim && r[i + m] == r[i + m - d]) m++;
        if (m > best) { best = m; bd = d; }
      }
      if (best >= 3) { deflate_match(b, best, bd); i += best; }
      else b.lit(r[i++]);
    }
    b.lit(256);
    b.flush();
  }
  uint32_t a = 1, c = 0;   // adler32
  for (uint8_t v : raw) { a = (a + v) % 65521; c = (c + a) % 65521; }
  be32(z, c << 16 | a);
  static const uint8_t SIG[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  o.insert(o.end(), SIG, SIG + 8);
  uint8_t ih[13] = {0};
  ih[0] = (uint8_t)(w >> 24); ih[1] = (uint8_t)(w >> 16); ih[2] = (uint8_t)(w >> 8); ih[3] = (uint8_t)w;
  ih[4] = (uint8_t)(h >> 24); ih[5] = (uint8_t)(h >> 16); ih[6] = (uint8_t)(h >> 8); ih[7] = (uint8_t)h;
  ih[8] = 8; ih[9] = 6;   // 8-bit RGBA
  png_chunk(o, "IHDR", ih, 13);
  png_chunk(o, "IDAT", z.data(), z.size());
  png_chunk(o, "IEND", nullptr, 0);
}
// tile record: u16 x, u16 y, u16 w, u16 h, u8 enc, u32 len, bytes
void encode_tile(const uint8_t *rgba, int stride, bool premul, int x0, int y0, int tw, int th, std::vector<uint8_t> &out, bool as_png) {
  thread_local uint32_t px[TILE * TILE];
  int n = tw * th;
  for (int y = 0; y < th; y++) {
    const uint32_t *s = (const uint32_t *)(rgba + (size_t)(y0 + y) * stride) + x0;
    uint32_t *d = px + y * tw;
    if (!premul) { memcpy(d, s, (size_t)tw * 4); continue; }
    for (int x = 0; x < tw; x++) {
      uint32_t c = s[x], a = c >> 24;
      if (a == 255) d[x] = c;
      else if (a == 0) d[x] = 0;
      else {
        uint32_t r = ((c & 255) * 255 + a / 2) / a, g = (((c >> 8) & 255) * 255 + a / 2) / a, b = (((c >> 16) & 255) * 255 + a / 2) / a;
        d[x] = (r > 255 ? 255 : r) | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b) << 16 | a << 24;
      }
    }
  }
  out.clear();
  put16(out, x0); put16(out, y0); put16(out, tw); put16(out, th);
  bool solid = true;
  for (int i = 1; i < n && solid; i++) solid = px[i] == px[0];
  if (solid) { out.push_back(SOLID); put32(out, 4); put32(out, px[0]); return; }
  size_t hdr = out.size();
  if (as_png) {
    out.push_back(PNG); put32(out, 0);
    png(px, tw, th, out);
    size_t len = out.size() - hdr - 5;
    for (int i = 0; i < 4; i++) out[hdr + 1 + i] = (uint8_t)(len >> (8 * i));
    return;
  }
  out.push_back(QOI); put32(out, 0);
  qoi(px, n, out);
  size_t len = out.size() - hdr - 5;
  if (len >= (size_t)n * 4) {   // incompressible: raw
    out.resize(hdr);
    out.push_back(RAW); put32(out, (uint32_t)n * 4);
    out.insert(out.end(), (const uint8_t *)px, (const uint8_t *)px + (size_t)n * 4);
    return;
  }
  for (int i = 0; i < 4; i++) out[hdr + 1 + i] = (uint8_t)(len >> (8 * i));
}

// small persistent worker pool: run(f) calls f(k, N) on N = workers + caller, returns when all are done
struct Pool {
  std::vector<std::thread> th;
  std::mutex m;
  std::condition_variable go, done;
  std::function<void(int, int)> job;
  int gen = 0, pending = 0;
  bool quit = false;
  int n() { return (int)th.size() + 1; }
  void start() {
    if (!th.empty()) return;
    unsigned hw = std::thread::hardware_concurrency();
    int k = hw >= 8 ? 3 : hw >= 4 ? 2 : hw >= 2 ? 1 : 0;   // leave cores to the sim
    for (int i = 0; i < k; i++) th.emplace_back([this, i] {
      int seen = 0;
      for (;;) {
        std::function<void(int, int)> f;
        {
          std::unique_lock<std::mutex> l(m);
          go.wait(l, [&] { return quit || gen != seen; });
          if (quit) return;
          seen = gen; f = job;
        }
        f(i, n());
        std::lock_guard<std::mutex> l(m);
        if (--pending == 0) done.notify_one();
      }
    });
  }
  void run(const std::function<void(int, int)> &f) {
    start();
    if (th.empty()) { f(0, 1); return; }
    { std::lock_guard<std::mutex> l(m); job = f; pending = (int)th.size(); gen++; }
    go.notify_all();
    f((int)th.size(), n());
    std::unique_lock<std::mutex> l(m);
    done.wait(l, [&] { return pending == 0; });
  }
  void stop() {
    { std::lock_guard<std::mutex> l(m); quit = true; }
    go.notify_all();
    for (auto &t : th) t.join();
    th.clear(); quit = false;
  }
  ~Pool() {   // process exit without view_stop(): release the workers, never std::terminate
    { std::lock_guard<std::mutex> l(m); quit = true; }
    go.notify_all();
    for (auto &t : th) t.detach();
  }
} g_pool;

void reset(Gauge &G, int w, int h) {
  G.w = w; G.h = h; G.nx = (w + TILE - 1) / TILE; G.ny = (h + TILE - 1) / TILE;
  size_t n = (size_t)G.nx * G.ny;
  G.hash.assign(n, 0); G.gen.assign(n, 0); G.enc_gen.assign(n, 0); G.enc.assign(n, {}); G.encp_gen.assign(n, 0); G.encp.assign(n, {});
}
}  // namespace

std::vector<uint8_t> hello(int gauge) {   // u8 0, u8 gauge, u16 w, u16 h, u16 tile, u8 version, u8 flags
  const Gauge &G = g_g[gauge];
  std::vector<uint8_t> b;
  b.push_back(0); b.push_back((uint8_t)gauge);
  put16(b, G.w ? G.w : DEF_W[gauge]); put16(b, G.h ? G.h : DEF_H[gauge]); put16(b, TILE);
  b.push_back(1); b.push_back(0);
  return b;
}

Stats stats(int gauge, bool rst) { Stats s = g_g[gauge].st; if (rst) g_g[gauge].st = Stats(); return s; }

void on_full_request(Client *) {}   // the transport set want_full; the next frame sends every tile
void on_mouse(int gauge, int, float x, float y, uint32_t flags) {
  if (g_mh - g_mt >= 256) return;   // full: drop
  g_mq[g_mh++ & 255] = {gauge, x, y, flags};
}

}  // namespace view

bool view_start(int port) { std::lock_guard<std::mutex> l(view::g_vlk); bool ok = view::ws_start(port); view::count_clients(); return ok; }
void view_stop() { std::lock_guard<std::mutex> l(view::g_vlk); view::ws_stop(); view::g_pool.stop(); view::count_clients(); }
int view_clients(int gauge) { return gauge >= 0 && gauge < view::MAX_GAUGES ? view::g_ncl[gauge].load() : 0; }
void view_poll() {
  std::unique_lock<std::mutex> l(view::g_vlk, std::try_to_lock);
  if (!l.owns_lock()) return;
  view::ws_poll();
  view::count_clients();
}
void view_take_stats(int *tiles, long long *bytes) {
  int t = view::g_take_tiles.exchange(0);
  long long b = view::g_take_bytes.exchange(0);
  if (tiles) *tiles = t;
  if (bytes) *bytes = b;
}
bool view_mouse(ViewMouse *out) {
  using namespace view;
  if (g_mt == g_mh) return false;
  const Mouse &m = g_mq[g_mt++ & 255];
  out->gauge = m.gauge; out->x = m.x; out->y = m.y; out->flags = m.flags;
  return true;
}

void view_frame(int gauge, const uint8_t *rgba, int w, int h, int stride) { view_frame_rows(gauge, rgba, w, h, stride, nullptr, 0); }
// row_dirty[i] != 0: tile row i (TILE pixel rows) may have changed; others are known identical to the last frame of this
// gauge (same buffer contents), so their hashes are kept. nullptr = hash everything.
void view_frame_rows(int gauge, const uint8_t *rgba, int w, int h, int stride, const uint8_t *row_dirty, int nrows) {
  using namespace view;
  if (gauge < 0 || gauge >= MAX_GAUGES || !rgba || w <= 0 || h <= 0) return;
  std::lock_guard<std::mutex> vl(g_vlk);
  count_clients();
  if (g_ncl[gauge] == 0) { g_g[gauge].hint_ok = false; return; }   // this frame is not hashed: hints of the next one are void
  host_crumb(gauge ? "view_frame efb" : "view_frame panel");
  double t0 = now_ms();
  Gauge &G = g_g[gauge];
  bool premul = rgba == stub_fb_premul();
  if (w != G.w || h != G.h) { reset(G, w, h); row_dirty = nullptr; }
  if (row_dirty && (nrows < G.ny || !G.hint_ok)) row_dirty = nullptr;
  G.hint_ok = true;
  // 1. hash every tile; changed -> new generation
  static std::vector<uint64_t> nh;
  size_t n = G.gen.size();
  nh.resize(n);
  g_pool.run([&](int k, int N) {   // tile rows interleaved over the workers
    for (int ty = k; ty < G.ny; ty += N) if (!row_dirty || row_dirty[ty]) hash_band(rgba, stride, ty * TILE, std::min(h, (ty + 1) * TILE), w, G.nx, &nh[(size_t)ty * G.nx]);
  });
  long long changed = 0;
  for (size_t t = 0; t < n; t++) if ((!row_dirty || row_dirty[t / G.nx]) && nh[t] != G.hash[t]) { G.hash[t] = nh[t]; G.gen[t] = G.next_gen++; changed++; }
  double t1 = now_ms();
  // 2. per client: the tiles whose generation it has not seen, from this frame
  uint32_t frame = ++G.frame;
  long long sent = 0, bytes = 0, raw = 0;
  int skipped = 0;
  // 2a. clients that take this frame; the tiles any of them needs that are not encoded for their generation yet
  static std::vector<Client *> cl;
  static std::vector<uint32_t> need;
  cl.clear(); need.clear();
  ws_each([&](Client *c, int g, bool &want_full) {
    if (g != gauge) return;
    if (ws_queued(c) > TX_HIGH) { skipped++; return; }
    uint32_t *s = ws_sent(c, n);
    if (want_full) { memset(s, 0, n * sizeof(uint32_t)); want_full = false; }
    cl.push_back(c);
  });
  // need entries: tile index, bit 31 = PNG cache
  for (size_t t = 0; t < n; t++) {
    bool q = G.enc_gen[t] != G.gen[t], p = G.encp_gen[t] != G.gen[t];
    if (!q && !p) continue;
    bool nq = false, np = false;
    for (Client *c : cl) if (ws_sent(c, n)[t] != G.gen[t]) { if (ws_png(c)) np = true; else nq = true; }
    if (q && nq) need.push_back((uint32_t)t);
    if (p && np) need.push_back((uint32_t)t | 0x80000000u);
  }
  g_pool.run([&](int k, int N) {   // 2b. encode in parallel
    for (size_t i = k; i < need.size(); i += N) {
      uint32_t t = need[i] & 0x7FFFFFFFu;
      bool p = (need[i] >> 31) != 0;
      int x0 = (int)(t % G.nx) * TILE, y0 = (int)(t / G.nx) * TILE;
      encode_tile(rgba, stride, premul, x0, y0, std::min(TILE, w - x0), std::min(TILE, h - y0), p ? G.encp[t] : G.enc[t], p);
      (p ? G.encp_gen : G.enc_gen)[t] = G.gen[t];
    }
  });
  // 2c. messages per client
  for (Client *c : cl) {
    uint32_t *s = ws_sent(c, n);
    const std::vector<std::vector<uint8_t>> &E = ws_png(c) ? G.encp : G.enc;
    std::vector<uint8_t> msg;
    int count = 0;
    auto start = [&]() { msg.clear(); msg.push_back(1); msg.push_back((uint8_t)gauge); put16(msg, 0); put32(msg, frame); msg.push_back(0); msg.push_back(0); count = 0; };
    auto flush = [&](bool last) {
      msg[2] = (uint8_t)count; msg[3] = (uint8_t)(count >> 8); msg[8] = last ? 1 : 0;
      ws_send(c, msg.data(), msg.size());
      bytes += msg.size();
    };
    start();
    bool any = false;
    for (size_t t = 0; t < n; t++) {
      if (s[t] == G.gen[t]) continue;
      msg.insert(msg.end(), E[t].begin(), E[t].end());
      raw += (size_t)std::min(TILE, w - (int)(t % G.nx) * TILE) * std::min(TILE, h - (int)(t / G.nx) * TILE) * 4;
      s[t] = G.gen[t];
      count++; sent++; any = true;
      if (msg.size() >= MSG_MAX || count == 65535) { flush(false); start(); }
    }
    if (any) flush(true);
  }
  ws_flush();
  double t2 = now_ms();
  Stats &S = G.st;
  S.frames++;
  S.hash_ms += t1 - t0; S.enc_ms += t2 - t1; S.total_ms += t2 - t0;
  if (t2 - t0 > S.max_ms) S.max_ms = t2 - t0;
  g_take_tiles += (int)sent; g_take_bytes += bytes;
  S.tiles_changed += changed; S.tiles_sent += sent; S.bytes_sent += bytes; S.raw_bytes += raw; S.skipped += skipped;
}

}  // namespace bridge
}  // namespace t154
