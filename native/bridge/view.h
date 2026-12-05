// Tu-154M systems bridge (BRIDGE.md) - display stream between gfx (software-rendered in the exe) and the HTML gauges
// in the sim. CORE owns this header; BR-VIEW implements it (bridge/view_*.cpp) and documents the wire format in
// bridge/PROTOCOL_VIEW.md. Gauge 0 = panel (4096 x 3096), 1 = EFB (1536 x 1536), same numbering as gfx.
#pragma once
#include <cstdint>

namespace t154 {
namespace bridge {

bool view_start(int port);                          // WebSocket server on 127.0.0.1:port (47155); false = port busy
void view_stop();
int view_clients(int gauge);                        // connected HTML gauges showing `gauge` (0 = nobody: skip drawing it)
// one rendered frame of `gauge` (RGBA8, top row first). The stream diffs it against the last frame sent to each
// client and sends the changed tiles (non-blocking: a slow client gets fewer, never stale, frames).
void view_frame(int gauge, const uint8_t *rgba, int w, int h, int stride);
// PERF 03/12: the same, with a hint: row_dirty[i] == 0 = tile row i (64 px rows) unchanged since this gauge's last frame
// (desk_raster band skipping); safe to call from a render thread (view_poll / view_frame are serialised internally).
void view_frame_rows(int gauge, const uint8_t *rgba, int w, int h, int stride, const uint8_t *row_dirty, int nrows);
// pump the server (accept, read client messages, write queued data). Called every host loop iteration.
void view_poll();
// mouse from a gauge (EFB pop-out window): gauge px, y down, flags = MSFS MOUSE_* bits. Returns false when empty.
// perf stats (--stats): tiles and bytes queued by view_frame since the last call, then reset (CORE request to BR-VIEW)
void view_take_stats(int *tiles, long long *bytes);
struct ViewMouse { int gauge; float x, y; unsigned flags; };
bool view_mouse(ViewMouse *out);

}  // namespace bridge
}  // namespace t154
