// Which simulator the systems app is connected to, for display only (EFB lock screen, settings "version" row).
// Set by the SimConnect link from SIMCONNECT_RECV_OPEN (application major 11 = MSFS 2020 "KittyHawk", 12 = MSFS 2024
// "SunRise"); "MSFS" until then and in the desk / mock builds.
#pragma once
namespace t154 {
inline const char *&sim_label_ref() { static const char *s = "MSFS"; return s; }
inline const char *sim_label() { return sim_label_ref(); }
inline void set_sim_label(const char *s) { sim_label_ref() = s; }
}  // namespace t154
