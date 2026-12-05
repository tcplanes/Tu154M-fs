// Tu-154M native - logx.h. Exe (T154_BRIDGE): straight into the structured log (bridge/logcore.cpp) with level and
// category. Wasm / desk: ERROR / WARN / INFO through t154::log with a "[cat] " prefix; DEBUG / TRACE dropped.
//
// Optional core hook (CORE, src/core/state.cpp) so plain t154::log() lines get the category of the running system:
//   #include "logx.h"
//   void sys_init_all()   { ... for (auto &s : v) if (s.init) { log_context(s.name); s.init(); } log_context(nullptr); ... }
//   void sys_update_all() { for (auto &s : systems()) if (s.update) { log_context(s.name); s.update(); } log_context(nullptr); }
#include "logx.h"
#include <cstdarg>
#include <cstdio>

#if defined(T154_BRIDGE)
namespace t154 {
namespace bridge {
void host_logx(int level, const char *cat, const char *msg);
void host_log_context(const char *system_name);
}  // namespace bridge
}  // namespace t154
#endif

namespace t154 {
void logx(int level, const char *cat, const char *fmt, ...) {
#if !defined(T154_BRIDGE)
  if (level > LOGL_INFO) return;
#endif
  char b[1024];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
#if defined(T154_BRIDGE)
  bridge::host_logx(level, cat, b);
#else
  log("[%s] %s", cat ? cat : "core", b);
#endif
}
void log_context(const char *system_name) {
#if defined(T154_BRIDGE)
  bridge::host_log_context(system_name);
#else
  (void)system_name;
#endif
}
}  // namespace t154
