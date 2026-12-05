// Tu-154M native - shared cockpit seams in the core frame (implemented by native/bridge/share_link.cpp).
// All pointers nullptr = solo flight: no cost, no behaviour change.
#pragma once

namespace t154 {
namespace schook {
// lv_pull start (slave: run the host's broadcast commands; host: inject the slaves' cockpit inputs)
extern void (*pre_pull)();
// true while this PC is crew (slave) in a shared cockpit: local automatics that would fight the host's state stay off
extern bool slave;
// true on host and crew while a shared cockpit session runs (X-Plane: tu154sc/active = 1)
extern bool session;
// 04/12 user (UNS / MFD screens differ on the crew PC): plain-data system state kept outside the dataref store (UNS-1 FMS
// instances, MFD-640 state, ...) registered here; the host streams these memory regions, a slave copies them in every frame.
// Regions must hold no pointers. Register at static init (blob_add), read by bridge/share_link.cpp.
struct Blob { const char *name; void *p; int n; };
void blob_add(const char *name, void *p, int n);
int blob_count();
const Blob &blob(int i);
// lv_pull is about to apply a cockpit input. kind = LvKind (LV_DREF / LV_CMD_HOLD / LV_CMD_ONCE / LV_SIM), name = dataref
// or command, idx = dataref index (-1 none), lvar = the cockpit L:var, v = its raw value. true = consumed: the input is
// forwarded to the host and NOT applied here (lv_pull still does the L:var bookkeeping: -1 / once counters back to 0)
extern bool (*input)(int kind, const char *name, int idx, const char *lvar, double v);
// lv_pull dispatched a cockpit command phase (host: broadcast to the slaves)
extern void (*cmd)(const char *name, int phase);
// after sys_update_all, before sim_frame_end / lv_push (host: publish the state; slave: adopt the host's state)
extern void (*post_systems)();
// 05/12 user (crew taps on the 3D tablet did nothing): a 3D screen touch (gfx_main.cpp touch_poll, area = kTouch index,
// kind = scr mouse kind). true = apply here. Host: broadcast + apply; crew: sent to the host only (it comes back from there).
extern bool (*touch)(int area, int kind, float x, float y, float v);
// the next touch from the crew / host to replay here (false = none left)
extern bool (*touch_remote)(int *area, int *kind, float *x, float *y, float *v);
// dyn scalars (names built at run time): count and name of dyn slot j (state id = D_COUNT + j)
int dyn_count();
const char *dyn_name(int j);
int arr_base();   // state id of array element 0 (D_COUNT + DYN_MAX): array element k = arr_base() + k
}  // namespace schook
}  // namespace t154
