// Tu-154M native, stream SND (misc): writable per-user files (saved_state.ini, looks.txt).
//  - wasm gauge: the WASI work folder "\work\" (fallback "work/").
//  - out-of-process systems exe (BRIDGE.md) or desk twin: env T154_WORK_DIR = folder (the exe sets it, e.g.
//    %LOCALAPPDATA%\Tu154M_Systems\work). Desk test runs without it use "work/" only with T154_SAVE_STATE=1, so
//    test runs stay reproducible.
#pragma once
#include <cstdio>
#include <cstdlib>
namespace t154 {
namespace misc {
inline bool work_enabled() {
#ifdef _MSFS_WASM
  return true;
#else
  const char *d = std::getenv("T154_WORK_DIR");
  if (d && d[0]) return true;
  const char *e = std::getenv("T154_SAVE_STATE");
  return e && e[0] == '1';
#endif
}
inline FILE *open_work_file(const char *name, const char *mode) {
  if (!work_enabled()) return nullptr;
  char p[512];
#ifndef _MSFS_WASM
  const char *d = std::getenv("T154_WORK_DIR");
  if (d && d[0]) { snprintf(p, sizeof p, "%s/%s", d, name); return fopen(p, mode); }
#endif
  snprintf(p, sizeof p, "\\work\\%s", name);
  FILE *f = fopen(p, mode);
  if (!f) { snprintf(p, sizeof p, "work/%s", name); f = fopen(p, mode); }
  return f;
}
}  // namespace misc
}  // namespace t154
