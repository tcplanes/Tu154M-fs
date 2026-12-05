// SND stream: generated sound tables (snd_table.gen.cpp, gen_snd.js). Internal to src/sys/sounds.
#pragma once
namespace t154 {
namespace snd {
enum { M_SHOT = 1, M_LOOP = 2, M_NATIVE = 3, M_DROP = 4, M_VOICE = 5 };
struct SampleRow { const char *path; const char *lvar; int mode; double sec; int voice; };  // path lower case, below "Custom Sounds/"
struct VoiceRow { const char *path; int idx; double sec; };
struct PhraseRow { int tbl; const char *name; int idx[3]; };   // tbl 0 cpt 1 cop 2 nav 3 eng 4 gnd; idx rus/eng/pol, -1 missing
extern const SampleRow kSampleRows[];
extern const int kSampleRowN;
extern const VoiceRow kVoiceRows[];
extern const int kVoiceRowN;
extern const PhraseRow kPhraseRows[];
extern const int kPhraseRowN;
extern const char *const kFmodEventLvar[3];
}  // namespace snd
}  // namespace t154
