// BR-SC gate: the whole module (native/src minus files_desk.cpp) + the bridge files + test/desk/rpn.cpp compiled /MD (the
// SimConnect SDK libs are /MD) and linked against SimConnect's static lib with a stub main -> every MSFS API symbol the
// module imports must resolve without msfs_mock.cpp. Run through link_check.cmd (MSVC env). Out: native/build/bridge_sc/md.
'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');
const NAT = path.join(__dirname, '..', '..');
const OUT = path.join(NAT, 'build', 'bridge_sc', 'md');
const INC = path.join(NAT, 'build', 'desk', 'inc');   // desk-safe SDK header copy (native/test/build_desk.cmd)
const SC = 'C:\\MSFS 2024 SDK\\SimConnect SDK';
fs.mkdirSync(OUT, { recursive: true });
if (!fs.existsSync(path.join(INC, 'MSFS'))) { console.error('run native/test/build_desk.cmd once (SDK header copy)'); process.exit(2); }
function walk(d, acc = []) { for (const e of fs.readdirSync(d, { withFileTypes: true })) { const p = path.join(d, e.name); if (e.isDirectory()) walk(p, acc); else if (e.name.endsWith('.cpp')) acc.push(p); } return acc; }
const stub = path.join(OUT, 'stub_main.cpp');
fs.writeFileSync(stub, [   // host_main.cpp (CORE) stand-ins: main + the host symbols the module / bridge call
  '#include "simlink.h"',
  'namespace t154 { namespace bridge {',
  'void host_log(const char *, const char *) {}',
  'void host_crumb(const char *) {}',
  'void host_logf(const char *, const char *, ...) {}',
  'SimLink *link() { return nullptr; }',
  '} }',
  'int main() { return 0; }', ''].join('\n'));
const srcs = [...walk(path.join(NAT, 'src')).filter(s => !/files_desk\.cpp$/.test(s)),
  ...['sc_api', 'sc_keys', 'sc_tcas', 'files_net', 'sc_link'].map(n => path.join(NAT, 'bridge', n + '.cpp')),
  path.join(NAT, 'test', 'desk', 'rpn.cpp'), stub];
const hdrNewest = Math.max(...[...walk(path.join(NAT, 'src')), ...fs.readdirSync(path.join(NAT, 'bridge')).map(f => path.join(NAT, 'bridge', f))]
  .concat(fs.readdirSync(path.join(NAT, 'src', 'core')).map(f => path.join(NAT, 'src', 'core', f))).filter(f => fs.statSync(f).isFile()).map(f => fs.statSync(f).mtimeMs));
const FLAGS = ['/nologo', '/c', '/O2', '/std:c++20', '/EHsc', '/MD', '/utf-8', '/bigobj', '/W3', '/wd4244', '/wd4267', '/wd4996', '/wd4305', '/wd4005', '/wd4146',
  '/D__INTELLISENSE__', '/DT154_DESK', '/DT154_BRIDGE', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '/FIinitializer_list', '/FIcstdint',
  '/FI' + path.join(NAT, 'test', 'desk', 'compat.h'), '/I' + INC, '/I' + path.join(NAT, 'src', 'core'), '/I' + path.join(NAT, 'src'),
  '/I' + path.join(NAT, 'bridge'), '/I' + path.join(SC, 'include')];
const objOf = s => path.join(OUT, path.relative(NAT, s).replace(/[\\/:]/g, '_').replace(/\.cpp$/, '.obj'));
const todo = srcs.filter(s => !fs.existsSync(objOf(s)) || fs.statSync(objOf(s)).mtimeMs < Math.max(fs.statSync(s).mtimeMs, hdrNewest));
let fail = 0, i = 0, run = 0;
const N = os.cpus().length;
console.log(`link_check: ${srcs.length} sources, ${todo.length} to compile (/MD)`);
function next() {
  if (i >= todo.length && run === 0) return done();
  while (run < N && i < todo.length) {
    const s = todo[i++]; run++;
    const p = cp.spawn('cl', [...FLAGS, s, '/Fo' + objOf(s)]);
    let o = ''; p.stdout.on('data', d => o += d); p.stderr.on('data', d => o += d);
    p.on('close', c => { run--; if (c) { fail++; console.log(o.split(/\r?\n/).filter(l => /error/.test(l)).slice(0, 5).join('\n')); } next(); });
  }
}
function done() {
  if (fail) { console.error(`link_check: ${fail} compile error(s)`); process.exit(1); }
  const r = cp.spawnSync('link', ['/nologo', '/OUT:' + path.join(OUT, 'link_check.exe'), ...srcs.map(objOf), path.join(SC, 'lib', 'static', 'SimConnect.lib'),
    'winhttp.lib', 'ws2_32.lib', 'shlwapi.lib', 'user32.lib', 'advapi32.lib', 'ole32.lib', 'shell32.lib'], { encoding: 'latin1' });
  const out = (r.stdout || '') + (r.stderr || '');
  const unres = [...new Set([...out.matchAll(/LNK20(?:01|19)[^\n]*?(?:symbol|symbol zewn.trzny) ("[^"]*"|\S+)/g)].map(m => m[1]))];
  if (r.status !== 0) { console.log(out.split(/\r?\n/).filter(l => /error/.test(l)).slice(0, 40).join('\n')); console.error(`link_check: FAIL (${unres.length} unresolved)`); process.exit(1); }
  console.log('link_check: PASS - all module imports resolve (' + path.relative(NAT, path.join(OUT, 'link_check.exe')) + ')');
}
next();
