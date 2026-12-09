#pragma once
namespace t154 {
namespace covers {
enum Group { G_CHOCKS, G_ENGINES, G_SENSORS, G_N };
int count();
int group(int i);
const char *name(int i, int lang);
bool on(int i);
void set_on(int i, bool v);
void toggle(int i);
void set_group(int g, bool v);
void efb_group(int g, bool v);
int installed(int g);
}
}
