#!/usr/bin/env node
// Tu-154M (MSFS 2024) shared cockpit relay - "T154 relay v1".
//
// A small, dependency-free node (>= 16) TCP relay between one HOST (authoritative: runs the aircraft systems) and its
// SLAVES (send cockpit inputs, adopt the host's state). The relay never interprets aircraft data: it authenticates,
// encrypts, keeps rooms and forwards opaque payloads.
//
// Security
//  - Password authentication: K = PBKDF2-HMAC-SHA256(password, "T154M-SC-relay-v1", 100000, 32). The password itself
//    never travels. Mutual proof: server nonce sn (16), client nonce cn (16), client proof HMAC(K,"C"|sn|cn),
//    server proof HMAC(K,"S"|sn|cn) (a client never talks to a server that does not know the password).
//  - Every frame after the handshake is AES-256-GCM with per-direction keys kc = HMAC(K,"kc"|sn|cn) (client->server),
//    ks = HMAC(K,"ks"|sn|cn) (server->client); 96-bit nonce = 4 zero bytes + u64 big-endian frame counter.
//  - Rate limits: connections per IP / minute, auth failures -> temporary ban, per-connection byte budget,
//    control messages per second, max connections / rooms / members, handshake + idle timeouts.
//
// Wire (see sc/relay/PROTOCOL.md): TCP. S->C "T154R1" + sn. C->S "T154C1" + cn + proof. S->C proof (32).
// Then frames: u32 BE length (ciphertext + 16-byte tag), ciphertext. Plaintext: u8 type + body.
//   type 1 = JSON control (both directions)
//   type 2 = data. client->relay: u16 BE target (0 = host, 0xFFFF = everyone else, else member id) + payload.
//                  relay->client: u16 BE sender id + payload.
//
// Config: relay.cfg next to this file (key = value): port, password, bind (default 0.0.0.0). NEVER commit it.
// Run: node relay.js [--cfg path]   (start.sh / watchdog.sh keep it alive)
'use strict';
const net = require('net');
const crypto = require('crypto');
const fs = require('fs');
const path = require('path');

const VERSION = 1;
const SALT = 'T154M-SC-relay-v1';
const ITER = 100000;
const MAX_FRAME = 2 << 20;            // 2 MB plaintext limit
const HS_TIMEOUT = 10000;             // ms to finish the handshake
const IDLE_TIMEOUT = 45000;           // ms without any frame (clients ping every 5 s)
const HOST_GRACE = 180000;            // ms a room waits for its host to reconnect
const MAX_CONN = 120, MAX_CONN_IP = 12, MAX_ROOMS = 60, MAX_MEMBERS = 8;
const CONN_PER_MIN_IP = 40;
const FAIL_MAX = 6, FAIL_WINDOW = 10 * 60000, BAN_MS = 30 * 60000;
const BYTES_PER_S = 4 << 20, BYTES_BURST = 12 << 20;   // per connection (screens + state at 30 Hz fit easily)
const CTRL_PER_S = 40;

// ---- config ------------------------------------------------------------------------------------------------------
function argVal(n) { const i = process.argv.indexOf(n); return i > 0 ? process.argv[i + 1] : undefined; }
const cfgPath = argVal('--cfg') || path.join(__dirname, 'relay.cfg');
const cfg = {};
for (const l of fs.readFileSync(cfgPath, 'utf8').split(/\r?\n/)) {
  const m = /^\s*([a-z_]+)\s*=\s*(.*?)\s*$/i.exec(l);
  if (m && !l.trim().startsWith('#')) cfg[m[1].toLowerCase()] = m[2];
}
if (!cfg.password || cfg.password.length < 16) { console.error('relay.cfg: password missing or shorter than 16 characters'); process.exit(2); }
const PORT = parseInt(cfg.port || '0', 10);
if (!(PORT > 0 && PORT < 65536)) { console.error('relay.cfg: bad port'); process.exit(2); }
const K = crypto.pbkdf2Sync(cfg.password, SALT, ITER, 32, 'sha256');
delete cfg.password;

const hmac = (key, ...parts) => { const h = crypto.createHmac('sha256', key); for (const p of parts) h.update(p); return h.digest(); };
const ts = () => new Date().toISOString().replace('T', ' ').slice(0, 19);
const log = (...a) => console.log(ts(), ...a);   // no payloads, no passwords, IPs only for abuse lines

// ---- abuse bookkeeping -------------------------------------------------------------------------------------------
const ipConn = new Map();    // ip -> [timestamps]
const ipFail = new Map();    // ip -> [timestamps]
const ipBan = new Map();     // ip -> until
const ipLive = new Map();    // ip -> open count
function banned(ip) { const u = ipBan.get(ip); if (u && u > Date.now()) return true; if (u) ipBan.delete(ip); return false; }
function noteFail(ip) {
  const now = Date.now();
  const a = (ipFail.get(ip) || []).filter(t => now - t < FAIL_WINDOW);
  a.push(now); ipFail.set(ip, a);
  if (a.length >= FAIL_MAX) { ipBan.set(ip, now + BAN_MS); ipFail.delete(ip); log('ban', ip, 'after', a.length, 'auth failures'); }
}
setInterval(() => {   // housekeeping
  const now = Date.now();
  for (const [ip, a] of ipConn) { const b = a.filter(t => now - t < 60000); if (b.length) ipConn.set(ip, b); else ipConn.delete(ip); }
  for (const [ip, a] of ipFail) { const b = a.filter(t => now - t < FAIL_WINDOW); if (b.length) ipFail.set(ip, b); else ipFail.delete(ip); }
  for (const [ip, u] of ipBan) if (u <= now) ipBan.delete(ip);
  for (const r of rooms.values()) if (!r.host && r.hostLostAt && now - r.hostLostAt > HOST_GRACE) closeRoom(r, 'host did not come back');
}, 10000).unref();

// ---- rooms -------------------------------------------------------------------------------------------------------
const rooms = new Map();     // code -> {code, token, host: Conn|null, members: Map(id -> Conn), next, hostLostAt}
let conns = 0;
function newCode() {
  for (let i = 0; i < 1000; i++) { const c = String(crypto.randomInt(100000, 1000000)); if (!rooms.has(c)) return c; }
  return null;
}
function memberList(r) {
  const l = [];
  for (const [id, c] of r.members) l.push({ id, name: c.name, role: c === r.host ? 'host' : 'slave' });
  return l;
}
function broadcastMembers(r) { const m = { op: 'members', code: r.code, list: memberList(r), host_online: !!r.host }; for (const c of r.members.values()) c.ctrl(m); }
function closeRoom(r, why) {
  for (const c of r.members.values()) { c.ctrl({ op: 'closed', why }); c.room = null; c.id = 0; }
  rooms.delete(r.code);
  log('room', r.code, 'closed:', why);
}
function leaveRoom(c, why) {
  const r = c.room;
  if (!r) return;
  r.members.delete(c.id);
  c.room = null;
  if (r.host === c) {
    r.host = null;
    if (why === 'leave') { closeRoom(r, 'host ended the session'); return; }
    r.hostLostAt = Date.now();
    for (const m of r.members.values()) m.ctrl({ op: 'host_lost' });
    log('room', r.code, 'host lost (', why, '), waiting', HOST_GRACE / 1000, 's');
  }
  if (r.members.size === 0 && !r.host && !r.hostLostAt) { rooms.delete(r.code); return; }
  broadcastMembers(r);
}

// ---- connection --------------------------------------------------------------------------------------------------
class Conn {
  constructor(sock) {
    this.sock = sock;
    this.ip = (sock.remoteAddress || '?').replace(/^::ffff:/, '');
    this.buf = Buffer.alloc(0);
    this.stage = 0;              // 0 waiting client hello, 1 authenticated
    this.sn = crypto.randomBytes(16);
    this.rxN = 0n; this.txN = 0n;
    this.room = null; this.id = 0; this.name = '?';
    this.tokens = BYTES_BURST; this.tokT = Date.now();
    this.ctrlN = 0; this.ctrlT = Date.now();
    this.last = Date.now();
    this.dropped = 0;
    sock.setNoDelay(true);
    sock.write(Buffer.concat([Buffer.from('T154R1'), this.sn]));
    this.hsTimer = setTimeout(() => { if (this.stage === 0) this.kill('handshake timeout'); }, HS_TIMEOUT);
    sock.on('data', d => this.onData(d));
    sock.on('error', () => {});
    sock.on('close', () => this.onClose());
  }
  kill(why) { if (this.dead) return; this.dead = true; this.why = why; this.sock.destroy(); }
  onClose() {
    clearTimeout(this.hsTimer);
    conns--;
    ipLive.set(this.ip, Math.max(0, (ipLive.get(this.ip) || 1) - 1));
    if (this.room) leaveRoom(this, this.why || 'disconnect');
  }
  onData(d) {
    this.buf = this.buf.length ? Buffer.concat([this.buf, d]) : d;
    if (this.buf.length > MAX_FRAME + 64 + 4) { this.kill('oversized'); return; }
    if (this.stage === 0) {
      if (this.buf.length < 6 + 16 + 32) return;
      const magic = this.buf.subarray(0, 6).toString('latin1');
      const cn = this.buf.subarray(6, 22), proof = this.buf.subarray(22, 54);
      this.buf = this.buf.subarray(54);
      if (magic !== 'T154C1') { noteFail(this.ip); this.kill('bad magic'); return; }
      const want = hmac(K, 'C', this.sn, cn);
      if (!crypto.timingSafeEqual(want, proof)) {
        noteFail(this.ip);
        log('auth failed from', this.ip);
        setTimeout(() => this.kill('auth'), 1500);   // slow down guessing
        this.stage = -1;
        return;
      }
      this.kc = hmac(K, 'kc', this.sn, cn);
      this.ks = hmac(K, 'ks', this.sn, cn);
      this.sock.write(hmac(K, 'S', this.sn, cn));
      this.stage = 1;
      clearTimeout(this.hsTimer);
    }
    if (this.stage !== 1) { this.buf = Buffer.alloc(0); return; }
    while (this.buf.length >= 4) {
      const n = this.buf.readUInt32BE(0);
      if (n < 17 || n > MAX_FRAME + 16) { this.kill('bad frame length'); return; }
      if (this.buf.length < 4 + n) break;
      const ct = this.buf.subarray(4, 4 + n);
      this.buf = this.buf.subarray(4 + n);
      let pt;
      try {
        const iv = Buffer.alloc(12); iv.writeBigUInt64BE(this.rxN, 4); this.rxN++;
        const dc = crypto.createDecipheriv('aes-256-gcm', this.kc, iv);
        dc.setAuthTag(ct.subarray(n - 16));
        pt = Buffer.concat([dc.update(ct.subarray(0, n - 16)), dc.final()]);
      } catch (e) { this.kill('decrypt failed'); return; }
      this.last = Date.now();
      this.onMsg(pt, n + 4);
      if (this.dead) return;
    }
  }
  sendRaw(pt) {
    if (this.dead || this.stage !== 1) return;
    const iv = Buffer.alloc(12); iv.writeBigUInt64BE(this.txN, 4); this.txN++;
    const c = crypto.createCipheriv('aes-256-gcm', this.ks, iv);
    const ct = Buffer.concat([c.update(pt), c.final(), c.getAuthTag()]);
    const h = Buffer.alloc(4); h.writeUInt32BE(ct.length, 0);
    this.sock.write(Buffer.concat([h, ct]));
  }
  ctrl(obj) { this.sendRaw(Buffer.concat([Buffer.from([1]), Buffer.from(JSON.stringify(obj))])); }
  budget(n) {
    const now = Date.now();
    this.tokens = Math.min(BYTES_BURST, this.tokens + (now - this.tokT) * BYTES_PER_S / 1000); this.tokT = now;
    if (this.tokens < n) return false;
    this.tokens -= n; return true;
  }
  onMsg(pt, wire) {
    if (pt.length < 1) return;
    const type = pt[0];
    if (type === 1) {
      const now = Date.now();
      if (now - this.ctrlT > 1000) { this.ctrlT = now; this.ctrlN = 0; }
      if (++this.ctrlN > CTRL_PER_S) { this.kill('control flood'); return; }
      let m;
      try { m = JSON.parse(pt.subarray(1).toString('utf8')); } catch (e) { this.kill('bad json'); return; }
      this.onCtrl(m || {});
      return;
    }
    if (type === 2) {
      if (!this.room || pt.length < 3) return;
      if (!this.budget(wire)) { if (this.dropped++ % 200 === 0) log('room', this.room.code, 'member', this.id, 'over byte budget - dropping data'); return; }
      const target = pt.readUInt16BE(1);
      const out = Buffer.allocUnsafe(pt.length); out[0] = 2; out.writeUInt16BE(this.id, 1); pt.copy(out, 3, 3);
      const r = this.room;
      if (target === 0) { if (r.host && r.host !== this) r.host.sendRaw(out); }
      else if (target === 0xFFFF) { for (const c of r.members.values()) if (c !== this) c.sendRaw(out); }
      else { const c = r.members.get(target); if (c && c !== this) c.sendRaw(out); }
    }
  }
  onCtrl(m) {
    switch (m.op) {
      case 'hello':
        this.name = String(m.name || 'pilot').replace(/[^\w .\-]/g, '').slice(0, 24) || 'pilot';
        this.ac = String(m.ac || '').slice(0, 16);
        this.ctrl({ op: 'welcome', v: VERSION });
        return;
      case 'ping': this.ctrl({ op: 'pong', t: m.t }); return;
      case 'host': {
        if (this.room) leaveRoom(this, 'leave');
        let r = m.code ? rooms.get(String(m.code)) : null;
        if (r && r.token === m.token && !r.host) {           // host reconnect: same room, same id 1
          r.host = this; r.hostLostAt = 0; this.room = r; this.id = 1; r.members.set(1, this);
          this.ctrl({ op: 'room', code: r.code, id: 1, role: 'host', token: r.token, resumed: true });
          for (const c of r.members.values()) if (c !== this) c.ctrl({ op: 'host_back' });
          broadcastMembers(r);
          log('room', r.code, 'host back');
          return;
        }
        if (rooms.size >= MAX_ROOMS) { this.ctrl({ op: 'error', code: 'full', msg: 'relay full' }); return; }
        const code = newCode();
        if (!code) { this.ctrl({ op: 'error', code: 'full', msg: 'no free code' }); return; }
        r = { code, token: crypto.randomBytes(16).toString('hex'), host: this, members: new Map([[1, this]]), next: 2, hostLostAt: 0, ac: this.ac };
        rooms.set(code, r); this.room = r; this.id = 1;
        this.ctrl({ op: 'room', code, id: 1, role: 'host', token: r.token });
        broadcastMembers(r);
        log('room', code, 'created');
        return;
      }
      case 'join': {
        if (this.room) leaveRoom(this, 'leave');
        const r = rooms.get(String(m.code || '').replace(/\D/g, ''));
        if (!r) { this.ctrl({ op: 'error', code: 'no_room', msg: 'no session with that code' }); return; }
        if (r.ac && this.ac && r.ac !== this.ac) { this.ctrl({ op: 'error', code: 'aircraft', msg: 'session is for another aircraft' }); return; }
        if (r.members.size >= MAX_MEMBERS) { this.ctrl({ op: 'error', code: 'room_full', msg: 'session full' }); return; }
        const id = r.next++;
        if (r.next > 60000) r.next = 2;
        r.members.set(id, this); this.room = r; this.id = id;
        this.ctrl({ op: 'room', code: r.code, id, role: 'slave', host_online: !!r.host });
        broadcastMembers(r);
        log('room', r.code, 'member', id, 'joined');
        return;
      }
      case 'leave': if (this.room) leaveRoom(this, 'leave'); this.ctrl({ op: 'left' }); return;
      default: return;
    }
  }
}

const srv = net.createServer(sock => {
  const ip = (sock.remoteAddress || '?').replace(/^::ffff:/, '');
  const now = Date.now();
  const a = (ipConn.get(ip) || []).filter(t => now - t < 60000);
  a.push(now); ipConn.set(ip, a);
  if (banned(ip) || a.length > CONN_PER_MIN_IP || conns >= MAX_CONN || (ipLive.get(ip) || 0) >= MAX_CONN_IP) { sock.destroy(); return; }
  conns++;
  ipLive.set(ip, (ipLive.get(ip) || 0) + 1);
  const c = new Conn(sock);
  c.idle = setInterval(() => { if (Date.now() - c.last > IDLE_TIMEOUT) c.kill('idle'); }, 5000);
  sock.on('close', () => clearInterval(c.idle));
});
srv.on('error', e => { log('server error', e.code || e.message); process.exit(1); });
srv.listen(PORT, cfg.bind || '0.0.0.0', () => log(`T154 relay v${VERSION} listening on port ${PORT}`));
process.on('SIGTERM', () => { log('SIGTERM - exit'); process.exit(0); });
setInterval(() => log(`alive: ${conns} connections, ${rooms.size} rooms`), 3600000).unref();
