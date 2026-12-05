// TEST stream - desktop twin build (MSVC cl, /O2): native/src/**/*.cpp + native/test/desk/*.cpp -> native/build/desk/t154n.exe
// Run through native/test/build_desk.cmd (sets the MSVC environment first). Incremental: an object is rebuilt when its
// source or any header under native/src | native/test/desk is newer. --clean rebuilds all.
// SDK headers: <SDK>/WASM/include/MSFS copied to native/build/desk/inc/MSFS with MSFS_WindowsTypes.h made desktop-safe
// (it pulls wasi-libc's bits/alltypes.h); the module sources compile unchanged with __INTELLISENSE__ (MSFS_CALLBACK empty).
'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');
const ROOT = path.join(__dirname, '..', '..', '..');
const NAT = path.join(ROOT, 'native');
// NATIVE_TAG=<stream> (like build.sh): own out/obj dirs native/build/desk_<tag>, so parallel stream builds never collide
const TAG = (process.env.NATIVE_TAG || '').trim();
const OUT = path.join(NAT, 'build', 'desk' + (TAG ? '_' + TAG : ''));
const OBJ = path.join(OUT, 'obj');
const INC = path.join(OUT, 'inc');
const SDK = (process.env.MSFS2024_SDK || 'C:\\MSFS 2024 SDK').replace(/[\\/]+$/, '');
const clean = process.argv.includes('--clean');
// --allow-fail: a module source (native/src) that does not compile is left out of the link with an EXCLUDED warning
// (sibling streams' work in progress must not block the twin); test sources always must compile
const allowFail = process.argv.includes('--allow-fail');
const excluded = [];
fs.mkdirSync(OBJ, { recursive: true });

// ---- SDK headers --------------------------------------------------------------------------------------------------
function copyDir(a, b) {
  fs.mkdirSync(b, { recursive: true });
  for (const e of fs.readdirSync(a, { withFileTypes: true })) {
    const s = path.join(a, e.name), d = path.join(b, e.name);
    if (e.isDirectory()) copyDir(s, d);
    else if (!fs.existsSync(d) || fs.statSync(d).mtimeMs < fs.statSync(s).mtimeMs) fs.copyFileSync(s, d);
  }
}
const sdkInc = path.join(SDK, 'WASM', 'include', 'MSFS');
if (!fs.existsSync(sdkInc)) { console.error('MSFS SDK headers not found: ' + sdkInc); process.exit(2); }
copyDir(sdkInc, path.join(INC, 'MSFS'));
const wt = path.join(INC, 'MSFS', 'MSFS_WindowsTypes.h');
fs.writeFileSync(wt, fs.readFileSync(wt, 'utf8').split(/\r?\n/)
  .filter(l => !/#define _M_IX86|__NEED_|bits.alltypes\.h|#define _FILE_DEFINED/.test(l)).join('\n'));

// ---- click spots (input of t154n clicks) ----------------------------------------------------------------------------
cp.execFileSync(process.execPath, [path.join(__dirname, 'extract_clicks.js')], { stdio: 'inherit' });

// ---- sources ------------------------------------------------------------------------------------------------------
function walk(d, ext, acc = []) {
  if (!fs.existsSync(d)) return acc;
  for (const e of fs.readdirSync(d, { withFileTypes: true })) {
    const p = path.join(d, e.name);
    if (e.isDirectory()) walk(p, ext, acc); else if (ext.some(x => e.name.endsWith(x))) acc.push(p);
  }
  return acc;
}
// + the bridge's SimLink mock (BR-TEST, test/bridge: `t154n bridge-mock`); its self-test main is built separately
const bridgeMock = ['mock_link.cpp', 'mock_scen.cpp'].map(f => path.join(NAT, 'test', 'bridge', f)).filter(f => fs.existsSync(f));
const srcs = [...walk(path.join(NAT, 'src'), ['.cpp']), ...walk(path.join(NAT, 'test', 'desk'), ['.cpp']), ...bridgeMock];
const hdrs = [...walk(path.join(NAT, 'src'), ['.h', '.inc']), ...walk(path.join(NAT, 'test', 'desk'), ['.h']),
  ...walk(path.join(NAT, 'test', 'bridge'), ['.h']), ...walk(path.join(NAT, 'bridge'), ['.h'])];
const hNewest = Math.max(0, ...hdrs.map(h => fs.statSync(h).mtimeMs));
const FLAGS = ['/nologo', '/c', '/O2', '/std:c++20', '/EHsc', '/MT', '/utf-8', '/bigobj', '/W3', '/wd4244', '/wd4267', '/wd4996',
  '/wd4305', '/wd4005', '/wd4146', '/D__INTELLISENSE__', '/DT154_DESK', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '/FIinitializer_list', '/FIcstdint', '/FI' + path.join(NAT, 'test', 'desk', 'compat.h'),
  '/I' + INC, '/I' + path.join(NAT, 'src', 'core'), '/I' + path.join(NAT, 'src')];
// embedded PUC Lua 5.1 (the host's patched sources, compiled as C, read only) for the scripted MSFS world of `t154n scen`
// (host/tests/mock_msfs.lua) and the scenario scripts; test tooling only, nothing of it reaches the wasm
// copied to <out>/lua (host/ stays untouched); t154_pow.h's constant 0.0 / 0.0 is a compile error in MSVC (C2124) -> NAN
const LUA_SRC = path.join(ROOT, 'host', 'src', 'core', 'lua51');
const LUA = path.join(OUT, 'lua');
copyDir(LUA_SRC, LUA);
{
  const pw = path.join(LUA, 't154_pow.h');
  const t = fs.readFileSync(path.join(LUA_SRC, 't154_pow.h'), 'utf8').replace(/\(0\.0 \/ 0\.0\)/g, '(NAN)');
  if (!fs.existsSync(pw) || fs.readFileSync(pw, 'utf8') !== t) fs.writeFileSync(pw, t);
}
const luaSrcs = walk(LUA, ['.c']);
srcs.push(...luaSrcs);
FLAGS.push('/I' + LUA);
const CFLAGS = ['/nologo', '/c', '/O2', '/MT', '/W0', '/TC', '/D_CRT_SECURE_NO_WARNINGS', '/I' + LUA];
const objName = s => path.relative(ROOT, s).replace(/[\\/:]/g, '_').replace(/\.cpp$|\.c$/, '.obj');
const jobs = srcs.map(s => ({ s, o: path.join(OBJ, objName(s)), c: s.endsWith('.c') }));
const todo = jobs.filter(j => clean || !fs.existsSync(j.o) || fs.statSync(j.o).mtimeMs < Math.max(fs.statSync(j.s).mtimeMs, j.c ? 0 : hNewest));
// stale objects of deleted sources
const keep = new Set(jobs.map(j => path.basename(j.o)));
for (const f of fs.readdirSync(OBJ)) if (f.endsWith('.obj') && !keep.has(f)) fs.unlinkSync(path.join(OBJ, f));

let fail = 0, running = 0, i = 0;
const N = Math.max(1, os.cpus().length);
function next(done) {
  if (i >= todo.length && running === 0) return done();
  while (running < N && i < todo.length) {
    const j = todo[i++];
    running++;
    const p = cp.spawn('cl', [...(j.c ? CFLAGS : FLAGS), j.s, '/Fo' + j.o], { shell: false });
    let out = '';
    p.stdout.on('data', d => out += d); p.stderr.on('data', d => out += d);
    p.on('close', code => {
      running--;
      const lines = out.split(/\r?\n/).filter(l => l && !/^\S+\.cpp$/.test(l.trim()));
      if (lines.length) console.log(lines.join('\n'));
      if (code !== 0) { try { fs.unlinkSync(j.o); } catch (e) { } if (allowFail && j.s.startsWith(path.join(NAT, 'src'))) excluded.push(j); else fail++; }
      next(done);
    });
    p.on('error', e => { console.error('cl: ' + e.message + ' (run through native/test/build_desk.cmd)'); process.exit(2); });
  }
}
console.log(`desk: ${srcs.length} sources, ${todo.length} to compile`);
next(() => {
  if (fail) { console.error(`desk: ${fail} compile error(s)`); process.exit(1); }
  const exe = path.join(OUT, 't154n.exe');
  for (const j of excluded) console.log('EXCLUDED (does not compile): ' + path.relative(ROOT, j.s));
  // --allow-fail: an excluded file can leave unresolved symbols in its siblings (LNK2019 "<obj> : error LNK2019"); those
  // native/src objects are dropped too and the link is retried (up to 20 rounds)
  let r;
  for (let round = 0; ; round++) {
    r = cp.spawnSync('link', ['/nologo', '/OUT:' + exe, ...jobs.filter(j => !excluded.includes(j)).map(j => j.o)], { encoding: 'utf8' });
    if (r.status === 0 || !allowFail || round >= 20) break;
    const why = new Map();
    for (const m of (r.stdout + r.stderr).matchAll(/^(\S+\.obj) : error LNK20(?:19|01):[^"]*"([^"]*)"/gm)) { const k = m[1].toLowerCase(); if (!why.has(k)) why.set(k, m[2]); }
    const drop = jobs.filter(j => !excluded.includes(j) && j.s.startsWith(path.join(NAT, 'src')) && why.has(path.basename(j.o).toLowerCase()));
    if (!drop.length) break;
    for (const j of drop) { excluded.push(j); console.log('EXCLUDED (unresolved symbols after exclusions): ' + path.relative(ROOT, j.s) + '  (e.g. ' + why.get(path.basename(j.o).toLowerCase()) + ')'); }
  }
  process.stdout.write(r.stdout || ''); process.stderr.write(r.stderr || '');
  if (r.status !== 0) { console.error('desk: link failed'); process.exit(1); }
  console.log('desk: ' + path.relative(ROOT, exe));
});
