// Tu-154M shared cockpit - relay client (see share_net.h). Never logs the password, keys or payloads.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include "share_net.h"
#include "simlink.h"
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "ws2_32.lib")

namespace t154 {
namespace share {

static const char *SALT = "T154M-SC-relay-v1";
static const ULONG ITER = 100000;

// ---- crypto (CNG) --------------------------------------------------------------------------------------------------
static BCRYPT_ALG_HANDLE alg_hmac() {
  static BCRYPT_ALG_HANDLE h = nullptr;
  if (!h) BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG);
  return h;
}
static BCRYPT_ALG_HANDLE alg_gcm() {
  static BCRYPT_ALG_HANDLE h = nullptr;
  if (!h && BCryptOpenAlgorithmProvider(&h, BCRYPT_AES_ALGORITHM, nullptr, 0) == 0)
    BCryptSetProperty(h, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0);
  return h;
}
static void hmac(const uint8_t key[32], std::initializer_list<std::pair<const void *, size_t>> parts, uint8_t out[32]) {
  BCRYPT_HASH_HANDLE h = nullptr;
  BCryptCreateHash(alg_hmac(), &h, nullptr, 0, (PUCHAR)key, 32, 0);
  for (auto &p : parts) BCryptHashData(h, (PUCHAR)p.first, (ULONG)p.second, 0);
  BCryptFinishHash(h, out, 32, 0);
  BCryptDestroyHash(h);
}
static bool pbkdf2(const std::string &pw, uint8_t out[32]) {
  return BCryptDeriveKeyPBKDF2(alg_hmac(), (PUCHAR)pw.data(), (ULONG)pw.size(), (PUCHAR)SALT, (ULONG)strlen(SALT), ITER, out, 32, 0) == 0;
}
struct Gcm {
  BCRYPT_KEY_HANDLE k = nullptr;
  uint64_t n = 0;
  void init(const uint8_t key[32]) { done(); n = 0; BCryptGenerateSymmetricKey(alg_gcm(), &k, nullptr, 0, (PUCHAR)key, 32, 0); }
  void done() { if (k) BCryptDestroyKey(k); k = nullptr; }
  void iv(uint8_t v[12]) { memset(v, 0, 12); for (int i = 0; i < 8; i++) v[4 + i] = (uint8_t)(n >> (56 - 8 * i)); n++; }
  bool enc(const uint8_t *p, size_t len, std::vector<uint8_t> &out) {   // out = ct + tag
    uint8_t v[12], tag[16];
    iv(v);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ai;
    BCRYPT_INIT_AUTH_MODE_INFO(ai);
    ai.pbNonce = v; ai.cbNonce = 12; ai.pbTag = tag; ai.cbTag = 16;
    size_t o = out.size();
    out.resize(o + len + 16);
    ULONG got = 0;
    if (BCryptEncrypt(k, (PUCHAR)p, (ULONG)len, &ai, nullptr, 0, out.data() + o, (ULONG)len, &got, 0) != 0) return false;
    memcpy(out.data() + o + len, tag, 16);
    return true;
  }
  bool dec(const uint8_t *c, size_t len, std::string &out) {   // c = ct + tag
    if (len < 16) return false;
    uint8_t v[12];
    iv(v);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ai;
    BCRYPT_INIT_AUTH_MODE_INFO(ai);
    ai.pbNonce = v; ai.cbNonce = 12; ai.pbTag = (PUCHAR)c + len - 16; ai.cbTag = 16;
    out.resize(len - 16);
    ULONG got = 0;
    return BCryptDecrypt(k, (PUCHAR)c, (ULONG)(len - 16), &ai, nullptr, 0, (PUCHAR)out.data(), (ULONG)(len - 16), &got, 0) == 0;
  }
};

bool crypto_selftest(std::string *why) {
  // PBKDF2-HMAC-SHA256("password", "salt", 1 iteration) = 120fb6cf... (RFC 7914 test vector)
  uint8_t o[32];
  if (BCryptDeriveKeyPBKDF2(alg_hmac(), (PUCHAR) "password", 8, (PUCHAR) "salt", 4, 1, o, 32, 0) != 0) { *why = "pbkdf2 call"; return false; }
  static const uint8_t want[4] = {0x12, 0x0f, 0xb6, 0xcf};
  if (memcmp(o, want, 4)) { *why = "pbkdf2 vector"; return false; }
  uint8_t key[32] = {1}, msg[5] = {'h', 'e', 'l', 'l', 'o'};
  Gcm a, b;
  a.init(key); b.init(key);
  std::vector<uint8_t> ct;
  std::string pt;
  if (!a.enc(msg, 5, ct) || !b.dec(ct.data(), ct.size(), pt) || pt != "hello") { *why = "gcm round trip"; return false; }
  ct[0] ^= 1;
  Gcm c; c.init(key);
  if (c.dec(ct.data(), ct.size(), pt)) { *why = "gcm tamper not detected"; return false; }
  a.done(); b.done(); c.done();
  return true;
}

// ---- client ---------------------------------------------------------------------------------------------------------
struct Net::Impl {
  std::string host, name;
  int port = 0;
  uint8_t K[32];
  std::thread th;
  std::atomic<bool> run{false}, isup{false};
  std::mutex lk;
  std::condition_variable cv;
  std::deque<std::string> out;    // plaintext messages (type byte first)
  size_t outBytes = 0;
  std::deque<NetMsg> in;
  SOCKET s = INVALID_SOCKET;
  std::atomic<long long> tx{0}, rx{0};

  void push_in(NetMsg &&m) { std::lock_guard<std::mutex> g(lk); in.push_back(std::move(m)); }
  static bool send_all(SOCKET s, const uint8_t *p, size_t n) {
    while (n) { int k = ::send(s, (const char *)p, (int)(n > (1 << 20) ? (1 << 20) : n), 0); if (k <= 0) return false; p += k; n -= k; }
    return true;
  }
  static bool recv_all(SOCKET s, uint8_t *p, size_t n) {
    while (n) { int k = ::recv(s, (char *)p, (int)n, 0); if (k <= 0) return false; p += k; n -= k; }
    return true;
  }
  SOCKET dial(std::string *why) {
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM; hints.ai_protocol = IPPROTO_TCP;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) { *why = "server name not found"; return INVALID_SOCKET; }
    SOCKET r = INVALID_SOCKET;
    for (addrinfo *a = res; a && r == INVALID_SOCKET; a = a->ai_next) {
      SOCKET x = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if (x == INVALID_SOCKET) continue;
      u_long nb = 1;
      ioctlsocket(x, FIONBIO, &nb);
      ::connect(x, a->ai_addr, (int)a->ai_addrlen);
      fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(x, &w); FD_SET(x, &e);
      timeval tv{6, 0};
      int k = select(0, nullptr, &w, &e, &tv);
      nb = 0;
      ioctlsocket(x, FIONBIO, &nb);
      if (k > 0 && FD_ISSET(x, &w)) r = x; else closesocket(x);
    }
    freeaddrinfo(res);
    if (r == INVALID_SOCKET) *why = "server not reachable";
    return r;
  }
  void loop() {
    int backoff = 1000;
    while (run) {
      std::string why;
      SOCKET x = dial(&why);
      if (x != INVALID_SOCKET) {
        BOOL nd = TRUE; setsockopt(x, IPPROTO_TCP, TCP_NODELAY, (const char *)&nd, sizeof nd);
        DWORD to = 10000; setsockopt(x, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof to);
        uint8_t hs[22], cn[16], proof[32], sp[32], want[32];
        bool ok = recv_all(x, hs, 22) && !memcmp(hs, "T154R1", 6);
        if (!ok) why = "not a Tu-154 relay";
        if (ok) {
          BCryptGenRandom(nullptr, cn, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
          hmac(K, {{"C", 1}, {hs + 6, 16}, {cn, 16}}, proof);
          uint8_t m[54]; memcpy(m, "T154C1", 6); memcpy(m + 6, cn, 16); memcpy(m + 22, proof, 32);
          ok = send_all(x, m, 54) && recv_all(x, sp, 32);
          hmac(K, {{"S", 1}, {hs + 6, 16}, {cn, 16}}, want);
          if (!ok) why = "password rejected by the relay";
          else if (memcmp(sp, want, 32)) { ok = false; why = "relay failed to prove the password"; }
        }
        if (ok) {
          uint8_t kc[32], ks[32];
          hmac(K, {{"kc", 2}, {hs + 6, 16}, {cn, 16}}, kc);
          hmac(K, {{"ks", 2}, {hs + 6, 16}, {cn, 16}}, ks);
          Gcm tx_c, rx_c;
          tx_c.init(kc); rx_c.init(ks);
          SecureZeroMemory(kc, 32); SecureZeroMemory(ks, 32);
          to = 0; setsockopt(x, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof to);
          { std::lock_guard<std::mutex> g(lk); s = x; out.clear(); outBytes = 0; }
          isup = true;
          backoff = 1000;
          push_in(NetMsg{100, 0, ""});
          std::atomic<bool> wdone{false};
          std::thread writer([&] {
            std::vector<uint8_t> f;
            for (;;) {
              std::string msg;
              {
                std::unique_lock<std::mutex> g(lk);
                cv.wait_for(g, std::chrono::milliseconds(200), [&] { return !out.empty() || !run || !isup; });
                if (!run || !isup) break;
                if (out.empty()) continue;
                msg = std::move(out.front()); out.pop_front(); outBytes -= msg.size();
              }
              f.assign(4, 0);
              if (!tx_c.enc((const uint8_t *)msg.data(), msg.size(), f)) break;
              uint32_t n = (uint32_t)(f.size() - 4);
              f[0] = (uint8_t)(n >> 24); f[1] = (uint8_t)(n >> 16); f[2] = (uint8_t)(n >> 8); f[3] = (uint8_t)n;
              if (!send_all(x, f.data(), f.size())) break;
              tx += f.size();
            }
            isup = false;
            shutdown(x, SD_BOTH);
            wdone = true;
          });
          std::vector<uint8_t> ct;
          for (;;) {
            uint8_t h[4];
            if (!recv_all(x, h, 4)) { why = "connection lost"; break; }
            uint32_t n = ((uint32_t)h[0] << 24) | ((uint32_t)h[1] << 16) | ((uint32_t)h[2] << 8) | h[3];
            if (n < 17 || n > (3u << 20)) { why = "bad frame"; break; }
            ct.resize(n);
            if (!recv_all(x, ct.data(), n)) { why = "connection lost"; break; }
            rx += n + 4;
            std::string pt;
            if (!rx_c.dec(ct.data(), n, pt) || pt.empty()) { why = "decrypt failed"; break; }
            NetMsg m;
            m.type = (uint8_t)pt[0];
            if (m.type == 2 && pt.size() >= 3) { m.from = ((uint8_t)pt[1] << 8) | (uint8_t)pt[2]; m.body = pt.substr(3); }
            else m.body = pt.substr(1);
            push_in(std::move(m));
          }
          isup = false;
          cv.notify_all();
          shutdown(x, SD_BOTH);
          writer.join();
          tx_c.done(); rx_c.done();
          { std::lock_guard<std::mutex> g(lk); s = INVALID_SOCKET; }
        }
        closesocket(x);
      }
      if (!run) break;
      push_in(NetMsg{101, 0, why});
      for (int t = 0; t < backoff && run; t += 50) Sleep(50);
      backoff = backoff < 8000 ? backoff * 2 : 10000;
    }
  }
};

Net::Net() : m(new Impl) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); }
Net::~Net() { stop(); delete m; }
void Net::start(const std::string &host, int port, const std::string &pw, const std::string &name) {
  stop();
  m->host = host; m->port = port; m->name = name;
  if (!pbkdf2(pw, m->K)) bridge::host_log("SC", "ERROR: key derivation failed");
  m->run = true;
  m->th = std::thread([this] { m->loop(); });
}
void Net::stop() {
  if (!m->run && !m->th.joinable()) return;
  m->run = false;
  { std::lock_guard<std::mutex> g(m->lk); if (m->s != INVALID_SOCKET) shutdown(m->s, SD_BOTH); }
  m->cv.notify_all();
  if (m->th.joinable()) m->th.join();
  m->isup = false;
  SecureZeroMemory(m->K, 32);
}
bool Net::up() const { return m->isup; }
void Net::ctrl(const std::string &json) {
  if (!m->isup) return;
  std::lock_guard<std::mutex> g(m->lk);
  std::string s; s.reserve(json.size() + 1); s.push_back(1); s += json;
  m->outBytes += s.size();
  m->out.push_back(std::move(s));
  m->cv.notify_one();
}
void Net::data(int target, const uint8_t *p, size_t n) {
  if (!m->isup) return;
  std::lock_guard<std::mutex> g(m->lk);
  std::string s; s.resize(3 + n);
  s[0] = 2; s[1] = (char)(target >> 8); s[2] = (char)target;
  if (n) memcpy(&s[3], p, n);
  m->outBytes += s.size();
  m->out.push_back(std::move(s));
  m->cv.notify_one();
}
bool Net::poll(NetMsg *o) {
  std::lock_guard<std::mutex> g(m->lk);
  if (m->in.empty()) return false;
  *o = std::move(m->in.front());
  m->in.pop_front();
  return true;
}
long long Net::tx_bytes() const { return m->tx; }
long long Net::rx_bytes() const { return m->rx; }
size_t Net::queued() const { std::lock_guard<std::mutex> g(m->lk); return m->outBytes; }

// ---- local relay (sc/relay/relay.js in C++) ---------------------------------------------------------------------------
struct Relay::Impl {
  struct Conn {
    SOCKET s = INVALID_SOCKET;
    std::string in, out;
    int stage = 0;                 // 0 handshake, 1 authenticated, -1 closing
    uint8_t sn[16];
    Gcm rx, tx;                    // rx: client->relay (kc), tx: relay->client (ks)
    std::string room, name = "pilot", ac;
    int id = 0;
    double t0 = 0, last = 0, ctrl_t = 0;
    int ctrl_n = 0;
    bool dead = false;
  };
  struct Room { std::string code, token, ac; Conn *host = nullptr; std::map<int, Conn *> members; int next = 2; double lost = 0; };
  uint8_t K[32];
  SOCKET ls = INVALID_SOCKET;
  int port = 0;
  std::thread th;
  std::atomic<bool> run{false};
  std::atomic<int> nconn{0};
  std::vector<std::unique_ptr<Conn>> conns;
  std::map<std::string, Room> rooms;

  static double now() { return GetTickCount64() / 1000.0; }
  void send_pt(Conn *c, const std::string &pt) {
    if (c->dead || c->stage != 1) return;
    std::vector<uint8_t> f(4, 0);
    if (!c->tx.enc((const uint8_t *)pt.data(), pt.size(), f)) { c->dead = true; return; }
    uint32_t n = (uint32_t)(f.size() - 4);
    f[0] = (uint8_t)(n >> 24); f[1] = (uint8_t)(n >> 16); f[2] = (uint8_t)(n >> 8); f[3] = (uint8_t)n;
    if (c->out.size() > (24u << 20)) { c->dead = true; return; }   // a client that stopped reading
    c->out.append((const char *)f.data(), f.size());
  }
  void ctrl(Conn *c, const std::string &json) { send_pt(c, std::string(1, '\x01') + json); }
  std::string members_json(Room &r) {
    std::string l;
    for (auto &kv : r.members) {
      if (!l.empty()) l += ",";
      l += "{\"id\":" + std::to_string(kv.first) + ",\"name\":" + json_str(kv.second->name) + ",\"role\":\"" + (kv.second == r.host ? "host" : "slave") + "\"}";
    }
    return "{\"op\":\"members\",\"code\":\"" + r.code + "\",\"list\":[" + l + "],\"host_online\":" + (r.host ? "true" : "false") + "}";
  }
  void bcast_members(Room &r) { std::string m = members_json(r); for (auto &kv : r.members) ctrl(kv.second, m); }
  void close_room(const std::string &code, const char *why) {
    auto it = rooms.find(code);
    if (it == rooms.end()) return;
    for (auto &kv : it->second.members) { ctrl(kv.second, std::string("{\"op\":\"closed\",\"why\":") + json_str(why) + "}"); kv.second->room.clear(); kv.second->id = 0; }
    rooms.erase(it);
    bridge::host_logf("SC", "local relay: room %s closed (%s)", code.c_str(), why);
  }
  void leave_room(Conn *c, bool leave) {
    if (c->room.empty()) return;
    auto it = rooms.find(c->room);
    c->room.clear();
    if (it == rooms.end()) return;
    Room &r = it->second;
    r.members.erase(c->id);
    if (r.host == c) {
      r.host = nullptr;
      if (leave) { close_room(r.code, "host ended the session"); return; }
      r.lost = now();
      for (auto &kv : r.members) ctrl(kv.second, "{\"op\":\"host_lost\"}");
    }
    if (r.members.empty() && !r.host && r.lost == 0) { rooms.erase(it); return; }
    bcast_members(r);
  }
  std::string new_code() {
    for (int i = 0; i < 1000; i++) {
      uint32_t v; BCryptGenRandom(nullptr, (PUCHAR)&v, 4, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
      std::string c = std::to_string(100000 + v % 900000);
      if (!rooms.count(c)) return c;
    }
    return "";
  }
  void on_ctrl(Conn *c, const JVal &m) {
    const std::string op = m.str("op");
    if (op == "hello") {
      std::string n;
      for (char ch : m.str("name")) if (isalnum((unsigned char)ch) || ch == ' ' || ch == '.' || ch == '-' || ch == '_') n += ch;
      if (n.size() > 24) n.resize(24);
      c->name = n.empty() ? "pilot" : n;
      c->ac = m.str("ac").substr(0, 16);
      ctrl(c, "{\"op\":\"welcome\",\"v\":1}");
    } else if (op == "ping") {
      const JVal &t = m["t"];
      char b[64]; snprintf(b, sizeof b, "%.17g", t.t == JVal::NUM ? t.n : 0.0);
      ctrl(c, std::string("{\"op\":\"pong\",\"t\":") + b + "}");
    } else if (op == "host") {
      if (!c->room.empty()) leave_room(c, true);
      auto it = rooms.find(m.str("code"));
      if (it != rooms.end() && !it->second.host && it->second.token == m.str("token")) {
        Room &r = it->second;
        r.host = c; r.lost = 0; c->room = r.code; c->id = 1; r.members[1] = c;
        ctrl(c, "{\"op\":\"room\",\"code\":\"" + r.code + "\",\"id\":1,\"role\":\"host\",\"token\":\"" + r.token + "\",\"resumed\":true}");
        for (auto &kv : r.members) if (kv.second != c) ctrl(kv.second, "{\"op\":\"host_back\"}");
        bcast_members(r);
        return;
      }
      if (rooms.size() >= 8) { ctrl(c, "{\"op\":\"error\",\"code\":\"full\",\"msg\":\"relay full\"}"); return; }
      std::string code = new_code();
      uint8_t tk[16]; BCryptGenRandom(nullptr, tk, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
      char hex[33]; for (int i = 0; i < 16; i++) snprintf(hex + 2 * i, 3, "%02x", tk[i]);
      Room &r = rooms[code];
      r.code = code; r.token = hex; r.host = c; r.ac = c->ac; r.members[1] = c;
      c->room = code; c->id = 1;
      ctrl(c, "{\"op\":\"room\",\"code\":\"" + code + "\",\"id\":1,\"role\":\"host\",\"token\":\"" + r.token + "\"}");
      bcast_members(r);
      bridge::host_logf("SC", "local relay: room %s created", code.c_str());
    } else if (op == "join") {
      if (!c->room.empty()) leave_room(c, true);
      std::string code; for (char ch : m.str("code")) if (isdigit((unsigned char)ch)) code += ch;
      auto it = rooms.find(code);
      if (it == rooms.end()) { ctrl(c, "{\"op\":\"error\",\"code\":\"no_room\",\"msg\":\"no session with that code\"}"); return; }
      Room &r = it->second;
      if (!r.ac.empty() && !c->ac.empty() && r.ac != c->ac) { ctrl(c, "{\"op\":\"error\",\"code\":\"aircraft\",\"msg\":\"session is for another aircraft\"}"); return; }
      if (r.members.size() >= 8) { ctrl(c, "{\"op\":\"error\",\"code\":\"room_full\",\"msg\":\"session full\"}"); return; }
      int id = r.next++;
      if (r.next > 60000) r.next = 2;
      r.members[id] = c; c->room = code; c->id = id;
      ctrl(c, "{\"op\":\"room\",\"code\":\"" + code + "\",\"id\":" + std::to_string(id) + ",\"role\":\"slave\",\"host_online\":" + (r.host ? "true" : "false") + "}");
      bcast_members(r);
      bridge::host_logf("SC", "local relay: member %d (%s) joined room %s", id, c->name.c_str(), code.c_str());
    } else if (op == "leave") {
      if (!c->room.empty()) leave_room(c, true);
      ctrl(c, "{\"op\":\"left\"}");
    }
  }
  void on_msg(Conn *c, const std::string &pt) {
    if (pt.empty()) return;
    if (pt[0] == 1) {
      double t = now();
      if (t - c->ctrl_t > 1) { c->ctrl_t = t; c->ctrl_n = 0; }
      if (++c->ctrl_n > 40) { c->dead = true; return; }
      JVal m;
      if (!json_parse(pt.substr(1), &m)) { c->dead = true; return; }
      on_ctrl(c, m);
    } else if (pt[0] == 2 && pt.size() >= 3 && !c->room.empty()) {
      auto it = rooms.find(c->room);
      if (it == rooms.end()) return;
      Room &r = it->second;
      int target = ((uint8_t)pt[1] << 8) | (uint8_t)pt[2];
      std::string o = pt;
      o[1] = (char)(c->id >> 8); o[2] = (char)c->id;
      if (target == 0) { if (r.host && r.host != c) send_pt(r.host, o); }
      else if (target == 0xFFFF) { for (auto &kv : r.members) if (kv.second != c) send_pt(kv.second, o); }
      else { auto m = r.members.find(target); if (m != r.members.end() && m->second != c) send_pt(m->second, o); }
    }
  }
  void on_data(Conn *c) {
    if (c->stage == 0) {
      if (c->in.size() < 54) return;
      const uint8_t *b = (const uint8_t *)c->in.data();
      uint8_t want[32];
      hmac(K, {{"C", 1}, {c->sn, 16}, {b + 6, 16}}, want);
      if (memcmp(b, "T154C1", 6) || memcmp(want, b + 22, 32)) { bridge::host_log("SC", "local relay: a client failed the handshake"); c->dead = true; return; }
      uint8_t sp[32], kc[32], ks[32];
      hmac(K, {{"S", 1}, {c->sn, 16}, {b + 6, 16}}, sp);
      hmac(K, {{"kc", 2}, {c->sn, 16}, {b + 6, 16}}, kc);
      hmac(K, {{"ks", 2}, {c->sn, 16}, {b + 6, 16}}, ks);
      c->rx.init(kc); c->tx.init(ks);
      SecureZeroMemory(kc, 32); SecureZeroMemory(ks, 32);
      c->out.append((const char *)sp, 32);
      c->in.erase(0, 54);
      c->stage = 1;
    }
    while (c->stage == 1 && c->in.size() >= 4 && !c->dead) {
      const uint8_t *b = (const uint8_t *)c->in.data();
      uint32_t n = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
      if (n < 17 || n > (2u << 20) + 16) { c->dead = true; return; }
      if (c->in.size() < 4 + n) break;
      std::string pt;
      if (!c->rx.dec(b + 4, n, pt)) { c->dead = true; return; }
      c->in.erase(0, 4 + n);
      c->last = now();
      on_msg(c, pt);
    }
  }
  void drop(Conn *c) {
    if (!c->room.empty()) leave_room(c, false);
    closesocket(c->s); c->s = INVALID_SOCKET;
    c->rx.done(); c->tx.done();
  }
  void loop() {
    std::vector<char> buf(1 << 16);
    while (run) {
      fd_set r, w; FD_ZERO(&r); FD_ZERO(&w);
      FD_SET(ls, &r);
      for (auto &c : conns) { FD_SET(c->s, &r); if (!c->out.empty()) FD_SET(c->s, &w); }
      timeval tv{0, 100000};
      int k = select(0, &r, &w, nullptr, &tv);
      if (!run) break;
      double t = now();
      if (k > 0 && FD_ISSET(ls, &r)) {
        SOCKET s = accept(ls, nullptr, nullptr);
        if (s != INVALID_SOCKET) {
          if (conns.size() >= 16) closesocket(s);
          else {
            u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
            BOOL nd = TRUE; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&nd, sizeof nd);
            auto c = std::make_unique<Conn>();
            c->s = s; c->t0 = c->last = t;
            BCryptGenRandom(nullptr, c->sn, 16, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
            c->out.assign("T154R1", 6); c->out.append((const char *)c->sn, 16);
            conns.push_back(std::move(c));
          }
        }
      }
      for (auto &cp : conns) {
        Conn *c = cp.get();
        if (k > 0 && FD_ISSET(c->s, &r)) {
          int n = recv(c->s, buf.data(), (int)buf.size(), 0);
          if (n <= 0) { if (n == 0 || WSAGetLastError() != WSAEWOULDBLOCK) c->dead = true; }
          else { c->in.append(buf.data(), n); if (c->in.size() > (3u << 20)) c->dead = true; else on_data(c); }
        }
        if (!c->dead && k > 0 && FD_ISSET(c->s, &w) && !c->out.empty()) {
          int n = send(c->s, c->out.data(), (int)std::min<size_t>(c->out.size(), 1 << 20), 0);
          if (n > 0) c->out.erase(0, n); else if (WSAGetLastError() != WSAEWOULDBLOCK) c->dead = true;
        }
        if (c->stage == 0 && t - c->t0 > 10) c->dead = true;
        if (c->stage == 1 && t - c->last > 45) c->dead = true;
      }
      for (size_t i = 0; i < conns.size();) {
        if (conns[i]->dead) { drop(conns[i].get()); conns.erase(conns.begin() + i); } else i++;
      }
      for (auto it = rooms.begin(); it != rooms.end();) {
        auto nx = std::next(it);
        if (!it->second.host && it->second.lost > 0 && t - it->second.lost > 180) close_room(it->first, "host did not come back");
        it = nx;
      }
      nconn = (int)conns.size();
    }
    for (auto &c : conns) drop(c.get());
    conns.clear(); rooms.clear(); nconn = 0;
  }
};
Relay::Relay() : m(new Impl) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); }
Relay::~Relay() { stop(); delete m; }
bool Relay::start(int port, const std::string &pw, std::string *why) {
  stop();
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) { *why = "no socket"; return false; }
  BOOL ex = TRUE; setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&ex, sizeof ex);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = INADDR_ANY;
  if (bind(s, (sockaddr *)&a, sizeof a) != 0 || listen(s, 16) != 0) { closesocket(s); *why = "port " + std::to_string(port) + " is in use or blocked"; return false; }
  u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
  if (!pbkdf2(pw, m->K)) { closesocket(s); *why = "key derivation failed"; return false; }
  m->ls = s; m->port = port; m->run = true;
  m->th = std::thread([this] { m->loop(); });
  bridge::host_logf("SC", "local relay: listening on port %d", port);
  return true;
}
void Relay::stop() {
  if (!m->run && !m->th.joinable()) return;
  m->run = false;
  if (m->th.joinable()) m->th.join();
  if (m->ls != INVALID_SOCKET) closesocket(m->ls);
  m->ls = INVALID_SOCKET; m->port = 0;
  SecureZeroMemory(m->K, 32);
  bridge::host_log("SC", "local relay: stopped");
}
bool Relay::running() const { return m->run; }
int Relay::port() const { return m->port; }
int Relay::connections() const { return m->nconn; }
std::string local_ipv4() {
  char name[256] = {0};
  if (gethostname(name, sizeof name) != 0) return "";
  addrinfo hints{}, *res = nullptr;
  hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(name, nullptr, &hints, &res) != 0 || !res) return "";
  std::string best;
  for (addrinfo *p = res; p; p = p->ai_next) {
    const uint8_t *b = (const uint8_t *)&((sockaddr_in *)p->ai_addr)->sin_addr;
    if (b[0] == 127 || (b[0] == 169 && b[1] == 254)) continue;
    char s[32]; snprintf(s, sizeof s, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    bool priv = b[0] == 10 || (b[0] == 192 && b[1] == 168) || (b[0] == 172 && b[1] >= 16 && b[1] < 32);
    if (best.empty() || priv) { best = s; if (priv) break; }
  }
  freeaddrinfo(res);
  return best;
}

// ---- JSON -------------------------------------------------------------------------------------------------------------
const JVal &JVal::operator[](const char *k) const {
  static const JVal none;
  if (t == OBJ) for (auto &p : o) if (p.first == k) return p.second;
  return none;
}
namespace {
struct JP {
  const char *p, *e;
  void ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
  bool str(std::string &o) {
    if (p >= e || *p != '"') return false;
    p++;
    while (p < e && *p != '"') {
      if (*p == '\\' && p + 1 < e) {
        p++;
        char c = *p++;
        if (c == 'n') o += '\n'; else if (c == 't') o += '\t'; else if (c == 'u' && p + 4 <= e) { int v = (int)strtol(std::string(p, 4).c_str(), nullptr, 16); p += 4; o += v < 128 ? (char)v : '?'; }
        else o += c;
      } else o += *p++;
    }
    if (p >= e) return false;
    p++;
    return true;
  }
  bool val(JVal &v, int depth) {
    if (depth > 8) return false;
    ws();
    if (p >= e) return false;
    if (*p == '{') {
      v.t = JVal::OBJ; p++; ws();
      if (p < e && *p == '}') { p++; return true; }
      for (;;) {
        ws(); std::string k;
        if (!str(k)) return false;
        ws(); if (p >= e || *p != ':') return false; p++;
        JVal c; if (!val(c, depth + 1)) return false;
        v.o.emplace_back(k, std::move(c));
        ws(); if (p < e && *p == ',') { p++; continue; }
        if (p < e && *p == '}') { p++; return true; }
        return false;
      }
    }
    if (*p == '[') {
      v.t = JVal::ARR; p++; ws();
      if (p < e && *p == ']') { p++; return true; }
      for (;;) {
        JVal c; if (!val(c, depth + 1)) return false;
        v.a.push_back(std::move(c));
        ws(); if (p < e && *p == ',') { p++; continue; }
        if (p < e && *p == ']') { p++; return true; }
        return false;
      }
    }
    if (*p == '"') { v.t = JVal::STR; return str(v.s); }
    if (!strncmp(p, "true", 4)) { v.t = JVal::BOOL; v.b = true; p += 4; return true; }
    if (!strncmp(p, "false", 5)) { v.t = JVal::BOOL; v.b = false; p += 5; return true; }
    if (!strncmp(p, "null", 4)) { v.t = JVal::NUL; p += 4; return true; }
    char *q = nullptr;
    v.n = strtod(p, &q);
    if (q == p) return false;
    v.t = JVal::NUM; p = q;
    return true;
  }
};
}  // namespace
bool json_parse(const std::string &s, JVal *out) { JP j{s.data(), s.data() + s.size()}; *out = JVal(); return j.val(*out, 0); }
std::string json_str(const std::string &s) {
  std::string o = "\"";
  for (char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((unsigned char)c < 32) o += ' '; else o += c; }
  return o + "\"";
}

}  // namespace share
}  // namespace t154
