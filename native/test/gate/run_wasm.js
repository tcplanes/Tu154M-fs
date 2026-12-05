// TEST stream: node gate for the shipped module native/build/out/tu154_native.wasm (built by CORE, native/build/build.sh).
// Adapted from host/harness/run_gauge.js (not edited): drives the 2024 gauge exports like MSFS (ctors, tu154_panel /
// tu154_efb gauge_init, then gauge_update + gauge_draw per frame) over an in-memory MSFS mock and checks:
//   HANG     the module runs in a worker thread; a watchdog time-boxes each phase separately (compile, ctors,
//            gauge_init:<gauge>, boot = the load gate, run) and names the phase that stops making progress
//   BOOT     the module's load gate opens (L:T154N_STATE 2) with A:CAMERA STATE 2
//   TRAPS    no trap / exception in any export call (or fsIO callback)
//   MEMORY   linear memory pages and malloc in-use bytes (mallinfo export) stable over the last 2/3 of the run
//   TIME     gauge_update ms per frame (avg / p95 / max; budget --budget-ms, default 2.0 avg)
//   IMPORTS  every import is mocked here (an unmocked import is listed and fails the gate when it is called)
//   FILEIO   synchronous WASI file access (path_open / fd_read / path_create_directory) outside \work\ fails the gate
//            (--io warn: warning only), with the call sites; package files must go through the async fsIO API
//            (t154::read_file). fsIO is mocked asynchronously (callbacks run before the next frame) with the real
//            files of host/build/pkg (env T154_PKG; --pkg none: every fsIOOpen returns 0 = not found).
// Optional --seq <clicks_seq.tsv> replays the click test's cockpit writes (t154n clicks) into the wasm.
//   node native/test/gate/run_wasm.js [--wasm F] [--frames 3000] [--seq F] [--json out] [--budget-ms 2] [--io fail|warn]
//        [--pkg DIR|none] [--hang-scale 1] [--inline]
// --inline (or env T154_GATE_INLINE=1) runs without the worker / watchdog.
'use strict';
const fs = require('fs'), path = require('path');
const { Worker, isMainThread, parentPort } = require('worker_threads');
const ROOT = path.join(__dirname, '..', '..', '..');
const opt = { wasm: path.join(ROOT, 'native', 'build', 'out' + (process.env.NATIVE_TAG ? '_' + process.env.NATIVE_TAG : ''), 'tu154_native.wasm'), frames: 3000, dt: 1 / 30, budget: 2.0,
  json: path.join(ROOT, 'native', 'test', 'out', 'gate.json'), io: 'fail', pkg: process.env.T154_PKG || path.join(ROOT, 'host', 'build', 'pkg'),
  hangScale: +(process.env.T154_GATE_HANG_SCALE || 1), inline: !!process.env.T154_GATE_INLINE };
const av = process.argv.slice(2);
for (let i = 0; i < av.length; i++) {
  const a = av[i];
  if (a === '--wasm') opt.wasm = av[++i]; else if (a === '--frames') opt.frames = +av[++i]; else if (a === '--seq') opt.seq = av[++i];
  else if (a === '--twin') opt.twin = av[++i];   // clicks_lvars_end.tsv of `t154n clicks`: run its frame count, compare L:vars
  else if (a === '--json') opt.json = av[++i]; else if (a === '--budget-ms') opt.budget = +av[++i]; else if (a === '--dt') opt.dt = +av[++i];
  else if (a === '--io') opt.io = av[++i]; else if (a === '--pkg') opt.pkg = av[++i]; else if (a === '--hang-scale') opt.hangScale = +av[++i];
  else if (a === '--inline') opt.inline = true;
  else if (a === '--test-hang') opt.testHang = av[++i];   // self-test of the watchdog: spin forever in that phase
  else { console.error('unknown option ' + a); process.exit(2); }
}

// ---- watchdog (main thread) -----------------------------------------------------------------------------------------
// seconds without progress per phase; boot / run send a heartbeat every 10 frames, so their limit is per 10 frames
const HANG_S = { start: 60, compile: 180, ctors: 30, gauge_init: 30, boot: 30, run: 30, report: 60 };
if (isMainThread && !opt.inline) {
  const w = new Worker(__filename, { argv: process.argv.slice(2) });
  let ph = 'start', at = Date.now(), done = false;
  const iv = setInterval(() => {
    const lim = (HANG_S[ph.split(':')[0]] || 60) * opt.hangScale, s = (Date.now() - at) / 1000;
    if (done || s <= lim) return;
    clearInterval(iv); done = true;
    const msg = `HANG in phase ${ph}: no progress for ${s.toFixed(0)} s (limit ${lim} s)`;
    console.log(`GATE FAIL: ${path.relative(ROOT, opt.wasm)}: ${msg}`);
    try { fs.mkdirSync(path.dirname(opt.json), { recursive: true }); fs.writeFileSync(opt.json, JSON.stringify({ wasm: path.relative(ROOT, opt.wasm), result: 'FAIL', hang: { phase: ph, seconds: +s.toFixed(1) }, fail: [msg] }, null, 1)); } catch (e) { /* report only */ }
    w.terminate().then(() => process.exit(1));
  }, 250);
  w.on('message', m => {
    at = Date.now();
    if (m.line !== undefined) console.log(m.line);
    if (m.phase) ph = m.phase;
    if (m.done !== undefined) { done = true; clearInterval(iv); process.exitCode = m.done; }
  });
  w.on('error', e => { if (!done) { done = true; clearInterval(iv); console.log(`GATE FAIL: gate worker error in phase ${ph}: ${e && e.stack || e}`); process.exitCode = 1; } });
  w.on('exit', c => { clearInterval(iv); if (!done) { console.log(`GATE FAIL: gate worker exited (${c}) in phase ${ph}`); process.exitCode = 1; } });
} else {
  const code = main();
  if (isMainThread) process.exit(code); else parentPort.postMessage({ done: code });
}

function main() {
const out = s => (isMainThread ? console.log(s) : parentPort.postMessage({ line: s }));
const PH = {};
let phName = null, phT = 0;
const phase = n => {            // phase timing + watchdog progress
  const t = process.hrtime.bigint();
  if (phName) PH[phName] = +((PH[phName] || 0) + Number(t - phT) / 1e6).toFixed(1);
  phName = n; phT = t;
  if (!isMainThread) parentPort.postMessage({ phase: n });
  if (opt.testHang === n) for (;;);
};
const beat = () => { if (!isMainThread) parentPort.postMessage({ beat: 1 }); };

if (!fs.existsSync(opt.wasm)) { out(`GATE FAIL: ${opt.wasm} missing (bash native/build/build.sh)`); return 1; }
phase('compile');
const bytes = fs.readFileSync(opt.wasm);
const mod = new WebAssembly.Module(bytes);
const IMPORTS = WebAssembly.Module.imports(mod), EXPORTS = WebAssembly.Module.exports(mod).map(e => e.name);

// ---- MSFS mock ----------------------------------------------------------------------------------------------------
let mem = null;
const dv = () => new DataView(mem.buffer);
const str = p => { const b = new Uint8Array(mem.buffer); let e = p; while (b[e]) e++; return Buffer.from(b.subarray(p, e)).toString('latin1'); };
const LV = [], LVN = new Map(), AVN = [], AVI = new Map(), UN = ['number'], H = [], EV = [], LOG = [];
let KEYH = [];   // registered key event handlers (legacy register_key_event_handler*)
const A = new Map([['CAMERA STATE', 2], ['SIM ON GROUND', 1], ['SIMULATION RATE', 1]]);
let frame = 0;
const lvId = n => { if (!LVN.has(n)) { LVN.set(n, LV.length); LV.push({ n, v: 0, w: 0 }); } return LVN.get(n); };
const avId = n => { n = n.trim().toUpperCase(); if (!AVI.has(n)) { AVI.set(n, AVN.length); AVN.push(n); } return AVI.get(n); };
const unitId = n => { n = (n || 'number').toLowerCase(); let i = UN.indexOf(n); if (i < 0) { UN.push(n); i = UN.length - 1; } return i; };
const paramIndex = p => {      // FsVarParamArray by pointer: {u32 size, ptr array}; variant: u8 type @0, union @4
  if (!p) return 0;
  const d = dv(), n = d.getUint32(p, true), a = d.getUint32(p + 4, true);
  if (!n || !a) return 0;
  const t = d.getUint8(a);
  return t === 0 ? d.getUint32(a + 4, true) : (t === 3 ? Math.trunc(d.getFloat64(a + 4, true)) : 0);
};
const aval = (name, idx) => { const k = idx ? `${name}:${idx}` : name; return A.has(k) ? A.get(k) : (A.has(name) ? A.get(name) : 0); };
// calculator code: L: reads / writes, K: events recorded (subset; values are not evaluated beyond literals)
function calc(code) {
  const st = [];
  for (const m of code.matchAll(/\(([^)]*)\)|(\S+)/g)) {
    if (m[2] !== undefined) { const v = Number(m[2]); st.push(Number.isFinite(v) ? v : 0); continue; }
    const t = m[1].split(',')[0].trim();
    if (t.startsWith('>K:')) EV.push({ frame, k: 'K', n: t.slice(3), v: st.length ? st.pop() : 0 });
    else if (t.startsWith('>L:')) { const i = lvId(t.slice(3)); LV[i].v = st.length ? st.pop() : 0; LV[i].w++; }
    else if (t.startsWith('L:')) st.push(LV[lvId(t.slice(2))].v);
    else if (t.startsWith('A:')) st.push(aval(t.slice(2).toUpperCase(), 0));
  }
  return st.length ? st[st.length - 1] : 0;
}

// ---- file I/O: WASI audit + async fsIO --------------------------------------------------------------------------------
// wasi-libc preopens: fd 3 "/" (everything else: the package / host file system), fd 4 "/work" (MSFS' writable \work\).
Error.stackTraceLimit = 30;
const PREOPEN = { 3: '/', 4: '/work' };
const FIO = { calls: 0, sites: new Map(), work: 0 };      // non-\work\ synchronous calls by call site
const WORKF = new Map(), WFD = new Map();                 // in-memory \work\ files: name -> Buffer; fd -> {name, pos}
let nextFd = 10;
const site = () => {        // the first wasm frames of the current JS stack (function names if the module has a name section)
  const fr = String(new Error().stack).split('\n').filter(l => /wasm/.test(l) && !/run_wasm\.js/.test(l))
    .map(l => l.trim().replace(/^at /, '').replace(/ \(wasm:\/\/[^)]*\)$/, ''));
  const user = fr.filter(n => !/^(__|_?f?open|openat|fopen|freopen|stat|access|mkdir|opendir)/.test(n));   // skip libc frames
  return (user.length ? user : fr).slice(0, 3).join(' < ') || '?';
};
const sysIO = (op, p) => {
  FIO.calls++;
  const k = `${op} ${p} @ ${site()}`;
  FIO.sites.set(k, (FIO.sites.get(k) || 0) + 1);
};
const isWork = (fd, p) => fd === 4 || /^[\\/]*work([\\/]|$)/i.test(p);
const bytesAt = (p, n) => Buffer.from(new Uint8Array(mem.buffer, p, n));
const FS = { open: 0, notFound: 0, reads: 0, bytes: 0, paths: new Map() };
const FH = new Map();
let fhNext = 1n;
const fioQ = [];                                     // fsIO callbacks: run before the next gauge frame (async like MSFS)
const fn = i => X.__indirect_function_table.get(i);
const pkgFile = p => {
  const rel = p.replace(/\\/g, '/').replace(/^(\.\/|\/)+/, '');
  if (opt.pkg === 'none' || /(^|\/)\.\.(\/|$)/.test(rel)) return null;
  const f = path.join(opt.pkg, rel);
  try { const st = fs.statSync(f); return st.isFile() ? { f, size: st.size } : null; } catch (e) { return null; }
};
const fsOpen = (p, flags) => {
  const s = str(p), pf = (flags & 1) ? pkgFile(s) : null;   // FsIOOpenFlag_RDONLY only
  FS.paths.set(s, pf ? 'ok' : 'not found');
  if (!pf) { FS.notFound++; return 0n; }
  FS.open++;
  const h = fhNext++;
  FH.set(h, pf);
  return h;
};
const fsRead = (h, buf, off, n, cb, ud) => {
  const e = FH.get(h);
  if (!e) return 4;                                  // FsIOErr_FileNotOpened
  fioQ.push(() => {
    let got = 0;
    if (FH.has(h)) {
      const b = Buffer.alloc(Math.max(0, n));
      const fd = fs.openSync(e.f, 'r');
      try { got = fs.readSync(fd, b, 0, b.length, off); } finally { fs.closeSync(fd); }
      new Uint8Array(mem.buffer).set(b.subarray(0, got), buf);
      FS.reads++; FS.bytes += got;
    }
    if (cb) fn(cb)(h, buf, off, got, ud);
  });
  return 0;
};
const called = new Map();
const IMPL = {
  env: {
    fsVarsRegisterLVar: p => lvId(str(p)),
    fsVarsGetLVarId: p => (LVN.has(str(p)) ? LVN.get(str(p)) : -1),
    fsVarsLVarGet: (id, u, out) => { if (!LV[id]) return -1; dv().setFloat64(out, LV[id].v, true); return 0; },
    fsVarsLVarSet: (id, u, v) => { if (!LV[id]) return -1; LV[id].v = v; LV[id].w++; return 0; },
    fsVarsGetUnitId: p => unitId(str(p)),
    fsVarsGetAVarId: p => avId(str(p)),
    fsVarsAVarGet: (id, u, par, out) => { if (AVN[id] === undefined) return -1; dv().setFloat64(out, aval(AVN[id], paramIndex(par)), true); return 0; },
    fsVarsAVarSet: (id, u, par, v) => { const i = paramIndex(par), k = i ? `${AVN[id]}:${i}` : AVN[id]; A.set(k, v); EV.push({ frame, k: 'A', n: k, v }); return 0; },
    fsVarsGetEVarId: p => avId('E:' + str(p)),
    fsVarsEVarGet: (id, u, out) => { dv().setFloat64(out, aval(AVN[id], 0), true); return 0; },
    fsEventsRegisterHEvent: p => { H.push(str(p)); return H.length - 1; },
    fsEventsHEventCall: (id) => { EV.push({ frame, k: 'H', n: H[id] }); return 0; },
    fsEventsTriggerKeyEvent: (id) => { EV.push({ frame, k: 'K', n: '#' + id }); },
    execute_calculator_code: (p, fv, iv, sv) => { const r = calc(str(p)); if (fv) dv().setFloat64(fv, r, true); if (iv) dv().setInt32(iv, r | 0, true); if (sv) dv().setUint32(sv, 0, true); return 1; },
    register_named_variable: p => lvId(str(p)),
    check_named_variable: p => (LVN.has(str(p)) ? LVN.get(str(p)) : -1),
    get_named_variable_value: id => (LV[id] ? LV[id].v : 0),
    set_named_variable_value: (id, v) => { if (LV[id]) { LV[id].v = v; LV[id].w++; } },
    get_units_enum: p => unitId(str(p)),
    get_aircraft_var_enum: p => avId(str(p)),
    aircraft_varget: (sv, u, idx) => aval(AVN[sv], idx),
    trigger_key_event: (id, v) => { EV.push({ frame, k: 'K', n: '#' + id, v }); return 0; },
    // core msfs_io.cpp: hardware throttle / gear key handler (02/12). Recorded; the gate sends no hardware key events.
    register_key_event_handler_EX1: (f, ud) => { KEYH.push([f, ud]); },
    unregister_key_event_handler_EX1: (f) => { KEYH = KEYH.filter(h => h[0] !== f); },
    // core msfs_io.cpp: TCAS traffic over SimConnect (02/12). Open succeeds (handle 1), definitions / requests are
    // accepted, GetNextDispatch has nothing (E_FAIL) -> no traffic in the gate.
    SimConnect_Open: (ph) => { dv().setUint32(ph, 1, true); return 0; },
    SimConnect_Close: () => 0,
    SimConnect_AddToDataDefinition: () => 0,
    SimConnect_RequestDataOnSimObjectType: () => 0,
    SimConnect_GetNextDispatch: () => -2147467259,
    register_key_event_handler: (f, ud) => { KEYH.push([f, ud]); },
    unregister_key_event_handler: (f) => { KEYH = KEYH.filter(h => h[0] !== f); },
    // MSFS_IO.h (async package files, core read_file): FsIOFile is u64 (BigInt), 0 = failed / not found
    fsIOOpen: (p, flags, cb, ud) => { const h = fsOpen(p, flags); if (h && cb) fioQ.push(() => fn(cb)(h, ud)); return h; },
    fsIOOpenRead: (p) => { FS.paths.set(str(p), 'fsIOOpenRead not mocked'); FS.notFound++; return 0n; },   // unused by core
    fsIORead: fsRead,
    fsIOWrite: () => 7,                              // FsIOErr_OperationImpossible: the package is read-only
    fsIOClose: h => { FH.delete(h); return 0; },
    fsIOIsOpened: h => (FH.has(h) ? 1 : 0),
    fsIOInProgress: () => 0,
    fsIOIsDone: () => 1,
    fsIOHasError: h => (FH.has(h) ? 0 : 1),
    fsIOGetLastError: h => (FH.has(h) ? 0 : 4),
    fsIOGetFileSize: h => BigInt(FH.has(h) ? FH.get(h).size : 0),
  },
  wasi_snapshot_preview1: {
    fd_write: (fd, iov, n, nw) => {
      const d = dv(); let t = 0;
      for (let i = 0; i < n; i++) {
        const b = d.getUint32(iov + i * 8, true), l = d.getUint32(iov + i * 8 + 4, true);
        if (WFD.has(fd)) { const w = WFD.get(fd), old = WORKF.get(w.name) || Buffer.alloc(0), nb = Buffer.alloc(Math.max(old.length, w.pos + l)); old.copy(nb); bytesAt(b, l).copy(nb, w.pos); WORKF.set(w.name, nb); w.pos += l; }
        else LOG.push(bytesAt(b, l).toString());
        t += l;
      }
      d.setUint32(nw, t, true); return 0;
    },
    fd_read: (fd, iov, n, nr) => {
      const d = dv(); let t = 0;
      if (WFD.has(fd)) {
        const w = WFD.get(fd), data = WORKF.get(w.name) || Buffer.alloc(0);
        for (let i = 0; i < n; i++) {
          const b = d.getUint32(iov + i * 8, true), l = d.getUint32(iov + i * 8 + 4, true), c = Math.max(0, Math.min(l, data.length - w.pos));
          new Uint8Array(mem.buffer).set(data.subarray(w.pos, w.pos + c), b); w.pos += c; t += c;
        }
      } else if (fd > 2) sysIO('fd_read', 'fd ' + fd);
      d.setUint32(nr, t, true); return 0;
    },
    fd_close: fd => { WFD.delete(fd); return 0; },
    fd_seek: (fd, off, wh, np) => {
      if (WFD.has(fd)) { const w = WFD.get(fd), len = (WORKF.get(w.name) || Buffer.alloc(0)).length; w.pos = Math.max(0, Number(off) + (wh === 1 ? w.pos : wh === 2 ? len : 0)); dv().setBigUint64(np, BigInt(w.pos), true); }
      else if (np) dv().setBigUint64(np, 0n, true);
      return 0;
    },
    fd_fdstat_get: () => 0,
    fd_prestat_get: (fd, p) => { if (!PREOPEN[fd]) return 8; dv().setUint8(p, 0); dv().setUint32(p + 4, PREOPEN[fd].length, true); return 0; },
    fd_prestat_dir_name: (fd, p, len) => { if (!PREOPEN[fd]) return 8; new Uint8Array(mem.buffer).set(Buffer.from(PREOPEN[fd]).subarray(0, len), p); return 0; },
    path_open: (fd, dirflags, p, plen, oflags, rb, ri, fdflags, outfd) => {
      const s = bytesAt(p, plen).toString('latin1');
      if (!isWork(fd, s)) { sysIO('path_open', s); return 44; }   // ENOENT: package files go through fsIO
      FIO.work++;
      const name = s.replace(/^[\\/]*work[\\/]*/i, '').replace(/\\/g, '/');
      if (!WORKF.has(name)) { if (!(oflags & 1)) return 44; WORKF.set(name, Buffer.alloc(0)); }   // O_CREAT
      if (oflags & 8) WORKF.set(name, Buffer.alloc(0));                                            // O_TRUNC
      const f = nextFd++;
      WFD.set(f, { name, pos: 0 });
      dv().setUint32(outfd, f, true); return 0;
    },
    path_create_directory: (fd, p, plen) => { const s = bytesAt(p, plen).toString('latin1'); if (isWork(fd, s)) return 0; sysIO('path_create_directory', s); return 2; },
    environ_sizes_get: (c, s) => { dv().setUint32(c, 0, true); dv().setUint32(s, 0, true); return 0; }, environ_get: () => 0,
    args_sizes_get: (c, s) => { dv().setUint32(c, 0, true); dv().setUint32(s, 0, true); return 0; }, args_get: () => 0,
    clock_time_get: (id, prec, o) => { dv().setBigUint64(o, process.hrtime.bigint(), true); return 0; },
    random_get: (p, n) => { for (let i = 0; i < n; i++) dv().setUint8(p + i, (i * 97 + 13) & 255); return 0; },
    proc_exit: c => { throw new Error('proc_exit(' + c + ')'); },
    commit_pages: () => 0,          // MSFS extension (wasi-libc malloc commits pages)
  },
};
const unmocked = [];
const imports = {};
for (const im of IMPORTS) {
  if (im.kind !== 'function') continue;
  imports[im.module] = imports[im.module] || {};
  const f = IMPL[im.module] && IMPL[im.module][im.name];
  const key = im.module + '.' + im.name;
  if (!f) unmocked.push(key);
  imports[im.module][im.name] = (...a) => {
    called.set(key, (called.get(key) || 0) + 1);
    if (!f) { if (im.module === 'wasi_snapshot_preview1') return 52; throw new Error('unmocked import called: ' + key); }
    return f(...a);
  };
}

// ---- run ------------------------------------------------------------------------------------------------------------
const res = { wasm: path.relative(ROOT, opt.wasm), built: fs.statSync(opt.wasm).mtime.toISOString(), sizeKB: Math.round(bytes.length / 1024), imports: IMPORTS.length, unmocked, traps: [], frames: 0 };
const fail = [];
let X;
const callX = (name, ...a) => {
  if (!X[name]) return undefined;
  try { return X[name](...a); } catch (e) { res.traps.push({ frame, call: name, error: String(e && e.message || e), stack: String(e && e.stack || '').split('\n').slice(0, 8).join(' | ') }); return undefined; }
};
const drainIO = () => {         // fsIO completions, in order; a callback may queue the next request (next frame)
  for (let n = fioQ.length; n > 0 && !res.traps.length; n--) {
    const f = fioQ.shift();
    try { f(); } catch (e) { res.traps.push({ frame, call: 'fsIO callback', error: String(e && e.message || e), stack: String(e && e.stack || '').split('\n').slice(0, 8).join(' | ') }); }
  }
};
const inst = new WebAssembly.Instance(mod, imports);
X = inst.exports;
mem = X.memory;
phase('ctors');
callX('_initialize'); callX('__wasm_call_ctors');
for (const g of ['tu154_panel', 'tu154_efb']) { phase('gauge_init:' + g); callX(g + '_gauge_init', 1n, 0); }
phase('boot');
// mallinfo (wasi-libc dlmalloc): struct mallinfo (10 x int) returned through an sret pointer; uordblks = in use
let mi = 0;
const inUse = () => {
  if (!X.mallinfo || !X.malloc) return null;
  if (!mi) mi = X.malloc(64);
  try { X.mallinfo(mi); return dv().getInt32(mi + 7 * 4, true); } catch (e) { return null; }
};
const seq = new Map();
if (opt.seq) {
  for (const l of fs.readFileSync(opt.seq, 'utf8').split(/\r?\n/)) {
    const m = l.match(/^(\d+)\t([LK])\t([^\t]+)\t(\S+)/);
    if (m) { const f = +m[1]; if (!seq.has(f)) seq.set(f, []); seq.get(f).push([m[2], m[3], +m[4]]); }
  }
}
let twin = null;
if (opt.twin) {
  twin = new Map();
  for (const l of fs.readFileSync(opt.twin, 'utf8').split(/\r?\n/)) {
    const t = l.split('\t');
    if (t[0] === '#frames') opt.frames = +t[1]; else if (t.length === 2) twin.set(t[0], +t[1]);
  }
}
const ms = [];
let booted = -1, core = 0, pagesAt = 0, useAt = null, writes = 0;
const STATE = () => (LVN.has('T154N_STATE') ? LV[LVN.get('T154N_STATE')].v : 0);
const maxGate = 600;
for (frame = 0; frame < maxGate + opt.frames; frame++) {
  if (frame % 10 === 0) beat();
  drainIO();
  if (booted >= 0) {
    const w = seq.get(core);
    if (w) for (const [k, n, v] of w) { if (k === 'L') { LV[lvId(n)].v = v; writes++; } else EV.push({ frame, k: 'K', n, v, cockpit: 1 }); }
  }
  const t0 = process.hrtime.bigint();
  callX('tu154_panel_gauge_update', 1n, opt.dt);
  const t1 = process.hrtime.bigint();
  callX('tu154_efb_gauge_update', 1n, opt.dt);
  if (res.traps.length) break;
  if (booted >= 0) { core++; ms.push(Number(t1 - t0) / 1e6); }
  else if (STATE() === 2) { booted = frame; phase('run'); }
  if (booted < 0 && frame >= maxGate) break;
  if (booted >= 0 && core === Math.floor(opt.frames / 3)) { pagesAt = mem.buffer.byteLength; useAt = inUse(); }
  if (booted >= 0 && core >= opt.frames) break;
}
phase('report');
res.phaseMs = PH;
res.frames = core; res.gateFrames = booted; res.clickWrites = writes; res.events = EV.length;
res.pages = { third: pagesAt / 65536, end: mem.buffer.byteLength / 65536 };
res.mallocInUse = { third: useAt, end: inUse() };
const s = ms.slice().sort((a, b) => a - b);
const top = ms.map((v, i) => [v, i]).sort((a, b) => b[0] - a[0]).slice(0, 5);
res.slowFrames = top.map(([v, i]) => ({ core: i, ms: +v.toFixed(2) }));
res.updateMs = { avg: +(ms.reduce((a, b) => a + b, 0) / Math.max(1, ms.length)).toFixed(4), p95: +(s[Math.floor(s.length * 0.95)] || 0).toFixed(4), max: +(s[s.length - 1] || 0).toFixed(4) };
res.lvars = LV.length; res.calledUnmocked = unmocked.filter(k => called.has(k));
res.fsIO = { pkg: opt.pkg, open: FS.open, notFound: FS.notFound, reads: FS.reads, bytes: FS.bytes, pending: fioQ.length, paths: Object.fromEntries([...FS.paths].slice(0, 200)) };
res.fileIO = { nonWorkCalls: FIO.calls, workOpens: FIO.work, sites: Object.fromEntries(FIO.sites) };
res.log = LOG.join('').trim().split('\n').slice(0, 20);
if (booted < 0) fail.push(`BOOT: L:T154N_STATE ${STATE()} after ${maxGate} frames`);
if (res.traps.length) fail.push(`TRAP at frame ${res.traps[0].frame} in ${res.traps[0].call}: ${res.traps[0].error}`);
if (core < opt.frames && booted >= 0 && !res.traps.length) fail.push(`ran ${core}/${opt.frames} frames`);
if (res.pages.end !== res.pages.third) fail.push(`MEMORY: pages ${res.pages.third} -> ${res.pages.end} after frame ${Math.floor(opt.frames / 3)}`);
if (useAt !== null && res.mallocInUse.end - useAt > 64 * 1024) fail.push(`MEMORY: malloc in use ${useAt} -> ${res.mallocInUse.end} (+${res.mallocInUse.end - useAt} B)`);
if (res.updateMs.avg > opt.budget) fail.push(`TIME: update avg ${res.updateMs.avg} ms > ${opt.budget} ms`);
if (res.calledUnmocked.length) fail.push('IMPORTS: unmocked imports called: ' + res.calledUnmocked.join(' '));
const ioMsg = FIO.calls ? `FILEIO: ${FIO.calls} synchronous file calls outside \\work\\ from ${FIO.sites.size} call sites (use t154::read_file / fsIO): ` +
  [...FIO.sites].slice(0, 6).map(([k, n]) => `${k} x${n}`).join('; ') : '';
if (ioMsg && opt.io !== 'warn') fail.push(ioMsg);
if (twin) {
  const diff = [];
  for (const [n, v] of twin) {
    const w = LVN.has(n) ? LV[LVN.get(n)].v : undefined;
    if (!(w === v || (Number.isNaN(w) && Number.isNaN(v)) || (w !== undefined && Math.abs(w - v) <= 1e-9 * Math.max(1, Math.abs(v))))) diff.push(`${n} desk ${v} wasm ${w}`);
  }
  res.twin = { compared: twin.size, differ: diff.length, first: diff.slice(0, 20) };
  if (diff.length) fail.push(`TWIN: ${diff.length}/${twin.size} L:vars differ between desk twin and wasm, e.g. ${diff.slice(0, 3).join('; ')}`);
}
// a wasm older than the newest module source explains TWIN differences (CORE rebuilds: bash native/build/build.sh)
{
  let newest = 0, nf = '';
  const walk = d => { for (const e of fs.readdirSync(d, { withFileTypes: true })) { const p = path.join(d, e.name); if (e.isDirectory()) walk(p); else if (/\.(cpp|h)$/.test(e.name)) { const t = fs.statSync(p).mtimeMs; if (t > newest) { newest = t; nf = p; } } } };
  walk(path.join(ROOT, 'native', 'src'));
  if (newest > fs.statSync(opt.wasm).mtimeMs) res.stale = `wasm older than ${path.relative(ROOT, nf)} (${new Date(newest).toISOString()})`;
}
res.result = fail.length ? 'FAIL' : 'PASS';
res.fail = fail;
fs.mkdirSync(path.dirname(opt.json), { recursive: true });
fs.writeFileSync(opt.json, JSON.stringify(res, null, 1));
const phs = ['ctors', 'gauge_init:tu154_panel', 'gauge_init:tu154_efb', 'boot'].map(k => `${k.replace('gauge_init:tu154_', 'init_')} ${PH[k] !== undefined ? PH[k] : '-'}`).join(' / ');
out(`GATE ${res.result}: ${res.wasm} ${res.sizeKB} KB, gate ${booted} frames, ${core} core frames, update ms avg ${res.updateMs.avg} p95 ${res.updateMs.p95} max ${res.updateMs.max}, ` +
  `pages ${res.pages.third}->${res.pages.end}, malloc in use ${res.mallocInUse.third}->${res.mallocInUse.end}, ${LV.length} L:vars, ${writes} click writes, ${EV.length} events, traps ${res.traps.length}` +
  (unmocked.length ? `, unmocked imports (never called: ok) ${unmocked.length}` : '') +
  (res.twin ? `, twin ${res.twin.compared - res.twin.differ}/${res.twin.compared} L:vars equal` : ''));
out(`  slowest core frames: ${res.slowFrames.map(f => `#${f.core} ${f.ms} ms`).join(", ")}`);
out(`  phases ms: ${phs}; fsIO ${FS.open} opened / ${FS.notFound} not found / ${FS.reads} reads ${FS.bytes} B` + (fioQ.length ? ` / ${fioQ.length} pending` : '') +
  `; WASI non-\\work\\ file calls ${FIO.calls}, \\work\\ opens ${FIO.work}`);
for (const f of fail) out('  ' + f);
if (ioMsg && opt.io === 'warn') out('  WARN ' + ioMsg);
if (res.stale) out('  NOTE: STALE ' + res.stale);
return fail.length ? 1 : 0;
}
