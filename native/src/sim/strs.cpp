// Tu-154M native - string sim datarefs (SND-2) + livery -> X-Plane livery folder / cockpit look (CORE stream).
// Same rules as the Lua build's host/lua/host/livery.lua: (A:LIVERY NAME) or (A:LIVERY FOLDER) is looked up in
// contract/ext_liveries.csv (msfs folder, livery name, xp folder; case-insensitive; a folder path's last part too).
// acf_livery_path = "/XP/Aircraft/tu154m/liveries/<xp folder>/" (read_file maps "/XP/" to the packaged "xp/" tree);
// unknown livery = "" (X-Plane's default livery). tu154b2/custom/cockpit/look = the livery twin's look (" [PL cockpit]" = 1):
// in MSFS the beige textures come with the twin livery, so the look follows the livery.
#include "../core/core_int.h"
#include <cctype>
#include <cstring>
#include <string>

namespace t154 {
namespace {
const char *AC = "/XP/Aircraft/tu154m";
std::string gLivName = "\x01", gPath, gTail;
double gT = -9;
int gLook = 0;

std::string norm(const char *s) {
  std::string r(s ? s : "");
  size_t a = r.find_first_not_of(" \t"), b = r.find_last_not_of(" \t");
  r = a == std::string::npos ? "" : r.substr(a, b - a + 1);
  for (char &c : r) c = (char)tolower((unsigned char)c);
  return r;
}
const LiveryRow *lookup(const std::string &name) {
  std::string n = norm(name.c_str());
  for (int i = 0; i < kLiveryN; i++) {
    const LiveryRow &r = kLivery[i];
    if (n == norm(r.msfs) || n == norm(r.name) || n == norm(r.xp)) return &r;
  }
  size_t p = name.find_last_of("/\\");
  if (p != std::string::npos && p + 1 < name.size()) return lookup(name.substr(p + 1));
  return nullptr;
}
void livery_tick() {
  if (run_time() - gT < 1 && gLivName[0] != '\x01') return;
  gT = run_time();
  std::string name = plat::calc_str("(A:LIVERY NAME, string)");
  if (name.empty()) name = plat::calc_str("(A:LIVERY FOLDER, string)");
  if (name == gLivName) return;
  gLivName = name;
  const LiveryRow *r = lookup(name);
  gPath = r ? std::string(AC) + "/liveries/" + r->xp + "/" : "";
  gLook = r ? r->look : (name.find("[PL cockpit]") != std::string::npos ? 1 : 0);
  std::string atc = plat::calc_str("(A:ATC ID, string)");
  gTail = (r && *r->atc) ? r->atc : (atc.empty() ? "555" : atc);
  *slot_of("tu154b2/custom/cockpit/look", -1) = gLook;
  log("native: livery '%s' -> %s, cockpit look %d", name.c_str(), r ? r->xp : "(default)", gLook);
}
struct Reg {   // the look is applied at boot and whenever the livery changes
  Reg() { register_system({"livery", 6, livery_tick, livery_tick}); }
} gReg;
}  // namespace

const char *sim_str(const char *name) {
  if (!name) return "";
  if (!strcmp(name, "sim/aircraft/view/acf_livery_path")) { livery_tick(); return gPath.c_str(); }
  if (!strcmp(name, "sim/aircraft/view/acf_tailnum")) { livery_tick(); return gTail.c_str(); }
  if (!strcmp(name, "sim/aircraft/view/acf_ui_name")) return "Tu-154M";
  if (!strcmp(name, "sim/aircraft/view/acf_ICAO")) return "T154";
  if (!strcmp(name, "sim/aircraft/view/acf_descrip")) return "Tupolev Tu154M";
  if (!strcmp(name, "sim/aircraft/view/acf_author")) return "Felis/Masterskaya";
  if (!strcmp(name, "sim/aircraft/view/acf_studio")) return "Felis Planes";
  if (!strcmp(name, "sim/aircraft/view/acf_manufacturer")) return "Tupolev";
  if (!strcmp(name, "sim/aircraft/acf_relative_path") || !strcmp(name, "sim/aircraft/view/acf_relative_path")) return "Aircraft/tu154m/tu154.acf";
  return "";
}

}  // namespace t154
