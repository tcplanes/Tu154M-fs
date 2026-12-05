// Tu-154M native, stream ENV: port of xp154 Custom Module/antiice/antiice_fails.lua (component 3 of antiice).
// Random anti-ice failures (inlet / pitot / surface heat, SOI-21, window heat). xp154 does not reset the three pitot
// failures when failures are disabled (kept).
#include "../../core/t154.h"
#include "../anim/env_fails.h"

namespace t154 { namespace antiice_fails {
using namespace env;

static const FailItem ITEMS[] = {
    {D_COUNT, "sim/operation/failures/rel_ice_inlet_heat", 6, true},
    {D_COUNT, "sim/operation/failures/rel_ice_inlet_heat2", 6, true},
    {D_COUNT, "sim/operation/failures/rel_ice_inlet_heat3", 6, true},
    {D_COUNT, "sim/operation/failures/rel_ice_pitot_heat1", 6, false},
    {D_COUNT, "sim/operation/failures/rel_ice_pitot_heat2", 6, false},
    {D_COUNT, "sim/operation/failures/rel_ice_pitot_heat_stby", 6, false},
    {D_antiice_ppd_3_heat_fail, nullptr, 1, true},
    {D_COUNT, "sim/operation/failures/rel_ice_surf_heat", 6, true},
    {D_COUNT, "sim/operation/failures/rel_ice_surf_heat2", 6, true},
    {D_failures_rio_fail, nullptr, 1, true},
    {D_failures_window_heat_fail_1, nullptr, 1, true},
    {D_failures_window_heat_fail_2, nullptr, 1, true},
    {D_failures_window_heat_fail_3, nullptr, 1, true},
};
static RandomFails g;

static void init() { g.init("antiice_fails"); }
static void update() { g.update(ITEMS); }

}}  // namespace t154::antiice_fails

T154_SYSTEM(antiice_fails, 223, ::t154::antiice_fails::init, ::t154::antiice_fails::update)
