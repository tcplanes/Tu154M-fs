// Tu-154M native, AVX: sample trigger slots for stream SND (see avx_sound.h).
#include "avx_sound.h"
namespace t154 {
namespace avx {
static SndSlot gS[SND_COUNT];
static const char *gF[SND_COUNT];
static bool gInit = false;
static void ini() { if (gInit) return; gInit = true; for (int i = 0; i < SND_COUNT; i++) { gS[i] = {0, 0, false, 1000, 1000}; gF[i] = ""; } }
const SndSlot &sound(int id) { ini(); static SndSlot z{}; return (id >= 0 && id < SND_COUNT) ? gS[id] : z; }
const char *sound_file(int id) { ini(); return (id >= 0 && id < SND_COUNT) ? gF[id] : ""; }
void snd_register(int id, const char *file) { ini(); if (id >= 0 && id < SND_COUNT) gF[id] = file; }
void snd_play(int id, bool loop) { ini(); if (id < 0 || id >= SND_COUNT) return; if (loop) gS[id].looping = true; else gS[id].plays++; }
void snd_stop(int id) { ini(); if (id < 0 || id >= SND_COUNT) return; gS[id].looping = false; gS[id].stops++; }
void snd_gain(int id, double g) { ini(); if (id >= 0 && id < SND_COUNT) gS[id].gain = g; }
void snd_pitch(int id, double p) { ini(); if (id >= 0 && id < SND_COUNT) gS[id].pitch = p; }
}  // namespace avx
}  // namespace t154

// terrain probe hook (avx.h)
#include "avx.h"
namespace t154 {
namespace avx {
static TerrainFn gTerrain = nullptr;
void set_terrain_probe(TerrainFn f) { gTerrain = f; }
// default (CORE answer to AVX-3): MSFS WASM has no terrain grid; probes within 0.5 NM of the aircraft are answered from
// its own ground elevation (elevation - y_agl = A:GROUND ALTITUDE), everything farther misses (xp154's no-terrain branch)
bool terrain_msl(double lat, double lon, double *e) {
  if (gTerrain) return gTerrain(lat, lon, e);
  static const SimRef s_la{"sim/flightmodel/position/latitude", -1}, s_lo{"sim/flightmodel/position/longitude", -1},
      s_el{"sim/flightmodel/position/elevation", -1}, s_agl{"sim/flightmodel/position/y_agl", -1};
  double la0 = s_la.get(), lo0 = s_lo.get();
  double dy = (lat - la0) * 60, dl = lon - lo0;
  if (dl > 180) dl -= 360; else if (dl < -180) dl += 360;
  double dx = dl * 60 * std::cos(la0 * M_PI / 180);
  if (dx * dx + dy * dy > 0.25) return false;
  *e = s_el.get() - s_agl.get();
  return true;
}
void local_offset_to_latlon(double lat0, double lon0, double dx, double dz, double *lat, double *lon) {
  const double M_PER_DEG = 6371000.0 * M_PI / 180.0;
  *lat = lat0 - dz / M_PER_DEG;
  double c = std::cos(lat0 * M_PI / 180.0);
  *lon = lon0 + (c > 1e-6 ? dx / (M_PER_DEG * c) : 0);
}
}  // namespace avx
}  // namespace t154

// panned panel click (avx.h snd_panned_click): xp154 inn_balance + dist gain, used by every *_panel.lua port
namespace t154 {
namespace avx {
void snd_panned_click(int idL, int idR, double panel_x, double panel_z, double dist_gain) {
  static const SimRef peZ{"sim/aircraft/view/acf_peZ", -1}, peX{"sim/aircraft/view/acf_peX", -1},
      head{"sim/graphics/view/pilots_head_psi", -1};
  double z = peZ.get() - 0.6142, x = peX.get(), hdg = head.get();
  double d = std::sqrt((panel_x - x) * (panel_x - x) + (panel_z - z) * (panel_z - z));
  if (d < 1) d = 1;
  double a = hdg + std::atan2(x - panel_x, z - panel_z) * 180 / M_PI;
  while (a > 180) a -= 360;
  while (a < -180) a += 360;
  double L = std::fmin(1, 0.2 / (d * d) + (1 + std::sin(a * M_PI / 180)));
  double R = std::fmin(1, 0.2 / (d * d) + (1 + std::sin(-a * M_PI / 180)));
  double dist = 1;
  if (z - panel_z != 0) dist = std::fmin(1, 1 / std::sqrt((z - panel_z) * (z - panel_z) + (x - panel_x) * (x - panel_x)) / dist_gain);
  snd_gain(idL, L * 1000 * dist); snd_gain(idR, R * 1000 * dist);
  snd_play(idL); snd_play(idR);
}
}  // namespace avx
}  // namespace t154

// file reader hook (avx.h AVX-4): default = CORE t154::read_file (async package files) with the AVX logical paths mapped
// ("xp/<f>" -> "xp/Aircraft/tu154m/<f>", "nav/..." as is); "work/<f>" = the writable \work\ folder (WASI fopen, as the
// EFB / looks prefs: small, rare). Writer (AVX-7) = \work\ fopen.
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace t154 {
namespace avx {
static FileReadFn gReader = nullptr;
void set_file_reader(FileReadFn f) { gReader = f; }
struct ReadSlot { bool used; FileDone done; void *ud; char path[128]; };
static ReadSlot gSlots[64];
static void core_done(const char *, const char *data, size_t len, void *ud) {
  ReadSlot *s = (ReadSlot *)ud;
  FileDone d = s->done; void *u = s->ud;
  char p[128]; std::memcpy(p, s->path, sizeof p);
  s->used = false;
  d(p, data, (unsigned)len, u);
}
static FILE *work_open(const char *name, const char *mode) {
  char p[160];
  std::snprintf(p, sizeof p, "\\work\\%s", name);
  FILE *f = std::fopen(p, mode);
  if (!f) { std::snprintf(p, sizeof p, "work/%s", name); f = std::fopen(p, mode); }
  return f;
}
void read_file(const char *path, FileDone done, void *ud) {
  if (gReader) { gReader(path, done, ud); return; }
  if (!std::strncmp(path, "work/", 5)) {
    FILE *f = work_open(path + 5, "rb");
    if (!f) { done(path, nullptr, 0, ud); return; }
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    char *b = n >= 0 ? (char *)std::malloc((size_t)n + 1) : nullptr;
    size_t got = b ? std::fread(b, 1, (size_t)n, f) : 0;
    std::fclose(f);
    if (!b) { done(path, nullptr, 0, ud); return; }
    b[got] = 0;
    done(path, b, (unsigned)got, ud);
    std::free(b);
    return;
  }
  ReadSlot *s = nullptr;
  for (auto &x : gSlots) if (!x.used) { s = &x; break; }
  if (!s) { done(path, nullptr, 0, ud); return; }
  s->used = true; s->done = done; s->ud = ud;
  std::snprintf(s->path, sizeof s->path, "%s", path);
  char rel[160];
  if (!std::strncmp(path, "xp/", 3) && std::strncmp(path, "xp/Aircraft/", 12)) std::snprintf(rel, sizeof rel, "xp/Aircraft/tu154m/%s", path + 3);
  else std::snprintf(rel, sizeof rel, "%s", path);
  ::t154::read_file(rel, core_done, s);
}
static FileWriteFn gWriter = nullptr;
void set_file_writer(FileWriteFn f) { gWriter = f; }
bool write_file(const char *path, const char *data, unsigned len) {
  if (gWriter) return gWriter(path, data, len);
  if (std::strncmp(path, "work/", 5)) return false;
  FILE *f = work_open(path + 5, "wb");
  if (!f) return false;
  bool ok = std::fwrite(data, 1, len, f) == len;
  std::fclose(f);
  return ok;
}
static HttpFn gHttp = nullptr;
void set_http(HttpFn f) { gHttp = f; }
bool http_request(const char *url, const char *post, HttpDone done, void *ud) { return gHttp ? gHttp(url, post, done, ud) : false; }
}  // namespace avx
}  // namespace t154
