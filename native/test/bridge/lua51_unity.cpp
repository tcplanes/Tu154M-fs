// BR-TEST - the host's patched PUC Lua 5.1 (host/src/core/lua51, read only) in one translation unit for
// Tu154M_Systems_mock.exe (desk scenarios inside the exe: mock_scen.cpp / test/desk/world.cpp). build_bridge.js compiles
// .cpp only, so Lua is built as C++ (Lua 5.1 is clean C = ANSI C and C++; one-file builds are upstream's etc/all.c), with C
// linkage so world.cpp's extern "C" lua.h matches. Errors use C++ exceptions (luaconf.h LUAI_THROW under __cplusplus).
// t154_pow.h's constant 0.0 / 0.0 is a compile error in MSVC (C2124): its guard is taken here and the same function is
// defined with NAN instead (build_desk.js applies the same fix to its copy).
#if defined(T154_BRIDGE_MOCK)
#include <math.h>
#define T154_POW_H
static inline double t154_ipow(double x, long n) {
  double r = 1.0, b = x; unsigned long e = n < 0 ? (unsigned long)(-n) : (unsigned long)n;
  while (e) { if (e & 1) r *= b; b *= b; e >>= 1; }
  return n < 0 ? 1.0 / r : r;
}
static inline double t154_pow(double x, double y) {
  double r, ref, ay;
  if (y != y || x != x) return x == 1.0 ? 1.0 : (y == 0.0 ? 1.0 : (x != x ? x : y));
  if (y == 0.0 || x == 1.0) return 1.0;
  ay = fabs(y);
  if (ay <= 1024.0 && y == floor(y)) return t154_ipow(x, (long)y);
  if (y == 0.5 && x >= 0.0 && x < HUGE_VAL) return sqrt(x);
  r = pow(x, y);
  if (x < 0.0) return (y == floor(y)) ? r : NAN;
  if (x == 0.0) return y > 0.0 ? 0.0 : HUGE_VAL;
  ref = exp(y * log(x));
  if (ref == HUGE_VAL || ref == 0.0) return ref;
  if (r == r && fabs(r - ref) <= 1e-9 * fabs(ref)) return r;
  return ref;
}
#define LUA_CORE
#define luaall_c
extern "C" {
#include "../../../host/src/core/lua51/lapi.c"
#include "../../../host/src/core/lua51/lcode.c"
#include "../../../host/src/core/lua51/ldebug.c"
#include "../../../host/src/core/lua51/ldo.c"
#include "../../../host/src/core/lua51/ldump.c"
#include "../../../host/src/core/lua51/lfunc.c"
#include "../../../host/src/core/lua51/lgc.c"
#include "../../../host/src/core/lua51/llex.c"
#include "../../../host/src/core/lua51/lmem.c"
#include "../../../host/src/core/lua51/lobject.c"
#include "../../../host/src/core/lua51/lopcodes.c"
#include "../../../host/src/core/lua51/lparser.c"
#include "../../../host/src/core/lua51/lstate.c"
#include "../../../host/src/core/lua51/lstring.c"
#include "../../../host/src/core/lua51/ltable.c"
#include "../../../host/src/core/lua51/ltm.c"
#include "../../../host/src/core/lua51/lundump.c"
#include "../../../host/src/core/lua51/lvm.c"
#include "../../../host/src/core/lua51/lzio.c"
#include "../../../host/src/core/lua51/lauxlib.c"
#include "../../../host/src/core/lua51/lbaselib.c"
#include "../../../host/src/core/lua51/ldblib.c"
#include "../../../host/src/core/lua51/liolib.c"
#include "../../../host/src/core/lua51/linit.c"
#include "../../../host/src/core/lua51/lmathlib.c"
#include "../../../host/src/core/lua51/loadlib.c"
#include "../../../host/src/core/lua51/loslib.c"
#include "../../../host/src/core/lua51/lstrlib.c"
#include "../../../host/src/core/lua51/ltablib.c"
}
#endif
