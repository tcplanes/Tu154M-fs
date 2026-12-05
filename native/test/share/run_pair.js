// Shared cockpit offline pair test: two Tu154M_Systems_mock.exe (HOST + SLAVE) against a live relay.
// The relay comes from the environment (never from a file in the tree): T154_SC_HOST, T154_SC_PORT [, T154_SC_PASS].
//   node run_pair.js [exe_dir]   -> out_host/, out_slave/, report on stdout (exit 1 on failure)
'use strict';
const cp = require('child_process'), fs = require('fs'), path = require('path');
const EXE = path.join(process.argv[2] || path.join(__dirname, '..', '..', 'build', 'bridge_share'), 'Tu154M_Systems_mock.exe');
const H = path.join(__dirname, 'out_host'), S = path.join(__dirname, 'out_slave');
for (const d of [H, S]) { fs.rmSync(d, { recursive: true, force: true }); fs.mkdirSync(d, { recursive: true }); }
if (!process.env.T154_SC_HOST || !process.env.T154_SC_PORT) { console.log('set T154_SC_HOST and T154_SC_PORT'); process.exit(2); }
const CFG = path.join(require('os').tmpdir(), 't154_pair_relay.cfg');
fs.writeFileSync(CFG, `host = ${process.env.T154_SC_HOST}
port = ${process.env.T154_SC_PORT}
` + (process.env.T154_SC_PASS ? `password = ${process.env.T154_SC_PASS}
` : ''));
process.on('exit', () => { try { fs.unlinkSync(CFG); } catch (e) {} });
const run = (dir, opts, extra) => cp.spawn(EXE, ['--mock', `pace=1;out=${dir};${opts}`, '--no-view', '--log-dir', dir, '--sc-cfg', CFG, ...extra], { stdio: ['ignore', 'pipe', 'pipe'] });
const logOf = dir => { try { return fs.readdirSync(dir).filter(f => f.endsWith('.log')).map(f => fs.readFileSync(path.join(dir, f), 'utf8')).join('\n'); } catch (e) { return ''; } };
const sleep = ms => new Promise(r => setTimeout(r, ms));
const done = p => new Promise(r => p.on('exit', c => r(c)));
const out = (p, tag) => { let b = ''; p.stdout.on('data', d => b += d); p.stderr.on('data', d => b += d); return () => b; };
(async () => {
  const host = run(H, `frames=1500;seq=${path.join(__dirname, 'host_seq.tsv')}`, ['--sc-host', '--sc-name', 'TestHost']);
  const hostOut = out(host);
  let code = null;
  for (let i = 0; i < 300 && !code; i++) { await sleep(100); const m = /session (\d{6}): HOST/.exec(logOf(H) + hostOut()); if (m) code = m[1]; }
  if (!code) { console.log('FAIL: host got no session code'); console.log(hostOut().slice(-3000)); host.kill(); process.exit(1); }
  console.log('host session', code);
  const slave = run(S, `frames=1100;seq=${path.join(__dirname, 'slave_seq.tsv')}`, ['--sc-join', code, '--sc-name', 'TestSlave', ...(process.env.TAKE ? ['--sc-take'] : [])]);
  const slaveOut = out(slave);
  const [hc, sc] = await Promise.all([done(host), done(slave)]);
  fs.writeFileSync(path.join(H, 'stdout.txt'), hostOut()); fs.writeFileSync(path.join(S, 'stdout.txt'), slaveOut());
  console.log('exit codes host', hc, 'slave', sc);
  const dump = d => { const m = new Map(); const f = path.join(d, 'bridge_lvars_end.tsv'); if (!fs.existsSync(f)) return m;
    for (const l of fs.readFileSync(f, 'utf8').split(/\r?\n/)) { const [k, v] = l.split('\t'); if (k && v !== undefined && !k.startsWith('#')) m.set(k, parseFloat(v)); } return m; };
  const hd = dump(H), sd = dump(S);
  console.log('L:vars host', hd.size, 'slave', sd.size);
  let ok = 0, bad = 0;
  const check = (c, what) => { console.log((c ? 'PASS ' : 'FAIL ') + what); c ? ok++ : bad++; };
  const both = (k, v) => check(hd.get(k) === v && sd.get(k) === v, `${k} = ${v} on host (${hd.get(k)}) and slave (${sd.get(k)})`);
  both('T154_switchers_eng_bat1_on', 1);           // slave click -> host -> slave
  both('T154_switchers_eng_bat2_on', 1);
  both('T154_switchers_eng_apu_start_mode', 1);    // host click -> slave
  // every cockpit-visible value (T154_ / T154X_ L:vars the module publishes): slave == host
  let same = 0, diff = 0; const diffs = [];
  for (const [k, v] of hd) { if (!/^T154X?_/.test(k) || !sd.has(k)) continue; const w = sd.get(k); if (Math.abs(v - w) <= 1e-3 * Math.max(1, Math.abs(v))) same++; else { diff++; diffs.push(`${k} host ${v} slave ${w}`); } }
  console.log(`published L:vars equal: ${same}, different: ${diff}`);
  fs.writeFileSync(path.join(__dirname, 'diffs.txt'), diffs.join('\n'));
  const sw = diffs.filter(d => /^T154_(switchers|buttons|covers|knobs|absu_|uns_)/.test(d));
  check(sw.length === 0, `every switch / button / cover / knob position equal (${sw.length} differ${sw.length ? ': ' + sw.slice(0, 5).join('; ') : ''})`);
  check(diff <= (same + diff) * 0.05, 'cockpit values equal within 5 % (the rest = needles / lamp ramps sampled at different instants, diffs.txt)');
  const sl = logOf(S) + slaveOut(), hl = logOf(H) + hostOut();
  check(/host state adopted/.test(sl), 'slave adopted the host state');
  check(/full state to crew/.test(hl), 'host sent the snapshot');
  check(sd.get('T154SC_MIR') === 1 && hd.get('T154SC_MIR') !== 1, 'slave mirror on (L:T154SC_MIR 1), host off');
  { const na = [...sd.keys()].filter(k => /^T154SC_A\d+$/.test(k)).length; check(na >= 40, `slave publishes the model mirror vars (${na})`); }
  console.log('mirror log: ' + ((sl.match(/mirror: [^\n]*/g) || []).slice(0, 6).join(' | ') || 'none (the mock sim has nothing to mirror)'));
  check(/avatar of TestHost( \(host\))? received/.test(sl), 'slave received the host avatar profile');
  check(/avatar of TestSlave received/.test(hl), 'host received the slave avatar profile');
  check(/state: uns_fms1 from the host/.test(sl) && /state: mfd_state from the host/.test(sl), 'slave got the host UNS / MFD state (plain-data regions)');
  { const ks = ['T154_uns_power', 'T154X_tu154b2_custom_efb_win_power']; console.log('efb/uns: ' + ks.map(k => k + ' host ' + hd.get(k) + ' slave ' + sd.get(k)).join(', ')); }
  check(/crew: .*TestHost.*TestSlave|crew: .*TestSlave.*TestHost/.test(sl), 'slave crew list has both names');
  if (process.env.TAKE) {   // --sc-take: the slave asks for yoke + throttles; the mock host never answers -> granted after 10 s
    check(/TestSlave asks for the yoke and throttles/.test(hl), 'host was asked for the yoke and throttles');
    check(/controls: TestSlave/.test(hl), 'yoke went to the slave (host log)');
    check(/throttles: TestSlave/.test(hl), 'throttles went to the slave (host log)');
    check(/YOU HAVE THE CONTROLS/.test(sl) && /YOU HAVE THE THROTTLES/.test(sl), 'slave told it has yoke and throttles');
  }
  // RC-21 avatars (05/12 user: "the whole avatar should move when I move in the cockpit"): each PC shows the OTHER pilot
  // at the right seat with head lean + whole-body movement + look direction (expected values: share_link.cpp avatars_publish)
  { const near = (m, k, v, tol = 0.01) => Math.abs((m.get(k) ?? NaN) - v) <= tol;
    const show = (m, s) => ['ON', 'YAW', 'PITCH', 'DX', 'DY', 'DZ', 'BX', 'BY', 'BZ'].map(x => x + ' ' + m.get('T154SC_AV' + s + '_' + x)).join(', ');
    console.log('host sees seat 1: ' + show(hd, 1)); console.log('slave sees seat 0: ' + show(sd, 0));
    check(near(hd, 'T154SC_AV1_DX', -0.25) && near(hd, 'T154SC_AV1_DY', 0.108) && near(hd, 'T154SC_AV1_DZ', 0.25), 'host: FO head leans 0.25 right / 0.11 up / 0.25 forward');
    check(near(hd, 'T154SC_AV1_BX', -0.185) && near(hd, 'T154SC_AV1_BY', 0) && near(hd, 'T154SC_AV1_BZ', 0.293), 'host: FO body moved 0.19 right + 0.29 forward (the rest of 0.4 / 0.5 m at 92 %; lean read relative to the FO seat)');
    check(near(hd, 'T154SC_AV1_PITCH', 20, 0.2), 'host: FO looks 20 deg up');
    check(near(sd, 'T154SC_AV0_ON', 1) && near(sd, 'T154SC_AV0_DZ', -0.25) && near(sd, 'T154SC_AV0_BZ', -0.837), 'slave: captain figure on, head -0.25 + body -0.84 back (1 m / 92 %)');
    check(near(sd, 'T154SC_AV0_YAW', -30, 0.2), 'slave: captain looks 30 deg right');
    check(!/sits in seat [23]/.test(hl + sl), 'nobody jumped to another seat'); }
  const tr = /traffic (\d+) KB\/s/.exec(hl);
  console.log('host traffic:', tr ? tr[0] : 'no line');
  console.log(`${ok} passed, ${bad} failed`);
  process.exit(bad ? 1 : 0);
})();
