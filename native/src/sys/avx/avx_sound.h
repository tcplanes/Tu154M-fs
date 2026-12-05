// Tu-154M native, stream AVX -> SND: sample triggers of the avionics modules (xp154 loadSample / playSample /
// stopSample / setSampleGain). One slot per xp154 sample. SND polls every frame:
//   plays  : incremented on every xp154 playSample(s, false) (play once per increment)
//   looping: xp154 playSample(s, true) active (stopSample clears it)
//   stops  : incremented on every xp154 stopSample(s)
//   gain   : last setSampleGain value (xp154 0..1000 scale, default 1000), pitch: setSamplePitch (default 1000)
// File = the xp154 sample path below Custom Module (SND maps it to its sound package entry).
#pragma once
namespace t154 {
namespace avx {

enum Snd {
  SND_KAV_ALERT,            // Custom Sounds/kav_alert.wav (kav485.lua chime)
  SND_TCAS_SW_L, SND_TCAS_SW_R,           // Custom Sounds/metal_switch_L/R.wav (tcas_panel.lua)
  SND_TCAS_ROT_L, SND_TCAS_ROT_R,         // Custom Sounds/TCAS_rot_L/R.wav
  SND_TCAS_BTN_L, SND_TCAS_BTN_R,         // Custom Sounds/TCAS_release_L/R.wav
  SND_TSS_ROT_L, SND_TSS_ROT_R,           // Custom Sounds/tss_rot_L/R.wav
  SND_TCAS_ADJUST_VS, SND_TCAS_CLEAR, SND_TCAS_CLIMB, SND_TCAS_CLIMB_NOW, SND_TCAS_CLIMB_CROSS, SND_TCAS_DESCEND,
  SND_TCAS_DESCEND_CROSS, SND_TCAS_DESCEND_NOW, SND_TCAS_INCREASE_CLIMB, SND_TCAS_INCREASE_DESCEND,
  SND_TCAS_MAINTAIN_VS, SND_TCAS_MAINTAIN_CROSS, SND_TCAS_MONITOR_VS, SND_TCAS_TEST_PASSED, SND_TCAS_TEST_FAIL,
  SND_TCAS_TRAFFIC,                       // Custom Sounds/tcas/*.wav (tcas_panel.lua)
  SND_TAWS_BTN_L, SND_TAWS_BTN_R,         // Custom Sounds/TCAS_click_L/R.wav (taws_panel.lua)
  SND_TAWS_ENG0,                          // + phrase 1..20: Custom Sounds/taws/eng/*.wav (taws_sound.lua; 0 unused)
  SND_TAWS_RUS0 = SND_TAWS_ENG0 + 21,     // + phrase 1..20: Custom Sounds/taws/rus/*.wav
  SND_TAWS_POL0 = SND_TAWS_RUS0 + 21,     // + phrase 1..20: Custom Sounds/taws/pol/<rus name>.wav (voice_lang 3)
  SND_TAWS_POLENG0 = SND_TAWS_POL0 + 21,  // + phrase 1..4: Custom Sounds/taws/pol/alt_ft_*.wav (english callouts)
  SND_NVU_ROT_L = SND_TAWS_POLENG0 + 5, SND_NVU_ROT_R,   // Custom Sounds/plastic_switch_L/R.wav (nvu_panel.lua)
  SND_NVU_SW_L, SND_NVU_SW_R,             // Custom Sounds/metal_switch_L/R.wav
  SND_NVU_BTN_L, SND_NVU_BTN_R,           // Custom Sounds/plastic_btn_L/R.wav
  SND_RLS_ROT_L, SND_RLS_ROT_R,           // Custom Sounds/plastic_switch_L/R.wav (radar.lua)
  SND_RLS_BTN_L, SND_RLS_BTN_R,           // Custom Sounds/plastic_btn_L/R.wav
  SND_COUNT_BASE,                         // further modules append below (see native/status/AVX.md "Sounds")
  SND_COUNT = 160
};
struct SndSlot { int plays; int stops; bool looping; double gain; double pitch; };
const SndSlot &sound(int id);            // SND: read
const char *sound_file(int id);          // xp154 sample path (Custom Module relative), "" when unused
// AVX side
void snd_play(int id, bool loop = false);
void snd_stop(int id);
void snd_gain(int id, double g);
void snd_pitch(int id, double p);
void snd_register(int id, const char *file);
}  // namespace avx
}  // namespace t154
