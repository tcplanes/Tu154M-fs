// BR-TEST - bridge gate (native\test\run_bridge_gate.cmd; CORE runs it before the final build: "make sure the exe works").
// Never starts MSFS: the exe runs on the SimLink mock (test/bridge/mock_link.cpp).
//
// FAST (default, ~1 min): three exe runs in parallel, each in its own home/logs, the two with a view on their own port
//   CLICKS   desk click test; reused when its outputs are newer than t154n.exe (else run)
//   TWIN     Tu154M_Systems_mock.exe --mock "seq=..;twin=.." --fast --stats + view on: frames, 2582 L:vars and the module ->
//            sim writes / K events == desk; screens drawn once at the start and at the end (--linger)
//   VIEW_*   two WebSocket clients on that same TWIN run: panel / EFB end frames pixel-equal to the desk end renders
//   CRASH    mock crash=100: access violation -> log "CRASH:" + crash trail lines + logs\crash_*.dmp (> 0 B)
//   PERF     scen/perf.lua QUICK (cold & dark, batteries + GPU, busy screens; no engine start), 3 s per phase, not paced,
//            both clients: exe --stats per phase (core / draw / view ms, tiles and KB per sim second) -> perf_report.md.
//            Runs next to TWIN, so its ms are indicative; --full gives real-time numbers.
//   LOG_*    systems.log of every exe run: "Tu-154M loaded", a "status:" line (runs > 10 s), no "CRASH", "exit (ok)", code 0
// FULL (--full, ~13 min): one run after the other: CLICKS fresh, STANDIN (the mock under the desk build's host loop ==
//   desk), TWIN --no-view, VIEW (separate replay, draw every 30th frame), CRASH, PERF in real time (mock pace=1, 30 s
//   per phase, APU + engine start + taxi phase).
// Options: --full --exe F (default native/build/bridge/Tu154M_Systems_mock.exe, env T154_BRIDGE_EXE) --reuse (keep CLICKS)
//   --no-view --no-perf --no-crash --standin-only --port N (47165, not the installed exe's 47155; fast PERF uses N+1) --linger S (fast 2, full 10)
//   --perf-hold S (fast 3, full 30) --view-every N (full VIEW, 30)
// Exit 0 = every step that ran PASSED. Output: native/test/out[_TAG]/bridge/ (gate.txt, perf_report.md, one dir per step)
'use strict';
const fs = require('fs'), path = require('path'), cp = require('child_process');
const ROOT = path.join(__dirname, '..', '..', '..');
process.chdir(ROOT);
const T0 = Date.now();
const TAG = (process.env.NATIVE_TAG || '').trim();
const TOUT = path.join('native', 'test', 'out' + (TAG ? '_' + TAG : ''));
const DESK = path.join('native', 'build', 'desk' + (TAG ? '_' + TAG : ''), 't154n.exe');
const B = path.join(TOUT, 'bridge');
const av = process.argv.slice(2);
const opt = { exe: process.env.T154_BRIDGE_EXE || path.join('native', 'build', 'bridge', 'Tu154M_Systems_mock.exe'), port: 47165, viewEvery: 30 };
for (let i = 0; i < av.length; i++) {
  const a = av[i];
  if (a === '--exe') opt.exe = av[++i]; else if (a === '--reuse') opt.reuse = true; else if (a === '--no-view') opt.noView = true;
  else if (a === '--full') opt.full = true;
  else if (a === '--no-perf') opt.noPerf = true; else if (a === '--no-crash') opt.noCrash = true; else if (a === '--standin-only') opt.standinOnly = true;
  else if (a === '--port') opt.port = +av[++i]; else if (a === '--linger') opt.linger = +av[++i]; else if (a === '--perf-hold') opt.perfHold = +av[++i];
  else if (a === '--view-every') opt.viewEvery = +av[++i];
  else { console.error('unknown option ' + a); process.exit(2); }
}
if (opt.linger === undefined) opt.linger = opt.full ? 10 : 2;
if (opt.perfHold === undefined) opt.perfHold = opt.full ? 30 : 3;
fs.mkdirSync(B, { recursive: true });
const summary = [], results = {};
const say = (k, ok, msg) => { results[k] = ok; const l = `${ok ? 'PASS' : 'FAIL'}  ${k.padEnd(10)} ${msg}`; summary.push(l); console.log(l); };
const freshDir = d => { fs.rmSync(d, { recursive: true, force: true }); fs.mkdirSync(d, { recursive: true }); return path.resolve(d); };
const run = (cmd, args, env, o = {}) => cp.spawnSync(cmd, args, { encoding: 'utf8', env: { ...process.env, ...env }, maxBuffer: 1 << 28, ...o });
const last = (s, n = 3) => (s || '').trim().split(/\r?\n/).slice(-n).join(' | ');
const hex = c => (c === null || c === undefined) ? String(c) : c < 0 ? '0x' + (c >>> 0).toString(16).toUpperCase() : String(c);
const secs = ms => (ms / 1000).toFixed(0) + ' s';
const mtime = f => fs.existsSync(f) ? fs.statSync(f).mtimeMs : 0;

// one exe run on the mock in its own home (fresh \work\ and logs); resolves { code, out, ms, log }
function exeRun(dir, mockOpts, args, env = {}) {
  const home = freshDir(path.join(dir, 'home'));
  const t0 = Date.now();
  return new Promise(res => {
    const c = cp.spawn(path.resolve(opt.exe), ['--mock', mockOpts, '--log-dir', path.resolve(dir, 'logs'), ...args],
      { env: { ...process.env, T154_BRIDGE_HOME: home, ...env }, stdio: ['ignore', 'pipe', 'pipe'] });
    let out = ''; c.stdout.on('data', d => out += d); c.stderr.on('data', d => out += d);
    c.on('close', code => {
      fs.writeFileSync(path.join(dir, 'exe_output.txt'), out);
      const lf = path.join(dir, 'logs', 'systems.log');
      res({ code, out, ms: Date.now() - t0, log: fs.existsSync(lf) ? fs.readFileSync(lf, 'utf8') : null, logFile: lf });
    });
  });
}
// CORE's log checks (a) "Tu-154M loaded" and a status line (every 10 s: only for runs longer than that), (b) no CRASH
// line; + a clean exit
function logCheck(name, r, needStatus) {
  if (r.log === null) return say('LOG_' + name, false, 'no systems.log: ' + r.logFile);
  const miss = [];
  const st = needStatus && r.ms > 10500;
  if (!/Tu-154M loaded/.test(r.log)) miss.push('"Tu-154M loaded"');
  if (st && !/\] status: /.test(r.log)) miss.push('"status:" line');
  const crash = r.log.split(/\r?\n/).filter(l => /CRASH/.test(l));
  if (crash.length) miss.push(`CRASH line: ${crash[0]}`);
  if (!/exit \(ok\)/.test(r.log)) miss.push('"exit (ok)"');
  if (r.code !== 0) miss.push(`exit code ${hex(r.code)}`);
  say('LOG_' + name, !miss.length, miss.length ? miss.join('; ') : `${r.log.split(/\r?\n/).length} lines, loaded${st ? ' + status' : ''} + exit (ok), exit code 0`);
}
function viewClient(dir, g, port, extra) {
  const name = g ? 'efb' : 'panel';
  const args = [path.join(__dirname, 'view_client.js'), '--url', `ws://127.0.0.1:${port}/`, '--gauge', String(g), '--wait', '120', '--seconds', '7200',
    '--json', path.join(dir, `view_${name}.json`), ...extra(name)];
  return new Promise(res => { const c = cp.spawn(process.execPath, args, { stdio: ['ignore', 'pipe', 'pipe'] }); let out = ''; c.stdout.on('data', d => out += d); c.stderr.on('data', d => out += d); c.on('close', code => res({ code, out, name })); });
}

const seq = path.resolve(TOUT, 'clicks_seq.tsv'), twin = path.resolve(TOUT, 'clicks_lvars_end.tsv');
const compare = o => run(process.execPath, [path.join(__dirname, 'compare.js'), '--desk', TOUT, '--exe', o, '--json', path.join(o, 'compare.json')]);
const endShots = o => n => ['--out', path.join(o, `view_end_${n}.png`), '--compare', path.resolve(TOUT, `clicks_end_${n}.png`)];

// ---- steps (each returns a function that reports, so parallel runs still print in a fixed order) ------------------------
async function stepTwin(withView) {
  const o = path.join(B, 'twin');
  freshDir(o);
  const port = opt.port;
  const cl = withView ? [0, 1].map(g => viewClient(o, g, port, endShots(o))) : [];
  // view on: draw at frame 0 (draw-every huge) and the final frame at --linger -> the end frames for VIEW_*
  const va = withView ? ['--view-port', String(port), '--draw-every', '1000000000', '--linger', String(opt.linger)] : ['--no-view'];
  const r = await exeRun(o, `seq=${seq};twin=${twin};out=${path.resolve(o)}`, ['--fast', '--stats', path.resolve(o, 'stats.tsv'), ...va]);
  const c = compare(o);
  const v = await Promise.all(cl);
  return () => {
    say('TWIN', r.code === 0 && c.status === 0, `${last(c.stdout, 3)} (exe exit ${hex(r.code)}, ${secs(r.ms)})`);
    for (const x of v) say(`VIEW_${x.name.toUpperCase()}`, x.code === 0 && r.code === 0, last(x.out, 2));
    logCheck('TWIN', r, true);
  };
}
async function stepView() {   // full: a separate replay with the screens streamed every 30th frame
  const o = path.join(B, 'view');
  freshDir(o);
  const cl = [0, 1].map(g => viewClient(o, g, opt.port, endShots(o)));
  const r = await exeRun(o, `seq=${seq};twin=${twin};out=${path.resolve(o)}`, ['--fast', '--view-port', String(opt.port), '--draw-every', String(opt.viewEvery), '--linger', String(opt.linger)]);
  const v = await Promise.all(cl);
  return () => {
    for (const x of v) say(`VIEW_${x.name.toUpperCase()}`, x.code === 0 && r.code === 0, `${last(x.out, 2)}${r.code ? ` (exe exit ${hex(r.code)})` : ''}`);
    logCheck('VIEW', r, false);
  };
}
async function stepCrash() {
  const o = path.join(B, 'crash');
  freshDir(o);
  const r = await exeRun(o, `frames=${opt.full ? 600 : 150};crash=${opt.full ? 300 : 100};out=${path.resolve(o)}`, ['--no-view', '--fast']);
  const lines = (r.log || '').split(/\r?\n/);
  const ci = lines.findIndex(l => /CRASH:/.test(l));
  const trail = ci < 0 ? [] : lines.slice(ci + 1).filter(l => /\[trail\]/.test(l));
  const dmp = fs.existsSync(path.join(o, 'logs')) ? fs.readdirSync(path.join(o, 'logs')).filter(f => /^crash_.*\.dmp$/.test(f)) : [];
  const dsz = dmp.length ? fs.statSync(path.join(o, 'logs', dmp[0])).size : 0;
  const ok = r.code !== 0 && ci >= 0 && trail.length > 0 && trail.some(l => /crash test/.test(l)) && dsz > 0;
  return () => say('CRASH', ok, `exit ${hex(r.code)}, ${ci >= 0 ? 'CRASH: line' : 'NO CRASH: line'}, ${trail.length} trail lines${trail.some(l => /crash test/.test(l)) ? ' (last step = the crash test)' : ''}, dump ${dmp[0] || 'MISSING'} ${dsz} B, ${secs(r.ms)}`);
}
async function stepPerf() {
  const o = path.join(B, 'perf');
  freshDir(o);
  const port = opt.full ? opt.port : opt.port + 1;
  const cl = opt.noView ? [] : [0, 1].map(g => viewClient(o, g, port, () => []));
  const mo = `scen=${path.resolve('native/test/scen/perf.lua')};marks=${path.resolve(o, 'marks.txt')};results=${path.resolve(o, 'results.txt')};out=${path.resolve(o)}` +
    (opt.full ? `;pace=1;stats=${path.resolve(o, 'frame_stats.tsv')}` : '');
  const r = await exeRun(o, mo, [...(opt.full ? [] : ['--fast']), '--stats', path.resolve(o, 'stats.tsv'), ...(opt.noView ? ['--no-view'] : ['--view-port', String(port), '--linger', '1'])],
    { T154_PERF_HOLD_S: String(opt.perfHold), T154_PERF_QUICK: opt.full ? '0' : '1' });
  await Promise.all(cl);
  const md = path.join(B, 'perf_report.md');
  const boot = (/boot at (\d+)/.exec(fs.existsSync(path.join(o, 'bridge_mock.txt')) ? fs.readFileSync(path.join(o, 'bridge_mock.txt'), 'utf8') : '') || [0, 90])[1];
  const res = fs.existsSync(path.join(o, 'results.txt')) ? fs.readFileSync(path.join(o, 'results.txt'), 'utf8').split(/\r?\n/).filter(Boolean) : [];
  const bad = res.filter(l => !/^PASS/.test(l));
  // view client per-second bins mean something only in real time (full); fast: tiles / KB per sim second from exe --stats
  const p = fs.existsSync(path.join(o, 'stats.tsv')) ? run(process.execPath, [path.join(__dirname, 'perf.js'), '--stats', path.join(o, 'stats.tsv'), '--host-frames', '--marks', path.join(o, 'marks.txt'),
    '--boot-frames', String(boot), ...(opt.noView || !opt.full ? [] : ['--view', path.join(o, 'view_panel.json'), '--view', path.join(o, 'view_efb.json')]), '--md', md, '--json', path.join(B, 'perf_report.json')])
    : { status: 1, stdout: 'no stats.tsv' };
  return () => {
    say('PERF', r.code === 0 && p.status === 0 && res.length > 0 && !bad.length,
      p.status !== 0 ? last(p.stdout + p.stderr) : `${opt.full ? 'real time' : 'quick, not paced'}: report ${md}, scenario ${res.length - bad.length}/${res.length}${bad.length ? ' (' + bad[0] + ')' : ''} (exe exit ${hex(r.code)}, ${secs(r.ms)})`);
    logCheck('PERF', r, true);
  };
}

(async () => {
  // ---- CLICKS -------------------------------------------------------------------------------------------------------
  const have = fs.existsSync(path.join(TOUT, 'clicks_events.tsv')) && fs.existsSync(path.join(TOUT, 'clicks_end_panel.png')) && fs.existsSync(path.join(TOUT, 'clicks_end_efb.png'));
  const fresh = have && mtime(path.join(TOUT, 'clicks_events.tsv')) > mtime(DESK);
  if (opt.full ? !(opt.reuse && have) : !((opt.reuse && have) || fresh)) {
    const t0 = Date.now();
    const r = run('cmd', ['/c', path.join('native', 'test', 'run_clicks.cmd')], { T154_CLICKS_SHOTS: path.resolve(TOUT) });
    const sumf = path.join(TOUT, 'clicks_summary.txt');
    const s = fs.existsSync(sumf) ? fs.readFileSync(sumf, 'utf8').split(/\r?\n/)[0] : last(r.stdout + r.stderr);
    say('CLICKS', r.status === 0 && /PASS/.test(s), `${s} (${secs(Date.now() - t0)})`);
    if (r.status !== 0) return done();
  } else say('CLICKS', true, `reused ${TOUT} (newer than ${DESK})`);

  // ---- STANDIN (full only: checks the mock itself under the desk build's host loop) ----------------------------------
  if (opt.full || opt.standinOnly) {
    const o = path.join(B, 'standin');
    freshDir(o);
    const work = freshDir(path.join(o, 'work'));
    const r = run(DESK, ['bridge-mock', `seq=${seq};twin=${twin};out=${path.resolve(o)}`], { T154_DESK_WORK: work });
    const c = compare(o);
    say('STANDIN', r.status === 0 && c.status === 0, last(c.stdout, 3) || last(r.stderr));
  }
  if (opt.standinOnly) return done();
  if (!fs.existsSync(opt.exe)) { say('TWIN', false, `exe missing: ${opt.exe} (native\\build\\build_bridge.cmd --mock)`); return done(); }

  if (opt.full) {
    for (const s of [() => stepTwin(false), ...(opt.noView ? [] : [stepView]), ...(opt.noCrash ? [] : [stepCrash]), ...(opt.noPerf ? [] : [stepPerf])]) (await s())();
  } else {
    const rep = await Promise.all([stepTwin(!opt.noView), ...(opt.noCrash ? [] : [stepCrash()]), ...(opt.noPerf ? [] : [stepPerf()])]);
    for (const f of rep) f();
  }
  done();
})().catch(e => { say('GATE', false, e.stack || String(e)); done(); });

function done() {
  const ok = Object.values(results).every(Boolean);
  const head = `BRIDGE GATE ${ok ? 'PASS' : 'FAIL'} ${opt.full ? 'FULL' : 'FAST'} (${new Date().toISOString().slice(0, 16)}, ${secs(Date.now() - T0)} wall, exe ${opt.exe})`;
  fs.writeFileSync(path.join(B, 'gate.txt'), [head, ...summary].join('\n') + '\n');
  console.log(head);
  process.exit(ok ? 0 : 1);
}
