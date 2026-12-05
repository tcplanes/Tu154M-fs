// Tu-154M native, stream AVX: shared helpers for the avionics ports (UNS-1 / uns_fms / NVU / radar / TAWS / TCAS /
// KAV-485 / WX radar / GNS430 / GTN750 logic). Owner: AVX session. Codes against src/core/t154.h only.
// Screen state for drawing (stream GFX) is in avx_screens.h; sound triggers for stream SND in avx_sound.h.
#pragma once
#include "../../core/t154.h"
#include <cmath>

namespace t154 {
namespace avx {

// system orders (t154.h table: main_panel 90, components 91..99 in main_panel.lua order; uns_logic 40)
enum {
  ORD_NAVDB = 39,     // navdb.cpp loader (own system)
  ORD_UNS_LOGIC = 40,
  ORD_TCAS = 92,      // INST_orders.md 02/12: 91 INST (.. door_panel), 92 tcas + taws, 93 INST (tks .. radio), 94 nvu
  ORD_TAWS = 92,      // (taws.cpp links before tcas.cpp: independent, no shared state)
  ORD_NVU = 94,       // ABSU (INST 96) reads NVU outputs of the same frame
  ORD_RADAR = 97,     // after INST 96 (absu, misc_lamps, water_panel) and ANIM vent 95
  ORD_GNS = 98,       // gns430, gtn750, kav485, uns1: file order g < g < k < u = xp154 order
  ORD_KAV = 98,
  ORD_UNS1 = 98,
  ORD_RADAR_TEST = 99, // after uns1 (with INST misc_fails 99: independent)
};

inline double lua_mod(double a, double b) { return a - std::floor(a / b) * b; }   // Lua a % b
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline double b2i(bool b) { return b ? 1.0 : 0.0; }
inline double sgn(double x) { return x >= 0 ? 1.0 : -1.0; }   // xp154 sign()
// xp154 global interpolate(tbl, value): tbl = {{x, y}, ...} ascending x, extrapolates past the last key (slope 1!)
inline double interpolate(const double (*t)[2], int n, double value) {
  double lastA = 0, lastR = 0;
  for (int i = 0; i < n; i++) {
    if (value == t[i][0]) return t[i][1];
    if (value < t[i][0]) {
      double d = t[i][0] - lastA;
      if (d == 0) return t[i][1];
      return lastR + (value - lastA) / d * (t[i][1] - lastR);
    }
    lastA = t[i][0]; lastR = t[i][1];
  }
  return value - lastA + lastR;
}
// xp154 line(x, x1, y1, x2, y2)
inline double line(double x, double x1, double y1, double x2, double y2) {
  return (x2 - x1 != 0) ? (x - x1) * (y2 - y1) / (x2 - x1) + y1 : 0;
}

// sim dataref handle: resolves the name once (no string work per frame beyond the core's cached lookup)
struct SimRef {
  const char *name; int idx;
  double get() const { return ::t154::sim(name, idx); }
  void set(double v) const { ::t154::sim_set(name, v, idx); }
};

// terrain elevation (m MSL) at lat / lon: xp154 sasl.probeTerrain + localToWorld. false = probe missed (xp154: no
// location returned). The provider is set by CORE / sim (requests_CORE_AVX.md AVX-3); none set = always missed.
typedef bool (*TerrainFn)(double lat, double lon, double *elev_m);
void set_terrain_probe(TerrainFn f);
bool terrain_msl(double lat, double lon, double *elev_m);
// X-Plane local x / z offset (m, x east, z south) from the aircraft -> lat / lon (flat earth around the aircraft)
void local_offset_to_latlon(double lat0, double lon0, double dx, double dz, double *lat, double *lon);

// AVX-4: async read of a package data file (CORE: fsIO in the wasm module, stdio in the desk twin). Paths are logical:
//   "nav/Custom Data/<file>", "nav/Resources/default data/<file>" (navpack.js layout, PRIVATE nav data), "xp/<file>"
//   (aircraft files: mag_dec.dat, rsbn.dat). The reader calls done() once, later (any frame), data = nullptr when the
//   file does not exist; data is only valid during the call. No reader set = every file missing.
typedef void (*FileDone)(const char *path, const char *data, unsigned len, void *ud);
typedef void (*FileReadFn)(const char *path, FileDone done, void *ud);
void set_file_reader(FileReadFn f);
void read_file(const char *path, FileDone done, void *ud);
// AVX-7: write a package work file (persistence: UNS save files, CDU look). Logical path "work/<file>". false = not
// written (no writer set: nothing persists, as xp154 without a writable output folder).
typedef bool (*FileWriteFn)(const char *path, const char *data, unsigned len);
void set_file_writer(FileWriteFn f);
bool write_file(const char *path, const char *data, unsigned len);
// AVX-8: HTTP request (UNS datalink: Hoppie ACARS / CPDLC, SimBrief OFP), async. post = nullptr: GET. done() once, from
// a later frame; body valid during the call. false = no HTTP provider (the request is not sent).
typedef void (*HttpDone)(bool ok, const char *body, unsigned len, const char *err, void *ud);
typedef bool (*HttpFn)(const char *url, const char *post, HttpDone done, void *ud);
void set_http(HttpFn f);
bool http_request(const char *url, const char *post, HttpDone done, void *ud);

// xp154 inn_balance() + distance gain click (the panned L/R sample pair of a panel at panel_x / panel_z, cockpit m):
// gains = balance * 1000 * min(1, 1 / dist / dist_gain), then both played once
void snd_panned_click(int idL, int idR, double panel_x, double panel_z, double dist_gain);

}  // namespace avx
}  // namespace t154
