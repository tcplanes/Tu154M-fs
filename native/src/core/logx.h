#pragma once
#include "t154.h"

namespace t154 {
enum LogLevel { LOGL_ERROR = 1, LOGL_WARN = 2, LOGL_INFO = 3, LOGL_DEBUG = 4, LOGL_TRACE = 5 };
void logx(int level, const char *cat, const char *fmt, ...);
void log_context(const char *system_name);
}

#if defined(T154_BRIDGE)
#define T154_DBG(cat, ...) ::t154::logx(::t154::LOGL_DEBUG, cat, __VA_ARGS__)
#define T154_DBG_RL(sec, cat, ...)                                                       \
  do {                                                                                   \
    static double t154_rl_last_ = -1e9;                                                  \
    double t154_rl_now_ = ::t154::run_time();                                            \
    if (t154_rl_now_ - t154_rl_last_ >= (sec) || t154_rl_now_ < t154_rl_last_) {         \
      t154_rl_last_ = t154_rl_now_;                                                      \
      ::t154::logx(::t154::LOGL_DEBUG, cat, __VA_ARGS__);                                \
    }                                                                                    \
  } while (0)
#else
#define T154_DBG(cat, ...) do { } while (0)
#define T154_DBG_RL(sec, cat, ...) do { } while (0)
#endif
