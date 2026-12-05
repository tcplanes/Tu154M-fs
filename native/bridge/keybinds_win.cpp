// Tu-154M systems bridge - Key bindings window (03/12, KEYS). Opened from the log window's "Key bindings" button; runs on
// the log window's UI thread (its message loop dispatches this window too). Engine: keybinds.cpp.
//   top    : search, group filter, "Bound only", Rescan controllers, Clear all
//   info   : attached controllers + what is pressed right now (live: lets you find a button's number)
//   list   : every bindable function (common ABSU / controls functions first, then every cockpit control by panel,
//            then commands without a cockpit control) with its binding and action
//   bottom : the selected function: action (hold / toggle / set / step / command), value, repeat while held,
//            Bind (then press the controller button; Esc = cancel), Clear. Double click = Bind, Del = Clear.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include "keybinds.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <map>
#include <string>
#include <vector>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

namespace t154 {
namespace bridge {
namespace {

enum { ID_KSEARCH = 301, ID_KGROUP, ID_KBOUND, ID_KRESCAN, ID_KCLEARALL, ID_KLIST, ID_KACT, ID_KVAL, ID_KREP, ID_KBIND, ID_KCLEAR,
       ID_KTIMER = 3 };
const COLORREF K_BG = RGB(30, 30, 30), K_PANEL = RGB(37, 37, 38), K_TEXT = RGB(212, 212, 212), K_DIM = RGB(140, 140, 140),
               K_EDIT = RGB(60, 60, 60), K_WARN = RGB(229, 192, 123), K_OK = RGB(106, 153, 85), K_CAT = RGB(86, 156, 214);

HWND w_main, w_search, w_group, w_bound, w_rescan, w_clearall, w_list, w_act, w_val, w_rep, w_bind, w_clear;
HFONT w_ui, w_uib;
HBRUSH w_brPanel, w_brEdit;
int w_dpi = 96, w_toph = 34, w_infoh = 44, w_both = 76;
WNDPROC w_listProc0;

const std::vector<KbEntry> *w_cat = nullptr;
std::vector<int> w_rows;                       // shown catalogue indices
std::map<std::string, KbBind> w_bind_of;       // entry id -> binding
std::vector<std::string> w_groups;
std::wstring w_q;
int w_sel = -1;                                // catalogue index of the selection
bool w_capturing = false;
DWORD w_cap_t = 0;
std::string w_note, w_info_last;
COLORREF w_note_col = K_TEXT;
bool w_loading = false;                        // filling the bottom panel (no change events)

int S(int v) { return MulDiv(v, w_dpi, 96); }
std::wstring W(const std::string &s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}
std::string U(const std::wstring &w) {
  if (w.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, 0);
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}
std::wstring lw(std::wstring s) { for (auto &c : s) c = (wchar_t)towlower(c); return s; }
void note(const std::string &s, COLORREF c = K_TEXT) {
  w_note = s; w_note_col = c;
  RECT rc; GetClientRect(w_main, &rc);
  RECT r{0, rc.bottom - w_both, rc.right, rc.bottom};
  InvalidateRect(w_main, &r, FALSE);
}
bool is_command(const KbEntry &e) { return e.tk == TK_CMD || e.lvkind == 1 /*LV_CMD_HOLD*/ || e.lvkind == 2 /*LV_CMD_ONCE*/; }
std::string act_text(const KbEntry &e, int act, double val, bool rep) {
  char b[96];
  if (is_command(e)) snprintf(b, sizeof b, "command%s", rep ? ", repeat" : "");
  else if (act == KA_HOLD) snprintf(b, sizeof b, "hold %g", val);
  else if (act == KA_TOGGLE) snprintf(b, sizeof b, "toggle %g / %g", e.lo, e.hi);
  else if (act == KA_SET) snprintf(b, sizeof b, "set %g", val);
  else if (act == KA_STEP) snprintf(b, sizeof b, "step %+g%s", val, rep ? ", repeat" : "");
  else snprintf(b, sizeof b, "%s", kb_act_name(act));
  return b;
}

void reload_bindings() {
  w_bind_of.clear();
  for (const KbBind &b : kb_bindings()) w_bind_of[b.entry] = b;
}
void refilter() {
  if (!w_cat) return;
  int g = (int)SendMessageW(w_group, CB_GETCURSEL, 0, 0);
  std::string grp = g > 0 && g - 1 < (int)w_groups.size() ? w_groups[g - 1] : std::string();
  bool bound = SendMessageW(w_bound, BM_GETCHECK, 0, 0) == BST_CHECKED;
  w_rows.clear();
  for (int i = 0; i < (int)w_cat->size(); i++) {
    const KbEntry &e = (*w_cat)[i];
    if (!grp.empty() && e.group != grp) continue;
    if (bound && !w_bind_of.count(e.id)) continue;
    if (!w_q.empty()) {
      std::wstring hay = lw(W(e.name + "  " + e.group + "  " + e.target));
      auto it = w_bind_of.find(e.id);
      if (it != w_bind_of.end()) hay += lw(W(kb_bind_text(it->second)));
      if (hay.find(w_q) == std::wstring::npos) continue;
    }
    w_rows.push_back(i);
  }
  ListView_SetItemCountEx(w_list, (int)w_rows.size(), LVSICF_NOSCROLL);
  InvalidateRect(w_list, nullptr, FALSE);
  int pos = -1;
  for (int r = 0; r < (int)w_rows.size(); r++) if (w_rows[r] == w_sel) pos = r;
  ListView_SetItemState(w_list, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
  if (pos >= 0) { ListView_SetItemState(w_list, pos, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); ListView_EnsureVisible(w_list, pos, FALSE); }
}
void fill_catalogue() {
  w_cat = kb_catalogue();
  if (!w_cat) return;
  w_groups.clear();
  for (const KbEntry &e : *w_cat) if (std::find(w_groups.begin(), w_groups.end(), e.group) == w_groups.end()) w_groups.push_back(e.group);
  std::sort(w_groups.begin() + (w_groups.empty() ? 0 : 1), w_groups.end());   // "* Common" stays first
  SendMessageW(w_group, CB_RESETCONTENT, 0, 0);
  SendMessageW(w_group, CB_ADDSTRING, 0, (LPARAM)L"All panels / groups");
  for (const std::string &g : w_groups) SendMessageW(w_group, CB_ADDSTRING, 0, (LPARAM)W(g).c_str());
  SendMessageW(w_group, CB_SETCURSEL, 0, 0);
  reload_bindings();
  refilter();
  char b[128];
  snprintf(b, sizeof b, "%d functions. Select one, then Bind and press a button on any controller.", (int)w_cat->size());
  note(b);
}

// ---- bottom panel ------------------------------------------------------------------------------------------------------
void act_items(const KbEntry &e) {
  SendMessageW(w_act, CB_RESETCONTENT, 0, 0);
  if (is_command(e)) { SendMessageW(w_act, CB_ADDSTRING, 0, (LPARAM)L"Command: press = begin, release = end"); return; }
  SendMessageW(w_act, CB_ADDSTRING, 0, (LPARAM)L"Hold: value while held, 0 on release");
  SendMessageW(w_act, CB_ADDSTRING, 0, (LPARAM)L"Toggle: between min and max");
  SendMessageW(w_act, CB_ADDSTRING, 0, (LPARAM)L"Set: value on press");
  SendMessageW(w_act, CB_ADDSTRING, 0, (LPARAM)L"Step: add value on press");
}
void current_action(int *act, double *val, bool *rep) {
  const KbEntry &e = (*w_cat)[w_sel];
  auto it = w_bind_of.find(e.id);
  if (it != w_bind_of.end()) { *act = it->second.act; *val = it->second.val; *rep = it->second.rep; }
  else { *act = e.act; *val = e.val; *rep = e.rep; }
  if (is_command(e)) *act = KA_CMD;
}
void panel_action(int *act, double *val, bool *rep);
void update_enables() {
  bool sel = w_cat && w_sel >= 0;
  int act = KA_CMD; double val = 1; bool rep = false;
  if (sel) panel_action(&act, &val, &rep);
  EnableWindow(w_act, sel && !w_capturing);
  EnableWindow(w_val, sel && !w_capturing && (act == KA_HOLD || act == KA_SET || act == KA_STEP));
  EnableWindow(w_rep, sel && !w_capturing && (act == KA_STEP || act == KA_CMD));
  EnableWindow(w_bind, sel);
  EnableWindow(w_clear, sel && !w_capturing && w_bind_of.count((*w_cat)[w_sel].id));
  SetWindowTextW(w_bind, w_capturing ? L"Cancel" : L"Bind...");
}
void load_panel() {
  w_loading = true;
  if (w_cat && w_sel >= 0) {
    const KbEntry &e = (*w_cat)[w_sel];
    act_items(e);
    int act; double val; bool rep;
    current_action(&act, &val, &rep);
    SendMessageW(w_act, CB_SETCURSEL, is_command(e) ? 0 : std::max(0, act - KA_HOLD), 0);
    wchar_t b[32]; swprintf(b, 32, L"%g", val);
    SetWindowTextW(w_val, b);
    SendMessageW(w_rep, BM_SETCHECK, rep ? BST_CHECKED : BST_UNCHECKED, 0);
  } else {
    SendMessageW(w_act, CB_RESETCONTENT, 0, 0);
    SetWindowTextW(w_val, L"");
  }
  w_loading = false;
  update_enables();
  RECT rc; GetClientRect(w_main, &rc);
  RECT r{0, rc.bottom - w_both, rc.right, rc.bottom};
  InvalidateRect(w_main, &r, FALSE);
}
// the panel's action for the selection (binding being made or edited)
void panel_action(int *act, double *val, bool *rep) {
  const KbEntry &e = (*w_cat)[w_sel];
  int c = (int)SendMessageW(w_act, CB_GETCURSEL, 0, 0);
  *act = is_command(e) ? KA_CMD : KA_HOLD + std::max(0, c);
  wchar_t b[64]; GetWindowTextW(w_val, b, 64);
  *val = _wtof(b);
  if (*act == KA_TOGGLE) *val = 1;
  *rep = SendMessageW(w_rep, BM_GETCHECK, 0, 0) == BST_CHECKED;
}
void panel_changed() {
  if (w_loading || !w_cat || w_sel < 0) return;
  auto it = w_bind_of.find((*w_cat)[w_sel].id);
  int act; double val; bool rep;
  panel_action(&act, &val, &rep);
  if (it != w_bind_of.end()) {
    KbBind b = it->second;
    b.act = act; b.val = val; b.rep = rep;
    kb_set_binding(b);
    reload_bindings();
    InvalidateRect(w_list, nullptr, FALSE);
  }
  update_enables();
}
void cancel_capture(const char *why) {
  if (!w_capturing) return;
  w_capturing = false;
  kb_capture(false);
  update_enables();
  if (why) note(why, K_DIM);
}
void start_capture() {
  if (!w_cat || w_sel < 0) return;
  if (w_capturing) { cancel_capture("binding cancelled"); return; }
  kb_ensure_polling();
  kb_capture(true);
  w_capturing = true; w_cap_t = GetTickCount();
  update_enables();
  note("Press the controller button / hat for:  " + (*w_cat)[w_sel].name + "   (Esc = cancel, 15 s)", K_WARN);
  SetFocus(w_list);
}
void finish_capture(const std::string &dev, const std::string &devname, int btn) {
  w_capturing = false;
  const KbEntry &e = (*w_cat)[w_sel];
  KbBind b; b.entry = e.id; b.dev = dev; b.devname = devname; b.btn = btn;
  panel_action(&b.act, &b.val, &b.rep);
  kb_set_binding(b);
  reload_bindings();
  std::string also;
  for (auto &kv : w_bind_of)
    if (kv.first != e.id && kv.second.dev == dev && kv.second.btn == btn)
      for (const KbEntry &x : *w_cat) if (x.id == kv.first) { also += (also.empty() ? "" : ", ") + x.name; break; }
  refilter();
  update_enables();
  if (also.empty()) note("bound: " + e.name + "  =  " + kb_bind_text(b), K_OK);
  else note("bound: " + e.name + "  =  " + kb_bind_text(b) + "   (this button also does: " + also + ")", K_WARN);
}

// ---- list --------------------------------------------------------------------------------------------------------------
void list_getdisp(NMLVDISPINFOW *di) {
  static std::wstring buf;
  if (!(di->item.mask & LVIF_TEXT) || di->item.iItem < 0 || di->item.iItem >= (int)w_rows.size()) return;
  const KbEntry &e = (*w_cat)[w_rows[di->item.iItem]];
  auto it = w_bind_of.find(e.id);
  switch (di->item.iSubItem) {
    case 0: buf = W(e.name); break;
    case 1: buf = W(e.group); break;
    case 2: buf = it != w_bind_of.end() ? W(kb_bind_text(it->second)) : L"-"; break;
    case 3: buf = it != w_bind_of.end() ? W(act_text(e, it->second.act, it->second.val, it->second.rep))
                                        : W(act_text(e, e.act, e.val, e.rep)); break;
    default: buf.clear();
  }
  wcsncpy_s(di->item.pszText, di->item.cchTextMax, buf.c_str(), _TRUNCATE);
}
LRESULT list_custom(NMLVCUSTOMDRAW *cd) {
  switch (cd->nmcd.dwDrawStage) {
    case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
    case CDDS_ITEMPREPAINT: return CDRF_NOTIFYSUBITEMDRAW;
    case CDDS_ITEMPREPAINT | CDDS_SUBITEM: {
      int i = (int)cd->nmcd.dwItemSpec;
      if (i < 0 || i >= (int)w_rows.size()) return CDRF_DODEFAULT;
      const KbEntry &e = (*w_cat)[w_rows[i]];
      bool bound = w_bind_of.count(e.id) != 0;
      cd->clrTextBk = (i & 1) ? RGB(34, 34, 34) : K_BG;
      cd->clrText = cd->iSubItem == 2 && bound ? K_OK : cd->iSubItem == 1 ? K_CAT : (cd->iSubItem == 3 ? K_DIM : K_TEXT);
      return CDRF_NEWFONT;
    }
  }
  return CDRF_DODEFAULT;
}
LRESULT CALLBACK list_sub(HWND h, UINT msg, WPARAM w, LPARAM l) {
  if (msg == WM_GETDLGCODE && w_capturing) return DLGC_WANTALLKEYS;
  if (msg == WM_KEYDOWN) {
    if (w == VK_ESCAPE && w_capturing) { cancel_capture("binding cancelled"); return 0; }
    if (w == VK_RETURN) { start_capture(); return 0; }
    if (w == VK_DELETE && w_cat && w_sel >= 0 && !w_capturing) { SendMessageW(w_main, WM_COMMAND, ID_KCLEAR, 0); return 0; }
  }
  return CallWindowProcW(w_listProc0, h, msg, w, l);
}

// ---- window ------------------------------------------------------------------------------------------------------------
void layout() {
  RECT rc; GetClientRect(w_main, &rc);
  int x = S(8), y = S(5), h = w_toph - S(10), gap = S(6);
  MoveWindow(w_search, x, y, S(300), h, TRUE); x += S(300) + gap;
  MoveWindow(w_group, x, y, S(260), S(400), TRUE); x += S(260) + gap;
  MoveWindow(w_bound, x, y, S(100), h, TRUE); x += S(100) + gap;
  MoveWindow(w_rescan, x, y, S(130), h, TRUE); x += S(130) + gap;
  MoveWindow(w_clearall, x, y, S(80), h, TRUE);
  int top = w_toph + w_infoh, bot = rc.bottom - w_both;
  MoveWindow(w_list, 0, top, rc.right, std::max(10, (int)(bot - top)), TRUE);
  int by = bot + S(8);
  x = S(8);
  MoveWindow(w_act, x, by + S(22), S(300), S(300), TRUE); x += S(300) + gap;
  x += S(44);   // "Value" label (paint)
  MoveWindow(w_val, x, by + S(22), S(70), S(24), TRUE); x += S(70) + gap;
  MoveWindow(w_rep, x, by + S(22), S(140), S(24), TRUE); x += S(140) + gap;
  MoveWindow(w_bind, x, by + S(21), S(90), S(26), TRUE); x += S(90) + gap;
  MoveWindow(w_clear, x, by + S(21), S(70), S(26), TRUE);
  int cw = rc.right - S(20);
  int c0 = std::max(S(260), cw * 40 / 100), c1 = cw * 18 / 100, c2 = cw * 26 / 100, c3 = cw - c0 - c1 - c2;
  ListView_SetColumnWidth(w_list, 0, c0); ListView_SetColumnWidth(w_list, 1, c1);
  ListView_SetColumnWidth(w_list, 2, c2); ListView_SetColumnWidth(w_list, 3, std::max(S(80), c3));
}
std::string info_text() {
  std::string s;
  auto dv = kb_devices();
  if (dv.empty()) s = "Controllers: none found yet (plug one in, then Rescan)";
  else {
    s = "Controllers: ";
    for (size_t i = 0; i < dv.size(); i++) s += (i ? ",  " : "") + dv[i].name + " [" + dv[i].key + "]";
  }
  std::string p = kb_pressed_text();
  s += "\n";
  s += p.empty() ? "Pressed now: -" : "Pressed now: " + p;
  return s;
}
void paint(HWND h) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(h, &ps);
  RECT rc; GetClientRect(h, &rc);
  RECT top{0, 0, rc.right, w_toph + w_infoh};
  FillRect(dc, &top, w_brPanel);
  RECT bot{0, rc.bottom - w_both, rc.right, rc.bottom};
  FillRect(dc, &bot, w_brPanel);
  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, w_ui);
  SetTextColor(dc, K_DIM);
  std::wstring info = W(info_text());
  RECT ir{S(10), w_toph, rc.right - S(10), w_toph + w_infoh};
  DrawTextW(dc, info.c_str(), (int)info.size(), &ir, DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS | DT_WORDBREAK);
  int by = rc.bottom - w_both + S(8);
  SelectObject(dc, w_uib);
  SetTextColor(dc, K_TEXT);
  std::wstring t = w_cat && w_sel >= 0 ? W((*w_cat)[w_sel].name) + L"     " + W((*w_cat)[w_sel].target) : L"(select a function)";
  RECT tr{S(10), by, rc.right - S(10), by + S(20)};
  DrawTextW(dc, t.c_str(), (int)t.size(), &tr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
  SelectObject(dc, w_ui);
  SetTextColor(dc, K_DIM);
  RECT vr{S(8) + S(300) + S(6), by + S(22), S(8) + S(300) + S(6) + S(42), by + S(46)};
  DrawTextW(dc, L"Value", 5, &vr, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
  SetTextColor(dc, w_note_col);
  std::wstring n = W(w_note.empty() ? kb_status() : w_note);
  RECT nr{S(10), by + S(50), rc.right - S(10), rc.bottom};
  DrawTextW(dc, n.c_str(), (int)n.size(), &nr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
  EndPaint(h, &ps);
}
LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
    case WM_SIZE: if (w_list) layout(); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_PAINT: paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_GETMINMAXINFO: { MINMAXINFO *mm = (MINMAXINFO *)l; mm->ptMinTrackSize.x = S(1000); mm->ptMinTrackSize.y = S(400); return 0; }
    case WM_CTLCOLOREDIT: SetTextColor((HDC)w, K_TEXT); SetBkColor((HDC)w, K_EDIT); return (LRESULT)w_brEdit;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)w, K_TEXT); SetBkColor((HDC)w, K_PANEL); return (LRESULT)w_brPanel;
    case WM_CTLCOLORLISTBOX: SetTextColor((HDC)w, K_TEXT); SetBkColor((HDC)w, K_EDIT); return (LRESULT)w_brEdit;
    case WM_TIMER: {
      if (!IsWindowVisible(h)) return 0;
      if (!w_cat && kb_catalogue()) fill_catalogue();
      std::string inf = info_text();
      if (inf != w_info_last) { w_info_last = inf; RECT r{0, w_toph, 30000, w_toph + w_infoh}; InvalidateRect(h, &r, FALSE); }
      if (w_capturing) {
        std::string dev, name; int btn;
        if (kb_captured(&dev, &name, &btn)) finish_capture(dev, name, btn);
        else if (GetTickCount() - w_cap_t > 15000) cancel_capture("no button pressed - binding cancelled");
      }
      return 0;
    }
    case WM_NOTIFY: {
      NMHDR *nh = (NMHDR *)l;
      if (nh->hwndFrom != w_list || !w_cat) break;
      if (nh->code == LVN_GETDISPINFOW) { list_getdisp((NMLVDISPINFOW *)l); return 0; }
      if (nh->code == NM_CUSTOMDRAW) return list_custom((NMLVCUSTOMDRAW *)l);
      if (nh->code == LVN_ITEMCHANGED) {
        NMLISTVIEW *lv = (NMLISTVIEW *)l;
        if ((lv->uNewState & LVIS_SELECTED) && lv->iItem >= 0 && lv->iItem < (int)w_rows.size() && w_rows[lv->iItem] != w_sel) {
          cancel_capture(nullptr);
          w_sel = w_rows[lv->iItem];
          load_panel();
        }
        return 0;
      }
      if (nh->code == NM_DBLCLK) { if (((NMITEMACTIVATE *)l)->iItem >= 0) start_capture(); return 0; }
      break;
    }
    case WM_COMMAND:
      switch (LOWORD(w)) {
        case ID_KSEARCH:
          if (HIWORD(w) == EN_CHANGE) { wchar_t b[256]; GetWindowTextW(w_search, b, 256); w_q = lw(b); refilter(); }
          break;
        case ID_KGROUP: if (HIWORD(w) == CBN_SELCHANGE) refilter(); break;
        case ID_KBOUND: refilter(); break;
        case ID_KRESCAN: kb_ensure_polling(); kb_rescan(); note("looking for controllers...", K_DIM); break;
        case ID_KCLEARALL:
          if (!w_bind_of.empty() &&
              MessageBoxW(h, L"Remove ALL controller key bindings?", L"Key bindings", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
            cancel_capture(nullptr); kb_clear_all(); reload_bindings(); refilter(); load_panel(); note("all bindings removed", K_DIM);
          }
          break;
        case ID_KBIND: start_capture(); break;
        case ID_KCLEAR:
          if (w_cat && w_sel >= 0 && w_bind_of.count((*w_cat)[w_sel].id)) {
            kb_clear_binding((*w_cat)[w_sel].id); reload_bindings(); refilter(); load_panel();
            note("binding removed: " + (*w_cat)[w_sel].name, K_DIM);
          }
          break;
        case ID_KACT: if (HIWORD(w) == CBN_SELCHANGE) panel_changed(); break;
        case ID_KVAL: if (HIWORD(w) == EN_KILLFOCUS) panel_changed(); break;
        case ID_KREP: panel_changed(); break;
      }
      return 0;
    case WM_CLOSE: cancel_capture(nullptr); ShowWindow(h, SW_HIDE); return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}
HWND ctl(const wchar_t *cls, const wchar_t *t, DWORD style, int id, DWORD ex = 0) {
  HWND c = CreateWindowExW(ex, cls, t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 10, 10, w_main, (HMENU)(INT_PTR)id,
                           GetModuleHandleW(nullptr), nullptr);
  SendMessageW(c, WM_SETFONT, (WPARAM)w_ui, TRUE);
  return c;
}
void create(HWND owner) {
  INITCOMMONCONTROLSEX ic{sizeof ic, ICC_LISTVIEW_CLASSES};
  InitCommonControlsEx(&ic);
  HDC sdc = GetDC(nullptr); w_dpi = GetDeviceCaps(sdc, LOGPIXELSY); ReleaseDC(nullptr, sdc);
  w_ui = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  w_uib = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  w_brPanel = CreateSolidBrush(K_PANEL); w_brEdit = CreateSolidBrush(K_EDIT);
  w_toph = S(34); w_infoh = S(42); w_both = S(80);
  WNDCLASSW wc{};
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hIcon = owner ? (HICON)SendMessageW(owner, WM_GETICON, ICON_BIG, 0) : nullptr;
  wc.lpfnWndProc = proc; wc.lpszClassName = L"T154KeyBindings"; wc.hbrBackground = w_brPanel;
  RegisterClassW(&wc);
  // a top-level window of its own (not owned: it can sit behind / beside the log window and has its own taskbar button)
  w_main = CreateWindowExW(0, L"T154KeyBindings", L"Tu-154M Systems - Key bindings", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                           S(1180), S(760), nullptr, nullptr, wc.hInstance, nullptr);
  if (owner) {
    HICON sm = (HICON)SendMessageW(owner, WM_GETICON, ICON_SMALL, 0);
    if (sm) SendMessageW(w_main, WM_SETICON, ICON_SMALL, (LPARAM)sm);
    if (wc.hIcon) SendMessageW(w_main, WM_SETICON, ICON_BIG, (LPARAM)wc.hIcon);
  }
  w_search = ctl(L"EDIT", L"", ES_AUTOHSCROLL, ID_KSEARCH);
  SendMessageW(w_search, 0x1501 /*EM_SETCUEBANNER*/, TRUE, (LPARAM)L"Search functions / bindings");
  w_group = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, ID_KGROUP);
  w_bound = ctl(L"BUTTON", L"Bound only", BS_AUTOCHECKBOX, ID_KBOUND);
  w_rescan = ctl(L"BUTTON", L"Rescan controllers", BS_PUSHBUTTON, ID_KRESCAN);
  w_clearall = ctl(L"BUTTON", L"Clear all", BS_PUSHBUTTON, ID_KCLEARALL);
  w_list = ctl(WC_LISTVIEWW, L"", LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS, ID_KLIST);
  ListView_SetExtendedListViewStyle(w_list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
  ListView_SetBkColor(w_list, K_BG); ListView_SetTextBkColor(w_list, K_BG); ListView_SetTextColor(w_list, K_TEXT);
  const wchar_t *cols[] = {L"Function", L"Panel / group", L"Binding", L"Action"};
  for (int i = 0; i < 4; i++) {
    LVCOLUMNW c{}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)cols[i]; c.cx = S(200);
    SendMessageW(w_list, LVM_INSERTCOLUMNW, i, (LPARAM)&c);   // W explicitly (the build has no UNICODE define)
  }
  w_listProc0 = (WNDPROC)SetWindowLongPtrW(w_list, GWLP_WNDPROC, (LONG_PTR)list_sub);
  w_act = ctl(L"COMBOBOX", L"", CBS_DROPDOWNLIST, ID_KACT);
  w_val = ctl(L"EDIT", L"", ES_AUTOHSCROLL, ID_KVAL);
  w_rep = ctl(L"BUTTON", L"Repeat while held", BS_AUTOCHECKBOX, ID_KREP);
  w_bind = ctl(L"BUTTON", L"Bind...", BS_PUSHBUTTON, ID_KBIND);
  w_clear = ctl(L"BUTTON", L"Clear", BS_PUSHBUTTON, ID_KCLEAR);
  layout();
  load_panel();
  if (kb_catalogue()) fill_catalogue();
  else note("the function list appears once the Tu-154M is loaded in the sim (the systems are running)", K_WARN);
  SetTimer(w_main, ID_KTIMER, 100, nullptr);
}

}  // namespace

void keybinds_window(void *owner) {
  kb_ensure_polling();   // the window shows live controller input
  if (!w_main) create((HWND)owner);
  ShowWindow(w_main, IsIconic(w_main) ? SW_RESTORE : SW_SHOW);
  SetForegroundWindow(w_main);
  if (!w_cat && kb_catalogue()) fill_catalogue();
  else if (w_cat) { reload_bindings(); refilter(); }
}

}  // namespace bridge
}  // namespace t154
