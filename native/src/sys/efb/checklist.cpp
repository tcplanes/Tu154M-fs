#include <cstdio>
#include "checklist.h"
#include "efb.h"
#include "../../core/t154.h"

namespace t154 {
namespace efb {
namespace chk {

const Section SEC[NSEC + 1] = {
  {},
  {0, false, 1, 10, 1, 10, 1, 1, 9, 4, 76, 28, 350},
  {0, false, 11, 20, 11, 20, 1, 11, 20, 4, 443, 28, 350},
  {0, true, 1, 3, 1, 3, 0, 1, 3, 207, 71, 28, 91},
  {0, true, 4, 12, 4, 12, 0, 4, 12, 207, 173, 28, 327},
  {0, true, 13, 20, 13, 20, 0, 13, 13, 207, 513, 28, 289},
  {1, false, 8, 14, 0, 0, 0, 8, 12, 4, 323, 28, 257},
  {1, false, 15, 20, 0, 0, 0, 15, 19, 4, 590, 28, 213},
  {1, true, 1, 9, 1, 9, 0, 1, 3, 207, 73, 28, 315},
  {1, true, 10, 20, 10, 20, 0, 10, 14, 207, 404, 28, 396},
};

static const char *const NAMES[NSEC + 1][3] = {
  {"", "", ""},
  {"Перед запуском двигателей", "Before engines start", "Przed uruchomieniem silników"},
  {"Перед выруливанием", "Before taxi", "Przed kołowaniem"},
  {"На рулении", "On taxi", "Kołowanie"},
  {"На предварительном старте", "Before line-up", "Przed wejściem na pas"},
  {"На исполнительном старте", "Before take-off", "Na starcie wykonawczym"},
  {"Перед снижением", "On top of descent", "Przed zniżaniem"},
  {"После перехода на давление аэродрома", "After passing transition level", "Po przejściu na QFE"},
  {"Перед 3-м разворотом или на удалении 20-25 км", "Before base turn or 20-25 km before final", "Przed 3. zakrętem lub w odległości 20-25 km"},
  {"До пролёта ДПРМ", "After ILS established", "Przed przelotem DRL"},
};
static const char *const SIDES[2][3] = {{"Перед взлётом", "Before take-off", "Przed startem"},
                                        {"Перед посадкой", "Before landing", "Przed lądowaniem"}};
static const char *const TITLE[3] = {"Карта контрольных проверок", "Checklists", "Listy kontrolne"};
static int li(int l) { return l < 0 || l > 2 ? 1 : l; }
const char *section_name(int n, int l) { return n >= 1 && n <= NSEC ? NAMES[n][li(l)] : ""; }
const char *side_name(int s, int l) { return SIDES[s ? 1 : 0][li(l)]; }
const char *app_title(int l) { return TITLE[li(l)]; }
}
const char *tx_extra(int t, int l) { return t == TX_X_CHECKLIST ? chk::app_title(l) : ""; }
namespace chk {

static D fid(int row) {
  static D ids[NROW + 1];
  static bool init = false;
  if (!init) {
    init = true;
    for (int r = 1; r <= NROW; r++) { char n[64]; std::snprintf(n, sizeof n, "tu154b2/custom/checklist/fishka_%d", r); ids[r] = dr(n); }
  }
  return row >= 1 && row <= NROW ? ids[row] : ids[1];
}
static D d_side() { static D d = dr("tu154b2/custom/checklist/side"); return d; }
static D d_sel() { static D d = dr("tu154b2/custom/checklist/checklist_selected"); return d; }

int slider(int row) { return get(fid(row)) != 0 ? 1 : 0; }
void toggle(int row) { if (row >= 1 && row <= NROW) { set(fid(row), 1 - slider(row)); dirty(); } }
int side() { return get(d_side()) != 0 ? 1 : 0; }
void set_side(int s) { set(d_side(), s ? 1 : 0); dirty(); }
int selected() { const int s = (int)get(d_sel()); return s >= 1 && s <= NSEC ? s : 0; }
static bool STARTED[NSEC + 1];
bool started(int n) { return n >= 1 && n <= NSEC && (STARTED[n] || selected() == n); }
void choose(int n) {
  if (n < 1 || n > NSEC) return;
  STARTED[n] = true;
  const Section &c = SEC[n];
  if (c.set_lo) for (int r = c.set_lo; r <= c.set_hi; r++) set(fid(r), c.set_v);
  if (selected() != n) set(d_sel(), n);
  set_side(c.side);
}
void stop() { set(d_sel(), 0); dirty(); }
int total_items(int n) { return n >= 1 && n <= NSEC ? SEC[n].it_hi - SEC[n].it_lo + 1 : 0; }
int done_items(int n) {
  if (n < 1 || n > NSEC) return 0;
  int k = 0;
  for (int r = SEC[n].it_lo; r <= SEC[n].it_hi; r++) if (slider(r) == (SEC[n].right ? 1 : 0)) k++;
  return k;
}
bool completed(int n) { return started(n) && total_items(n) > 0 && done_items(n) == total_items(n); }
double pack() {
  double v = 0;
  for (int r = NROW; r >= 1; r--) v = v * 2 + slider(r);
  v += side() * 1048576.0 + selected() * 2097152.0;
  for (int n = 1; n <= NSEC; n++) if (started(n)) v += 33554432.0 * (double)(1 << (n - 1));
  return v;
}

}
}
}
