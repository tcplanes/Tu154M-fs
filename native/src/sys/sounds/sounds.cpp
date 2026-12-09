#include "snd_internal.h"
#include "sndlua.h"

namespace t154 {
namespace snd {
#define SND_MOD(n) void n##_init(); void n##_update();
SND_MOD(cabin) SND_MOD(cabin2) SND_MOD(cockpit) SND_MOD(engines) SND_MOD(starter_cutout) SND_MOD(crew) SND_MOD(touchdown)
SND_MOD(fe_top) SND_MOD(right_panel) SND_MOD(left_panel) SND_MOD(door) SND_MOD(fmod_events) SND_MOD(ext_sounds) SND_MOD(panel_clicks)
#undef SND_MOD

static void init() {
  bind_all();
  cabin_init(); cabin2_init(); cockpit_init(); engines_init(); starter_cutout_init(); crew_init(); touchdown_init();
  fe_top_init(); right_panel_init(); left_panel_init(); door_init(); fmod_events_init(); ext_sounds_init();
  panel_clicks_init();
}
static void sound_prefs() {
  static bool done = false;
  if (done) return;
  done = true;
  sim_set("sim/operation/sound/sound_on", 1);
  sim_set("sim/operation/sound/master_volume_ratio", 1);
  sim_set("sim/operation/sound/engine_volume_ratio", 1);
  sim_set("sim/operation/sound/exterior_volume_ratio", 1);
  sim_set("sim/operation/sound/interior_volume_ratio", 1);
  sim_set("sim/operation/sound/copilot_volume_ratio", 1);
  sim_set("sim/operation/sound/radio_volume_ratio", 1);
  sim_set("sim/operation/sound/enviro_volume_ratio", 1);
  sim_set("sim/operation/sound/ui_volume_ratio", 1);
  sim_set("sim/operation/sound/ground_volume_ratio", 1);
  sim_set("sim/operation/sound/warning_volume_ratio", 1);
  sim_set("sim/operation/sound/fan_volume_ratio", 1);
}
static void update() {
  sound_prefs();
  cabin_update(); cabin2_update(); cockpit_update(); engines_update(); starter_cutout_update(); crew_update();
  touchdown_update(); fe_top_update(); right_panel_update(); left_panel_update(); door_update();
  ext_sounds_update();
  fmod_events_update();
  panel_clicks_update();
  frame();
}
}
}

static void sounds_init() { t154::snd::init(); }
static void sounds_update() { t154::snd::update(); }
T154_SYSTEM(sounds, 250, sounds_init, sounds_update)
