// Tu-154M systems bridge - BR-SC glue API (BR-SC owns this header). What host_main (CORE) calls around the SimLink loop,
// plus the internal seams between the BR-SC files. Pure C++ / Windows-free so any TU can include it.
//
// Host loop (see native/status/BR-SC.md):
//   files_net_init();                               // once: work dir, package root, HTTP worker, AVX hooks
//   SimLink *l = make_sc_link();
//   loop: if (!l->connected()) { if (l->open("Tu154M_Systems")) api_attach(l); else { sleep; continue; } }
//         double t; if (!l->pump(&t)) { link_wait(l, 5); continue; }   // never blocks longer than max_ms
//         api_frame();                              // key notes -> handlers, HTTP + file callbacks (main thread)
//         ... gauge update / draw (core_frame) ...
//         l->flush();
//         if (l->quit_requested()) break;
//   api_detach(); files_net_shutdown();
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace t154 {
namespace bridge {

class SimLink;

// ---- sc_api.cpp: the MSFS wasm API on SimLink ---------------------------------------------------------------------
void api_attach(SimLink *l);         // after every successful open(): resets the slot caches (slots die with close())
void api_detach();                   // the API keeps answering from its last values (writes are dropped)
SimLink *api_link();                 // attached link or nullptr
void api_frame();                    // once per sim frame after pump(): key notes -> registered key handlers,
                                     // HTTP / file completions (callbacks always run on the caller's thread)
// read-after-write: a module write is what the module reads back until the sim echoes it or this many frames pass
void api_set_write_hold(int frames); // default 3

// string SimVars ("(A:LIVERY NAME, string)" in calculator code). SimLink has no strings (requests_CORE.md BR-SC-2);
// sc_link.cpp registers a provider while connected. Returns false = unknown / not yet received.
typedef bool (*StrVarFn)(const char *name, std::string *out);
void set_string_var_source(StrVarFn f);

// true when name is a KEY_* event of the SDK (MSFS_EventsEnum.h); sc_link.cpp holds back other names until SimConnect
// had the chance to reject them
bool key_name_known(const char *name);

// ---- sc_keys.cpp: hardware throttle / gear keys (the wasm msfs_io.cpp hw_key, on SimLink key notes) ------------------
const char *const *hw_key_names(int *n);   // SimConnect event names the core intercepts (watch_keys list)

// ---- sc_link.cpp ------------------------------------------------------------------------------------------------
void link_wait(SimLink *l, int max_ms);    // sleep until SimConnect signals data (or max_ms); plain Sleep for other links
// env T154_KEYS_NOMASK=1: hardware keys are only observed, not masked (default: masked = the sim never sees them)

// ---- files_net.cpp ----------------------------------------------------------------------------------------------
void files_net_init();               // idempotent
void files_net_shutdown();
bool files_restart_wanted();         // the user picked the package folder in the "not found" message: restart the app
const std::string &work_dir();       // %LOCALAPPDATA%\Tu154M_Systems\work (created)
const std::string &package_root();   // <Community>\tu154m-fs ("" = not found; env T154_PKG_ROOT overrides)
const std::string &sasl_root();      // package_root + html_ui/Pages/VCockpit/Instruments/TU154M/SASL (env T154_PKG_SASL)
void files_poll();                   // deliver finished file reads (called by api_frame)
// HTTP (WinHTTP on a worker thread); completion delivered by net_poll() on the main thread
struct HttpResult { int status; int transport_err; std::string body; std::string headers; };
typedef void (*HttpCb)(uint64_t id, const HttpResult &r, void *ud);
uint64_t http_start(const char *method, const char *url, const std::string &body, const std::string &headers, HttpCb cb,
                    void *ud);       // 0 = rejected (bad url)
bool http_cancel(uint64_t id);
int http_state(uint64_t id);          // 1 new, 2 waiting, 3 data ready, 4 failed, 0 unknown
void net_poll();                     // called by api_frame

}  // namespace bridge
}  // namespace t154
