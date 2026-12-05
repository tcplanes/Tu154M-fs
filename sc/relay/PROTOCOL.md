# Tu-154M shared cockpit relay (v1)

`relay.js` is a small, dependency-free node (>= 16) TCP relay for the MSFS 2024 Tu-154M shared cockpit
(`Tu154M_Systems.exe`, `native/bridge/share_*.cpp`). It authenticates, encrypts, keeps rooms and forwards payloads it
never interprets. `client.js` is the same protocol in node: monitor a session outside the sim, or run the self-test.

## Security
- **Password authentication.** K = PBKDF2-HMAC-SHA256(password, `"T154M-SC-relay-v1"`, 100000 iterations, 32 bytes).
  The password itself never travels.
- **Handshake with proof in both directions.** The server sends `"T154R1"` and a server nonce sn (16 bytes). The client
  replies with `"T154C1"`, a client nonce cn (16 bytes) and HMAC(K, `"C"`|sn|cn). The server answers with
  HMAC(K, `"S"`|sn|cn), so the client also checks that the server knows the password.
- **Frames.** Each frame is a u32 big-endian length followed by AES-256-GCM ciphertext and its 16-byte tag. Keys:
  client to server = HMAC(K, `"kc"`|sn|cn), server to client = HMAC(K, `"ks"`|sn|cn). The nonce is 4 zero bytes plus a
  u64 big-endian frame counter, kept separately for each direction.
- **Limits:**
  - 40 connections per IP per minute
  - 6 authentication failures in 10 minutes ban the IP for 30 minutes (each failure also costs 1.5 s)
  - 4 MB/s per connection (burst 12 MB); data over budget is dropped
  - 40 control messages per second
  - 120 connections, 12 per IP, 60 rooms, 8 crew per room
  - handshake must finish in 10 s; idle connections close after 45 s
- **Logs** never contain a payload or the password. IP addresses are logged only on authentication failures and bans.

## Messages (plaintext inside a frame: first byte = type)
- **Type 1 (JSON control).** Client to relay: `hello {name, ac}`, `host {code?, token?}` (to resume a room after a
  reconnect), `join {code}`, `leave`, `ping {t}`. Relay to client: `welcome`, `room {code, id, role, token?, resumed?}`,
  `members {list:[{id,name,role}]}`, `host_lost`, `host_back`, `closed {why}`, `error {code,msg}`, `pong {t}`.
- **Type 2 (data).** Client to relay: u16 target (0 = host, 0xFFFF = everyone else, otherwise a crew id), then the
  payload. Relay to client: u16 sender id, then the payload. The host is always id 1. A room keeps its code for
  180 s while the host is away.
- **Payloads** (exe to exe) are described in `native/status/SHARE.md`.

## Deploy on a Linux server (no root needed)
```
mkdir -p ~/tu154sc/msfs && cd ~/tu154sc/msfs      # copy relay.js client.js *.sh relay.cfg.example here
cp relay.cfg.example relay.cfg && chmod 600 relay.cfg   # port; password = the public key from the example
./start.sh                                          # nohup node relay.js >> relay.log
crontab -e   ->  @reboot $HOME/tu154sc/msfs/watchdog.sh   and   */5 * * * * $HOME/tu154sc/msfs/watchdog.sh
```
`status.sh` / `stop.sh` control it. Pilots enter only host and port (toolbar menu, Shared > Server). The password is the
public key built into Tu154M_Systems.exe (kOpenRelayKey): it keeps random traffic out, while sessions are protected by
their 6-digit codes.

## Test
`node client.js selftest`: handshake, room create / join, forwarding both ways, a 300 KB frame, host reconnect, wrong
password rejected, unknown code rejected, room closed by the host. `node client.js monitor CODE`: watch a session
(crew, traffic per message kind).
