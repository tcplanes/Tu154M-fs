// Tu-154M shared cockpit (host <-> slave) - what host_main.cpp calls. Design: native/status/SHARE.md.
#pragma once

namespace t154 {
namespace bridge {

class SimLink;

// wraps the exe's SimLink. Without a session it is a pure pass-through. Options (also from the in-sim menu, L:T154SC_*):
//   --sc-host            start a session as HOST at launch      --sc-join CODE   join session CODE as SLAVE at launch
//   --sc-name NAME       crew name shown to the others          --sc-cfg PATH    relay settings file for the offline
//   test harness only (host, port [, password, name]); players enter host + port in the menu, Shared > Server
SimLink *share_wrap(SimLink *inner, int argc, char **argv);

// EFB / panel mouse from the view stream: false = consumed (a slave sends it to the host instead of applying it).
bool share_mouse_local(int gauge, float x, float y, unsigned flags);
// mouse events from the session to apply now (host: slaves' clicks; slave: the host's broadcast). false = none left.
bool share_mouse_remote(int *gauge, float *x, float *y, unsigned *flags);

}  // namespace bridge
}  // namespace t154
