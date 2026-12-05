// Tu-154M native, AVX: NVU / PA-3 flight plan model API (fpln_editor.lua operations) for the editor UI (GFX / EFB)
// and the navaid cache builder (nvu_cache.cpp, port of navaid_cache.lua).
#pragma once
#include "avx_screens.h"
namespace t154 {
namespace avx {
bool nvu_plan_add_leg();            // addLeg(): max 10 legs, new leg S 100, redraw
void nvu_plan_remove_leg();         // removeLeg()
NvuScreen &nvu_plan_edit();         // field edits (plan name / descriptions / leg NAME, S, Z, DTK) write here ...
void nvu_plan_changed();            // ... then call this (xp154 loadFPLN: nvu_navplan_changed = 1 + redraw)
void nvu_plan_redraw();             // tu154b2/custom/nvu/pa3/redraw
void nvu_build_navaid_cache(NvuScreen &m);   // buildNavaidCache() (nvu_cache.cpp)
}  // namespace avx
}  // namespace t154
