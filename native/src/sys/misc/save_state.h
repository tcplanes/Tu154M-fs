// Tu-154M native, stream SND (misc): xp154 save_state.lua key table (generated: save_state.gen.cpp by gen_save.js).
#pragma once
namespace t154 {
namespace misc {
struct SaveRead { const char *path; char op; double v; };   // op '*' value*v, '/' value/v, 'n' 1-value
struct SaveRow {
  const char *key;
  const char *wpath; double wmul; int wkind;                 // write: value*wmul; kind 1 floor(), 2 floor(+0.5)
  SaveRead r[2];                                             // read: set(path, op(value)) (1-2 targets)
};
extern const SaveRow kSaveRows[];
extern const int kSaveRowN;
}  // namespace misc
}  // namespace t154
