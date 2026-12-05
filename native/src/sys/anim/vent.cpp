// Tu-154M native: port of xp154 Custom Module/main_panel/vent.lua (cockpit fans, component of `main_panel`).
// Fan blade angles from the overhead fan switches and 27 V. The fan sound part (loadSample / gains / pitch) belongs to
// the sounds port (stream SOUND): it needs the fan speeds, exported below as vent_speed(i).
#include "../../core/t154.h"

namespace t154 { namespace vent {

static const double UP_SPD = 500, DN_SPD = 100, MAX_SPD = 1500;  // deg/s
static double spd[3];
static const D kAnim[3] = {D_anim_cockpit_vent_1, D_anim_cockpit_vent_2, D_anim_cockpit_vent_3};
static const D kSw[3] = {D_switchers_ovhd_vent_1, D_switchers_ovhd_vent_2, D_switchers_ovhd_vent_3};

static void init() { spd[0] = spd[1] = spd[2] = 0; }

static void update() {
  const double passed = get(D_time_frame_time);
  const bool power = get(D_elec_bus27_volt_left) > 13 || get(D_elec_bus27_volt_right) > 13;
  for (int i = 0; i < 3; i++) {
    if (power && get(kSw[i]) == 1) spd[i] = spd[i] + UP_SPD * passed;
    else spd[i] = spd[i] - DN_SPD * passed;
    if (spd[i] > MAX_SPD) spd[i] = MAX_SPD;
    else if (spd[i] < 0) spd[i] = 0;
    double deg = get(kAnim[i]) + spd[i] * passed;
    while (deg > 360) deg = deg - 360;
    set(kAnim[i], deg);
  }
}

}  // namespace vent
double vent_speed(int i) { return (i >= 0 && i < 3) ? vent::spd[i] : 0; }  // deg/s, for the fan sound
}  // namespace t154

T154_SYSTEM(vent, 95, ::t154::vent::init, ::t154::vent::update)
