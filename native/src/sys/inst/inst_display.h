#pragma once
namespace t154 { namespace inst {

struct VbeDisplay {
  bool power;
  int mode;
  double brightness;
  double altitude_100, altitude_1000, flight_level_show, needle_angle, press, self_test_timer;
  bool show_border, show_E, minus_10, minus_1, negative, show_pr2;
  int border_mode;
  int alarm_play;
  int alarm_stop;
};
const VbeDisplay &vbe_display(int num);

}}

namespace t154 { namespace inst {
struct VhfDisplay { bool power; char freq_show[16]; };
const VhfDisplay &vhf_display(int num);
}}

namespace t154 { namespace inst {
struct CourseMpDisplay { bool power; char freq_show[24]; };
const CourseMpDisplay &course_mp_display(int num);
}}
