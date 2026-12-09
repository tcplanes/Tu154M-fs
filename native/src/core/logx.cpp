#include "logx.h"
#include <cstdarg>
#include <cstdio>

#if defined(T154_BRIDGE)
namespace t154 {
namespace bridge {
void host_logx(int level, const char *cat, const char *msg);
void host_log_context(const char *system_name);
}
}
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
}
