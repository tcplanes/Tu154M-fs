#pragma once
namespace t154 {
namespace snd {
enum { M_SHOT = 1, M_LOOP = 2, M_NATIVE = 3, M_DROP = 4, M_VOICE = 5 };
struct SampleRow { const char *path; const char *lvar; int mode; double sec; int voice; };
struct VoiceRow { const char *path; int idx; double sec; };
struct PhraseRow { int tbl; const char *name; int idx[3]; };
extern const SampleRow kSampleRows[];
extern const int kSampleRowN;
extern const VoiceRow kVoiceRows[];
extern const int kVoiceRowN;
extern const PhraseRow kPhraseRows[];
extern const int kPhraseRowN;
extern const char *const kFmodEventLvar[3];
}
}
