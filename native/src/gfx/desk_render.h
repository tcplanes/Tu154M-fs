// GFX desktop renderer API (T154_DESK only; see desk_render.cpp)
#pragma once
#include <stdint.h>
#include <vector>
struct StubCounters { int fills = 0, strokes = 0, triangles = 0, creates = 0, updates = 0, updateBytes = 0; };
extern StubCounters g_stub;
void stub_clear(float r, float g, float b, float a);
void stub_set_size(int w, int h);
int stub_width();
int stub_height();
void stub_read_rgba8(std::vector<uint8_t>& out);   // straight alpha, row 0 = top
const uint8_t* stub_fb_premul();                  // the framebuffer itself: premultiplied RGBA8, row 0 = top, stride W*4 (no copy)
int stub_tex_count();
bool png_write(const char* path, int w, int h, const uint8_t* rgba);
extern bool g_stub_null;   // true: fsRender calls do nothing (CPU timing of the gfx code only)

// PERF 03/12 - recorded jobs (bridge exe): with desk_set_deferred(true) the fsRender* calls are only recorded between
// desk_record_begin / desk_record_end (texture ops made outside are queued for the next job) and desk_raster() draws a
// job later, on any ONE thread at a time, in parallel horizontal bands (raster pool, T154_RASTER_THREADS, default half
// the cores up to 8). Unchanged bands of the same owner's framebuffer are not redrawn. After desk_raster,
// stub_fb_premul() / stub_width() / stub_height() describe that job's framebuffer (on the raster thread).
struct DeskJob;
struct DeskJobStats { int cmds = 0, segs = 0, tex_ops = 0, bands = 0, bands_drawn = 0; long long vert_bytes = 0; std::vector<uint8_t> dirty; };   // dirty[band] = redrawn (band = 64 rows)
void desk_set_deferred(bool on, bool async);   // async: desk_raster runs on another thread (nothing immediate outside a record window)
void desk_raster_threads(int n);   // before the first desk_raster; 0 = auto
void desk_record_begin(int owner, int w, int h, float r, float g, float b, float a);   // + clear colour (straight)
DeskJob *desk_record_end();
void desk_raster(DeskJob *job, DeskJobStats *st);
void desk_job_free(DeskJob *job);
