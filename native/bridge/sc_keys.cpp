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

namespace t154 {
void hw_yoke(int axis, double v);        // 0 elevator, 1 ailerons, 2 rudder; raw / 16383 (absu_servo.cpp)
void hw_yoke_step(int axis, double d);   // keyboard step, + = nose up / right
void hw_yoke_center(int mask);           // bit0 elevator, bit1 ailerons, bit2 rudder
void hw_trim_step(int axis, int dir);    // trim switch held (trimmers.cpp): 0 pitch + nose up, 1 roll, 2 yaw (+ right)
void hw_trim_set(int axis, double v);    // absolute trim -1..1
}

namespace {
void hw_key(ID32 ev, UINT32 d0, UINT32, UINT32, UINT32, UINT32, PVOID) {
  const double sv = (double)(int32_t)d0;
  const double ax = (sv + 16384.0) / 32768.0;   // -16384..16384 axis
  const double ab = sv / 16383.0;               // 0..16383 absolute
  using t154::hw_throttle; using t154::hw_throttle_step; using t154::hw_throttle_key;
  switch (ev) {
  case KEY_THROTTLE_SET: hw_throttle_key(-1, ab); break;
  case KEY_THROTTLE1_SET: hw_throttle_key(0, ab); break;
  case KEY_THROTTLE2_SET: hw_throttle_key(1, ab); break;
  case KEY_THROTTLE3_SET: hw_throttle_key(2, ab); break;
  case KEY_AXIS_THROTTLE_SET: case KEY_THROTTLE_AXIS_SET_EX1: hw_throttle(-1, ax); break;
  case KEY_AXIS_THROTTLE1_SET: case KEY_THROTTLE1_AXIS_SET_EX1: hw_throttle(0, ax); break;
  case KEY_AXIS_THROTTLE2_SET: case KEY_THROTTLE2_AXIS_SET_EX1: hw_throttle(1, ax); break;
  case KEY_AXIS_THROTTLE3_SET: case KEY_THROTTLE3_AXIS_SET_EX1: hw_throttle(2, ax); break;
  case KEY_THROTTLE_FULL: hw_throttle_key(-1, 1); break;
  case KEY_THROTTLE_CUT: t154::hw_throttle_cut(); break;
  case KEY_THROTTLE_REVERSE_THRUST_TOGGLE: t154::hw_reverse(-1); break;
  case KEY_THROTTLE_REVERSE_THRUST_HOLD: t154::hw_reverse(sv != 0 ? 2 : 0); break;
  case KEY_SET_THROTTLE1_REVERSE_THRUST_ON: case KEY_SET_THROTTLE3_REVERSE_THRUST_ON: t154::hw_reverse(1); break;
  case KEY_SET_THROTTLE1_REVERSE_THRUST_OFF: case KEY_SET_THROTTLE3_REVERSE_THRUST_OFF: t154::hw_reverse(0); break;
  case KEY_TOGGLE_THROTTLE1_REVERSE_THRUST: case KEY_TOGGLE_THROTTLE3_REVERSE_THRUST: t154::hw_reverse(-1); break;
  case KEY_THROTTLE_INCR: case KEY_INCREASE_THROTTLE: hw_throttle_step(-1, 0.05); break;
  case KEY_THROTTLE_DECR: case KEY_DECREASE_THROTTLE: hw_throttle_step(-1, -0.05); break;
  case KEY_THROTTLE_INCR_SMALL: hw_throttle_step(-1, 0.01); break;
  case KEY_THROTTLE_DECR_SMALL: hw_throttle_step(-1, -0.01); break;
  case KEY_THROTTLE1_FULL: hw_throttle_key(0, 1); break; case KEY_THROTTLE2_FULL: hw_throttle_key(1, 1); break; case KEY_THROTTLE3_FULL: hw_throttle_key(2, 1); break;
  case KEY_THROTTLE1_CUT: hw_throttle_key(0, 0); break; case KEY_THROTTLE2_CUT: hw_throttle_key(1, 0); break; case KEY_THROTTLE3_CUT: hw_throttle_key(2, 0); break;
  case KEY_THROTTLE1_INCR: hw_throttle_step(0, 0.05); break; case KEY_THROTTLE2_INCR: hw_throttle_step(1, 0.05); break; case KEY_THROTTLE3_INCR: hw_throttle_step(2, 0.05); break;
  case KEY_THROTTLE1_DECR: hw_throttle_step(0, -0.05); break; case KEY_THROTTLE2_DECR: hw_throttle_step(1, -0.05); break; case KEY_THROTTLE3_DECR: hw_throttle_step(2, -0.05); break;
  case KEY_AXIS_LEFT_BRAKE_SET: t154::hw_brake(0, ax); break;
  case KEY_AXIS_RIGHT_BRAKE_SET: t154::hw_brake(1, ax); break;
  case KEY_BRAKES: t154::hw_brake_key(-1); break;
  case KEY_BRAKES_LEFT: t154::hw_brake_key(0); break;
  case KEY_BRAKES_RIGHT: t154::hw_brake_key(1); break;
  case KEY_PARKING_BRAKES: t154::hw_park(-1); break;
  case KEY_PARKING_BRAKE_SET: t154::hw_park(sv != 0 ? 1 : 0); break;
  case KEY_GEAR_UP: t154::hw_gear(1); break;
  case KEY_GEAR_DOWN: t154::hw_gear(2); break;
  case KEY_GEAR_TOGGLE: t154::hw_gear(3); break;
  case KEY_AXIS_ELEVATOR_SET: case KEY_ELEVATOR_SET: t154::hw_yoke(0, sv / 16383.0); break;
  case KEY_AXIS_AILERONS_SET: case KEY_AILERON_SET: t154::hw_yoke(1, sv / 16383.0); break;
  case KEY_AXIS_RUDDER_SET: case KEY_RUDDER_SET: t154::hw_yoke(2, sv / 16383.0); break;
  case KEY_ELEV_UP: case KEY_ELEVATOR_UP: t154::hw_yoke_step(0, 0.02); break;
  case KEY_ELEV_DOWN: case KEY_ELEVATOR_DOWN: t154::hw_yoke_step(0, -0.02); break;
  case KEY_AILERONS_LEFT: case KEY_AILERON_LEFT: t154::hw_yoke_step(1, -0.02); break;
  case KEY_AILERONS_RIGHT: case KEY_AILERON_RIGHT: t154::hw_yoke_step(1, 0.02); break;
  case KEY_RUDDER_LEFT: t154::hw_yoke_step(2, -0.02); break;
  case KEY_RUDDER_RIGHT: t154::hw_yoke_step(2, 0.02); break;
  case KEY_CENTER_AILER_RUDDER: t154::hw_yoke_center(6); break;
  case KEY_AILERON_CENTER: t154::hw_yoke_center(2); break;
  case KEY_RUDDER_CENTER: t154::hw_yoke_center(4); break;
  case KEY_ELEV_TRIM_UP: t154::hw_trim_step(0, 1); break;
  case KEY_ELEV_TRIM_DN: t154::hw_trim_step(0, -1); break;
  case KEY_AILERON_TRIM_LEFT: t154::hw_trim_step(1, -1); break;
  case KEY_AILERON_TRIM_RIGHT: t154::hw_trim_step(1, 1); break;
  case KEY_RUDDER_TRIM_LEFT: t154::hw_trim_step(2, -1); break;
  case KEY_RUDDER_TRIM_RIGHT: t154::hw_trim_step(2, 1); break;
  case KEY_AXIS_ELEV_TRIM_SET: case KEY_ELEVATOR_TRIM_SET: t154::hw_trim_set(0, sv / 16383.0); break;
  case KEY_AILERON_TRIM_SET: t154::hw_trim_set(1, sv / 100.0); break;
  case KEY_RUDDER_TRIM_SET: t154::hw_trim_set(2, sv / 100.0); break;
  case KEY_AILERON_TRIM_SET_EX1: t154::hw_trim_set(1, sv / 16383.0); break;
  case KEY_RUDDER_TRIM_SET_EX1: t154::hw_trim_set(2, sv / 16383.0); break;
  default:
    if (ev >= KEY_THROTTLE_10 && ev <= KEY_THROTTLE_90) hw_throttle_key(-1, (ev - KEY_THROTTLE_10 + 1) / 10.0);
  }
}

// every event hw_key handles, by SimConnect name
const char *const kNames[] = {
  "THROTTLE_SET", "THROTTLE1_SET", "THROTTLE2_SET", "THROTTLE3_SET",
  "AXIS_THROTTLE_SET", "THROTTLE_AXIS_SET_EX1", "AXIS_THROTTLE1_SET", "THROTTLE1_AXIS_SET_EX1",
  "AXIS_THROTTLE2_SET", "THROTTLE2_AXIS_SET_EX1", "AXIS_THROTTLE3_SET", "THROTTLE3_AXIS_SET_EX1",
  "THROTTLE_FULL", "THROTTLE_CUT", "THROTTLE_INCR", "INCREASE_THROTTLE", "THROTTLE_DECR", "DECREASE_THROTTLE",
  "THROTTLE_INCR_SMALL", "THROTTLE_DECR_SMALL",
  "THROTTLE_REVERSE_THRUST_TOGGLE", "THROTTLE_REVERSE_THRUST_HOLD",   // (no SET_THROTTLE_REVERSE_THRUST_ON/OFF in MSFS)
  "SET_THROTTLE1_REVERSE_THRUST_ON", "SET_THROTTLE3_REVERSE_THRUST_ON",
  "SET_THROTTLE1_REVERSE_THRUST_OFF", "SET_THROTTLE3_REVERSE_THRUST_OFF", "TOGGLE_THROTTLE1_REVERSE_THRUST",
  "TOGGLE_THROTTLE3_REVERSE_THRUST",
  "THROTTLE1_FULL", "THROTTLE2_FULL", "THROTTLE3_FULL", "THROTTLE1_CUT", "THROTTLE2_CUT", "THROTTLE3_CUT",
  "THROTTLE1_INCR", "THROTTLE2_INCR", "THROTTLE3_INCR", "THROTTLE1_DECR", "THROTTLE2_DECR", "THROTTLE3_DECR",
  "GEAR_UP", "GEAR_DOWN", "GEAR_TOGGLE",
  "AXIS_LEFT_BRAKE_SET", "AXIS_RIGHT_BRAKE_SET", "BRAKES", "BRAKES_LEFT", "BRAKES_RIGHT", "PARKING_BRAKES", "PARKING_BRAKE_SET",
  "AXIS_ELEVATOR_SET", "ELEVATOR_SET", "AXIS_AILERONS_SET", "AILERON_SET", "AXIS_RUDDER_SET", "RUDDER_SET",
  "ELEV_UP", "ELEVATOR_UP", "ELEV_DOWN", "ELEVATOR_DOWN", "AILERONS_LEFT", "AILERON_LEFT", "AILERONS_RIGHT",
  "AILERON_RIGHT", "RUDDER_LEFT", "RUDDER_RIGHT", "CENTER_AILER_RUDDER", "AILERON_CENTER", "RUDDER_CENTER",
  "THROTTLE_10", "THROTTLE_20", "THROTTLE_30", "THROTTLE_40", "THROTTLE_50", "THROTTLE_60", "THROTTLE_70",
  "THROTTLE_80", "THROTTLE_90",
  "ELEV_TRIM_UP", "ELEV_TRIM_DN", "AILERON_TRIM_LEFT", "AILERON_TRIM_RIGHT", "RUDDER_TRIM_LEFT", "RUDDER_TRIM_RIGHT",
  "AXIS_ELEV_TRIM_SET", "ELEVATOR_TRIM_SET", "AILERON_TRIM_SET", "RUDDER_TRIM_SET", "AILERON_TRIM_SET_EX1",
  "RUDDER_TRIM_SET_EX1",
};
}  // namespace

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
