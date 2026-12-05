// Tu-154M systems bridge: navigation data from the simulator (SimConnect Facilities API).
// The exe reads the nav database MSFS itself uses (its built-in data, or a Navigraph update installed in the sim) live,
// in memory only: nothing is written to disk and nothing is cached between runs.
//   * fixes / navaids / airports: from the sim's facility lists, served as X-Plane-format text to navdb.cpp
//   * SIDs / STARs / approaches: fetched per airport when the UNS asks for it
//   * airways + holds: fetched per fix / per airway on demand (navdb::Provider)
// read_file("nav/...") requests wait here until their data is ready. Nav data contents are never logged (counts only).
// env T154_NAV_SOURCE=package: the old behaviour (files from the package's nav folder, provider off).
#pragma once
#include <string>
#include <vector>

namespace t154 {
namespace bridge {
namespace navsc {

bool enabled();                                          // provider in use (default) - starts its thread on first call
// rel = "nav/..." package path. 0 = still fetching, 1 = *data holds the file, 2 = no such file
int resolve(const std::string &rel, std::vector<char> *data);
void poll();                                             // main thread, every frame: hands fetched airways / holds to navdb
void shutdown();
const char *status();                                    // one line for the log / EFB ("" = idle)
// shared cockpit (05/12 user: "navdata must be synced to host"): a guest takes SIDs / STARs / approaches from the HOST's
// simulator so both UNS show the same lists (the blob sync carries list indices). Any thread.
void remote_mode(bool on);                               // guest joined (true) / left (false): parsed procedures are dropped
bool remote_take(std::string *name);                     // guest: next file to ask the host for ("CIFP/EPWA.dat")
void remote_put(const std::string &name, int st, const std::string &data);   // guest: the host's answer (st 1 data, 2 none)
int host_fetch(const std::string &name, std::string *data);                   // host: 0 still fetching, 1 data, 2 none
// airways / holds: a guest's fetch requests go to the host ("AWYF\tid\tregion", "AWYW\tname\tid\tregion" via remote_take);
// the host runs them for crew member 'tag' and hands the results back as records
void host_awy(int tag, const std::string &req);
bool host_awy_take(int *tag, std::string *rec);         // host: next result record for crew member *tag
void remote_awy(const std::string &rec);                 // guest: a result record from the host

}  // namespace navsc
}  // namespace bridge
}  // namespace t154
