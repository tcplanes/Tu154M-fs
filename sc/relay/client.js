#!/usr/bin/env node
// Tu-154M shared cockpit relay - node client (library + CLI). Same handshake / framing as relay.js and the exe
// (native/bridge/share_net.cpp). Used for monitoring a session outside the sim and for relay tests.
//
//   node client.js [--cfg sc_server.cfg] monitor CODE     join CODE as an observer: members, host traffic per message kind
//   node client.js [--cfg ...] host                       create a session, print the code, echo statistics
//   node client.js [--cfg ...] selftest                   handshake + host/join/forward round trip + wrong password check
// Config (key = value): host, port [, password - default: the public relay key]. Pass it with --cfg FILE.
'use strict';
const net = require('net');
const crypto = require('crypto');
const fs = require('fs');
const path = require('path');
const { EventEmitter } = require('events');

const SALT = 'T154M-SC-relay-v1', ITER = 100000;
const hmac = (key, ...parts) => { const h = crypto.createHmac('sha256', key); for (const p of parts) h.update(p); return h.digest(); };

function readCfg(p) {
  const cfg = {};
  for (const l of fs.readFileSync(p, 'utf8').split(/\r?\n/)) {
    const m = /^\s*([a-z_]+)\s*=\s*(.*?)\s*$/i.exec(l);
    if (m && !l.trim().startsWith('#')) cfg[m[1].toLowerCase()] = m[2];
  }
  return cfg;
}
const keyCache = new Map();
function deriveKey(pw) { if (!keyCache.has(pw)) keyCache.set(pw, crypto.pbkdf2Sync(pw, SALT, ITER, 32, 'sha256')); return keyCache.get(pw); }

class RelayClient extends EventEmitter {
  constructor(opts) { super(); this.o = opts; this.K = deriveKey(opts.password); this.rxN = 0n; this.txN = 0n; this.buf = Buffer.alloc(0); this.stage = 0; }
  connect() {
    return new Promise((res, rej) => {
      const s = this.sock = net.connect(this.o.port, this.o.host);
      s.setNoDelay(true);
      const fail = e => { if (this.stage < 2) rej(e); this.emit('close', e); };
      s.on('error', fail);
      s.on('close', () => fail(new Error('closed')));
      s.on('data', d => {
        this.buf = Buffer.concat([this.buf, d]);
        if (this.stage === 0 && this.buf.length >= 22) {
          if (this.buf.subarray(0, 6).toString('latin1') !== 'T154R1') { s.destroy(); return rej(new Error('not a T154 relay')); }
          this.sn = Buffer.from(this.buf.subarray(6, 22)); this.buf = this.buf.subarray(22);
          this.cn = crypto.randomBytes(16);
          s.write(Buffer.concat([Buffer.from('T154C1'), this.cn, hmac(this.K, 'C', this.sn, this.cn)]));
          this.stage = 1;
        }
        if (this.stage === 1 && this.buf.length >= 32) {
          const p = this.buf.subarray(0, 32); this.buf = this.buf.subarray(32);
          if (!crypto.timingSafeEqual(p, hmac(this.K, 'S', this.sn, this.cn))) { s.destroy(); return rej(new Error('server proof mismatch')); }
          this.kc = hmac(this.K, 'kc', this.sn, this.cn); this.ks = hmac(this.K, 'ks', this.sn, this.cn);
          this.stage = 2;
          this.ctrl({ op: 'hello', v: 1, name: this.o.name || 'monitor', ac: 'T154M' });
          this.ping = setInterval(() => this.ctrl({ op: 'ping', t: Date.now() }), 5000);
          s.on('close', () => clearInterval(this.ping));
          res(this);
        }
        while (this.stage === 2 && this.buf.length >= 4) {
          const n = this.buf.readUInt32BE(0);
          if (this.buf.length < 4 + n) break;
          const ct = this.buf.subarray(4, 4 + n); this.buf = this.buf.subarray(4 + n);
          const iv = Buffer.alloc(12); iv.writeBigUInt64BE(this.rxN++, 4);
          const dc = crypto.createDecipheriv('aes-256-gcm', this.ks, iv); dc.setAuthTag(ct.subarray(n - 16));
          const pt = Buffer.concat([dc.update(ct.subarray(0, n - 16)), dc.final()]);
          if (pt[0] === 1) this.emit('ctrl', JSON.parse(pt.subarray(1).toString('utf8')));
          else if (pt[0] === 2) this.emit('data', pt.readUInt16BE(1), pt.subarray(3));
        }
      });
    });
  }
  sendRaw(pt) {
    const iv = Buffer.alloc(12); iv.writeBigUInt64BE(this.txN++, 4);
    const c = crypto.createCipheriv('aes-256-gcm', this.kc, iv);
    const ct = Buffer.concat([c.update(pt), c.final(), c.getAuthTag()]);
    const h = Buffer.alloc(4); h.writeUInt32BE(ct.length, 0);
    this.sock.write(Buffer.concat([h, ct]));
  }
  ctrl(o) { this.sendRaw(Buffer.concat([Buffer.from([1]), Buffer.from(JSON.stringify(o))])); }
  data(target, payload) { const h = Buffer.alloc(3); h[0] = 2; h.writeUInt16BE(target, 1); this.sendRaw(Buffer.concat([h, payload])); }
  next(op, ms = 8000) {
    return new Promise((res, rej) => {
      const t = setTimeout(() => { this.off('ctrl', f); rej(new Error('timeout waiting for ' + op)); }, ms);
      const f = m => { if (m.op === op || m.op === 'error') { clearTimeout(t); this.off('ctrl', f); m.op === 'error' && op !== 'error' ? rej(new Error(m.msg)) : res(m); } };
      this.on('ctrl', f);
    });
  }
  close() { try { this.sock.destroy(); } catch (e) { } }
}
module.exports = { RelayClient, readCfg };

// ---- CLI ---------------------------------------------------------------------------------------------------------
if (require.main === module) {
  const args = process.argv.slice(2);
  let cfgPath = path.join(process.env.LOCALAPPDATA || '.', 'Tu154M_Systems', 'work', 'sc_server.cfg');
  const ci = args.indexOf('--cfg'); if (ci >= 0) { cfgPath = args[ci + 1]; args.splice(ci, 2); }
  const cfg = readCfg(cfgPath);
  const opts = { host: cfg.host, port: parseInt(cfg.port, 10), password: cfg.password || 'tu154m-fs-open-relay-v1', name: cfg.name || 'monitor' };
  const cmd = args[0] || 'selftest';
  const KIND = { 0x53: 'state', 0x4E: 'names', 0x76: 'simvar-def', 0x56: 'simvars', 0x46: 'fm', 0x43: 'cmd', 0x54: 'traffic',
    0x4F: 'roles', 0x5A: 'strings', 0x49: 'input', 0x4B: 'keys', 0x52: 'resync', 0x51: 'control', 0x4D: 'mouse', 0x48: 'hello' };
  (async () => {
    if (cmd === 'monitor' || cmd === 'host') {
      const c = new RelayClient(opts); await c.connect();
      c.on('ctrl', m => console.log(new Date().toISOString().slice(11, 19), 'ctrl', JSON.stringify(m)));
      const st = new Map(); let bytes = 0;
      c.on('data', (from, p) => { const k = KIND[p[0]] || ('0x' + p[0].toString(16)); st.set(k, (st.get(k) || 0) + 1); bytes += p.length + 3; });
      setInterval(() => { if (!st.size) return; console.log(new Date().toISOString().slice(11, 19), `${(bytes / 5 / 1024).toFixed(1)} KB/s`, JSON.stringify(Object.fromEntries(st))); st.clear(); bytes = 0; }, 5000);
      c.on('close', () => { console.log('connection closed'); process.exit(1); });
      if (cmd === 'host') c.ctrl({ op: 'host' }); else c.ctrl({ op: 'join', code: args[1] });
      if (cmd === 'monitor') setTimeout(() => c.data(1, Buffer.from([0x52])), 500);   // ask the host for a full snapshot
      return;
    }
    if (cmd === 'selftest') {
      let ok = 0, bad = 0;
      const check = (c, what) => { if (c) ok++; else bad++; console.log((c ? 'PASS ' : 'FAIL ') + what); };
      const h = new RelayClient({ ...opts, name: 'test-host' }); await h.connect(); check(true, 'handshake (host)');
      h.ctrl({ op: 'host' }); const room = await h.next('room'); check(/^\d{6}$/.test(room.code) && room.id === 1, 'room created ' + room.role);
      const s = new RelayClient({ ...opts, name: 'test-slave' }); await s.connect();
      s.ctrl({ op: 'join', code: room.code }); const j = await s.next('room'); check(j.role === 'slave' && j.id >= 2, 'joined as slave id ' + j.id);
      const got = new Promise(r => h.once('data', (from, p) => r([from, p.toString()])));
      s.data(0, Buffer.from('to-host')); const [f1, p1] = await got; check(f1 === j.id && p1 === 'to-host', 'slave -> host forward');
      const got2 = new Promise(r => s.once('data', (from, p) => r([from, p.length])));
      const big = crypto.randomBytes(300000); h.data(0xFFFF, big); const [f2, n2] = await got2; check(f2 === 1 && n2 === big.length, 'host -> all, 300 KB frame');
      // host reconnect keeps the room
      const lost = s.next('host_lost'); h.close(); await lost; check(true, 'slave told host_lost');
      const h2 = new RelayClient({ ...opts, name: 'test-host' }); await h2.connect();
      const back = s.next('host_back');
      h2.ctrl({ op: 'host', code: room.code, token: room.token }); const r2 = await h2.next('room'); await back;
      check(r2.code === room.code && r2.resumed, 'host reconnect resumes the room');
      const bad1 = new RelayClient({ ...opts, password: opts.password + 'x' });
      try { await bad1.connect(); check(false, 'wrong password rejected'); } catch (e) { check(true, 'wrong password rejected (' + e.message + ')'); }
      const s2 = new RelayClient(opts); await s2.connect(); s2.ctrl({ op: 'join', code: '000000' });
      try { await s2.next('room'); check(false, 'unknown code rejected'); } catch (e) { check(true, 'unknown code rejected'); }
      h2.ctrl({ op: 'leave' }); const cl = await s.next('closed'); check(!!cl, 'host leave closes the room');
      for (const c of [h2, s, s2]) c.close();
      console.log(`${ok} passed, ${bad} failed`);
      process.exit(bad ? 1 : 0);
    }
    console.log('usage: client.js [--cfg file] selftest | host | monitor CODE');
  })().catch(e => { console.error('error:', e.message); process.exit(1); });
}
