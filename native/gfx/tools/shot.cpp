// GFX stream offline renderer: boots the desktop twin (TEST's msfs mock + the whole native module), drives frames, holds
// datarefs, then draws gauge 0 (TU154_PANEL 4096x3096) / 1 (TU154_EFB 1536x1536) through the SDK NanoVG on the software
// fsRender (src/gfx/desk_render.cpp) and writes PNGs. Script lines (file argv[1], '#' comments):
//   frames N                 run N core frames (holds applied before each)
//   avar V NAME...           set an A: var in the mock (name may contain spaces), e.g. avar 52.17 PLANE LATITUDE
//   hold NAME VALUE          dataref (custom or sim/...) forced before every frame and draw; "unhold NAME"
//   set NAME VALUE           one write now
//   unsfpl ORIG DEST [WPT ...] UNS-1 FMS1 flight plan origin, waypoints, destination (nav database lookups) + LNAV link
//   lvar NAME VALUE          cockpit L:var write
//   cmd NAME                 command BEGIN+END
//   touch AREA X Y           EFB/paper touch at 0..1 (Y down) = L:T154_TOUCH_<AREA>_* press + release (2 frames)
//   shot G FILE [X Y W H]    draw gauge G, save PNG (optional crop, texture px y up)
//   time G N                 N draws with a null renderer: avg/max ms of the gfx code (CPU)
//   rtime G N                N draws with the software renderer (bridge exe cost) + per-screen ms
//   BR-VIEW: vstart PORT | vrec FILE G | vrecclose | vwait G SEC | vrun G N [HZ [DATAREF STEP]] | vserve SEC | vref FILE | vstop
#include <MSFS/MSFS.h>
#include <MSFS/MSFS_Core.h>
#include <MSFS/MSFS_GaugeContext.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "twin.h"
#include "mock.h"
#include "t154.h"
#include "../../src/gfx/desk_render.h"
#include "../../src/sys/avx/uns.h"
#include "../../src/sys/avx/nvu.h"
#include "../../bridge/view.h"
#include "../../bridge/view_int.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

extern "C" bool tu154_panel_gauge_draw(FsContext, sGaugeDrawData *);
extern "C" bool tu154_efb_gauge_draw(FsContext, sGaugeDrawData *);
namespace t154 { namespace scr { void stats(void (*cb)(const char *, double)); } }
extern "C" bool tu154_efb_gauge_init(FsContext, sGaugeInstallData *);
namespace t154 { namespace scr { void stats(void (*cb)(const char *, double)); } }

// host logging of the bridge exe (host_main.cpp) for the view stream in this tool: stdout
#include <cstdarg>
namespace t154 { namespace bridge {
void host_log(const char *tag, const char *msg) { printf("[%s] %s\n", tag, msg); }
void host_logf(const char *tag, const char *fmt, ...) { char b[1024]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); host_log(tag, b); }
void host_crumb(const char *) {}
} }

struct Hold { std::string n; double v; };
static std::vector<Hold> g_holds;
static void apply_holds() {
  for (auto &h : g_holds) {
    if (!h.n.compare(0, 4, "sim/") && h.n.compare(0, 11, "sim/custom/")) t154::sim_set(h.n.c_str(), h.v);
    else t154::set((t154::D)t154::dyn(h.n.c_str(), 'f'), h.v);
  }
}
static void draw(int gauge) {
  apply_holds();
  sGaugeDrawData d{};
  d.winWidth = d.fbWidth = gauge ? 1536 : 4096;
  d.winHeight = d.fbHeight = gauge ? 1536 : 3096;
  stub_set_size(d.winWidth, d.winHeight);
  if (!g_stub_null) stub_clear(0, 0, 0, 0);
  if (gauge) tu154_efb_gauge_draw((FsContext)2, &d); else tu154_panel_gauge_draw((FsContext)1, &d);
}

namespace t154 { namespace g { int images_loading(); } }
// draw until every lazily loaded image is resident (the gauge loads a few per frame, as in the sim)
static void warm(int gauge) {
  for (int i = 0; i < 400; i++) { draw(gauge); if (!t154::g::images_loading()) break; }
}

// unsfpl: a UNS-1 flight plan in FMS1 straight through the AVX model (test setup only)
static void uns_fpl(std::istringstream &s) {
  using namespace t154::avx::uns;
  FmsWith w(1);
  std::string o, d, x;
  s >> o >> d;
  Wpt a;
  if (get_airport(o.c_str(), &a)) set_origin(a); else printf("unsfpl: no airport %s\n", o.c_str());
  if (get_airport(d.c_str(), &a)) set_dest(a); else printf("unsfpl: no airport %s\n", d.c_str());
  while (s >> x) {
    Wpt wp; double la = POS.lat, lo = POS.lon;
    if (find_wpt(x.c_str(), &la, &lo, "", &wp)) fpl_insert(dest_index(), item_wpt(wp)); else printf("unsfpl: no waypoint %s\n", x.c_str());
  }
  fpl_changed("gfx shot");
  lnav_autolink("gfx shot");
  printf("unsfpl: %d items\n", FPL.n);
}

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: gfx_shot script.txt [outdir]\n"); return 2; }
  std::string out = argc > 2 ? argv[2] : ".";
  desk::av_defaults();
  desk::set_log_echo(getenv("GFX_LOG") != nullptr);
  desk::Twin tw;
  std::string err;
  if (!tw.boot(600, err)) { fprintf(stderr, "boot: %s\n", err.c_str()); return 1; }
  sGaugeInstallData gi{};
  tu154_efb_gauge_init((FsContext)2, &gi);
  std::ifstream f(argv[1]);
  std::string line;
  int fails = 0;
  while (std::getline(f, line)) {
    std::istringstream s(line);
    std::string c;
    if (!(s >> c) || c[0] == '#') continue;
    if (c == "frames") { int n; s >> n; for (int i = 0; i < n; i++) { apply_holds(); tw.frame(); } }
    else if (c == "hold") { Hold h; s >> h.n >> h.v; bool found = false; for (auto &x : g_holds) if (x.n == h.n) { x.v = h.v; found = true; } if (!found) g_holds.push_back(h); }
    else if (c == "unhold") { std::string n; s >> n; for (size_t i = 0; i < g_holds.size(); i++) if (g_holds[i].n == n) { g_holds.erase(g_holds.begin() + i); break; } }
    else if (c == "set") { Hold h; s >> h.n >> h.v; g_holds.push_back(h); apply_holds(); g_holds.pop_back(); }
    else if (c == "avar") { std::string n, rest; double v; s >> v; std::getline(s, rest); n = rest.substr(rest.find_first_not_of(" ")); desk::av_put(n, v); }
    else if (c == "unsfpl") uns_fpl(s);
    else if (c == "nvuplan") {   // nvuplan NAME: clear the NVU plan, set its name
      auto &m = t154::avx::nvu_plan_edit(); std::string n; s >> n;
      snprintf(m.plan_name, sizeof m.plan_name, "%s", n.c_str()); m.n_legs = 0;
    }
    else if (c == "nvuleg") {    // nvuleg NAME S Z DTK: append a leg, rebuild (nvu_plan_changed)
      auto &m = t154::avx::nvu_plan_edit(); std::string n; double S, Z, D; s >> n >> S >> Z >> D;
      if (m.n_legs < 10) { auto &l = m.legs[m.n_legs++]; snprintf(l.name, sizeof l.name, "%s", n == "-" ? "" : n.c_str()); l.S = S; l.Z = Z; l.DTK = D; }
      t154::avx::nvu_plan_changed();
    }
    else if (c == "nvudump") {
      auto &m = t154::avx::nvu_screen();
      printf("nvu: legs %d dep %d arr %d\n", m.n_legs, m.dep.valid, m.arr.valid);
      for (int i = 0; i < m.n_legs; i++) {
        printf(" leg %d valid %d n %d\n", i, m.leg_cache[i].valid, m.leg_cache[i].n);
        for (int k = 0; k < m.leg_cache[i].n; k++) { auto &v = m.leg_cache[i].nav[k]; printf("  t%d %s [%s] s %.1f z %.1f f %.0f\n", v.type, v.id, v.name, v.s, v.z, v.freq); }
      }
    }
    else if (c == "nvueditor") { if (!t154::avx::nvu_screen().editor_visible) t154::avx::nvu_plan_edit().editor_visible = true; }
    else if (c == "lvar") { std::string n; double v; s >> n >> v; desk::lv_cockpit_set(n, v); }
    else if (c == "cmd") { std::string n; s >> n; t154::run_command_name(n.c_str(), t154::BEGIN); t154::run_command_name(n.c_str(), t154::END); }
    else if (c == "touch") {
      std::string a; double x, y; s >> a >> x >> y;
      std::string p = "T154_TOUCH_" + a + "_";
      desk::lv_cockpit_set(p + "X", x); desk::lv_cockpit_set(p + "Y", y);
      desk::lv_cockpit_set(p + "CNT", desk::lv_get(p + "CNT") + 1); desk::lv_cockpit_set(p + "HELD", 1);
      draw(0); apply_holds(); tw.frame();
      desk::lv_cockpit_set(p + "HELD", 0);
      draw(0); apply_holds(); tw.frame();
    }
    else if (c == "shot") {
      int gauge; std::string name; s >> gauge >> name;
      int x = 0, y = 0, w = 0, h = 0;
      s >> x >> y >> w >> h;
      warm(gauge);
      std::vector<uint8_t> px; stub_read_rgba8(px);
      int W = stub_width(), H = stub_height();
      if (w <= 0 || h <= 0) { x = 0; y = 0; w = W; h = H; }
      std::vector<uint8_t> crop((size_t)w * h * 4);
      int top = H - (y + h);   // y up -> row
      for (int r = 0; r < h; r++)
        for (int k = 0; k < w; k++) {
          int sx = x + k, sy = top + r;
          for (int q = 0; q < 4; q++) crop[((size_t)r * w + k) * 4 + q] = (sx >= 0 && sy >= 0 && sx < W && sy < H) ? px[((size_t)sy * W + sx) * 4 + q] : 0;
        }
      // composite onto opaque grey for viewing (alpha 0 = transparent white on the panel)
      for (size_t i = 0; i < crop.size(); i += 4) {
        float a = crop[i + 3] / 255.f;
        for (int q = 0; q < 3; q++) crop[i + q] = (uint8_t)(crop[i + q] * a + 64 * (1 - a));
        crop[i + 3] = 255;
      }
      std::string p = out + "/" + name;
      bool ok = png_write(p.c_str(), w, h, crop.data());
      printf("shot %s %dx%d %s\n", p.c_str(), w, h, ok ? "ok" : "FAILED");
      if (!ok) fails++;
    }
    else if (c == "time") {
      int gauge, n; s >> gauge >> n;
      warm(gauge);   // resources resident
      t154::scr::stats([](const char *, double) {});   // drop the warm-up samples
      g_stub_null = true;
      double sum = 0, mx = 0;
      for (int i = 0; i < n; i++) {
        auto t0 = std::chrono::high_resolution_clock::now();
        draw(gauge);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - t0).count();
        sum += ms; if (ms > mx) mx = ms;
        apply_holds(); tw.frame();
      }
      g_stub_null = false;
      printf("time gauge %d: avg %.3f ms, max %.3f ms over %d draws\n", gauge, sum / n, mx, n);
      t154::scr::stats([](const char *nm, double ms) { printf("  %-24s %.3f ms\n", nm, ms); });
    }
    else if (c == "rtime") {   // rtime G N: N draws with the software renderer + read-out (bridge exe cost)
      int gauge, n; s >> gauge >> n;
      warm(gauge); t154::scr::stats([](const char *, double) {});
      double sum = 0, mx = 0, rs = 0;
      std::vector<uint8_t> px;
      for (int i = 0; i < n; i++) {
        auto t0 = std::chrono::high_resolution_clock::now();
        draw(gauge);
        auto t1 = std::chrono::high_resolution_clock::now();
        stub_read_rgba8(px);
        auto t2 = std::chrono::high_resolution_clock::now();
        double ms = std::chrono::duration<double, std::milli>(t2 - t0).count();
        rs += std::chrono::duration<double, std::milli>(t2 - t1).count();
        sum += ms; if (ms > mx) mx = ms;
        apply_holds(); tw.frame();
      }
      printf("rtime gauge %d: avg %.2f ms (read-out %.2f), max %.2f ms over %d draws\n", gauge, sum / n, rs / n, mx, n);
      t154::scr::stats([](const char *nm, double ms) { if (ms > 0.2) printf("  %-24s %.2f ms\n", nm, ms); });
      StubCounters c0 = g_stub; draw(gauge);
      printf("  calls/frame: fills %d strokes %d triangles %d\n", g_stub.fills - c0.fills, g_stub.strokes - c0.strokes, g_stub.triangles - c0.triangles);
    }
    // ---- BR-VIEW stream (bridge/view_*.cpp) ----
    else if (c == "vstart") { int port; s >> port; bool ok = t154::bridge::view_start(port); printf("vstart %d %s\n", port, ok ? "ok" : "FAILED (port busy)"); if (!ok) fails++; }
    else if (c == "vrec") {   // vrec FILE G [png]: record gauge G (png = as the MSFS gauge asks: PNG / SOLID tiles)
      std::string p, fmt; int g; s >> p >> g >> fmt; p = out + "/" + p;
      bool ok = t154::bridge::view::rec_open(p.c_str(), g, fmt == "png");
      printf("vrec %s %s%s\n", p.c_str(), ok ? "ok" : "FAILED", fmt == "png" ? " (png)" : ""); if (!ok) fails++;
    }
    else if (c == "vrecclose") t154::bridge::view::rec_close();
    else if (c == "vwait") {   // vwait G SECONDS: serve until a WebSocket client shows gauge G
      int g; double sec; s >> g >> sec;
      auto t0 = std::chrono::steady_clock::now();
      while (t154::bridge::view::ws_count(g) == 0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < sec) { t154::bridge::view_poll(); Sleep(5); }
      printf("vwait gauge %d: %d client(s)\n", g, t154::bridge::view::ws_count(g));
    }
    else if (c == "vrun") {    // vrun G N [PACE_HZ [DATAREF STEP]]: N frames: core frame + render + view_frame + poll
      int g, n; double hz = 0; std::string ref; double step = 0;
      s >> g >> n; s >> hz >> ref >> step;
      double rv = 0;
      for (auto &h : g_holds) if (h.n == ref) rv = h.v;
      double rsum = 0, rmax = 0;
      auto tp = std::chrono::steady_clock::now();
      for (int i = 0; i < n; i++) {
        if (!ref.empty()) { rv += step; bool f2 = false; for (auto &h : g_holds) if (h.n == ref) { h.v = rv; f2 = true; } if (!f2) g_holds.push_back({ref, rv}); }
        apply_holds(); tw.frame();
        auto t0 = std::chrono::high_resolution_clock::now();
        draw(g);
        const uint8_t *fb = stub_fb_premul();
        double rms = std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - t0).count();
        rsum += rms; if (rms > rmax) rmax = rms;
        t154::bridge::view_frame(g, fb, stub_width(), stub_height(), stub_width() * 4);
        t154::bridge::view_poll();
        { static int nm = 0; t154::bridge::ViewMouse m; while (t154::bridge::view_mouse(&m)) if (nm++ < 40) printf("vrun mouse: gauge %d x %.1f y %.1f flags %08x\n", m.gauge, m.x, m.y, m.flags); }
        if (hz > 0) {   // pace like the host (and keep the socket pumped)
          tp += std::chrono::microseconds((long long)(1e6 / hz));
          while (std::chrono::steady_clock::now() < tp) { t154::bridge::view_poll(); Sleep(1); }
        }
      }
      auto st = t154::bridge::view::stats(g, true);
      int f = st.frames ? st.frames : 1;
      printf("vrun gauge %d: %d frames, render avg %.2f max %.2f ms | view avg %.2f ms (hash %.2f, encode+queue %.2f) max %.2f ms | "
             "render+view avg %.2f ms | tiles changed %lld sent %lld | %.1f MB sent (raw %.1f MB) | skipped %d\n",
             g, n, rsum / n, rmax, st.total_ms / f, st.hash_ms / f, st.enc_ms / f, st.max_ms, rsum / n + st.total_ms / f,
             st.tiles_changed, st.tiles_sent, st.bytes_sent / 1048576.0, st.raw_bytes / 1048576.0, st.skipped);
    }
    else if (c == "vserve") {  // vserve SECONDS: keep serving (no new frames)
      double sec; s >> sec;
      auto t0 = std::chrono::steady_clock::now();
      int nm = 0;
      while (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < sec) {
        t154::bridge::view_poll();
        t154::bridge::ViewMouse m;
        while (t154::bridge::view_mouse(&m)) if (nm++ < 40) printf("vserve mouse: gauge %d x %.1f y %.1f flags %08x\n", m.gauge, m.x, m.y, m.flags);
        Sleep(2);
      }
      printf("vserve: %d mouse events, clients panel %d efb %d\n", nm, t154::bridge::view_clients(0), t154::bridge::view_clients(1));
      fflush(stdout);
    }
    else if (c == "vref") {    // vref FILE: the current framebuffer as straight RGBA (what the gauge canvas must hold) + FNV-1a
      std::string p; s >> p; p = out + "/" + p;
      std::vector<uint8_t> px; stub_read_rgba8(px);
      for (size_t i = 0; i < px.size(); i += 4) if (!px[i + 3]) px[i] = px[i + 1] = px[i + 2] = 0;
      uint32_t hsh = 2166136261u; for (uint8_t b : px) { hsh ^= b; hsh *= 16777619u; }
      FILE *fo = fopen(p.c_str(), "wb"); if (fo) { fwrite(px.data(), 1, px.size(), fo); fclose(fo); }
      printf("vref %s %dx%d fnv %08x\n", p.c_str(), stub_width(), stub_height(), hsh);
    }
    else if (c == "vstop") t154::bridge::view_stop();
    else { fprintf(stderr, "unknown: %s\n", line.c_str()); fails++; }
  }
  for (auto &l : desk::log_lines()) if (l.find("gfx") != std::string::npos) printf("log: %s\n", l.c_str());
  return fails ? 1 : 0;
}
