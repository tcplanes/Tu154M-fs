#pragma once

namespace t154 {
void hw_yoke(int axis, double v);
void hw_yoke_step(int axis, double d);
void hw_yoke_center(int mask);
void hw_trim_step(int axis, int dir);
void hw_trim_set(int axis, double v);
void hw_ap_off();
void hw_light(int sw, int mode);
}

namespace {
void hw_key(ID32 ev, UINT32 d0, UINT32, UINT32, UINT32, UINT32, PVOID) {
  const double sv = (double)(int32_t)d0;
  const double ax = (sv + 16384.0) / 32768.0;
  const double ab = sv / 16383.0;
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
  case KEY_AXIS_LEFT_BRAKE_SET: case KEY_AXIS_LEFT_BRAKE_LINEAR_SET: t154::hw_brake(0, ax); break;
  case KEY_AXIS_RIGHT_BRAKE_SET: case KEY_AXIS_RIGHT_BRAKE_LINEAR_SET: t154::hw_brake(1, ax); break;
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
  case KEY_AUTOPILOT_OFF: case KEY_AP_MASTER: case KEY_AUTOPILOT_DISENGAGE_TOGGLE: t154::hw_ap_off(); break;
  case KEY_AUTOPILOT_DISENGAGE_SET: if (sv != 0) t154::hw_ap_off(); break;
  case KEY_STROBES_TOGGLE: case KEY_TOGGLE_BEACON_LIGHTS: t154::hw_light(0, -1); break;
  case KEY_STROBES_ON: case KEY_BEACON_LIGHTS_ON: t154::hw_light(0, 1); break;
  case KEY_STROBES_OFF: case KEY_BEACON_LIGHTS_OFF: t154::hw_light(0, 0); break;
  case KEY_STROBES_SET: case KEY_BEACON_LIGHTS_SET: t154::hw_light(0, sv != 0 ? 1 : 0); break;
  case KEY_TOGGLE_NAV_LIGHTS: t154::hw_light(1, -1); break;
  case KEY_NAV_LIGHTS_ON: t154::hw_light(1, 1); break;
  case KEY_NAV_LIGHTS_OFF: t154::hw_light(1, 0); break;
  case KEY_NAV_LIGHTS_SET: t154::hw_light(1, sv != 0 ? 1 : 0); break;
  case KEY_TOGGLE_LOGO_LIGHTS: t154::hw_light(2, -1); break;
  case KEY_LOGO_LIGHTS_SET: t154::hw_light(2, sv != 0 ? 1 : 0); break;
  default:
    if (ev >= KEY_THROTTLE_10 && ev <= KEY_THROTTLE_90) hw_throttle_key(-1, (ev - KEY_THROTTLE_10 + 1) / 10.0);
  }
}

const char *const kNames[] = {
  "THROTTLE_SET", "THROTTLE1_SET", "THROTTLE2_SET", "THROTTLE3_SET",
  "AXIS_THROTTLE_SET", "THROTTLE_AXIS_SET_EX1", "AXIS_THROTTLE1_SET", "THROTTLE1_AXIS_SET_EX1",
  "AXIS_THROTTLE2_SET", "THROTTLE2_AXIS_SET_EX1", "AXIS_THROTTLE3_SET", "THROTTLE3_AXIS_SET_EX1",
  "THROTTLE_FULL", "THROTTLE_CUT", "THROTTLE_INCR", "INCREASE_THROTTLE", "THROTTLE_DECR", "DECREASE_THROTTLE",
  "THROTTLE_INCR_SMALL", "THROTTLE_DECR_SMALL",
  "THROTTLE_REVERSE_THRUST_TOGGLE", "THROTTLE_REVERSE_THRUST_HOLD",
  "SET_THROTTLE1_REVERSE_THRUST_ON", "SET_THROTTLE3_REVERSE_THRUST_ON",
  "SET_THROTTLE1_REVERSE_THRUST_OFF", "SET_THROTTLE3_REVERSE_THRUST_OFF", "TOGGLE_THROTTLE1_REVERSE_THRUST",
  "TOGGLE_THROTTLE3_REVERSE_THRUST",
  "THROTTLE1_FULL", "THROTTLE2_FULL", "THROTTLE3_FULL", "THROTTLE1_CUT", "THROTTLE2_CUT", "THROTTLE3_CUT",
  "THROTTLE1_INCR", "THROTTLE2_INCR", "THROTTLE3_INCR", "THROTTLE1_DECR", "THROTTLE2_DECR", "THROTTLE3_DECR",
  "GEAR_UP", "GEAR_DOWN", "GEAR_TOGGLE",
  "AXIS_LEFT_BRAKE_SET", "AXIS_RIGHT_BRAKE_SET", "AXIS_LEFT_BRAKE_LINEAR_SET", "AXIS_RIGHT_BRAKE_LINEAR_SET", "BRAKES", "BRAKES_LEFT", "BRAKES_RIGHT", "PARKING_BRAKES", "PARKING_BRAKE_SET",
  "AXIS_ELEVATOR_SET", "ELEVATOR_SET", "AXIS_AILERONS_SET", "AILERON_SET", "AXIS_RUDDER_SET", "RUDDER_SET",
  "ELEV_UP", "ELEVATOR_UP", "ELEV_DOWN", "ELEVATOR_DOWN", "AILERONS_LEFT", "AILERON_LEFT", "AILERONS_RIGHT",
  "AILERON_RIGHT", "RUDDER_LEFT", "RUDDER_RIGHT", "CENTER_AILER_RUDDER", "AILERON_CENTER", "RUDDER_CENTER",
  "THROTTLE_10", "THROTTLE_20", "THROTTLE_30", "THROTTLE_40", "THROTTLE_50", "THROTTLE_60", "THROTTLE_70",
  "THROTTLE_80", "THROTTLE_90",
  "ELEV_TRIM_UP", "ELEV_TRIM_DN", "AILERON_TRIM_LEFT", "AILERON_TRIM_RIGHT", "RUDDER_TRIM_LEFT", "RUDDER_TRIM_RIGHT",
  "AXIS_ELEV_TRIM_SET", "ELEVATOR_TRIM_SET", "AILERON_TRIM_SET", "RUDDER_TRIM_SET", "AILERON_TRIM_SET_EX1",
  "RUDDER_TRIM_SET_EX1",
  "ENGINE_AUTO_START", "ENGINE_AUTO_SHUTDOWN",
  "AUTOPILOT_OFF", "AP_MASTER", "AUTOPILOT_DISENGAGE_TOGGLE", "AUTOPILOT_DISENGAGE_SET",
  "STROBES_TOGGLE", "STROBES_ON", "STROBES_OFF", "TOGGLE_BEACON_LIGHTS", "BEACON_LIGHTS_ON", "BEACON_LIGHTS_OFF",
  "TOGGLE_NAV_LIGHTS", "NAV_LIGHTS_ON", "NAV_LIGHTS_OFF", "TOGGLE_LOGO_LIGHTS",
#ifndef T154_MSFS2020
  "STROBES_SET", "BEACON_LIGHTS_SET", "NAV_LIGHTS_SET", "LOGO_LIGHTS_SET",
#endif
};
}
