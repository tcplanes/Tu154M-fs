// Tu-154M systems bridge, stream BR-SC: hardware throttle / gear keys -> core (exe build of src/core/msfs_io.cpp's
// key half, which is wasm-only). plat::io_init registers the same handler with register_key_event_handler_EX1 (sc_api.cpp);
// sc_api feeds it from the SimLink key notes once a handler exists AND the loaded aircraft is the Tu154M-fs aircraft
// (watch_keys on a maskable, highest-priority notification group -> the core sees the hardware first).
// Keep the switch identical to msfs_io.cpp hw_key (CORE): same scaling, same events.
#include <MSFS/MSFS.h>
#include <MSFS/Legacy/gauges.h>
#include <MSFS/Types/MSFS_EventsEnum.h>
#include <cstdint>
#include "core_int.h"
#include "sc_bridge.h"

#include "hw_keys.inc"   // hw_key() + kNames[], shared with the wasm build (src/core/msfs_sc.cpp)

namespace t154 {
namespace bridge {
const char *const *hw_key_names(int *n) { if (n) *n = (int)(sizeof kNames / sizeof kNames[0]); return kNames; }
}  // namespace bridge
namespace plat {
// called by msfs.cpp after core_boot (needs T154_BRIDGE there, requests_CORE.md BR-SC-1)
void io_init() {
  static bool done = false;
  if (done) return;
  done = true;
  register_key_event_handler_EX1((GAUGE_KEY_EVENT_HANDLER_EX1)hw_key, nullptr);
}
}  // namespace plat
}  // namespace t154
