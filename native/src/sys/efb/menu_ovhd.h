#pragma once

namespace t154 {
namespace efb {

enum { OVH_CMD_SET = 91, OVH_CMD_STEP = 92 };
void ovhd_init();
bool ovhd_cmd(int code, double arg, double arg2);
void ovhd_publish();

}
}
