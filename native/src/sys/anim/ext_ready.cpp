// Tu-154M native (03/12, exterior fix): tu154b2/custom/HOST_READY = 1 while the native systems run.
// Every animation of the exterior model reads (L:T154_HOST_READY) if{ (L:T154_...) } els{ <stock SimVar fallback> }
// (contract/ext_drefs.csv). Nothing wrote it, so the exterior always used the stock fallbacks. Those have no service-
// door / cargo-door / cap / chock / GSE state, a binary bogie tilt, and the hide_antenna gate read 0 = antenna shown on
// every livery (xp154 default has_antenna "NO"). native/tools/gen_core.js (EXT-1) now publishes the exterior L:vars,
// HOST_READY included. The dataref is not created by xp154 (it is a dyn slot); the published L: follows it each frame.
#include "../../core/t154.h"
#include "../../core/core_int.h"

namespace t154 {
namespace ext_ready {
static double *p_ready;
static void init() { p_ready = slot_of("tu154b2/custom/HOST_READY", -1); *p_ready = 1; }
static void update() { *p_ready = 1; }
}  // namespace ext_ready
}  // namespace t154

T154_SYSTEM(ext_ready, 111, ::t154::ext_ready::init, ::t154::ext_ready::update)
