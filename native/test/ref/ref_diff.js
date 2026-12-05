// TEST stream: native vs Lua reference, per dataref per frame (traces in the host/tests/diff_state.lua format:
// "F <tag>" then changed "name=value" lines; tag "boot" = state before the first frame, then core frame numbers).
// Compares every dataref both sides have, at every common frame: exact for integers, 1e-9 relative for floats,
// arrays element-wise. Reports the first divergence per dataref (click targets first), sorted by frame.
//   node native/test/ref/ref_diff.js <native_trace> <lua_trace> [clicks_report.csv|-] [out_prefix]
//        [--stream NAME] [--only REGEX] [--marks marks.tsv]
// --stream: only the datarefs of a port stream (native/test/data/streams.tsv); --only: only names matching REGEX;
// --marks: scenario phase markers ("frame<TAB>label", t154n scen --marks) -> phase of each first divergence.
'use strict';
const fs = require('fs'), path = require('path');
const pos = [], opt = {};
for (let i = 2; i < process.argv.length; i++) {
  const a = process.argv[i];
  if (a === '--stream' || a === '--only' || a === '--marks') opt[a.slice(2)] = process.argv[++i];
  else pos.push(a);
}
const [nat, lua, rep, outp] = pos;
const ROOT = path.join(__dirname, '..', '..', '..');
const filt = [];   // regexes; a name passes when any matches (empty = all)
if (opt.stream) {
  const want = opt.stream.toLowerCase();
  let xt = null;
  for (const l of fs.readFileSync(path.join(ROOT, 'native', 'test', 'data', 'streams.tsv'), 'utf8').split(/\r?\n/)) {
    if (!l || l[0] === '#') continue;
    const [st, re] = l.split('\t');
    if (!st || st.toLowerCase() !== want) continue;
    if (re === '@xt') {
      xt = xt || new Set(Object.entries(require(path.join(ROOT, 'native', 'src', 'gen', 'drefs.json')).custom).filter(([, v]) => v.xt).map(([k]) => k));
      filt.push({ test: n => xt.has(n.replace(/\[\d+\]$/, '')) });
    } else filt.push(new RegExp(re));
  }
  if (!filt.length) { console.error('ref_diff: no lines for stream ' + opt.stream + ' in native/test/data/streams.tsv'); process.exit(2); }
}
const only = opt.only ? new RegExp(opt.only) : null;
const keep = n => (!filt.length || filt.some(r => r.test(n))) && (!only || only.test(n));
const marks = [];
if (opt.marks && fs.existsSync(opt.marks))
  for (const l of fs.readFileSync(opt.marks, 'utf8').split(/\r?\n/)) { const [f, lab] = l.split('\t'); if (lab) marks.push([Number(f), lab]); }
const phase = f => { let p = marks.length ? 'start' : ''; for (const [mf, lab] of marks) if (mf <= f) p = lab; return p; };
if (!nat || !lua) { console.error('usage: ref_diff.js <native_trace> <lua_trace> [clicks_report.csv] [out_prefix]'); process.exit(2); }
const OUT = (outp || path.join(path.dirname(nat), 'ref_diff')) + (opt.stream ? '_' + opt.stream.toLowerCase() : '');

function* frames(file) {   // yields [tag, Map(name -> text)] (changes of that frame)
  const s = fs.readFileSync(file, 'utf8');
  let tag = null, ch = new Map(), i = 0;
  while (i < s.length) {
    let j = s.indexOf('\n', i); if (j < 0) j = s.length;
    const line = s.charCodeAt(j - 1) === 13 ? s.slice(i, j - 1) : s.slice(i, j);
    i = j + 1;
    if (line.startsWith('F ')) { if (tag !== null) yield [tag, ch]; tag = line.slice(2); ch = new Map(); continue; }
    const e = line.indexOf('=');
    if (e > 0) ch.set(line.slice(0, e), line.slice(e + 1));
  }
  if (tag !== null) yield [tag, ch];
}
const num = t => (t === undefined ? undefined : t.startsWith('{') ? t.slice(1, -1).split(',').filter(x => x !== '').map(Number) : Number(t));
function same(a, b) {
  if (a === b) return true;
  const x = num(a), y = num(b);
  const eq = (p, q) => p === q || (Number.isFinite(p) && Number.isFinite(q) && Math.abs(p - q) <= 1e-9 * Math.max(1, Math.abs(p), Math.abs(q)))
    || (Number.isNaN(p) && Number.isNaN(q));
  if (Array.isArray(x) || Array.isArray(y)) {
    const X = Array.isArray(x) ? x : [x], Y = Array.isArray(y) ? y : [y];
    if (X.length !== Y.length) return false;
    for (let k = 0; k < X.length; k++) if (!eq(X[k], Y[k])) return false;
    return true;
  }
  return eq(x, y);
}

const targets = new Set();
if (rep && rep !== '-' && fs.existsSync(rep)) {
  for (const l of fs.readFileSync(rep, 'utf8').split(/\r?\n/).slice(1)) { const n = l.split(',')[0]; if (n) targets.add(n.replace(/^"|"$/g, '')); }
}
const fn = frames(nat), fl = frames(lua);
const N = new Map(), Lm = new Map();
const first = new Map();     // name -> {frame, n, l}
const divNow = new Set();
let nf = 0, common = new Set(), lastTag = '';
const pending = new Set();   // keys changed in frames only one side dumped
let a = fn.next(), b = fl.next();
const tagNum = t => (t === 'boot' ? 0 : Number(t));
while (!a.done && !b.done) {
  const ta = tagNum(a.value[0]), tb = tagNum(b.value[0]);
  if (ta < tb) { for (const [k, v] of a.value[1]) { N.set(k, v); pending.add(k); } a = fn.next(); continue; }
  if (tb < ta) { for (const [k, v] of b.value[1]) { Lm.set(k, v); pending.add(k); } b = fl.next(); continue; }
  const changed = new Set([...a.value[1].keys(), ...b.value[1].keys(), ...pending]);
  pending.clear();
  for (const [k, v] of a.value[1]) N.set(k, v);
  for (const [k, v] of b.value[1]) Lm.set(k, v);
  const check = nf === 0 ? new Set([...N.keys()].filter(k => Lm.has(k))) : changed;
  for (const k of check) {
    if (!N.has(k) || !Lm.has(k) || !keep(k)) continue;
    common.add(k);
    if (same(N.get(k), Lm.get(k))) { divNow.delete(k); continue; }
    divNow.add(k);
    if (!first.has(k)) first.set(k, { frame: a.value[0], n: N.get(k), l: Lm.get(k) });
  }
  nf++; lastTag = a.value[0];
  a = fn.next(); b = fl.next();
}
const rows = [...first.entries()].map(([k, v]) => ({ name: k, ...v, f: tagNum(v.frame), ph: phase(tagNum(v.frame)), target: targets.has(k), end: divNow.has(k) ? 'diff' : 'equal' }));
rows.sort((x, y) => (y.target - x.target) || (x.f - y.f) || (x.name < y.name ? -1 : 1));
const tgtCommon = [...common].filter(k => targets.has(k)).length;
const tgtDiv = rows.filter(r => r.target).length;
const scope = (opt.stream ? ` [stream ${opt.stream}]` : '') + (opt.only ? ` [only ${opt.only}]` : '');
const sum = [
  `REFDIFF${scope} ${common.size - first.size}/${common.size} datarefs identical over ${nf} common frames (last ${lastTag}); click targets ${tgtCommon - tgtDiv}/${tgtCommon} identical`,
  rows.length ? `  first divergence: frame ${rows.slice().sort((x, y) => x.f - y.f)[0].frame} ${rows.slice().sort((x, y) => x.f - y.f)[0].name}` : '  no divergence',
  `  still different at the end: ${divNow.size}`,
];
if (marks.length) {
  const per = new Map();
  for (const r of rows) per.set(r.ph, (per.get(r.ph) || 0) + 1);
  sum.push('  first divergences per phase: ' + [...new Set(['start', ...marks.map(m => m[1])])].map(p => `${p} ${per.get(p) || 0}`).join(', '));
}
const lines = [...sum, '', 'first divergences (click targets first, then by frame):  frame  name  native | lua  [end state]'];
for (const r of rows.slice(0, 400)) lines.push(`${r.target ? 'T' : ' '} ${String(r.frame).padStart(6)}${r.ph ? ' ' + r.ph.padEnd(14) : ''}  ${r.name}  ${r.n.slice(0, 60)} | ${r.l.slice(0, 60)}  [${r.end}]`);
fs.writeFileSync(OUT + '.txt', lines.join('\n') + '\n');
fs.writeFileSync(OUT + '.csv', 'name,target,first_frame,phase,native,lua,end\n' + rows.map(r => [r.name, r.target ? 1 : 0, r.frame, r.ph, JSON.stringify(r.n), JSON.stringify(r.l), r.end].join(',')).join('\n') + '\n');
console.log(sum.join('\n'));
console.log(`  -> ${path.relative(process.cwd(), OUT)}.txt / .csv`);
