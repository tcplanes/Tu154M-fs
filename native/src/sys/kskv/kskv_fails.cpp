// Tu-154M native, stream ENV: port of xp154 Custom Module/kskv/kskv_fails.lua (component 5 of kskv).
// Random air conditioning / pressurization failures (bleed valves, PSVP, turbo coolers, SARD valves / regulators).
#include "../../core/t154.h"
#include "../anim/env_fails.h"

namespace t154 { namespace kskv_fails {
using namespace env;

static const FailItem ITEMS[] = {
    {D_failures_airbleed_1, nullptr, 1, true},      {D_failures_airbleed_2, nullptr, 1, true},
    {D_failures_airbleed_3, nullptr, 1, true},      {D_failures_psvp_fail_left, nullptr, 1, true},
    {D_failures_psvp_fail_right, nullptr, 1, true}, {D_failures_tth_left_fail, nullptr, 1, true},
    {D_failures_tth_right_fail, nullptr, 1, true},  {D_failures_valve_1, nullptr, 1, true},
    {D_failures_valve_2, nullptr, 1, true},         {D_failures_valve_3, nullptr, 1, true},
    {D_failures_valve_4, nullptr, 1, true},         {D_failures_srd_regulator_1, nullptr, 1, true},
    {D_failures_srd_regulator_2, nullptr, 1, true},
};
static RandomFails g;

static void init() { g.init("kskv_fails"); }
static void update() { g.update(ITEMS); }

}}  // namespace t154::kskv_fails

T154_SYSTEM(kskv_fails, 185, ::t154::kskv_fails::init, ::t154::kskv_fails::update)
