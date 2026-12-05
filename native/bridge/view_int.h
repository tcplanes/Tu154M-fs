// Tu-154M systems bridge, BR-VIEW internals (bridge/view_*.cpp). Public API: view.h (CORE). Wire format:
// bridge/PROTOCOL_VIEW.md. Not for other streams; the GFX test tools (native/gfx/tools/view_*.cpp) use the stats and the
// recorder.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace t154 {
namespace bridge {
namespace view {

constexpr int TILE = 64;
constexpr int MAX_GAUGES = 2;
constexpr size_t MSG_MAX = 1 << 20;        // tile messages are cut at ~1 MB
constexpr size_t TX_HIGH = 4u << 20;       // a client with more than this queued skips frames (gets the newest later)

// ---- transport (view_ws.cpp) ----------------------------------------------------------------------------------------
struct Client;                              // one WebSocket connection (or the recorder)
bool ws_start(int port);
void ws_stop();
void ws_poll();                             // accept, handshake, read, write
void ws_flush();                            // write queued data only (PERF 03/12, under the view lock)
int ws_count(int gauge);
bool ws_png(Client *c);                     // the client asked for PNG tiles (FULL flags bit0)
size_t ws_queued(Client *c);                // bytes not yet written to the socket
void ws_send(Client *c, const uint8_t *msg, size_t n);   // one binary message
template <class F> void ws_each(F f);       // (Client *, int gauge, bool &want_full) for every open client
void ws_each_impl(void (*cb)(Client *, int, bool &, void *), void *u);
template <class F> void ws_each(F f) { ws_each_impl([](Client *c, int g, bool &w, void *u) { (*(F *)u)(c, g, w); }, &f); }
uint32_t *ws_sent(Client *c, size_t ntiles); // per-client tile generation last sent (resized + zeroed on first use)
// client -> server messages, delivered by ws_poll
void on_full_request(Client *c);
void on_mouse(int gauge, int kind, float x, float y, uint32_t flags);
// recorder: a virtual client of `gauge` whose messages go to a file ([u32 length][message] ...)
bool rec_open(const char *path, int gauge, bool png = false);
void rec_close();

// ---- stream (view_stream.cpp) ---------------------------------------------------------------------------------------
struct Stats {
  int frames = 0;             // view_frame calls with at least one client
  double hash_ms = 0, enc_ms = 0, total_ms = 0, max_ms = 0;   // sums (avg = / frames), max of total
  long long tiles_changed = 0, tiles_sent = 0, bytes_sent = 0, raw_bytes = 0;
  int skipped = 0;            // client-frames skipped because the client was backlogged
};
Stats stats(int gauge, bool reset);
std::vector<uint8_t> hello(int gauge);      // the HELLO message for a new client

}  // namespace view
}  // namespace bridge
}  // namespace t154
