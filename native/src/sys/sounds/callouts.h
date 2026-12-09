#pragma once
namespace t154 {
namespace snd {
namespace callouts {
enum Group { G_GROUND = 0, G_TAKEOFF, G_CLIMB, G_APPROACH, G_HEIGHTS, G_LANDING, G_N };
int count();
int group(int i);
const char *name(int i, int ui_lang);
const char *desc(int i, int ui_lang);
const char *group_name(int g, int ui_lang);
bool enabled(int i);
void set_enabled(int i, bool on);
void set_group(int g, bool on);
bool available(int i);
int voice_lang();
void load(const char *off_keys);
const char *save();
bool changed();
void preview(int i);

bool allow_phrase(int phrase_id);
void set_regular(bool on);
void heights(double rv_alt, double vvi, bool on_ground);
}
}
}
