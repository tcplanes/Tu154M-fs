// Tu-154M shared cockpit - relay client of Tu154M_Systems.exe (protocol: sc/relay/PROTOCOL.md, server sc/relay/relay.js).
// Password-derived key (PBKDF2-HMAC-SHA256), mutual HMAC proof, AES-256-GCM frames (Windows CNG / bcrypt).
// One background thread connects (and reconnects), reads and writes; the main thread exchanges messages through queues.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace t154 {
namespace share {

struct NetMsg {
  int type;                    // 1 = JSON control (text in body), 2 = data (from = sender id), 100 = connected, 101 = disconnected
  int from = 0;
  std::string body;            // JSON text / opaque payload / reason
};

class Net {
 public:
  Net();
  ~Net();
  // host / port / password are copied; the password is turned into the key at once and not kept
  void start(const std::string &host, int port, const std::string &password, const std::string &name);
  void stop();
  bool up() const;                                     // authenticated and connected
  void ctrl(const std::string &json);                  // JSON control message
  void data(int target, const uint8_t *p, size_t n);   // 0 = host, 0xFFFF = everyone else, else member id
  bool poll(NetMsg *out);                              // next received message / event (main thread)
  long long tx_bytes() const;
  long long rx_bytes() const;
  size_t queued() const;                               // bytes waiting to be sent
 private:
  struct Impl;
  Impl *m;
};

// 05/12 user: "locally hosted mode - the host HOSTS the server": the relay protocol of sc/relay/relay.js inside the exe
// (same handshake, keys, frames, control messages and rooms). One background thread, non-blocking sockets.
class Relay {
 public:
  Relay();
  ~Relay();
  bool start(int port, const std::string &password, std::string *why);   // listens on all interfaces
  void stop();
  bool running() const;
  int port() const;
  int connections() const;
 private:
  struct Impl;
  Impl *m;
};
std::string local_ipv4();   // this PC's LAN address (first non-loopback IPv4), "" if none

// crypto self-test against fixed vectors (used by the offline test); returns false on mismatch
bool crypto_selftest(std::string *why);

// minimal JSON (flat objects, arrays of flat objects, strings, numbers, booleans) for the control messages
struct JVal {
  enum T { NUL, NUM, STR, BOOL, ARR, OBJ } t = NUL;
  double n = 0;
  bool b = false;
  std::string s;
  std::vector<JVal> a;
  std::vector<std::pair<std::string, JVal>> o;
  const JVal &operator[](const char *k) const;
  std::string str(const char *k) const { const JVal &v = (*this)[k]; return v.t == STR ? v.s : v.t == NUM ? std::to_string((long long)v.n) : ""; }
  double num(const char *k, double d = 0) const { const JVal &v = (*this)[k]; return v.t == NUM ? v.n : v.t == BOOL ? (v.b ? 1 : 0) : d; }
};
bool json_parse(const std::string &s, JVal *out);
std::string json_str(const std::string &s);           // quoted + escaped

}  // namespace share
}  // namespace t154
