#pragma once
namespace t154 {
namespace snd {
int load(const char *xp_path);
void play(int h, bool loop = false);
void stop(int h);
bool playing(int h);
void gain(int h, double g);
double get_gain(int h);
void pitch(int h, double p);
double get_pitch(int h);
double duration(int h);
int voice_idx(int h);
}
}
