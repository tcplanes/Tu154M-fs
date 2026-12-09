#pragma once
#include <stdint.h>
#include <vector>
struct StubCounters { int fills = 0, strokes = 0, triangles = 0, creates = 0, updates = 0, updateBytes = 0; };
extern StubCounters g_stub;
void stub_clear(float r, float g, float b, float a);
void stub_set_size(int w, int h);
int stub_width();
int stub_height();
void stub_read_rgba8(std::vector<uint8_t>& out);
const uint8_t* stub_fb_premul();
int stub_tex_count();
bool png_write(const char* path, int w, int h, const uint8_t* rgba);
extern bool g_stub_null;

struct DeskJob;
struct DeskJobStats { int cmds = 0, segs = 0, tex_ops = 0, bands = 0, bands_drawn = 0; long long vert_bytes = 0; std::vector<uint8_t> dirty; };
void desk_set_deferred(bool on, bool async);
void desk_raster_threads(int n);
void desk_record_begin(int owner, int w, int h, float r, float g, float b, float a);
DeskJob *desk_record_end();
void desk_raster(DeskJob *job, DeskJobStats *st);
void desk_job_free(DeskJob *job);
