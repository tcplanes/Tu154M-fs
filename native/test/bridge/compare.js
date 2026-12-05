// BR-TEST - bridge twin gate: Tu154M_Systems.exe on the SimLink mock vs the desk twin, same click replay.
//   node native/test/bridge/compare.js --desk <dir with clicks_lvars_end.tsv, clicks_events.tsv>
//                                      --exe  <dir with bridge_lvars_end.tsv, bridge_events.tsv> [--json out.json]
// PASS = same core frame count, every L:var equal (2582/2582), and the same module -> sim writes (A sets, K / H / B
// events) in the same core frame with the same values (order inside a frame is not compared).
'use strict';
const fs = require('fs'), path = require('path');
const av = process.argv.slice(2), opt = {};
for (let i = 0; i < av.length; i++) { const a = av[i]; if (a === '--desk') opt.desk = av[++i]; else if (a === '--exe') opt.exe = av[++i]; else if (a === '--json') opt.json = av[++i]; else { console.error('unknown option ' + a); process.exit(2); } }
if (!opt.desk || !opt.exe) { console.error('usage: compare.js --desk DIR --exe DIR [--json F]'); process.exit(2); }

function lvars(f) {
  const m = new Map(); let frames = -1;
  for (const l of fs.readFileSync(f, 'utf8').split(/\r?\n/)) { const t = l.split('\t'); if (t[0] === '#frames') frames = +t[1]; else if (t.length === 2) m.set(t[0], +t[1]); }
  return { m, frames };
}
// multi-parameter K events: the desk's RPN records "v idx (>K:2:NAME)" as name "2:NAME" with one popped value, the exe
// (sc_api -> SimLink key_event) as "NAME" with p[0]; for those names count events per frame and ignore the value
const MULTI = new Set();
function events(f) {
  const by = new Map(); let n = 0;
  for (const l of fs.readFileSync(f, 'utf8').split(/\r?\n/)) {
    if (!l || l[0] === '#') continue;
    let [fr, k, name, v] = l.split('\t');
    const mm = k === 'K' && /^\d+:(.+)$/.exec(name);
    if (mm) { name = mm[1]; MULTI.add(name); }
    const key = `${k}\t${name}\t${k === 'K' && MULTI.has(name) ? '*' : (+v).toPrecision(12)}`;
    if (!by.has(+fr)) by.set(+fr, new Map());
    const m = by.get(+fr); m.set(key, (m.get(key) || 0) + 1); n++;
  }
  return { by, n };
}
const eq = (a, b) => a === b || (Number.isNaN(a) && Number.isNaN(b)) || (a !== undefined && b !== undefined && Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(a)));
const fail = [], res = {};
const D = lvars(path.join(opt.desk, 'clicks_lvars_end.tsv')), X = lvars(path.join(opt.exe, 'bridge_lvars_end.tsv'));
if (D.frames !== X.frames) fail.push(`FRAMES: desk ${D.frames} core frames, exe ${X.frames}`);
const diff = [];
for (const [n, v] of D.m) if (!eq(v, X.m.get(n))) diff.push(`${n} desk ${v} exe ${X.m.get(n)}`);
const extra = [...X.m.keys()].filter(n => !D.m.has(n));
res.lvars = { compared: D.m.size, equal: D.m.size - diff.length, differ: diff.slice(0, 30), exeOnly: extra.slice(0, 30), exeOnlyCount: extra.length };
if (diff.length) fail.push(`LVARS: ${D.m.size - diff.length}/${D.m.size} equal, e.g. ${diff.slice(0, 3).join('; ')}`);
const DE = events(path.join(opt.desk, 'clicks_events.tsv')), XE = events(path.join(opt.exe, 'bridge_events.tsv'));
const ed = [];
for (const fr of new Set([...DE.by.keys(), ...XE.by.keys()])) {
  const a = DE.by.get(fr) || new Map(), b = XE.by.get(fr) || new Map();
  for (const k of new Set([...a.keys(), ...b.keys()])) if ((a.get(k) || 0) !== (b.get(k) || 0)) ed.push({ frame: fr, ev: k.replace(/\t/g, ' '), desk: a.get(k) || 0, exe: b.get(k) || 0 });
}
ed.sort((x, y) => x.frame - y.frame);
res.events = { desk: DE.n, exe: XE.n, differ: ed.length, first: ed.slice(0, 30) };
if (ed.length) fail.push(`EVENTS: ${ed.length} (frame, event) counts differ (desk ${DE.n}, exe ${XE.n}), first: frame ${ed[0].frame} ${ed[0].ev} desk ${ed[0].desk} exe ${ed[0].exe}`);
res.pass = !fail.length; res.fail = fail;
if (opt.json) fs.writeFileSync(opt.json, JSON.stringify(res, null, 1));
console.log(`BRIDGE TWIN ${res.pass ? 'PASS' : 'FAIL'}: ${X.frames} core frames, L:vars ${res.lvars.equal}/${res.lvars.compared} equal` +
  `${extra.length ? ` (+${extra.length} exe-only)` : ''}, events ${DE.n} desk / ${XE.n} exe, ${ed.length} differ`);
for (const f of fail) console.log('  ' + f);
process.exit(res.pass ? 0 : 1);
