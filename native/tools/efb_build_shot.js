// EFB stream copy (own obj dir, no clash with GFX builds) of gfx/tools/build_shot.js: desktop build of the offline renderer (native/gfx/tools/shot.cpp + native/src/** + TEST's desk mock without
// its main) -> native/build/gfx_desk/gfx_shot.exe. Run through native/gfx/build_shot.cmd (MSVC env). Incremental.
// SDK headers: native/build/desk/inc (made by TEST's build_desk.js; run that once first).
'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');
const NAT = path.join(__dirname, '..');
// own sources = src/gfx except src/gfx/efb (EFB stream)
const own = f => f.includes(path.join('src', 'gfx', 'efb')) || f.includes(path.join('src', 'sys', 'efb'));
const OUT = path.join(NAT, 'build', 'efb_desk'), OBJ = path.join(OUT, 'obj'), INC = path.join(NAT, 'build', 'desk', 'inc');
fs.mkdirSync(OBJ, { recursive: true });
if (!fs.existsSync(path.join(INC, 'MSFS'))) { console.error('run native\test\build_desk.cmd once (SDK headers)'); process.exit(2); }
function walk(d, ext, acc = []) {
  if (!fs.existsSync(d)) return acc;
  for (const e of fs.readdirSync(d, { withFileTypes: true })) {
    const p = path.join(d, e.name);
    if (e.isDirectory()) walk(p, ext, acc); else if (ext.some(x => e.name.endsWith(x))) acc.push(p);
  }
  return acc;
}
const srcs = [...walk(path.join(NAT, 'src'), ['.cpp']),
  ...walk(path.join(NAT, 'test', 'desk'), ['.cpp']).filter(s => !/(desk_main|world|clicks)\.cpp$/.test(s)),
  path.join(NAT, 'gfx', 'tools', 'shot.cpp'), path.join(NAT, 'bridge', 'view_ws.cpp'), path.join(NAT, 'bridge', 'view_stream.cpp')];   // shot.cpp uses BR-VIEW (as gfx/tools/build_shot.js)
const hdrs = [...walk(path.join(NAT, 'src'), ['.h', '.inc']), ...walk(path.join(NAT, 'test', 'desk'), ['.h'])];
const hNewest = Math.max(0, ...hdrs.map(h => fs.statSync(h).mtimeMs));
const FLAGS = ['/nologo', '/c', '/O2', '/std:c++20', '/EHsc', '/MT', '/utf-8', '/bigobj', '/W3', '/wd4244', '/wd4267', '/wd4996',
  '/wd4305', '/wd4005', '/wd4146', '/wd4838', '/D__INTELLISENSE__', '/DT154_DESK', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '/D_USE_MATH_DEFINES',
  '/FIinitializer_list', '/FIcstdint', '/I' + INC, '/I' + path.join(NAT, 'src', 'core'), '/I' + path.join(NAT, 'src'),
  '/I' + path.join(NAT, 'test', 'desk')];
const objName = s => path.relative(NAT, s).split(path.sep).join("_").replace(/.cpp$/, ".obj");
const jobs = srcs.map(s => ({ s, o: path.join(OBJ, objName(s)) }));
const todo = jobs.filter(j => !fs.existsSync(j.o) || fs.statSync(j.o).mtimeMs < Math.max(fs.statSync(j.s).mtimeMs, hNewest));
const keep = new Set(jobs.map(j => path.basename(j.o)));
for (const f of fs.readdirSync(OBJ)) if (f.endsWith('.obj') && !keep.has(f)) fs.unlinkSync(path.join(OBJ, f));
const excluded = [];
let fail = 0, running = 0, i = 0;
const N = Math.max(1, os.cpus().length);
function next(done) {
  if (i >= todo.length && running === 0) return done();
  while (running < N && i < todo.length) {
    const j = todo[i++]; running++;
    const p = cp.spawn('cl', [...FLAGS, j.s, '/Fo' + j.o], { shell: false });
    let out = '';
    p.stdout.on('data', d => out += d); p.stderr.on('data', d => out += d);
    p.on('close', code => {
      running--;
      const lines = out.split(/\r?\n/).filter(l => l && !/^\S+\.cpp$/.test(l.trim()) && !/warning C4/.test(l));
      if (lines.length && (code !== 0 || j.s.includes("gfx"))) console.log(lines.join('\n'));
      if (code !== 0) {
        try { fs.unlinkSync(j.o); } catch (e) { }
        if (!own(j.s) && !j.s.includes(path.join("test", "desk")) && !j.s.includes("shot.cpp")) excluded.push(j); else fail++;
      }
      next(done);
    });
  }
}
console.log(`gfx desk: ${srcs.length} sources, ${todo.length} to compile`);
next(() => {
  if (fail) { console.error(`gfx desk: ${fail} compile error(s)`); process.exit(1); }
  for (const j of excluded) console.log('EXCLUDED (sibling source does not compile): ' + path.relative(NAT, j.s));
  const exe = path.join(OUT, 'gfx_shot.exe');
  // sibling work in progress: objects of other streams that reference missing symbols are dropped and the link retried
  let r;
  for (let tries = 0; tries < 8; tries++) {
    r = cp.spawnSync('link', ['/nologo', '/OUT:' + exe, ...jobs.filter(j => !excluded.includes(j)).map(j => j.o)], { encoding: 'utf8' });
    if (r.status === 0) break;
    const bad = new Set();
    for (const m of (r.stdout || '').matchAll(/^(\S+\.obj) : error LNK2019/gm)) bad.add(m[1]);
    const drop = jobs.filter(j => bad.has(path.basename(j.o)) && !own(j.s) && !j.s.includes('shot.cpp') && !excluded.includes(j));
    if (!drop.length) break;
    for (const j of drop) { excluded.push(j); console.log('EXCLUDED (sibling source does not link): ' + path.relative(NAT, j.s)); }
  }
  if (r.status !== 0) { process.stdout.write(r.stdout || ''); process.stderr.write(r.stderr || ''); console.error('gfx desk: link failed'); process.exit(1); }
  console.log('gfx desk: ' + path.relative(NAT, exe));
});
