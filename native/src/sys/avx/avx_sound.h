#pragma once
namespace t154 {
namespace avx {

enum Snd {
  SND_KAV_ALERT,
  SND_TCAS_SW_L, SND_TCAS_SW_R,
  SND_TCAS_ROT_L, SND_TCAS_ROT_R,
  SND_TCAS_BTN_L, SND_TCAS_BTN_R,
  SND_TSS_ROT_L, SND_TSS_ROT_R,
  SND_TCAS_ADJUST_VS, SND_TCAS_CLEAR, SND_TCAS_CLIMB, SND_TCAS_CLIMB_NOW, SND_TCAS_CLIMB_CROSS, SND_TCAS_DESCEND,
  SND_TCAS_DESCEND_CROSS, SND_TCAS_DESCEND_NOW, SND_TCAS_INCREASE_CLIMB, SND_TCAS_INCREASE_DESCEND,
  SND_TCAS_MAINTAIN_VS, SND_TCAS_MAINTAIN_CROSS, SND_TCAS_MONITOR_VS, SND_TCAS_TEST_PASSED, SND_TCAS_TEST_FAIL,
  SND_TCAS_TRAFFIC,
  SND_TAWS_BTN_L, SND_TAWS_BTN_R,
  SND_TAWS_ENG0,
  SND_TAWS_RUS0 = SND_TAWS_ENG0 + 21,
  SND_TAWS_POL0 = SND_TAWS_RUS0 + 21,
  SND_TAWS_POLENG0 = SND_TAWS_POL0 + 21,
  SND_NVU_ROT_L = SND_TAWS_POLENG0 + 5, SND_NVU_ROT_R,
  SND_NVU_SW_L, SND_NVU_SW_R,
  SND_NVU_BTN_L, SND_NVU_BTN_R,
  SND_RLS_ROT_L, SND_RLS_ROT_R,
  SND_RLS_BTN_L, SND_RLS_BTN_R,
  SND_COUNT_BASE,
  SND_COUNT = 160
};
struct SndSlot { int plays; int stops; bool looping; double gain; double pitch; };
const SndSlot &sound(int id);
const char *sound_file(int id);
void snd_play(int id, bool loop = false);
void snd_stop(int id);
void snd_gain(int id, double g);
void snd_pitch(int id, double p);
void snd_register(int id, const char *file);
}
}
