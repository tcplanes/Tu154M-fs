#pragma once
#include "avx_screens.h"
namespace t154 {
namespace avx {
bool nvu_plan_add_leg();
void nvu_plan_remove_leg();
NvuScreen &nvu_plan_edit();
void nvu_plan_changed();
void nvu_plan_redraw();
void nvu_build_navaid_cache(NvuScreen &m);
}
}
