#pragma once
namespace t154 {
namespace misc {
struct SaveRead { const char *path; char op; double v; };
struct SaveRow {
  const char *key;
  const char *wpath; double wmul; int wkind;
  SaveRead r[2];
};
extern const SaveRow kSaveRows[];
extern const int kSaveRowN;
}
}
