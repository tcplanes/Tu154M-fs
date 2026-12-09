#pragma once
#ifdef _MSFS_WASM
#include <MSFS/MSFS_WindowsTypes.h>
#include <SimConnect.h>
#include <string>
#include <vector>

namespace t154 {
namespace wsc {
HANDLE handle();
double now_ms();
bool paused();
bool calc_intercept(const char *code);
void nav_init();
bool nav_recv(const SIMCONNECT_RECV *r, DWORD sz);
void nav_poll();
int nav_resolve(const std::string &rel, std::string *data);
}
}
#endif
