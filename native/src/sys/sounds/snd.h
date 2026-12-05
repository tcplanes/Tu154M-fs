// Tu-154M native, stream SND: the xp154 SASL sound API in C++ (owner: SND). Any stream may include this header.
// The SASL modules decide WHEN a sample plays; this layer turns that into the MSFS sound package L:vars
// (project/.../common/sound/sound.xml, unchanged from the Lua build: contract/sound_samples.csv, voice_samples.csv,
// HOST rules S7 / S8):
//   shot  : play()            -> L:T154SND_<id> += 1 (sound.xml plays once per change); playing() true for the
//                                sample's length after the play
//   loop  : play() / stop()   -> L:T154SND_<id>_LP 1 / 0 (reference counted: several samples share one L:var)
//   voice : crew / checklist files -> L:T154VO_A / _B = file index (alternating), reset to 0 after 0.15 s
//   native / drop / unknown : a valid handle that never sounds (MSFS plays engine / wind / ground natively)
// gain / pitch are stored (WaveData has no L:var-driven volume; nothing publishes them).
//
//   static int h;                                     // in init():
//   h = snd::load("Custom Sounds/metal_switch_L.wav"); // any xp154 path: "...Custom Sounds/<rel>" or the bare file name
//   snd::play(h);                                     // in update(), = xp154 playSample(h, false)
// load() is init-time only (string lookup, allocation); play / stop / playing / gain are O(1).
#pragma once
namespace t154 {
namespace snd {
int load(const char *xp_path);        // handle >= 1, never 0
void play(int h, bool loop = false);   // playSample
void stop(int h);                      // stopSample (no-op on shots / voices: a one-shot cannot be cut)
bool playing(int h);                   // isSamplePlaying
void gain(int h, double g);            // setSampleGain (SASL 0..1000, default 1000); a loop sounds only while gain > 1
double get_gain(int h);
void pitch(int h, double p);           // setSamplePitch (stored only)
double get_pitch(int h);
double duration(int h);                // getSampleDuration (s)
int voice_idx(int h);                  // voice file index (S8), 0 = not a voice sample
}  // namespace snd
}  // namespace t154
