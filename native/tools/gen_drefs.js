// Tu-154M NATIVE (from-scratch C++ port, 02/12): dataref inventory -> native/src/gen/drefs.gen.h + drefs.json.
// Reads the X-Plane xp154 sources (read only) with the Lua parser and collects
//   - every custom dataref created by SASL (createGlobalProperty{i,f,s,ia,fa}(name, default | size)),
//   - every sim/... dataref the code reads or writes (globalProperty*, find_dataref, literal "sim/..." names),
//   - every command created (sasl.createCommand / createCommand / create_command),
// and assigns compile-time ids. The native systems address state only through these ids: no strings at run time.
//   node native/tools/gen_drefs.js
'use strict';
const fs = require('fs'), path = require('path');
// 05/12 user: "The failures must be off by default, do not have them low in any case by default" (xp154 default 1 = low)
const MSFS_DEF = { 'tu154b2/custom/failures/failures_enabled': 0 };

// parallel stream builds run the generators concurrently: write only on change, atomically (temp + rename)
function writeGen(p, s) { try { if (fs.readFileSync(p, 'utf8') === s) return; } catch (e) {} const t = p + '.' + process.pid + '.tmp'; fs.writeFileSync(t, s); fs.renameSync(t, p); }
const { parse } = require('../../host/tools/ncomp/parse.js');

const XP = process.env.T154_XP_DIR || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M';
const ROOTS = [XP + '/plugins/sasl/data/modules', XP + '/plugins/xtlua/init/scripts'];
const OUT = path.join(__dirname, '..', 'src', 'gen');

function walkFiles(d, out) {
  for (const f of fs.readdirSync(d)) {
    const p = path.join(d, f);
    const s = fs.statSync(p);
    if (s.isDirectory()) walkFiles(p, out); else if (f.endsWith('.lua')) out.push(p);
  }
  return out;
}
function walkAst(n, fn) {
  if (!n || typeof n !== 'object') return;
  if (Array.isArray(n)) { for (const x of n) walkAst(x, fn); return; }
  if (n.k) fn(n);
  for (const k in n) if (k !== 'line') walkAst(n[k], fn);
}
const lit = e => e && e.k === 'String' ? e.v : null;
function num(e) {
  if (!e) return null;
  if (e.k === 'Number') return e.v;
  if (e.k === 'Unop' && e.op === '-' && e.e.k === 'Number') return -e.e.v;
  if (e.k === 'True') return 1;
  if (e.k === 'False') return 0;
  return null;
}
function calleeName(c) {
  const f = c.fn;
  if (f.k === 'Name') return f.v;
  if (f.k === 'Index' && f.obj.k === 'Name' && lit(f.key)) return f.obj.v + '.' + lit(f.key);
  return null;
}

const custom = new Map();   // name -> {type, def, size, src}
const sims = new Map();     // name -> {idx:Set, src}
const cmds = new Map();     // name -> {desc, src}
const dyn = [];             // non-literal creations (reported, handled by hand)
const files = ROOTS.flatMap(r => walkFiles(r, []));
const rel = f => path.relative(XP, f).replace(/\\/g, '/');

for (const f of files) {
  let ast;
  try { ast = parse(fs.readFileSync(f, 'latin1'), f); } catch (e) { console.error('PARSE', rel(f), e.message); process.exitCode = 1; continue; }
  walkAst(ast, n => {
    if (n.k === 'String' && /^sim\/[A-Za-z0-9_\/]+(\[\d+\])?$/.test(n.v) && !n.v.startsWith('sim/custom/')) {
      const m = n.v.match(/^(.*?)(?:\[(\d+)\])?$/);
      const e = sims.get(m[1]) || { idx: new Set(), src: rel(f) };
      if (m[2] !== undefined) e.idx.add(+m[2]);
      sims.set(m[1], e);
    }
    if (n.k !== 'Call') return;
    const cn = calleeName(n);
    if (!cn) return;
    const m = cn.match(/^(?:sasl\.)?createGlobalProperty(i|f|d|s|ia|fa)?$/);
    if (m) {
      const name = lit(n.args[0]);
      if (!name) { dyn.push(`${rel(f)}:${n.line} ${cn}(<expr>)`); return; }
      const t = m[1] || 'f';
      const rec = { type: t, src: `${rel(f)}:${n.line}` };
      if (t === 'ia' || t === 'fa') { rec.size = num(n.args[1]); if (rec.size == null) dyn.push(`${rel(f)}:${n.line} ${name} size <expr>`); }
      else if (t === 's') rec.def = lit(n.args[1]) || '';
      else { const d = num(n.args[1]); rec.def = d == null ? 0 : d; if (n.args[1] && d == null) rec.defExpr = true; }
      if (MSFS_DEF[name] !== undefined) rec.def = MSFS_DEF[name];   // MSFS-only default overrides (X-Plane Lua untouched)
      const old = custom.get(name);
      if (old && (old.type !== rec.type || old.size !== rec.size)) dyn.push(`${rec.src} ${name} re-created as ${t} (first ${old.type} at ${old.src})`);
      if (!old) custom.set(name, rec);
      return;
    }
    if (cn === 'deferred_dataref' || cn === 'create_dataref') {   // XTLua (CLICKS-1)
      const name = lit(n.args[0]), ty = lit(n.args[1]) || 'number';
      if (!name) { dyn.push(`${rel(f)}:${n.line} ${cn}(<expr>)`); return; }
      if (custom.has(name)) return;
      const am = ty.match(/^array\[(\d+)\]$/);
      const rec = { src: `${rel(f)}:${n.line}`, xt: true };
      if (am) { rec.type = 'fa'; rec.size = +am[1]; } else if (ty === 'string') { rec.type = 's'; rec.def = ''; } else { rec.type = 'f'; rec.def = 0; }
      custom.set(name, rec);
      return;
    }
    if (/^(?:sasl\.)?createCommand$|^create_command$/.test(cn)) {
      const name = lit(n.args[0]);
      if (!name) { dyn.push(`${rel(f)}:${n.line} ${cn}(<expr>)`); return; }
      if (!cmds.has(name)) cmds.set(name, { desc: lit(n.args[1]) || '', src: `${rel(f)}:${n.line}` });
    }
  });
}

// CLICKS-5: an array is at least as long as the highest index the cockpit contract uses
{
  const rows = fs.readFileSync(path.join(__dirname, '..', '..', 'contract', 'ckpt_drefs.csv'), 'utf8').trim().split(/\r?\n/).slice(1);
  for (const l of rows) {
    const c = l.split(',');
    const r = custom.get(c[0]);
    if (r && (r.type === 'fa' || r.type === 'ia') && c[2] !== '' && +c[2] + 1 > (r.size || 1)) r.size = +c[2] + 1;
  }
}
// ids: scalars first (one double each), then arrays (slices), strings separately
const id = s => s.replace(/[^A-Za-z0-9]/g, '_').replace(/^tu154b2_custom_/, '').replace(/^sim_custom_/, 'simc_');
const names = [...custom.keys()].sort();
const used = new Set();
function uid(base) { let u = base, i = 2; while (used.has(u)) u = base + '_' + i++; used.add(u); return u; }
const H = [];
H.push('// GENERATED by native/tools/gen_drefs.js from the xp154 sources - do not edit.');
H.push('#pragma once');
H.push('#include <cstdint>');
H.push('namespace t154 {');
let nScal = 0, nArr = 0, nStr = 0;
const scal = [], arr = [], str = [];
for (const n of names) { const r = custom.get(n); (r.type === 's' ? str : (r.type === 'ia' || r.type === 'fa') ? arr : scal).push(n); }
H.push('enum D : uint16_t {');
for (const n of scal) { const r = custom.get(n); r.id = uid('D_' + id(n)); H.push(`  ${r.id},`); nScal++; }
H.push('  D_COUNT');
H.push('};');
H.push('enum DA : uint16_t {');
let off = 0;
for (const n of arr) { const r = custom.get(n); r.id = uid('DA_' + id(n)); r.off = off; off += r.size || 1; H.push(`  ${r.id},`); nArr++; }
H.push('  DA_COUNT');
H.push('};');
H.push(`constexpr int DA_TOTAL = ${off};`);
H.push('enum DS : uint16_t {');
for (const n of str) { const r = custom.get(n); r.id = uid('DS_' + id(n)); H.push(`  ${r.id},`); nStr++; }
H.push('  DS_COUNT');
H.push('};');
H.push('struct DInfo { const char *name; char type; double def; };');
H.push('struct DAInfo { const char *name; char type; uint16_t off, size; };');
H.push('extern const DInfo kD[D_COUNT];');
H.push('extern const DAInfo kDA[DA_COUNT];');
H.push('extern const char *const kDS[DS_COUNT];');
H.push(`enum C : uint16_t {`);
const cnames = [...cmds.keys()].sort();
for (const n of cnames) { const r = cmds.get(n); r.id = uid('C_' + id(n)); H.push(`  ${r.id},`); }
H.push('  C_COUNT');
H.push('};');
H.push('extern const char *const kC[C_COUNT];');
H.push('}  // namespace t154');

const fmtD = v => (Number.isInteger(v) ? v.toFixed(1) : String(v));
const C = ['// GENERATED by native/tools/gen_drefs.js - do not edit.', '#include "drefs.gen.h"', 'namespace t154 {'];
C.push('const DInfo kD[D_COUNT] = {');
for (const n of scal) { const r = custom.get(n); C.push(`  {"${n}", '${r.type}', ${fmtD(r.def)}},`); }
C.push('};');
C.push('const DAInfo kDA[DA_COUNT] = {');
for (const n of arr) { const r = custom.get(n); C.push(`  {"${n}", '${r.type[0]}', ${r.off}, ${r.size || 1}},`); }
C.push('};');
C.push('const char *const kDS[DS_COUNT] = {');
for (const n of str) C.push(`  "${n}",`);
C.push('};');
C.push('const char *const kC[C_COUNT] = {');
for (const n of cnames) C.push(`  "${n}",`);
C.push('};');
C.push('}  // namespace t154');

fs.mkdirSync(OUT, { recursive: true });
writeGen(path.join(OUT, 'drefs.gen.h'), H.join('\n') + '\n');
writeGen(path.join(OUT, 'drefs.gen.cpp'), C.join('\n') + '\n');
const simList = [...sims.keys()].sort().map(n => ({ name: n, idx: [...sims.get(n).idx].sort((a, b) => a - b), src: sims.get(n).src }));
writeGen(path.join(OUT, 'drefs.json'), JSON.stringify({
  custom: Object.fromEntries(names.map(n => [n, custom.get(n)])), sim: simList,
  commands: Object.fromEntries(cnames.map(n => [n, cmds.get(n)])), dynamic: dyn }, null, 1));
console.log(`files ${files.length}: custom ${names.length} (scalar ${nScal}, array ${nArr} = ${off} values, string ${nStr}), sim ${simList.length}, commands ${cnames.length}, dynamic ${dyn.length}`);
