// Tu-154M systems bridge, BR-VIEW: minimal non-blocking WebSocket server (RFC 6455 subset) on 127.0.0.1 for the HTML
// gauges. Handshake + unfragmented binary/close/ping frames; server frames are unmasked binary. No threads, no external
// libraries: everything runs inside view_poll() on the host loop. Wire format of the payloads: PROTOCOL_VIEW.md.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "view_int.h"
#include "simlink.h"   // host_log / host_logf (console + logs\systems.log, tag "view")
#pragma comment(lib, "ws2_32.lib")

namespace t154 {
namespace bridge {
namespace view {

struct Client {
  SOCKET s = INVALID_SOCKET;
  FILE *rec = nullptr;                // recorder (virtual client)
  bool open = false;                  // handshake done
  bool close_after = false;           // close once tx is flushed
  bool dead = false;
  bool want_full = true;
  bool png = false;                   // FULL flags bit0: tiles as PNG (Coherent GT has no working putImageData)
  int gauge = 0;
  std::string hs;                     // handshake request bytes
  std::vector<uint8_t> rx, tx;
  size_t txo = 0;
  std::vector<uint32_t> sent;         // tile generation last sent
};

static SOCKET g_ls = INVALID_SOCKET;
static std::vector<Client *> g_cl;
static bool g_wsa = false;
static const int MAX_CLIENTS = 8;

// ---- SHA-1 + base64 (handshake only) -------------------------------------------------------------------------------
static void sha1(const uint8_t *msg, size_t len, uint8_t out[20]) {
  uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};
  std::vector<uint8_t> m(msg, msg + len);
  m.push_back(0x80);
  while (m.size() % 64 != 56) m.push_back(0);
  uint64_t bits = (uint64_t)len * 8;
  for (int i = 7; i >= 0; i--) m.push_back((uint8_t)(bits >> (i * 8)));
  auto rol = [](uint32_t v, int n) { return (v << n) | (v >> (32 - n)); };
  for (size_t o = 0; o < m.size(); o += 64) {
    uint32_t w[80];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)m[o + i * 4] << 24 | (uint32_t)m[o + i * 4 + 1] << 16 | (uint32_t)m[o + i * 4 + 2] << 8 | m[o + i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; i++) {
      uint32_t f, k;
      if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; }
      else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
      else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
      else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
      uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
  }
  for (int i = 0; i < 5; i++) for (int k = 0; k < 4; k++) out[i * 4 + k] = (uint8_t)(h[i] >> (24 - 8 * k));
}
static std::string b64(const uint8_t *p, size_t n) {
  static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)p[i] << 16 | (i + 1 < n ? (uint32_t)p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    o += T[(v >> 18) & 63]; o += T[(v >> 12) & 63];
    o += i + 1 < n ? T[(v >> 6) & 63] : '=';
    o += i + 2 < n ? T[v & 63] : '=';
  }
  return o;
}

// ---- framing ----------------------------------------------------------------------------------------------------------
static void frame_out(Client *c, int opcode, const uint8_t *p, size_t n) {
  uint8_t h[10];
  size_t hn = 2;
  h[0] = (uint8_t)(0x80 | opcode);
  if (n < 126) h[1] = (uint8_t)n;
  else if (n < 65536) { h[1] = 126; h[2] = (uint8_t)(n >> 8); h[3] = (uint8_t)n; hn = 4; }
  else { h[1] = 127; for (int i = 0; i < 8; i++) h[2 + i] = (uint8_t)((uint64_t)n >> (56 - 8 * i)); hn = 10; }
  c->tx.insert(c->tx.end(), h, h + hn);
  c->tx.insert(c->tx.end(), p, p + n);
}
void ws_send(Client *c, const uint8_t *msg, size_t n) {
  if (c->rec) { uint32_t l = (uint32_t)n; fwrite(&l, 4, 1, c->rec); fwrite(msg, 1, n, c->rec); return; }
  frame_out(c, 2, msg, n);
}
// PERF 03/12: write what is queued now (non-blocking; errors only mark the client dead, ws_poll removes it). view_frame
// calls it on the render thread right after queuing a frame, so tiles leave without waiting for the next ws_poll.
void ws_flush() {
  for (Client *c : g_cl) {
    if (c->rec || c->dead || !c->open) continue;
    while (c->txo < c->tx.size()) {
      size_t left = c->tx.size() - c->txo;
      int n = send(c->s, (const char *)c->tx.data() + c->txo, (int)(left > (1u << 20) ? (1u << 20) : left), 0);
      if (n > 0) { c->txo += n; continue; }
      if (WSAGetLastError() != WSAEWOULDBLOCK) c->dead = true;
      break;
    }
    if (!c->dead && c->txo == c->tx.size() && !c->close_after) { c->tx.clear(); c->txo = 0; }
  }
}
bool ws_png(Client *c) { return c->png; }
size_t ws_queued(Client *c) { return c->rec ? 0 : c->tx.size() - c->txo; }
uint32_t *ws_sent(Client *c, size_t ntiles) {
  if (c->sent.size() != ntiles) c->sent.assign(ntiles, 0);
  return c->sent.data();
}
void ws_each_impl(void (*cb)(Client *, int, bool &, void *), void *u) {
  for (Client *c : g_cl) if (c->open && !c->dead && !c->close_after) cb(c, c->gauge, c->want_full, u);
}
int ws_count(int gauge) {
  int n = 0;
  for (Client *c : g_cl) if (c->open && !c->dead && !c->close_after && c->gauge == gauge) n++;
  return n;
}

static const char *gname(int g) { return g ? "efb" : "panel"; }
static void log_counts(const char *what, Client *c) {
  host_logf("view", "%s: gauge %s (clients: panel %d, efb %d)", what, gname(c->gauge), ws_count(0), ws_count(1));
}

static std::string lower(std::string s) { for (auto &ch : s) ch = (char)tolower((unsigned char)ch); return s; }

static void handshake(Client *c) {
  size_t end = c->hs.find("\r\n\r\n");
  if (end == std::string::npos) { if (c->hs.size() > 8192) { host_log("view", "handshake error: request header > 8 KB, connection closed"); c->dead = true; } return; }
  std::string req = c->hs.substr(0, end), lreq = lower(req);
  std::string path;
  if (req.compare(0, 4, "GET ") == 0) path = lower(req.substr(4, req.find(' ', 4) - 4));
  std::string key;
  size_t k = lreq.find("\r\nsec-websocket-key:");
  if (k != std::string::npos) {
    size_t v = k + 20, e = req.find("\r\n", v);
    key = req.substr(v, e - v);
    while (!key.empty() && key.front() == ' ') key.erase(0, 1);
    while (!key.empty() && key.back() == ' ') key.pop_back();
  }
  std::string extra = c->hs.substr(end + 4);
  c->hs.clear();
  if (key.empty()) {   // plain HTTP: a status line for humans, then close
    static const char *body = "Tu154M_Systems view stream: WebSocket ws://127.0.0.1:47155/panel | /efb (PROTOCOL_VIEW.md)\n";
    char r[256];
    snprintf(r, sizeof r, "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s", (int)strlen(body), body);
    c->tx.insert(c->tx.end(), r, r + strlen(r));
    c->close_after = true;
    host_logf("view", "plain HTTP request (no Sec-WebSocket-Key): status page sent, closed%s", req.compare(0, 4, "GET ") ? " - handshake error: not a GET" : "");
    return;
  }
  c->gauge = (path.find("efb") != std::string::npos || path.find("gauge=1") != std::string::npos) ? 1 : 0;
  std::string acc = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  uint8_t d[20];
  sha1((const uint8_t *)acc.data(), acc.size(), d);
  std::string r = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + b64(d, 20) + "\r\n\r\n";
  c->tx.insert(c->tx.end(), r.begin(), r.end());
  c->open = true;
  c->want_full = true;
  std::vector<uint8_t> h = hello(c->gauge);
  ws_send(c, h.data(), h.size());
  c->rx.assign(extra.begin(), extra.end());
  log_counts("client connected", c);
}

static void on_message(Client *c, const uint8_t *p, size_t n) {
  if (n < 1) return;
  if (p[0] == 2) {   // u8 2, u8 gauge [, u8 flags: bit0 = PNG tiles]
    c->want_full = true;
    if (n >= 3) c->png = (p[2] & 1) != 0;
    on_full_request(c);
    host_logf("view", "full-frame request: gauge %s%s", gname(c->gauge), c->png ? " (png tiles)" : "");
  }
  else if (p[0] == 3 && n >= 15) {   // u8 3, u8 gauge, u8 kind, f32 x, f32 y, u32 flags
    float x, y; uint32_t f;
    memcpy(&x, p + 3, 4); memcpy(&y, p + 7, 4); memcpy(&f, p + 11, 4);
    if (p[2] != 2) {   // down / up / wheel (moves are too many to log)
      static const char *kn[] = {"down", "up", "move", "wheel"};
      host_logf("view", "mouse %s: gauge %s at %.0f,%.0f flags 0x%08x", p[2] < 4 ? kn[p[2]] : "?",
                gname(p[1] < MAX_GAUGES ? p[1] : c->gauge), x, y, (unsigned)f);
    }
    on_mouse(p[1] < MAX_GAUGES ? p[1] : c->gauge, p[2], x, y, f);
  }
}

static void parse_frames(Client *c) {
  size_t o = 0;
  std::vector<uint8_t> &b = c->rx;
  while (b.size() - o >= 2) {
    uint8_t b0 = b[o], b1 = b[o + 1];
    int op = b0 & 15;
    bool masked = (b1 & 0x80) != 0;
    uint64_t n = b1 & 0x7F;
    size_t h = 2;
    if (n == 126) { if (b.size() - o < 4) break; n = (uint64_t)b[o + 2] << 8 | b[o + 3]; h = 4; }
    else if (n == 127) { if (b.size() - o < 10) break; n = 0; for (int i = 0; i < 8; i++) n = n << 8 | b[o + 2 + i]; h = 10; }
    if (n > (1u << 20)) { host_log("view", "protocol error: client frame > 1 MB, connection closed"); c->dead = true; return; }   // client messages are tiny
    size_t mh = masked ? 4 : 0;
    if (b.size() - o < h + mh + n) break;
    uint8_t *pl = &b[o + h + mh];
    if (masked) { const uint8_t *m = &b[o + h]; for (size_t i = 0; i < n; i++) pl[i] ^= m[i & 3]; }
    if (op == 8) { frame_out(c, 8, pl, n >= 2 ? 2 : 0); c->close_after = true; }
    else if (op == 9) frame_out(c, 10, pl, (size_t)n);
    else if (op == 2) on_message(c, pl, (size_t)n);
    o += h + mh + (size_t)n;
  }
  if (o) b.erase(b.begin(), b.begin() + o);
  if (b.size() > (1u << 21)) { host_log("view", "protocol error: client input > 2 MB, connection closed"); c->dead = true; }
}

bool ws_start(int port) {
  if (!g_wsa) { WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return false; g_wsa = true; }
  g_ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (g_ls == INVALID_SOCKET) { host_logf("view", "socket() failed (%d) - no displays", WSAGetLastError()); return false; }
  BOOL ex = TRUE;
  setsockopt(g_ls, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&ex, sizeof ex);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons((u_short)port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(g_ls, (sockaddr *)&a, sizeof a) != 0 || listen(g_ls, 8) != 0) {
    host_logf("view", "port %d busy (error %d) - FAILED, no displays", port, WSAGetLastError());
    closesocket(g_ls); g_ls = INVALID_SOCKET; return false;
  }
  u_long nb = 1;
  ioctlsocket(g_ls, FIONBIO, &nb);
  host_logf("view", "listening on ws://127.0.0.1:%d (/panel, /efb)", port);
  return true;
}

void ws_stop() {
  rec_close();
  int n = 0;
  for (Client *c : g_cl) { if (c->s != INVALID_SOCKET) closesocket(c->s); if (c->open) n++; delete c; }
  g_cl.clear();
  if (g_ls != INVALID_SOCKET) { closesocket(g_ls); g_ls = INVALID_SOCKET; host_logf("view", "stopped (%d client(s) closed)", n); }
}

void ws_poll() {
  if (g_ls != INVALID_SOCKET) {
    for (;;) {
      SOCKET s = accept(g_ls, nullptr, nullptr);
      if (s == INVALID_SOCKET) break;
      if ((int)g_cl.size() >= MAX_CLIENTS) { host_logf("view", "connection rejected: already %d clients", MAX_CLIENTS); closesocket(s); continue; }
      u_long nb = 1;
      ioctlsocket(s, FIONBIO, &nb);
      int sb = 8 << 20;
      setsockopt(s, SOL_SOCKET, SO_SNDBUF, (const char *)&sb, sizeof sb);
      BOOL nd = TRUE;
      setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&nd, sizeof nd);
      Client *c = new Client;
      c->s = s;
      g_cl.push_back(c);
    }
  }
  char buf[16384];
  for (Client *c : g_cl) {
    if (c->rec || c->dead) continue;
    for (;;) {   // read
      int n = recv(c->s, buf, sizeof buf, 0);
      if (n > 0) {
        if (!c->open) { c->hs.append(buf, n); handshake(c); if (c->open) parse_frames(c); }
        else { c->rx.insert(c->rx.end(), buf, buf + n); parse_frames(c); }
        continue;
      }
      if (n == 0 || WSAGetLastError() != WSAEWOULDBLOCK) c->dead = true;
      break;
    }
    while (!c->dead && c->txo < c->tx.size()) {   // write
      size_t left = c->tx.size() - c->txo;
      int n = send(c->s, (const char *)c->tx.data() + c->txo, (int)(left > (1u << 20) ? (1u << 20) : left), 0);
      if (n > 0) { c->txo += n; continue; }
      if (WSAGetLastError() != WSAEWOULDBLOCK) c->dead = true;
      break;
    }
    if (c->txo == c->tx.size()) { c->tx.clear(); c->txo = 0; if (c->close_after) c->dead = true; }
    else if (c->txo > (4u << 20)) { c->tx.erase(c->tx.begin(), c->tx.begin() + c->txo); c->txo = 0; }
  }
  for (size_t i = 0; i < g_cl.size();) {
    Client *c = g_cl[i];
    if (c->dead && !c->rec) {
      closesocket(c->s);
      bool was = c->open;
      g_cl.erase(g_cl.begin() + i);
      if (was) log_counts("client disconnected", c);
      delete c;
    }
    else i++;
  }
}

bool rec_open(const char *path, int gauge, bool png) {
  rec_close();
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  Client *c = new Client;
  c->rec = f; c->open = true; c->gauge = gauge; c->want_full = true; c->png = png;
  g_cl.push_back(c);
  std::vector<uint8_t> h = hello(gauge);
  ws_send(c, h.data(), h.size());
  return true;
}
void rec_close() {
  for (size_t i = 0; i < g_cl.size(); i++)
    if (g_cl[i]->rec) { fclose(g_cl[i]->rec); delete g_cl[i]; g_cl.erase(g_cl.begin() + i); return; }
}

}  // namespace view
}  // namespace bridge
}  // namespace t154
