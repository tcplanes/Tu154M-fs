// Tu-154M native, stream SND (misc): what the misc modules export to other streams (engine_study moved to the EFB stream 02/12).
#pragma once
namespace t154 {
namespace misc {
// loading_screen (xp154 loading_screen.lua): state / elapsed are datarefs; these feed the picture.
double loading_screen_progress();      // 0..1 progress bar
int loading_screen_fact_slot();        // floor(elapsed / 6): the drawing side picks fact (slot % count)
void loading_screen_skip();            // click / ESC: start the 0.7 s fade
}  // namespace misc
}  // namespace t154
