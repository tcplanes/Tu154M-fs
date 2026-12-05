// Tu-154M native, INST -> GFX / SND: display state the xp154 main_panel modules keep in Lua locals and draw() reads.
// Written by the INST update() each frame, read by the GFX draw code and the sounds stream (read only there).
#pragma once
namespace t154 { namespace inst {

// vbe_altimeter.lua (two instances: 0 left, 1 right)
struct VbeDisplay {
  bool power;
  int mode;                 // 0 meters (green), 1 feet (yellow)
  double brightness;
  double altitude_100, altitude_1000, flight_level_show, needle_angle, press, self_test_timer;
  bool show_border, show_E, minus_10, minus_1, negative, show_pr2;
  int border_mode;
  int alarm_play;           // incremented when xp154 playSample(vbe_alarm_snd); alarm_stop likewise (SND)
  int alarm_stop;
};
const VbeDisplay &vbe_display(int num);

}}  // namespace t154::inst

namespace t154 { namespace inst {
// radio/vhf.lua (0 = VHF1, 1 = VHF2): frequency text of the radio_display, shown while power
struct VhfDisplay { bool power; char freq_show[16]; };
const VhfDisplay &vhf_display(int num);
}}

namespace t154 { namespace inst {
// radio/course_mp.lua (0 = NAV1, 1 = NAV2): frequency text ("110.300" built like the Lua concat), power
struct CourseMpDisplay { bool power; char freq_show[24]; };
const CourseMpDisplay &course_mp_display(int num);
}}
