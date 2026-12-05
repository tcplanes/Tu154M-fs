// Tu-154M systems bridge - log window (03/12, LOG). Replaces the text console of Tu154M_Systems.exe (--console keeps it).
// USER32 + GDI only, own UI thread, reads the structured log store (logcore.h); costs ~nothing while minimised (the
// 100 ms timer returns at once).
//   top     : the host's latest status line + error / warning counters
//   left    : minimum level + the categories (Tu-154 systems / avionics / cockpit / bridge) with checkboxes and counts
//             (click = toggle, group header = whole group, double click = only this one, "All categories" = all / none)
//   right   : virtual list (only the visible rows are drawn), level colours, follows new lines until you scroll up or
//             press Pause; search box (case-insensitive, matches highlighted, Enter / F3 = next, Shift = previous,
//             "Only matches" filters), click / shift-click selects, Ctrl+C / Copy (selection or everything shown),
//             Export (everything shown -> logs\log_export_<time>.txt), Clear (the window's store, not the file)
// Tray (03/12 user): the exe starts in the notification area with a small "ТУ" icon (drawn at runtime, no .ico file);
// clicking the icon pops the log window up, closing / minimising the window hides it back to the tray. The systems keep
// running until the sim ends; logwin_stop() removes the icon before the process ends.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include "logcore.h"
#include "keybinds.h"
#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501   // commctrl.h (ECM_FIRST + 1)
#endif
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <string>
#include <atomic>
#include <thread>
#include <vector>
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")

namespace t154 {
namespace bridge {
namespace {

enum { ID_SEARCH = 101, ID_PREV, ID_NEXT, ID_ONLY, ID_PAUSE, ID_CLEAR, ID_COPY, ID_EXPORT, ID_LEVEL, ID_KEYS, ID_TIMER = 1 };
const COLORREF C_BG = RGB(30, 30, 30), C_PANEL = RGB(37, 37, 38), C_BAR = RGB(45, 45, 48), C_TEXT = RGB(212, 212, 212),
               C_DIM = RGB(128, 128, 128), C_DIM2 = RGB(95, 95, 95), C_ERR = RGB(241, 76, 76), C_WARN = RGB(229, 192, 123),
               C_CAT = RGB(86, 156, 214), C_SEL = RGB(38, 79, 120), C_CUR = RGB(70, 70, 30), C_HIL = RGB(255, 215, 0),
               C_EDIT = RGB(60, 60, 60), C_HEAD = RGB(200, 200, 200), C_OK = RGB(106, 153, 85);

std::string g_title, g_dir;
HWND g_main, g_cats, g_list, g_search, g_only, g_pause, g_level;
HWND g_btn[5], g_keys;   // g_keys: KEYS 03/12 "Key bindings" (top right of the toolbar)
HFONT g_mono, g_ui, g_uib;
HBRUSH g_brBg, g_brPanel, g_brEdit;
int g_rowh = 16, g_chw = 8, g_dpi = 96, g_catw = 240, g_toph = 26, g_barh = 30;
WNDPROC g_editProc;

// filter + view state (UI thread only)
bool g_on[64];
int g_minlv = LV_DEBUG;
std::wstring g_q;                    // search, lower case
bool g_onlym = false, g_paused = false, g_follow = true;
std::vector<uint64_t> g_rows;        // shown entries (seq)
uint64_t g_scanned = 0, g_seen = ~0ull;
int g_top = 0, g_ctop = 0;
uint64_t g_sa = 0, g_sb = 0, g_cur = 0;   // selection (seq range, 0 = none), current search match
uint32_t g_cnt[64][LV_N];
uint64_t g_total = 0;
std::string g_status, g_note;
DWORD g_note_t = 0;

// ---- tray icon
void update_view(bool full);
const UINT WM_TRAY = WM_APP + 1, ID_TRAY_SHOW = 201, ID_TRAY_QUIT = 202;
std::atomic<bool> g_connected{false}, g_quit{false};
NOTIFYICONDATAW g_nid{};
UINT g_msgTaskbar = 0;   // "TaskbarCreated": Explorer restarted -> add the icon again
HICON g_icoBig, g_icoSmall;

// taskbar / title bar / tray icon: the "ТУ" badge in the tcplanes brand colours (dark green #1F3B2D, lime #D9F26B)
HICON make_icon(int px) {
  HDC sdc = GetDC(nullptr), dc = CreateCompatibleDC(sdc), mdc = CreateCompatibleDC(sdc);
  HBITMAP col = CreateCompatibleBitmap(sdc, px, px), msk = CreateBitmap(px, px, 1, 1, nullptr);
  HGDIOBJ oc = SelectObject(dc, col), om = SelectObject(mdc, msk);
  RECT r{0, 0, px, px};
  int rad = std::max(3, px / 4);
  FillRect(mdc, &r, (HBRUSH)GetStockObject(WHITE_BRUSH));   // mask: 1 = transparent
  SelectObject(mdc, GetStockObject(BLACK_BRUSH)); SelectObject(mdc, GetStockObject(BLACK_PEN));
  RoundRect(mdc, 0, 0, px, px, rad, rad);
  FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
  HBRUSH bg = CreateSolidBrush(RGB(0x1F, 0x3B, 0x2D));
  HPEN pen = CreatePen(PS_SOLID, 1, RGB(0x1F, 0x3B, 0x2D));
  HGDIOBJ ob = SelectObject(dc, bg), op = SelectObject(dc, pen);
  RoundRect(dc, 0, 0, px, px, rad, rad);
  HFONT f = CreateFontW(-(px * 3 / 4), 0, 0, 0, FW_HEAVY, 0, 0, 0, RUSSIAN_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Arial");
  HGDIOBJ of = SelectObject(dc, f);
  SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(0xD9, 0xF2, 0x6B));   // tcplanes brand: lime on dark green
  RECT t{0, 0, px, px};
  DrawTextW(dc, L"\x0422\x0423", 2, &t, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);   // ТУ
  SelectObject(dc, of); SelectObject(dc, ob); SelectObject(dc, op); SelectObject(dc, oc); SelectObject(mdc, om);
  DeleteObject(f); DeleteObject(bg); DeleteObject(pen);
  ICONINFO ii{TRUE, 0, 0, msk, col};
  HICON ic = CreateIconIndirect(&ii);
  DeleteObject(col); DeleteObject(msk); DeleteDC(dc); DeleteDC(mdc); ReleaseDC(nullptr, sdc);
  return ic;
}
void show_log() { ShowWindow(g_main, IsIconic(g_main) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(g_main); update_view(true); }
void ask_quit() {
  if (g_connected.load()) {
    int r = MessageBoxW(g_main, L"Tu154M_Systems is connected to Microsoft Flight Simulator.\n\n"
                        L"If you quit now, the Tu-154M avionics go dark and nothing in the cockpit will work "
                        L"(systems, instruments, screens, EFB) until the app is started again.\n\nQuit anyway?",
                        L"Tu-154M Systems - quit", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_SETFOREGROUND | MB_TOPMOST);
    if (r != IDYES) return;
  }
  g_quit = true;   // the host loop ends cleanly (host_main: logwin_quit_requested)
}
void tray_menu() {
  HMENU m = CreatePopupMenu();
  AppendMenuW(m, MF_STRING, ID_TRAY_SHOW, L"Show log window");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, ID_TRAY_QUIT, L"Quit Tu-154M Systems");
  SetMenuDefaultItem(m, ID_TRAY_SHOW, FALSE);
  POINT p; GetCursorPos(&p);
  SetForegroundWindow(g_main);   // so the menu closes when clicking elsewhere
  int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, p.x, p.y, 0, g_main, nullptr);
  PostMessageW(g_main, WM_NULL, 0, 0);
  DestroyMenu(m);
  if (c == ID_TRAY_SHOW) show_log();
  else if (c == ID_TRAY_QUIT) ask_quit();
}
void tray_add() {
  g_nid.cbSize = sizeof g_nid;
  g_nid.hWnd = g_main;
  g_nid.uID = 1;
  g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
  g_nid.uCallbackMessage = WM_TRAY;
  g_nid.hIcon = g_icoSmall;
  wcsncpy_s(g_nid.szTip, L"Tu-154M Systems - click for the log window", _TRUNCATE);
  Shell_NotifyIconW(NIM_ADD, &g_nid);
}

int S(int v) { return MulDiv(v, g_dpi, 96); }
std::wstring W(const std::string &s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}
std::string U8(const std::wstring &w) {
  if (w.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}
std::wstring lower(std::wstring s) { for (auto &c : s) c = (wchar_t)towlower(c); return s; }
std::string line_of(const LogEntry &e) {   // the file / copy format
  char ts[16];
  snprintf(ts, sizeof ts, "%02u:%02u:%02u.%03u", e.ms / 3600000u, e.ms / 60000u % 60u, e.ms / 1000u % 60u, e.ms % 1000u);
  char h[64];
  snprintf(h, sizeof h, "%s %-5s %-11s ", ts, lv_name(e.lv), log_cat(e.cat).id);
  return std::string(h) + "[" + e.tag + "] " + e.text;
}
bool matches_q(const LogEntry &e) {
  if (g_q.empty()) return true;
  return lower(W("[" + e.tag + "] " + e.text)).find(g_q) != std::wstring::npos;
}
bool shown(const LogEntry &e) { return e.cat < 64 && g_on[e.cat] && e.lv <= g_minlv && (!g_onlym || matches_q(e)); }

// ---- settings (logs\logwin.ini: level=4, off=cat,cat) -----------------------------------------------------------------
void load_settings() {
  for (bool &b : g_on) b = true;
  FILE *f = fopen((g_dir + "\\logwin.ini").c_str(), "rb");
  if (!f) return;
  char l[2048];
  while (fgets(l, sizeof l, f)) {
    if (!strncmp(l, "level=", 6)) { int v = atoi(l + 6); if (v >= LV_ERROR && v <= LV_TRACE) g_minlv = v; }
    else if (!strncmp(l, "off=", 4)) {
      for (char *t = strtok(l + 4, ",\r\n"); t; t = strtok(nullptr, ",\r\n")) { int c = log_cat_find(t); if (c >= 0) g_on[c] = false; }
    }
  }
  fclose(f);
}
void save_settings() {
  FILE *f = fopen((g_dir + "\\logwin.ini").c_str(), "wb");
  if (!f) return;
  fprintf(f, "level=%d\noff=", g_minlv);
  bool first = true;
  for (int i = 0; i < log_ncat(); i++) if (!g_on[i]) { fprintf(f, "%s%s", first ? "" : ",", log_cat(i).id); first = false; }
  fprintf(f, "\n");
  fclose(f);
}

// ---- model ---------------------------------------------------------------------------------------------------------------
int visible_rows() { RECT r; GetClientRect(g_list, &r); return std::max(1, (int)(r.bottom / g_rowh)); }
void clamp_top() {
  int vis = visible_rows(), mx = std::max(0, (int)g_rows.size() - vis);
  if (g_follow) g_top = mx;
  g_top = std::max(0, std::min(g_top, mx));
}
void set_scroll() {
  SCROLLINFO si{sizeof si, SIF_ALL | SIF_DISABLENOSCROLL};
  si.nMin = 0; si.nMax = std::max(0, (int)g_rows.size() - 1); si.nPage = visible_rows(); si.nPos = g_top;
  SetScrollInfo(g_list, SB_VERT, &si, TRUE);
}
// pull new entries from the store; full = rebuild the shown list (filter changed)
bool refresh(bool full) {
  LogStore &st = log_store();
  std::lock_guard<std::mutex> l(st.m);
  if (!full && st.gen == g_seen) return false;
  g_seen = st.gen;
  if (full || g_scanned < st.first) { g_rows.clear(); g_scanned = st.first; }
  size_t drop = 0;
  while (drop < g_rows.size() && g_rows[drop] < st.first) drop++;
  if (drop) { g_rows.erase(g_rows.begin(), g_rows.begin() + drop); g_top = std::max(0, g_top - (int)drop); }
  for (uint64_t q = std::max(g_scanned, st.first); q < st.next; q++) if (shown(st.e[(size_t)(q - st.first)])) g_rows.push_back(q);
  g_scanned = st.next;
  memcpy(g_cnt, st.count, sizeof g_cnt);
  g_total = st.next - st.first;
  g_status = st.status;
  if (g_sa && g_sa < st.first) g_sa = g_sb = 0;
  return true;
}
void update_view(bool full) {
  if (!refresh(full) && !full) return;
  clamp_top();
  set_scroll();
  InvalidateRect(g_list, nullptr, FALSE);
  InvalidateRect(g_cats, nullptr, FALSE);
  RECT r{0, 0, 30000, g_toph};
  InvalidateRect(g_main, &r, FALSE);
}
void note(const std::string &s) { g_note = s; g_note_t = GetTickCount(); RECT r{0, 0, 30000, g_toph}; InvalidateRect(g_main, &r, FALSE); }
int row_of_seq(uint64_t q) {
  auto it = std::lower_bound(g_rows.begin(), g_rows.end(), q);
  return it != g_rows.end() && *it == q ? (int)(it - g_rows.begin()) : -1;
}

// ---- copy / export -------------------------------------------------------------------------------------------------------
std::string collect(bool selection) {
  std::string out;
  LogStore &st = log_store();
  std::lock_guard<std::mutex> l(st.m);
  uint64_t a = std::min(g_sa, g_sb), b = std::max(g_sa, g_sb);
  for (uint64_t q : g_rows) {
    if (q < st.first || q >= st.next) continue;
    if (selection && (q < a || q > b)) continue;
    out += line_of(st.e[(size_t)(q - st.first)]);
    out += "\r\n";
  }
  return out;
}
void copy_out() {
  bool sel = g_sa != 0;
  std::wstring w = W(collect(sel));
  if (!OpenClipboard(g_main)) return;
  EmptyClipboard();
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
  if (h) {
    memcpy(GlobalLock(h), w.c_str(), (w.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(h);
    SetClipboardData(CF_UNICODETEXT, h);
  }
  CloseClipboard();
  note(sel ? "selection copied" : "all shown lines copied");
}
void export_out() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  char n[64];
  snprintf(n, sizeof n, "\\log_export_%02d%02d%02d.txt", t.wHour, t.wMinute, t.wSecond);
  std::string p = g_dir + n, s = collect(false);
  FILE *f = fopen(p.c_str(), "wb");
  if (!f) { note("export FAILED: " + p); return; }
  fwrite(s.data(), 1, s.size(), f);
  fclose(f);
  note("exported " + std::to_string(g_rows.size()) + " lines to " + p);
}

// ---- search -------------------------------------------------------------------------------------------------------------
void find(int dir) {
  if (g_q.empty() || g_rows.empty()) return;
  int start = g_cur ? row_of_seq(g_cur) : (dir > 0 ? g_top - 1 : g_top + visible_rows());
  LogStore &st = log_store();
  int found = -1;
  {
    std::lock_guard<std::mutex> l(st.m);
    int n = (int)g_rows.size();
    for (int k = 1; k <= n; k++) {
      int i = ((start + dir * k) % n + n) % n;
      uint64_t q = g_rows[i];
      if (q < st.first || q >= st.next) continue;
      if (matches_q(st.e[(size_t)(q - st.first)])) { found = i; break; }
    }
  }
  if (found < 0) { note("no match"); return; }
  g_cur = g_sa = g_sb = g_rows[found];
  g_follow = false;
  int vis = visible_rows();
  if (found < g_top || found >= g_top + vis) g_top = found - vis / 2;
  clamp_top();
  set_scroll();
  InvalidateRect(g_list, nullptr, FALSE);
}
void query_changed() {
  wchar_t b[256];
  GetWindowTextW(g_search, b, 256);
  g_q = lower(b);
  g_cur = 0;
  update_view(g_onlym);
  InvalidateRect(g_list, nullptr, FALSE);
}
LRESULT CALLBACK edit_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_KEYDOWN && (w == VK_RETURN || w == VK_F3)) { find(GetKeyState(VK_SHIFT) < 0 ? -1 : 1); return 0; }
  if (m == WM_KEYDOWN && w == VK_ESCAPE) { SetWindowTextW(h, L""); return 0; }
  if (m == WM_CHAR && (w == L'\r' || w == 27)) return 0;
  return CallWindowProcW(g_editProc, h, m, w, l);
}

// ---- list ---------------------------------------------------------------------------------------------------------------
void paint_list(HWND h) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(h, &ps);
  RECT rc;
  GetClientRect(h, &rc);
  HDC m = CreateCompatibleDC(dc);
  HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom), ob = (HBITMAP)SelectObject(m, bm);
  FillRect(m, &rc, g_brBg);
  SelectObject(m, g_mono);
  SetBkMode(m, TRANSPARENT);
  int vis = rc.bottom / g_rowh + 1;
  uint64_t a = std::min(g_sa, g_sb), b = std::max(g_sa, g_sb);
  LogStore &st = log_store();
  {
    std::lock_guard<std::mutex> l(st.m);
    for (int i = 0; i < vis && g_top + i < (int)g_rows.size(); i++) {
      uint64_t q = g_rows[g_top + i];
      if (q < st.first || q >= st.next) continue;
      const LogEntry &e = st.e[(size_t)(q - st.first)];
      int y = i * g_rowh;
      RECT rr{0, y, rc.right, y + g_rowh};
      if (g_sa && q >= a && q <= b) { HBRUSH br = CreateSolidBrush(q == g_cur ? C_CUR : C_SEL); FillRect(m, &rr, br); DeleteObject(br); }
      std::wstring head = W(line_of(e).substr(0, 31));   // "hh:mm:ss.mmm LEVEL category    "
      std::wstring body = W("[" + e.tag + "] " + e.text);
      COLORREF lc = e.lv == LV_ERROR ? C_ERR : e.lv == LV_WARN ? C_WARN : e.lv == LV_DEBUG ? C_DIM : e.lv == LV_TRACE ? C_DIM2 : C_TEXT;
      SetTextColor(m, C_DIM);
      TextOutW(m, S(4), y, head.c_str(), 13);
      SetTextColor(m, lc);
      TextOutW(m, S(4) + 13 * g_chw, y, head.c_str() + 13, 6);
      SetTextColor(m, e.lv >= LV_DEBUG ? C_DIM : C_CAT);
      TextOutW(m, S(4) + 19 * g_chw, y, head.c_str() + 19, (int)head.size() - 19);
      int x0 = S(4) + 31 * g_chw;
      if (!g_q.empty()) {   // highlight every match
        std::wstring lb = lower(body);
        HBRUSH hb = CreateSolidBrush(C_HIL);
        for (size_t p = lb.find(g_q); p != std::wstring::npos; p = lb.find(g_q, p + g_q.size())) {
          RECT hr{x0 + (int)p * g_chw, y, x0 + (int)(p + g_q.size()) * g_chw, y + g_rowh};
          FillRect(m, &hr, hb);
        }
        DeleteObject(hb);
        SetTextColor(m, lc);
        TextOutW(m, x0, y, body.c_str(), (int)body.size());
        SetTextColor(m, RGB(0, 0, 0));   // matched characters in black on the highlight
        for (size_t p = lb.find(g_q); p != std::wstring::npos; p = lb.find(g_q, p + g_q.size()))
          TextOutW(m, x0 + (int)p * g_chw, y, body.c_str() + p, (int)g_q.size());
      } else {
        SetTextColor(m, lc);
        TextOutW(m, x0, y, body.c_str(), (int)body.size());
      }
    }
  }
  if (g_rows.empty()) {
    SetTextColor(m, C_DIM);
    const wchar_t *t = L"(no lines for this filter)";
    TextOutW(m, S(8), S(4), t, (int)wcslen(t));
  }
  BitBlt(dc, 0, 0, rc.right, rc.bottom, m, 0, 0, SRCCOPY);
  SelectObject(m, ob);
  DeleteObject(bm);
  DeleteDC(m);
  EndPaint(h, &ps);
}
void scroll_to(int top) {
  g_top = top;
  int mx = std::max(0, (int)g_rows.size() - visible_rows());
  g_top = std::max(0, std::min(g_top, mx));
  g_follow = !g_paused && g_top >= mx;
  set_scroll();
  InvalidateRect(g_list, nullptr, FALSE);
}
LRESULT CALLBACK list_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
    case WM_PAINT: paint_list(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: clamp_top(); set_scroll(); return 0;
    case WM_VSCROLL: {
      SCROLLINFO si{sizeof si, SIF_ALL};
      GetScrollInfo(h, SB_VERT, &si);
      int p = g_top, vis = visible_rows();
      switch (LOWORD(w)) {
        case SB_LINEUP: p--; break;
        case SB_LINEDOWN: p++; break;
        case SB_PAGEUP: p -= vis; break;
        case SB_PAGEDOWN: p += vis; break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: p = si.nTrackPos; break;
        case SB_TOP: p = 0; break;
        case SB_BOTTOM: p = 1 << 30; break;
      }
      scroll_to(p);
      return 0;
    }
    case WM_MOUSEWHEEL: scroll_to(g_top - GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * 3); return 0;
    case WM_LBUTTONDOWN: {
      SetFocus(h);
      int i = g_top + GET_Y_LPARAM(l) / g_rowh;
      if (i >= 0 && i < (int)g_rows.size()) {
        uint64_t q = g_rows[i];
        if ((w & MK_SHIFT) && g_sa) g_sb = q; else g_sa = g_sb = q;
        g_follow = false;
      } else g_sa = g_sb = 0;
      InvalidateRect(h, nullptr, FALSE);
      return 0;
    }
    case WM_KEYDOWN: {
      bool ctrl = GetKeyState(VK_CONTROL) < 0;
      int vis = visible_rows();
      if (ctrl && w == 'C') copy_out();
      else if (ctrl && w == 'A' && !g_rows.empty()) { g_sa = g_rows.front(); g_sb = g_rows.back(); InvalidateRect(h, nullptr, FALSE); }
      else if (ctrl && w == 'F') SetFocus(g_search);
      else if (w == VK_F3) find(GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
      else if (w == VK_PRIOR) scroll_to(g_top - vis);
      else if (w == VK_NEXT) scroll_to(g_top + vis);
      else if (w == VK_UP) scroll_to(g_top - 1);
      else if (w == VK_DOWN) scroll_to(g_top + 1);
      else if (w == VK_HOME) scroll_to(0);
      else if (w == VK_END) scroll_to(1 << 30);
      else if (w == VK_ESCAPE) { g_sa = g_sb = 0; InvalidateRect(h, nullptr, FALSE); }
      return 0;
    }
    case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
  }
  return DefWindowProcW(h, msg, w, l);
}

// ---- categories ---------------------------------------------------------------------------------------------------------
struct CatRow { int kind, idx; };   // kind 0 = all, 1 = group header, 2 = category
std::vector<CatRow> cat_rows() {
  std::vector<CatRow> v{{0, 0}};
  for (int g = 0; g < log_ngroup(); g++) {
    v.push_back({1, g});
    for (int i = 0; i < log_ncat(); i++) if (log_cat(i).group == g) v.push_back({2, i});
  }
  return v;
}
int crow_h() { return g_rowh + S(4); }
void group_state(int g, bool *any, bool *all) {
  *any = false; *all = true;
  for (int i = 0; i < log_ncat(); i++) if (g < 0 || log_cat(i).group == g) { *any |= g_on[i]; *all &= g_on[i]; }
}
void draw_box(HDC m, int x, int y, int sz, int state) {   // 0 off, 1 on, 2 partial
  RECT r{x, y, x + sz, y + sz};
  HBRUSH b = CreateSolidBrush(state ? RGB(0, 122, 204) : C_EDIT);
  FillRect(m, &r, b);
  DeleteObject(b);
  if (state == 1) {
    HPEN p = CreatePen(PS_SOLID, std::max(1, S(2)), RGB(255, 255, 255)), op = (HPEN)SelectObject(m, p);
    MoveToEx(m, x + sz / 5, y + sz / 2, nullptr);
    LineTo(m, x + sz * 2 / 5, y + sz * 3 / 4);
    LineTo(m, x + sz * 4 / 5, y + sz / 4);
    SelectObject(m, op);
    DeleteObject(p);
  } else if (state == 2) {
    RECT d{x + sz / 4, y + sz / 2 - S(1), x + sz * 3 / 4, y + sz / 2 + S(1)};
    FillRect(m, &d, (HBRUSH)GetStockObject(WHITE_BRUSH));
  }
}
void paint_cats(HWND h) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(h, &ps);
  RECT rc;
  GetClientRect(h, &rc);
  HDC m = CreateCompatibleDC(dc);
  HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom), ob = (HBITMAP)SelectObject(m, bm);
  FillRect(m, &rc, g_brPanel);
  SetBkMode(m, TRANSPARENT);
  auto rows = cat_rows();
  int rh = crow_h(), box = g_rowh - S(4);
  for (int k = g_ctop; k < (int)rows.size(); k++) {
    int y = (k - g_ctop) * rh;
    if (y > rc.bottom) break;
    const CatRow &r = rows[k];
    bool any, all;
    if (r.kind == 0 || r.kind == 1) {
      group_state(r.kind == 0 ? -1 : r.idx, &any, &all);
      draw_box(m, S(6), y + (rh - box) / 2, box, all ? 1 : any ? 2 : 0);
      SelectObject(m, g_uib);
      SetTextColor(m, C_HEAD);
      std::wstring t = r.kind == 0 ? L"All categories" : W(log_group(r.idx));
      TextOutW(m, S(12) + box, y + S(2), t.c_str(), (int)t.size());
      continue;
    }
    int c = r.idx;
    draw_box(m, S(20), y + (rh - box) / 2, box, g_on[c] ? 1 : 0);
    SelectObject(m, g_ui);
    SetTextColor(m, g_on[c] ? C_TEXT : C_DIM);
    std::wstring t = W(log_cat(c).label);
    TextOutW(m, S(26) + box, y + S(2), t.c_str(), (int)t.size());
    uint32_t n = 0;
    for (int lv = LV_ERROR; lv <= g_minlv; lv++) n += g_cnt[c][lv];
    if (n) {
      wchar_t nb[32];
      swprintf(nb, 32, L"%u", n);
      SetTextColor(m, g_cnt[c][LV_ERROR] ? C_ERR : g_cnt[c][LV_WARN] ? C_WARN : C_DIM);
      SIZE sz;
      GetTextExtentPoint32W(m, nb, (int)wcslen(nb), &sz);
      TextOutW(m, rc.right - sz.cx - S(8), y + S(2), nb, (int)wcslen(nb));
    }
  }
  BitBlt(dc, 0, 0, rc.right, rc.bottom, m, 0, 0, SRCCOPY);
  SelectObject(m, ob);
  DeleteObject(bm);
  DeleteDC(m);
  EndPaint(h, &ps);
}
void cats_changed() { save_settings(); update_view(true); }
LRESULT CALLBACK cats_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
    case WM_PAINT: paint_cats(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEWHEEL: {
      RECT rc; GetClientRect(h, &rc);
      int n = (int)cat_rows().size(), vis = rc.bottom / crow_h();
      g_ctop = std::max(0, std::min(g_ctop - GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * 2, std::max(0, n - vis)));
      InvalidateRect(h, nullptr, FALSE);
      return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
      auto rows = cat_rows();
      int k = g_ctop + GET_Y_LPARAM(l) / crow_h();
      if (k < 0 || k >= (int)rows.size()) return 0;
      const CatRow &r = rows[k];
      bool any, all;
      if (r.kind == 0) { group_state(-1, &any, &all); for (int i = 0; i < log_ncat(); i++) g_on[i] = !all; }
      else if (r.kind == 1) { group_state(r.idx, &any, &all); for (int i = 0; i < log_ncat(); i++) if (log_cat(i).group == r.idx) g_on[i] = !all; }
      else if (msg == WM_LBUTTONDBLCLK) { for (int i = 0; i < log_ncat(); i++) g_on[i] = i == r.idx; }   // only this one
      else g_on[r.idx] = !g_on[r.idx];
      cats_changed();
      return 0;
    }
  }
  return DefWindowProcW(h, msg, w, l);
}

// ---- main window -----------------------------------------------------------------------------------------------------------
void layout() {
  RECT rc;
  GetClientRect(g_main, &rc);
  int y = g_toph, x = g_catw + S(8), bh = g_barh - S(6), gap = S(4);
  MoveWindow(g_level, S(6), y + S(3), g_catw - S(12), S(300), TRUE);
  MoveWindow(g_search, x, y + S(3), S(260), bh, TRUE);
  x += S(260) + gap;
  const int bw[2] = {S(52), S(52)};
  MoveWindow(g_btn[0], x, y + S(3), bw[0], bh, TRUE); x += bw[0] + gap;
  MoveWindow(g_btn[1], x, y + S(3), bw[1], bh, TRUE); x += bw[1] + gap;
  MoveWindow(g_only, x, y + S(3), S(110), bh, TRUE); x += S(110) + gap * 3;
  MoveWindow(g_pause, x, y + S(3), S(70), bh, TRUE); x += S(70) + gap;
  for (int i = 2; i < 5; i++) { MoveWindow(g_btn[i], x, y + S(3), S(64), bh, TRUE); x += S(64) + gap; }
  MoveWindow(g_keys, std::max(x + gap * 3, (int)rc.right - S(128) - S(8)), y + S(3), S(128), bh, TRUE);
  int top = g_toph + g_barh;
  MoveWindow(g_cats, 0, top, g_catw, rc.bottom - top, TRUE);
  MoveWindow(g_list, g_catw + S(2), top, rc.right - g_catw - S(2), rc.bottom - top, TRUE);
}
void paint_main(HWND h) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(h, &ps);
  RECT rc;
  GetClientRect(h, &rc);
  RECT top{0, 0, rc.right, g_toph}, bar{0, g_toph, rc.right, g_toph + g_barh};
  HBRUSH b = CreateSolidBrush(C_BAR);
  FillRect(dc, &top, b);
  DeleteObject(b);
  FillRect(dc, &bar, g_brPanel);
  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, g_ui);
  uint32_t ne = 0, nw = 0;
  for (int c = 0; c < log_ncat(); c++) { ne += g_cnt[c][LV_ERROR]; nw += g_cnt[c][LV_WARN]; }
  wchar_t rt[128];
  swprintf(rt, 128, L"errors %u   warnings %u   shown %u / %llu", ne, nw, (unsigned)g_rows.size(), (unsigned long long)g_total);
  SIZE sz;
  GetTextExtentPoint32W(dc, rt, (int)wcslen(rt), &sz);
  SetTextColor(dc, ne ? C_ERR : nw ? C_WARN : C_OK);
  TextOutW(dc, rc.right - sz.cx - S(10), (g_toph - sz.cy) / 2, rt, (int)wcslen(rt));
  bool fresh = g_note_t && GetTickCount() - g_note_t < 6000;
  std::wstring st = fresh ? W(g_note) : W(g_status.empty() ? std::string("waiting for the first status line (every 10 s)") : g_status);
  SetTextColor(dc, fresh ? C_WARN : C_TEXT);
  RECT tr{S(10), 0, rc.right - sz.cx - S(24), g_toph};
  DrawTextW(dc, st.c_str(), (int)st.size(), &tr, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
  EndPaint(h, &ps);
}
LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
    case WM_SIZE: if (g_list) layout(); return 0;
    case WM_PAINT: paint_main(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_GETMINMAXINFO: { MINMAXINFO *mm = (MINMAXINFO *)l; mm->ptMinTrackSize.x = S(1040); mm->ptMinTrackSize.y = S(320); return 0; }
    case WM_TRAY:
      if (l == WM_LBUTTONUP || l == WM_LBUTTONDBLCLK) show_log();
      else if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU) tray_menu();
      return 0;
    case WM_SYSCOMMAND:
      if ((w & 0xFFF0) == SC_MINIMIZE) { ShowWindow(h, SW_HIDE); return 0; }   // minimise = into the tray
      break;
    case WM_TIMER:
      if (IsIconic(h) || !IsWindowVisible(h)) return 0;   // in the tray: nothing at all
      update_view(false);
      if (g_note_t && GetTickCount() - g_note_t > 6000) { g_note_t = 0; RECT r{0, 0, 30000, g_toph}; InvalidateRect(h, &r, FALSE); }
      return 0;
    case WM_CTLCOLOREDIT: SetTextColor((HDC)w, C_TEXT); SetBkColor((HDC)w, C_EDIT); return (LRESULT)g_brEdit;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: SetTextColor((HDC)w, C_TEXT); SetBkColor((HDC)w, C_PANEL); return (LRESULT)g_brPanel;
    case WM_CTLCOLORLISTBOX: SetTextColor((HDC)w, C_TEXT); SetBkColor((HDC)w, C_EDIT); return (LRESULT)g_brEdit;
    case WM_COMMAND:
      switch (LOWORD(w)) {
        case ID_SEARCH: if (HIWORD(w) == EN_CHANGE) query_changed(); break;
        case ID_PREV: find(-1); break;
        case ID_NEXT: find(1); break;
        case ID_ONLY: g_onlym = SendMessageW(g_only, BM_GETCHECK, 0, 0) == BST_CHECKED; update_view(true); break;
        case ID_PAUSE:
          g_paused = !g_paused;
          g_follow = !g_paused;
          SetWindowTextW(g_pause, g_paused ? L"Resume" : L"Pause");
          update_view(true);
          break;
        case ID_CLEAR: log_store_clear(); g_sa = g_sb = g_cur = 0; update_view(true); note("cleared (the log file keeps everything)"); break;
        case ID_COPY: copy_out(); break;
        case ID_EXPORT: export_out(); break;
        case ID_KEYS: keybinds_window(g_main); break;
        case ID_LEVEL:
          if (HIWORD(w) == CBN_SELCHANGE) { g_minlv = (int)SendMessageW(g_level, CB_GETCURSEL, 0, 0) + LV_ERROR; save_settings(); update_view(true); }
          break;
      }
      return 0;
    case WM_CLOSE: ShowWindow(h, SW_HIDE); return 0;   // closing only hides it into the tray; Quit = tray icon right-click
  }
  if (g_msgTaskbar && msg == g_msgTaskbar) { tray_add(); return 0; }
  return DefWindowProcW(h, msg, w, l);
}

HWND button(const wchar_t *t, int id, DWORD style = BS_PUSHBUTTON) {
  HWND b = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 10, 10, g_main, (HMENU)(INT_PTR)id, nullptr, nullptr);
  SendMessageW(b, WM_SETFONT, (WPARAM)g_ui, TRUE);
  return b;
}

void ui_main() {
  typedef BOOL(WINAPI * DpiFn)(void);
  if (DpiFn f = (DpiFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDPIAware")) f();
  HDC sdc = GetDC(nullptr);
  g_dpi = GetDeviceCaps(sdc, LOGPIXELSY);
  ReleaseDC(nullptr, sdc);
  g_mono = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
  g_ui = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  g_uib = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  {
    HDC dc = GetDC(nullptr);
    HFONT o = (HFONT)SelectObject(dc, g_mono);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    g_rowh = tm.tmHeight + S(2);
    g_chw = tm.tmAveCharWidth;
    SelectObject(dc, o);
    ReleaseDC(nullptr, dc);
  }
  g_catw = S(240); g_toph = S(26); g_barh = S(32);
  g_brBg = CreateSolidBrush(C_BG); g_brPanel = CreateSolidBrush(C_PANEL); g_brEdit = CreateSolidBrush(C_EDIT);
  HINSTANCE hi = GetModuleHandleW(nullptr);
  WNDCLASSW wc{};
  wc.hInstance = hi;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  g_icoBig = make_icon(GetSystemMetrics(SM_CXICON)); g_icoSmall = make_icon(GetSystemMetrics(SM_CXSMICON));
  wc.hIcon = g_icoBig;
  wc.lpfnWndProc = main_proc; wc.lpszClassName = L"T154LogMain"; wc.hbrBackground = g_brPanel;
  RegisterClassW(&wc);
  wc.lpfnWndProc = list_proc; wc.lpszClassName = L"T154LogList"; wc.hbrBackground = nullptr; wc.hIcon = nullptr;
  RegisterClassW(&wc);
  wc.style = CS_DBLCLKS; wc.lpfnWndProc = cats_proc; wc.lpszClassName = L"T154LogCats";
  RegisterClassW(&wc);
  load_settings();
  std::wstring title = W(g_title);
  g_main = CreateWindowExW(0, L"T154LogMain", title.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, S(1280), S(760),
                           nullptr, nullptr, hi, nullptr);
  g_level = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, 0, 0, 10, 10, g_main,
                            (HMENU)(INT_PTR)ID_LEVEL, hi, nullptr);
  SendMessageW(g_level, WM_SETFONT, (WPARAM)g_ui, TRUE);
  for (const wchar_t *t : {L"Level: Error", L"Level: Warning +", L"Level: Info +", L"Level: Debug +", L"Level: Trace (all)"})
    SendMessageW(g_level, CB_ADDSTRING, 0, (LPARAM)t);
  SendMessageW(g_level, CB_SETCURSEL, g_minlv - LV_ERROR, 0);
  g_search = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, g_main,
                             (HMENU)(INT_PTR)ID_SEARCH, hi, nullptr);
  SendMessageW(g_search, WM_SETFONT, (WPARAM)g_ui, TRUE);
  SendMessageW(g_search, EM_SETCUEBANNER, TRUE, (LPARAM)L"Search (Enter / F3 = next)");
  g_editProc = (WNDPROC)SetWindowLongPtrW(g_search, GWLP_WNDPROC, (LONG_PTR)edit_proc);
  g_btn[0] = button(L"Prev", ID_PREV);
  g_btn[1] = button(L"Next", ID_NEXT);
  g_only = button(L"Only matches", ID_ONLY, BS_AUTOCHECKBOX);
  g_pause = button(L"Pause", ID_PAUSE);
  g_btn[2] = button(L"Clear", ID_CLEAR);
  g_btn[3] = button(L"Copy", ID_COPY);
  g_btn[4] = button(L"Export", ID_EXPORT);
  g_keys = button(L"KEY BINDINGS", ID_KEYS);
  g_cats = CreateWindowExW(0, L"T154LogCats", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, g_main, nullptr, hi, nullptr);
  g_list = CreateWindowExW(0, L"T154LogList", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP, 0, 0, 10, 10, g_main, nullptr, hi, nullptr);
  layout();
  update_view(true);
  SendMessageW(g_main, WM_SETICON, ICON_SMALL, (LPARAM)g_icoSmall);
  SendMessageW(g_main, WM_SETICON, ICON_BIG, (LPARAM)g_icoBig);
  g_msgTaskbar = RegisterWindowMessageW(L"TaskbarCreated");
  tray_add();   // starts in the tray only (never steals the focus from the sim); click the icon for the window
  SetTimer(g_main, ID_TIMER, 100, nullptr);
  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    if (m.message == WM_KEYDOWN && m.wParam == 'F' && GetKeyState(VK_CONTROL) < 0) { SetFocus(g_search); continue; }
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
}
}  // namespace

void logwin_set_connected(bool c) { g_connected = c; }
bool logwin_quit_requested() { return g_quit.load(); }
void logwin_stop() { if (g_nid.cbSize) Shell_NotifyIconW(NIM_DELETE, &g_nid); }

void logwin_start(const char *title, const char *logs_dir) {
  g_title = title ? title : "Tu-154M Systems";
  g_dir = logs_dir ? logs_dir : ".";
  std::thread(ui_main).detach();
}

}  // namespace bridge
}  // namespace t154
