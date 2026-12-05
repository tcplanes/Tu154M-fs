// XTLUA stream: show datarefs frame by frame from the native and Lua reference traces (xt_refdiff.cmd output).
//   node native/tools/xt_trace.js <substring|re:regex> [fromFrame] [toFrame] [refdir]
// Prints one line per frame where any matching dataref changes on either side: frame  name  native | lua
'use strict';
const fs = require('fs'), path = require('path');
const [, , pat, from = '-1', to = '1e9', dir = path.join(__dirname, '..', 'build', 'desk_xtlua', 'ref')] = process.argv;
const re = pat.startsWith('re:') ? new RegExp(pat.slice(3)) : null;
const match = n => re ? re.test(n) : n.includes(pat);
function load(f) {   // frame -> {name: value}; 'boot' = -1
  const out = new Map(); let fr = null;
  for (const l of fs.readFileSync(f, 'utf8').split(/\r?\n/)) {
    if (l.startsWith('F ')) { const t = l.slice(2).trim(); fr = t === 'boot' ? -1 : +t; continue; }
    const e = l.indexOf('=');
    if (e < 0 || fr === null) continue;
    const n = l.slice(0, e);
    if (!match(n)) continue;
    if (!out.has(fr)) out.set(fr, {});
    out.get(fr)[n] = l.slice(e + 1);
  }
  return out;
}
const N = load(path.join(dir, 'native_trace.txt')), L = load(path.join(dir, 'lua_trace.txt'));
const frames = [...new Set([...N.keys(), ...L.keys()])].sort((a, b) => a - b).filter(f => f >= +from && f <= +to);
const curN = {}, curL = {};
for (const f of frames) {
  const n = N.get(f) || {}, l = L.get(f) || {};
  Object.assign(curN, n); Object.assign(curL, l);
  for (const k of [...new Set([...Object.keys(n), ...Object.keys(l)])].sort()) {
    const a = curN[k] ?? '-', b = curL[k] ?? '-';
    console.log(`${String(f === -1 ? 'boot' : f).padStart(5)}  ${k}  ${a} | ${b}${a === b ? '' : '   <>'}`);
  }
}
