// LuaJIT/5.2 goto -> Lua 5.1 rewrite for the patterns used in xp154 (3 files). Prints the result to stdout or writes <out>.
//  rule A: `goto L` is the last statement of an if-block (`goto L end`) and `::L::` is at the depth of that `if`
//          -> `else` ... `end` (the code between the if and the label becomes the else branch)
//  rule A': as A, label one level up right after the enclosing if-chain's end (continue at the end of a loop body)
//  rule B: `goto L` (+ `end`) inside an if directly in a loop, `::L::` right after that loop's `end` -> `break`
//  unused labels are removed. Anything else -> error (exit 2).
// usage: node goto51.js <in.lua> [out.lua]
const fs = require('fs');
const [inf, outf] = process.argv.slice(2);
let src = fs.readFileSync(inf, 'utf8');
// tokenizer that skips strings/comments, returns words with positions
function tokens(s) {
  const out = []; let i = 0;
  while (i < s.length) {
    const c = s[i];
    if (c === '-' && s[i + 1] === '-') {
      const m = s.slice(i + 2).match(/^\[(=*)\[/);
      if (m) { const close = ']' + m[1] + ']'; const j = s.indexOf(close, i + 2 + m[0].length); i = j < 0 ? s.length : j + close.length; }
      else { const j = s.indexOf('\n', i); i = j < 0 ? s.length : j; }
      continue;
    }
    if (c === '"' || c === "'") { let j = i + 1; while (j < s.length && s[j] !== c) { if (s[j] === '\\') j++; j++; } i = j + 1; continue; }
    if (c === '[') { const m = s.slice(i).match(/^\[(=*)\[/); if (m) { const close = ']' + m[1] + ']'; const j = s.indexOf(close, i + m[0].length); i = j < 0 ? s.length : j + close.length; continue; } }
    if (c === ':' && s[i + 1] === ':') { const m = s.slice(i).match(/^::\s*([A-Za-z_]\w*)\s*::/); if (m) { out.push({ t: 'label', v: m[1], p: i, e: i + m[0].length }); i += m[0].length; continue; } }
    if (/[A-Za-z_]/.test(c)) { const m = s.slice(i).match(/^[A-Za-z_]\w*/); out.push({ t: 'w', v: m[0], p: i, e: i + m[0].length }); i += m[0].length; continue; }
    i++;
  }
  return out;
}
const T = tokens(src);
let d = 0; const stack = [];
for (const t of T) {
  t.d = d;
  if (t.t === 'w') {
    if (['if', 'do', 'function', 'repeat'].includes(t.v)) { stack.push(t); d++; }
    else if (t.v === 'end' || t.v === 'until') { const o = stack.pop(); t.open = o; d--; t.d = d; }
  }
}
const edits = [];
const labels = T.filter(t => t.t === 'label'), used = new Set();
for (let k = 0; k < T.length; k++) {
  const t = T[k];
  if (!(t.t === 'w' && t.v === 'goto')) continue;
  const L = T[k + 1], E = T[k + 2];
  if (!L || !E || E.v !== 'end') throw fail('goto not followed by end at ' + t.p);
  const lab = labels.find(x => x.v === L.v && x.p > t.p);
  if (!lab) throw fail('label after goto not found: ' + L.v);
  used.add(lab);
  // E closes the if at depth E.d (the if token depth)
  if (lab.d === E.d) { edits.push([t.p, E.e, 'else']); edits.push([lab.p, lab.e, 'end']); }
  else if (lab.d === E.d - 1 && (() => { const pv = T[T.indexOf(lab) - 1]; return pv && pv.v === 'end' && pv.open && pv.open.v === 'if'; })()) {
    // rule A': the if holding the goto is the last statement of an if-chain that ends right before the label
    edits.push([t.p, E.e, 'else']); edits.push([lab.p, lab.e, 'end']);
  }
  else if (lab.d === E.d - 1) {
    // label must directly follow the end of the loop enclosing the if
    const prev = T[T.indexOf(lab) - 1];
    if (!(prev && prev.v === 'end' && prev.d === lab.d && prev.open && prev.open.v === 'do')) throw fail('rule B: label not right after the loop end: ' + L.v);
    edits.push([t.p, L.e, 'break']); edits.push([lab.p, lab.e, '']);
  } else throw fail(`unsupported goto ${L.v}: label depth ${lab.d}, if depth ${E.d}`);
}
for (const lab of labels) if (!used.has(lab)) edits.push([lab.p, lab.e, '']);
edits.sort((a, b) => b[0] - a[0]);
for (const [a, b, r] of edits) src = src.slice(0, a) + r + src.slice(b);
function fail(m) { console.error('goto51: ' + inf + ': ' + m); process.exit(2); }
if (outf) fs.writeFileSync(outf, src); else process.stdout.write(src);
console.error(`goto51: ${inf}: ${edits.length} edits`);
