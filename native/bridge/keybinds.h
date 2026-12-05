// Tu-154M systems bridge - controller key bindings (03/12, KEYS). Any button / POV direction of any game controller
// (DirectInput 8: up to 128 buttons + 4 POV hats per device, every attached device) can be bound to any cockpit function.
// A binding does exactly what the click on the cockpit control does: it writes the same cockpit L:var the 3D model writes
// (core lvars.cpp adopts it, a shared-cockpit slave forwards it to the host there), or - for commands that have no
// cockpit control (t154/absu/h, sim/flight_controls/landing_gear_up ...) - runs the command like the cockpit command
// rows (a slave forwards it to the host through the synthetic L:var T154K_<command>).
// Bindings: <home>\work\keybinds.json, loaded at start; nothing runs (no controller thread) while there are none.
#pragma once
#include <string>
#include <vector>

namespace t154 {
namespace bridge {

// ---- host_main.cpp ------------------------------------------------------------------------------------------------
void keybinds_start(const char *work_dir);   // load the bindings (controller thread only when there are some)
void keybinds_frame();                       // systems thread, every frame before the core frame
void keybinds_stop();
// ---- logwin.cpp (UI thread) ------------------------------------------------------------------------------------------
void keybinds_window(void *owner_hwnd);      // open / raise the Key bindings window

// ---- shared by keybinds.cpp (engine) and keybinds_win.cpp (window) -----------------------------------------------------
enum KbAct { KA_CMD = 0, KA_HOLD, KA_TOGGLE, KA_SET, KA_STEP, KA_N };
const char *kb_act_name(int a);
enum KbTk { TK_ROW = 0, TK_CMD = 1 };        // cockpit L:var row / command without a cockpit control
struct KbEntry {                             // one bindable function (catalogue: immutable once published)
  std::string id, name, group, target;       // id = "fav:..", "lv:<L:var>[#+|#-]", "cmd:<command>"
  int tk = TK_ROW;
  int row = -1;                              // kLv index (TK_ROW)
  int lvkind = 0;                            // LvKind of the row
  double lo = 0, hi = 1;                     // value range (row min / max)
  int act = KA_CMD; double val = 1; bool rep = false;   // default action
  bool fav = false;
};
struct KbBind {
  std::string entry;                         // KbEntry::id
  std::string dev, devname;                  // device key ("VID:PID#n") + product name (shown, fallback match)
  int btn = 0;                               // 0..127 button, 128 + 4*hat + dir (0 up, 1 right, 2 down, 3 left)
  int act = KA_CMD; double val = 1; bool rep = false;
};
struct KbDevice { std::string key, name; int buttons = 0, povs = 0; };

const std::vector<KbEntry> *kb_catalogue();  // nullptr until the systems are up (built on the systems thread)
std::vector<KbBind> kb_bindings();
void kb_set_binding(const KbBind &b);        // replaces the binding of b.entry
void kb_clear_binding(const std::string &entry);
void kb_clear_all();
std::vector<KbDevice> kb_devices();
std::string kb_button_name(int btn);
std::string kb_bind_text(const KbBind &b);   // "Honeycomb Alpha: button 5"
std::string kb_pressed_text();               // what is held right now on every controller (live view)
void kb_ensure_polling();                    // start the controller thread (window open / first binding)
void kb_rescan();
void kb_capture(bool on);                    // capture: bound actions pause; the next press is reported
bool kb_captured(std::string *dev, std::string *devname, int *btn);
std::string kb_file();
std::string kb_status();                     // engine note for the window (errors, last action)

}  // namespace bridge
}  // namespace t154
