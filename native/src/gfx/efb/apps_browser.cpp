// Tu-154M native EFB: the Browser app is not ported (xp154 runs an own CEF / Edge helper process, impossible in an MSFS
// WASM module). Its window slot stays and the app is hidden from the desktop / start menu (shell.cpp APPS).
#include "apps.h"
namespace t154 {
namespace efbg {
void app_browser(float, float, int) {}
}  // namespace efbg
}  // namespace t154
