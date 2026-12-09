#pragma once
namespace t154 {
inline const char *&sim_label_ref() { static const char *s = "MSFS"; return s; }
inline const char *sim_label() { return sim_label_ref(); }
inline void set_sim_label(const char *s) { sim_label_ref() = s; }
}
