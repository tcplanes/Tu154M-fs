// Tu-154M native - levelled / categorised logging (03/12, LOG). Plain t154::log() keeps working: in the exe its lines get
// a category from their text prefix or from the system running when they are logged (log_context, set by the core
// around each system update - optional hook, see logx.cpp).
//   t154::logx(LOGL_DEBUG, "absu", "roll mode %d -> %d", a, b);
//   T154_DBG("uns1", "...")                    debug line (compiled to nothing outside the bridge exe)
//   T154_DBG_RL(2.0, "tcas", "...")            at most one line per 2 s from this call site
// Levels: LOGL_ERROR / WARN / INFO always reach t154::log in the wasm/desk builds; DEBUG / TRACE exist only in the exe
// (Tu154M_Systems.exe log window: per-category filter + minimum level).
// Categories (bridge/logcore.cpp): electrics hydro fuel engines apu start fire aircond antiice lights controls gear brakes
// msrp | absu tks instruments uns1 nvu radios tcas taws radar | efb sounds screens cockpit xtlua core.
#pragma once
#include "t154.h"

namespace t154 {
enum LogLevel { LOGL_ERROR = 1, LOGL_WARN = 2, LOGL_INFO = 3, LOGL_DEBUG = 4, LOGL_TRACE = 5 };
void logx(int level, const char *cat, const char *fmt, ...);
void log_context(const char *system_name);   // the system now running (nullptr = none); cheap, exe only
}  // namespace t154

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
