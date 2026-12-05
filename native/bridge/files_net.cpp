// Tu-154M systems bridge, stream BR-SC: files + network for Tu154M_Systems.exe.
//  - t154::read_file (t154.h): package files straight from the installed package folder on disk
//    (<Community>\tu154m-fs\html_ui\Pages\VCockpit\Instruments\TU154M\SASL\<rel>), read on ONE worker thread (FIFO, so
//    completion order = request order) and delivered by files_poll() on the main thread from a later frame - the same
//    contract as the wasm fsIO path. "work/<f>" = the writable work folder.
//    Package root: env T154_PKG_ROOT (package folder) / T154_PKG_SASL (SASL folder) > the exe's own location inside a
//    package > UserCfg.opt InstalledPackagesPath (Steam: %APPDATA%\Microsoft Flight Simulator 2024, MS Store:
//    %LOCALAPPDATA%\Packages\Microsoft.Limitless_8wekyb3d8bbwe\LocalCache) + \Community\tu154m-fs.
//  - work folder: %LOCALAPPDATA%\Tu154M_Systems\work (the wasm's \work\). Exported as T154_WORK_DIR (work_file.h) and
//    T154_DESK_WORK (compat.h fopen redirect), and the process cwd = %LOCALAPPDATA%\Tu154M_Systems so the modules'
//    "work/<f>" fopen fallback lands there too.
//  - HTTP: WinHTTP on worker threads (SimBrief, Hoppie datalink); fsNetwork* (sc_api.cpp) and the AVX-8 provider
//    (avx::set_http) on top. Completions are delivered by net_poll() on the main thread.
// Private nav data: file contents and nav/ paths are never logged.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "core/sim_label.h"
#include <winhttp.h>
#include <shobjidl.h>
#pragma comment(lib, "ole32.lib")
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "core_int.h"
#include "sys/avx/avx.h"
#include "sc_bridge.h"
#include "simlink.h"
#include "nav_sc.h"

#pragma comment(lib, "winhttp.lib")

namespace t154 {
namespace bridge {
namespace {

std::wstring widen(const std::string &s) {
  if (s.empty()) return L"";
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}
std::string narrow(const std::wstring &w) {
  if (w.empty()) return "";
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, 0);
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}
std::string env(const char *n) {
  wchar_t b[2048];
  DWORD k = GetEnvironmentVariableW(widen(n).c_str(), b, 2048);
  return (k && k < 2048) ? narrow(std::wstring(b, k)) : "";
}
void mkdirs(const std::string &p) {
  std::string cur;
  for (size_t i = 0; i < p.size(); i++) {
    cur += p[i];
    if ((p[i] == '\\' || p[i] == '/') && cur.size() > 3) CreateDirectoryW(widen(cur).c_str(), nullptr);
  }
  CreateDirectoryW(widen(p).c_str(), nullptr);
}
std::string slashes(std::string s, char to) { for (char &c : s) if (c == '\\' || c == '/') c = to; return s; }
std::string strip_end(std::string s) { while (!s.empty() && (s.back() == '\\' || s.back() == '/')) s.pop_back(); return s; }
// 04/12 user: "fix the missing fonts issue on new installs". Package files sit ~160 characters deep inside the package
// (tu154m-fs\html_ui\...\SASL\xp\...\Custom Module\efb_win\...). With the MS Store default Community folder
// (C:\Users\<name>\AppData\Local\Packages\Microsoft.Limitless_8wekyb3d8bbwe\LocalCache\Packages\Community, ~104) the
// full path passes MAX_PATH (260) and every font / image open failed: blank EFB, UNS-1 and MFD. All file access here
// goes through \\?\ long paths (absolute, backslashes, no . / .. parts - read_file refuses "..").
std::wstring lpath(const std::string &p) {
  std::wstring w = widen(slashes(p, '\\'));
  if (w.size() < 3 || w.compare(0, 4, L"\\\\?\\") == 0) return w;
  if (w.compare(0, 2, L"\\\\") == 0) return L"\\\\?\\UNC\\" + w.substr(2);
  if (w[1] == L':' && w[2] == L'\\') return L"\\\\?\\" + w;
  return w;   // relative: leave to the normal rules
}
bool is_dir(const std::string &p) {
  DWORD a = GetFileAttributesW(lpath(p).c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
bool read_whole(const std::string &path, std::vector<char> &out) {
  FILE *f = _wfopen(lpath(path).c_str(), L"rb");
  if (!f) return false;
  out.clear();
  char tmp[65536];
  size_t n;
  while ((n = fread(tmp, 1, sizeof tmp, f)) > 0) out.insert(out.end(), tmp, tmp + n);
  fclose(f);
  return true;
}

const char *kSaslRel = "html_ui\\Pages\\VCockpit\\Instruments\\TU154M\\SASL";
const char *kPkg = "tu154m-fs";
const char *kPkgOld = "tu154m-2024";   // the package folder name before 04/12
std::string g_work, g_base, g_pkg, g_sasl;
bool g_init = false;

// InstalledPackagesPath "<dir>" from a UserCfg.opt
std::string user_cfg_packages(const std::string &file) {
  std::vector<char> b;
  if (!read_whole(file, b)) return "";
  std::string t(b.begin(), b.end());
  size_t p = t.find("InstalledPackagesPath");
  if (p == std::string::npos) return "";
  size_t a = t.find('"', p), e = a == std::string::npos ? a : t.find('"', a + 1);
  if (a == std::string::npos || e == std::string::npos) return "";
  return strip_end(t.substr(a + 1, e - a - 1));
}
// a folder holding the package's SASL tree, `d` itself or up to 5 levels below it (the whole zip dropped into
// Community, a renamed folder, an add-on manager's link name); skips the insides of other packages
std::string scan_pkg(const std::string &d, int depth) {
  if (is_dir(d + "\\" + kSaslRel)) return d;
  if (depth > 5) return "";
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW(lpath(d + "\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return "";
  std::vector<std::string> subs;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
    subs.push_back(d + "\\" + narrow(fd.cFileName));
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  for (const std::string &s : subs) if (is_dir(s + "\\" + kSaslRel)) return s;
  for (const std::string &s : subs) {
    std::string low = s.substr(s.find_last_of('\\') + 1);
    for (char &c : low) c = (char)tolower((unsigned char)c);
    if (low == "html_ui" || low == "simobjects" || low == "scenery" || low == "material_lib" || low == "official") continue;
    std::string f = scan_pkg(s, depth + 1);
    if (!f.empty()) return f;
  }
  return "";
}
std::string read_override() {   // work\package_path.txt: one line, quotes / spaces / UTF-8 BOM tolerated
  std::vector<char> b;
  if (!read_whole(g_work + "\\package_path.txt", b)) return "";
  std::string t(b.begin(), b.end());
  while (!t.empty() && (t.back() == '\r' || t.back() == '\n' || t.back() == ' ' || t.back() == '"')) t.pop_back();
  while (!t.empty() && (t[0] == ' ' || t[0] == '"' || (unsigned char)t[0] == 0xEF || (unsigned char)t[0] == 0xBB || (unsigned char)t[0] == 0xBF)) t.erase(0, 1);
  return strip_end(t);
}
std::string g_searched;   // the folders find_package looked in (logged when nothing was found)
std::atomic<bool> g_restart{false};   // the user picked the package folder: the host restarts the app (files_restart_wanted)
std::string pick_folder() {   // the Windows folder picker; "" = cancelled
  std::string out;
  HRESULT ci = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  IFileOpenDialog *dlg = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) {
    DWORD o = 0;
    dlg->GetOptions(&o);
    dlg->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dlg->SetTitle(L"Tu154M Systems - select the tu154m-fs folder or your MSFS Community folder");
    IShellItem *it = nullptr;
    if (SUCCEEDED(dlg->Show(nullptr)) && SUCCEEDED(dlg->GetResult(&it))) {
      PWSTR w = nullptr;
      if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &w))) { out = strip_end(narrow(w)); CoTaskMemFree(w); }
      it->Release();
    }
    dlg->Release();
  }
  if (SUCCEEDED(ci)) CoUninitialize();
  return out;
}
std::string find_package() {
  std::string p = env("T154_PKG_ROOT");
  if (!p.empty()) return strip_end(p);
  // the exe inside a package folder: walk up until a folder has html_ui\...\SASL
  wchar_t mod[MAX_PATH * 2];
  DWORD k = GetModuleFileNameW(nullptr, mod, MAX_PATH * 2);
  if (k) {
    std::string d = narrow(std::wstring(mod, k));
    for (int up = 0; up < 6; up++) {
      size_t s = d.find_last_of("\\/");
      if (s == std::string::npos) break;
      d.resize(s);
      if (is_dir(d + "\\" + kSaslRel)) return d;
    }
  }
  // 04/12 user (a friend's PC: EFB without text / icons / wallpaper = package files not found): the manual override
  // work\package_path.txt (package or Community folder, also written by the folder picker of the "not found" message),
  // then every Community folder we know of (MSFS 2024 and 2020, Steam and Store, UserCfg.opt InstalledPackagesPath and
  // the defaults): <Community>\tu154m-fs or \tu154m-2024 (the name before 04/12), then a scan 5 levels deep.
  std::vector<std::string> roots;
  std::string o = read_override();
  if (!o.empty()) roots.push_back(o);
  const std::string ad = env("APPDATA"), la = env("LOCALAPPDATA");
  const char *const sims[2][2] = {{"\\Microsoft Flight Simulator 2024", "\\Packages\\Microsoft.Limitless_8wekyb3d8bbwe\\LocalCache"},
                                  {"\\Microsoft Flight Simulator", "\\Packages\\Microsoft.FlightSimulator_8wekyb3d8bbwe\\LocalCache"}};
  // 05/12: the connected simulator's own Community folders first (MSFS 2020 read the MSFS 2024 package when both were installed)
  const bool is2020 = !strcmp(sim_label(), "MSFS 2020");
  const char *const *ord[2] = {sims[is2020 ? 1 : 0], sims[is2020 ? 0 : 1]};
  for (const auto *sm : ord) {
    for (const std::string &base : {ad + sm[0], la + sm[1]}) {
      std::string root = user_cfg_packages(base + "\\UserCfg.opt");
      if (!root.empty()) roots.push_back(root + "\\Community");
    }
  }
  for (const auto *sm : ord) { roots.push_back(ad + sm[0] + "\\Packages\\Community"); roots.push_back(la + sm[1] + "\\Packages\\Community"); }
  g_searched.clear();
  for (const std::string &r : roots) {
    const bool there = is_dir(r);
    g_searched += "\n    " + r + (there ? "" : "  (no such folder)");
    if (!there) continue;
    for (const char *name : {kPkg, kPkgOld}) if (is_dir(r + "\\" + name + "\\" + kSaslRel)) return r + "\\" + name;
  }
  for (const std::string &r : roots) {
    if (!is_dir(r)) continue;
    std::string f = scan_pkg(r, 1);
    if (!f.empty()) return f;
  }
  return "";
}

// ---- file worker ------------------------------------------------------------------------------------------------
struct FReq { std::string rel, path; FileDone done; void *ud; bool ok; std::vector<char> data; };
std::mutex g_fm;
std::condition_variable g_fcv;
std::deque<FReq *> g_fin, g_fout;
std::vector<FReq *> g_navwait;   // nav/ reads waiting for the sim nav data provider (main thread only, nav_sc.h)
std::thread g_fthr;
std::atomic<bool> g_stop{false};
void file_worker() {
  for (;;) {
    FReq *r;
    {
      std::unique_lock<std::mutex> lk(g_fm);
      g_fcv.wait(lk, [] { return g_stop || !g_fin.empty(); });
      if (g_stop) return;
      r = g_fin.front();
      g_fin.pop_front();
    }
    r->ok = !r->path.empty() && read_whole(r->path, r->data);
    {   // env T154_FILE_LOG=<file>: every package read as "OK|MISS rel" (release audit: which packaged files are used)
      static std::string flog = env("T154_FILE_LOG");
      if (!flog.empty()) { FILE *lf = ::fopen(flog.c_str(), "ab"); if (lf) { fprintf(lf, "%s %s\n", r->ok ? "OK" : "MISS", r->rel.c_str()); fclose(lf); } }
    }
    std::lock_guard<std::mutex> lk(g_fm);
    g_fout.push_back(r);
  }
}

// ---- HTTP worker ------------------------------------------------------------------------------------------------
struct HReq { uint64_t id; std::string method, url, body, headers; HttpCb cb; void *ud; HttpResult res; std::atomic<int> state{1}; bool cancelled = false; };
std::mutex g_hm;
std::map<uint64_t, HReq *> g_hall;
std::deque<HReq *> g_hdone;
std::atomic<uint64_t> g_hnext{1};
std::atomic<int> g_hrunning{0};
HINTERNET g_session = nullptr;

void http_run(HReq *q) {
  q->state = 2;
  HttpResult &r = q->res;
  r.status = 0; r.transport_err = 0;
  std::wstring wurl = widen(q->url);
  URL_COMPONENTS uc;
  memset(&uc, 0, sizeof uc);
  uc.dwStructSize = sizeof uc;
  wchar_t host[256], path[4096];
  uc.lpszHostName = host; uc.dwHostNameLength = 256;
  uc.lpszUrlPath = path; uc.dwUrlPathLength = 4096;
  wchar_t extra[4096];
  uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 4096;
  HINTERNET c = nullptr, h = nullptr;
  if (!g_session || !WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) { r.transport_err = (int)GetLastError(); if (!r.transport_err) r.transport_err = 1; goto done; }
  {
    std::wstring obj = std::wstring(path, uc.dwUrlPathLength) + std::wstring(extra, uc.dwExtraInfoLength);
    c = WinHttpConnect(g_session, std::wstring(host, uc.dwHostNameLength).c_str(), uc.nPort, 0);
    if (!c) { r.transport_err = (int)GetLastError(); goto done; }
    h = WinHttpOpenRequest(c, widen(q->method).c_str(), obj.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!h) { r.transport_err = (int)GetLastError(); goto done; }
    std::wstring hdr = widen(q->headers);
    if (q->method != "GET" && q->headers.find("Content-Type") == std::string::npos && q->headers.find("content-type") == std::string::npos)
      hdr += L"Content-Type: application/x-www-form-urlencoded\r\n";
    BOOL ok = WinHttpSendRequest(h, hdr.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr.c_str(), hdr.empty() ? 0 : (DWORD)-1L,
                                 q->body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)q->body.data(), (DWORD)q->body.size(),
                                 (DWORD)q->body.size(), 0);
    if (!ok || !WinHttpReceiveResponse(h, nullptr)) { r.transport_err = (int)GetLastError(); goto done; }
    DWORD st = 0, sz = sizeof st;
    WinHttpQueryHeaders(h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &sz, WINHTTP_NO_HEADER_INDEX);
    r.status = (int)st;
    DWORD hl = 0;
    WinHttpQueryHeaders(h, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, WINHTTP_NO_OUTPUT_BUFFER, &hl, WINHTTP_NO_HEADER_INDEX);
    if (hl) {
      std::wstring wh(hl / sizeof(wchar_t), 0);
      if (WinHttpQueryHeaders(h, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, &wh[0], &hl, WINHTTP_NO_HEADER_INDEX))
        r.headers = narrow(wh.substr(0, hl / sizeof(wchar_t)));
    }
    for (;;) {
      DWORD avail = 0;
      if (!WinHttpQueryDataAvailable(h, &avail)) { r.transport_err = (int)GetLastError(); break; }
      if (!avail) break;
      if (r.body.size() + avail > 64u * 1024 * 1024) { r.transport_err = ERROR_NOT_ENOUGH_MEMORY; break; }
      size_t at = r.body.size();
      r.body.resize(at + avail);
      DWORD got = 0;
      if (!WinHttpReadData(h, &r.body[at], avail, &got)) { r.transport_err = (int)GetLastError(); r.body.resize(at); break; }
      r.body.resize(at + got);
      if (!got) break;
    }
  }
done:
  if (h) WinHttpCloseHandle(h);
  if (c) WinHttpCloseHandle(c);
  q->state = (r.transport_err == 0 && r.status >= 200 && r.status < 400) ? 3 : 4;
  std::lock_guard<std::mutex> lk(g_hm);
  g_hdone.push_back(q);
}

// AVX-8 provider (Hoppie / SimBrief through avx::http_request)
struct AvxCtx { avx::HttpDone done; void *ud; };
void avx_done(uint64_t, const HttpResult &r, void *ud) {
  AvxCtx *c = (AvxCtx *)ud;
  bool ok = r.transport_err == 0 && r.status >= 200 && r.status < 400;
  char err[64] = "";
  if (!ok) snprintf(err, sizeof err, r.transport_err ? "network error %d" : "HTTP %d", r.transport_err ? r.transport_err : r.status);
  c->done(ok, r.body.c_str(), (unsigned)r.body.size(), ok ? nullptr : err, c->ud);
  delete c;
}
bool avx_http(const char *url, const char *post, avx::HttpDone done, void *ud) {
  if (!url || !done) return false;
  AvxCtx *c = new AvxCtx{done, ud};
  uint64_t id = http_start(post ? "POST" : "GET", url, post ? post : "", "", avx_done, c);
  if (!id) { delete c; return false; }
  return true;
}

}  // namespace

// ---- public (sc_bridge.h) -------------------------------------------------------------------------------------------
void files_net_init() {
  if (g_init) return;
  g_init = true;
  // host_main.cpp (CORE) exports T154_WORK_DIR = <home>\work before anything runs: keep it; else the default
  const char *wd = getenv("T154_WORK_DIR");
  g_work = strip_end(wd && *wd ? std::string(wd) : env("T154_WORK_DIR"));
  if (g_work.empty()) {
    std::string la = env("LOCALAPPDATA");
    if (la.empty()) la = env("TEMP");
    g_work = la + "\\Tu154M_Systems\\work";
  }
  size_t cut = g_work.find_last_of("\\/");
  g_base = cut == std::string::npos ? g_work : g_work.substr(0, cut);
  mkdirs(g_work);
  SetEnvironmentVariableW(L"T154_WORK_DIR", widen(g_work).c_str());
  SetEnvironmentVariableW(L"T154_DESK_WORK", widen(g_work).c_str());
  _wputenv_s(L"T154_WORK_DIR", widen(g_work).c_str());     // the CRT getenv copy (work_file.h / compat.h use getenv)
  _wputenv_s(L"T154_DESK_WORK", widen(g_work).c_str());
  SetCurrentDirectoryW(widen(g_base).c_str());
  g_pkg = find_package();
  std::string s = env("T154_PKG_SASL");
  g_sasl = !s.empty() ? strip_end(s) : (g_pkg.empty() ? "" : g_pkg + "\\" + kSaslRel);
  host_logf("SC", "work %s, package files %s", g_work.c_str(), g_sasl.empty() ? "MISSING (package tu154m-fs not found)" : g_sasl.c_str());
  if (g_sasl.empty()) host_logf("SC", "package search looked in:%s", g_searched.c_str());
  if (g_sasl.empty() && env("T154_NO_POPUP").empty()) {
    // 04/12: blank EFB / UNS-1 / MFD on a friend's PC = this case; say it on screen, not only in the log, and let the
    // user point at the folder (saved to work\package_path.txt, then the app restarts itself: files_restart_wanted)
    std::thread([] {
      std::wstring m = L"Tu154M Systems could not find the aircraft package folder \"tu154m-fs\" in your MSFS Community folder.\n\n"
                       L"Without it the EFB, UNS-1 and MFD screens stay blank (no text, icons or wallpaper).\n\n"
                       L"Do you want to select the folder now? Choose the tu154m-fs folder or your Community folder.";
      for (;;) {
        if (MessageBoxW(nullptr, m.c_str(), L"Tu154M Systems - package not found", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) return;
        std::string pick = pick_folder();
        if (pick.empty()) return;
        std::string found = scan_pkg(pick, 1);
        if (found.empty()) {
          m = L"No Tu-154M package was found in\n" + widen(pick) + L"\n\nDo you want to select another folder? Choose the tu154m-fs folder or your Community folder.";
          continue;
        }
        FILE *f = _wfopen(lpath(g_work + "\\package_path.txt").c_str(), L"wb");
        if (f) { fprintf(f, "%s\r\n", found.c_str()); fclose(f); }
        host_logf("SC", "package folder chosen by the user: %s - restarting", found.c_str());
        g_restart = true;
        return;
      }
    }).detach();
  }
  g_stop = false;
  g_fthr = std::thread(file_worker);
  g_session = WinHttpOpen(L"Tu154M_Systems/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!g_session) g_session = WinHttpOpen(L"Tu154M_Systems/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (g_session) WinHttpSetTimeouts(g_session, 10000, 10000, 20000, 30000);
  avx::set_http(avx_http);
}
bool files_restart_wanted() { return g_restart; }
void files_net_shutdown() {
  if (!g_init) return;
  navsc::shutdown();
  {
    std::lock_guard<std::mutex> lk(g_fm);
    g_stop = true;
  }
  g_fcv.notify_all();
  if (g_fthr.joinable()) g_fthr.join();
  for (int i = 0; i < 300 && g_hrunning > 0; i++) Sleep(10);   // let HTTP workers finish (they are detached)
  if (g_session) { WinHttpCloseHandle(g_session); g_session = nullptr; }
  std::lock_guard<std::mutex> lk(g_fm);
  for (FReq *r : g_fin) delete r;
  for (FReq *r : g_fout) delete r;
  for (FReq *r : g_navwait) delete r;
  g_navwait.clear();
  g_fin.clear(); g_fout.clear();
  g_init = false;
}
const std::string &work_dir() { files_net_init(); return g_work; }
const std::string &package_root() { files_net_init(); return g_pkg; }
const std::string &sasl_root() { files_net_init(); return g_sasl; }

void files_poll() {
  navsc::poll();
  if (!g_navwait.empty()) {   // nav/ files: delivered from memory once the provider has them (or knows there are none)
    std::vector<FReq *> still;
    for (FReq *r : g_navwait) {
      int st = navsc::resolve(r->rel, &r->data);
      if (st) {
        r->ok = st == 1;
        std::lock_guard<std::mutex> lk(g_fm);
        g_fout.push_back(r);
      } else still.push_back(r);
    }
    g_navwait.swap(still);
  }
  std::deque<FReq *> out;
  {
    std::lock_guard<std::mutex> lk(g_fm);
    out.swap(g_fout);
  }
  for (FReq *r : out) {
    size_t len = r->data.size();
    r->data.push_back(0);   // callers may treat it as a C string (desk / wasm did the same)
    r->done(r->rel.c_str(), r->ok ? r->data.data() : nullptr, r->ok ? len : 0, r->ud);   // may call read_file
    delete r;
  }
}

uint64_t http_start(const char *method, const char *url, const std::string &body, const std::string &headers, HttpCb cb, void *ud) {
  files_net_init();
  if (!url || (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) || !cb) return 0;
  HReq *q = new HReq;
  q->id = g_hnext++;
  q->method = method ? method : "GET";
  q->url = url; q->body = body; q->headers = headers; q->cb = cb; q->ud = ud;
  {
    std::lock_guard<std::mutex> lk(g_hm);
    g_hall[q->id] = q;
  }
  g_hrunning++;
  std::thread([q] { http_run(q); g_hrunning--; }).detach();
  return q->id;
}
bool http_cancel(uint64_t id) {   // the transfer finishes in the background; its result is dropped
  std::lock_guard<std::mutex> lk(g_hm);
  auto it = g_hall.find(id);
  if (it == g_hall.end()) return false;
  it->second->cancelled = true;
  return true;
}
int http_state(uint64_t id) {
  std::lock_guard<std::mutex> lk(g_hm);
  auto it = g_hall.find(id);
  return it == g_hall.end() ? 0 : it->second->state.load();
}
void net_poll() {
  std::deque<HReq *> d;
  {
    std::lock_guard<std::mutex> lk(g_hm);
    d.swap(g_hdone);
    for (HReq *q : d) g_hall.erase(q->id);
  }
  for (HReq *q : d) {
    if (!q->cancelled) q->cb(q->id, q->res, q->ud);
    delete q;
  }
}

}  // namespace bridge

// ---- t154.h read_file (exe build; replaces files_desk.cpp / msfs_io.cpp, requests_CORE.md BR-SC-1) ------------------
void read_file(const char *rel, FileDone done, void *ud) {
  using namespace bridge;
  if (!rel || !done) return;
  files_net_init();
  std::string r(rel);
  if (r.compare(0, 4, "/XP/") == 0) r = "xp/" + r.substr(4);   // X-Plane absolute paths of the packaged xp tree
  for (char &c : r) if (c == '\\') c = '/';
  FReq *q = new FReq;
  q->rel = r; q->done = done; q->ud = ud; q->ok = false;
  if (r.compare(0, 4, "nav/") == 0 && navsc::enabled()) { g_navwait.push_back(q); return; }   // the simulator's nav data (nav_sc.cpp)
  if (r.compare(0, 5, "work/") == 0) q->path = g_work + "\\" + slashes(r.substr(5), '\\');
  else if (!g_sasl.empty() && r.find("..") == std::string::npos) q->path = g_sasl + "\\" + slashes(r, '\\');
  {
    std::lock_guard<std::mutex> lk(g_fm);
    g_fin.push_back(q);
  }
  g_fcv.notify_one();
}

}  // namespace t154
