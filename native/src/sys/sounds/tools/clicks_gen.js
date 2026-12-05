// SND stream: build-time generator for panel_clicks.gen.cpp - the switch / button / knob click sounds that xp154 plays
// inside the SYSTEM modules (check_controls() and the like). The native ports of those modules keep the logic only and
// leave the sounds to SND (see their header comments). xp154 pattern:
//   local x_last = get(x)                         -- previous value(s)
//   if get(x) ~= x_last then ... playSample(snd_L) playSample(snd_R) end
//   (or a sum of several switches compared with the sum of the last values)
// For every playSample site the enclosing if-condition is resolved to the datarefs it reads (through the local helper
// variables of the same function); the runtime (panel_clicks.cpp) plays the sample once in a frame where the trigger
// holds. Rows that are not switch clicks (loops, timers, marker / morse / alarm audio) are listed as comments only.
//   node native/src/sys/sounds/tools/clicks_gen.js [--report]
const fs = require('fs'), path = require('path');
const ROOT = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/plugins/sasl/data/modules/Custom Module/';
// Modules whose sounds reach SND some other way are NOT listed: native snd:: calls (brakes, controls_panel, flaps,
// landing_gears, trimmers, hydro_panel, efb), AVX slots (tcas_panel, taws_*, kav485, nvu_panel, radar), ELEC hooks
// (electric_panel, bus27/gpu/generators_logic, light_panel), SND's own ports (sounds/*, vent, ext_anim windows).
const MODULES = [
  'main_panel/absu/absu_panel', 'main_panel/absu/absu_ppn', 'main_panel/radio/vhf', 'main_panel/radio/ark15',
  'main_panel/radio/spu', 'main_panel/radio/course_mp', 'main_panel/radio/mrp', 'overhead/overhead', 'kskv/kskv_panel',
  'fuel_system/fuel_engines', 'fuel_system/fuel_panel', 'antiice/antiice_panel', 'fire_system/fire_panel',
  'msrp/msrp_panel', 'engines_system/engines_panel', 'apu_system/apu_panel', 'start_system/start_panel',
  'main_panel/achs1', 'main_panel/tks/tks_panel', 'main_panel/rsbn/rsbn_panel', 'main_panel/diss/diss_panel',
  'main_panel/water_panel', 'main_panel/radar/radar_exp', 'main_panel/tcas/so72_panel',
  'main_panel/uvid_15fk', 'main_panel/misc_lamps', 'main_panel/door_panel', 'main_panel/vbe_altimeter/vbe_altimeter',
];
const FN = /^\s*(local\s+)?function\b/;
const ASSIGN = /^\s*(?:local\s+)?(\w+)\s*=\s*(.+)$/;
const report = process.argv.includes('--report');
const rows = [], unresolved = [];
// SASL component instances: "ark15 {}" and "ark15 { ark_mode = globalPropertyi("...ark_2..."), ... }" in the parent
// modules -> one row set per instance with the overridden properties.
const ALL = [];
(function walk(d) {
  for (const e of fs.readdirSync(d, { withFileTypes: true }))
    if (e.isDirectory()) walk(d + e.name + '/'); else if (e.name.endsWith('.lua')) ALL.push(fs.readFileSync(d + e.name, 'utf8'));
})(ROOT);
const instancesOf = base => {
  const out = [];
  const re = new RegExp('(^|[^\\w.])' + base + '\\s*\\{', 'g');
  for (const src of ALL) {
    let m;
    while ((m = re.exec(src))) {
      let k = m.index + m[0].length, depth = 1;
      while (k < src.length && depth > 0) { if (src[k] === '{') depth++; else if (src[k] === '}') depth--; k++; }
      const body = src.slice(m.index + m[0].length, k - 1), ov = {};
      for (const p of body.matchAll(/(\w+)\s*=\s*(?:sasl\.)?(?:global|createGlobal)Property\w*\(\s*"([^"]+)"\s*(?:,\s*(\d+))?\s*\)/g))
        ov[p[1]] = p[3] !== undefined ? `${p[2]}[${p[3]}]` : p[2];
      out.push(ov);
    }
  }
  return out.length ? out : [{}];
};
for (const mod of MODULES) {
  const src = fs.readFileSync(ROOT + mod + '.lua', 'utf8').replace(/--\[\[[\s\S]*?\]\]/g, '');
  const L = src.split(/\r?\n/).map(l => l.replace(/--.*$/, ''));
  const props = {}, samples = {}, assignAll = {};
  L.forEach(l => {
    let m;
    // SASL defineProperty keeps an existing property: the FIRST definition of a name wins (engines_panel.lua defines
    // egt_1 twice: the temperature-control switch, then the EGT gauge value)
    if ((m = l.match(/defineProperty\(\s*"(\w+)"\s*,\s*(?:sasl\.)?(?:global|createGlobal)Property\w*\(\s*"([^"]+)"\s*(?:,\s*(\d+))?/)) && !(m[1] in props))
      props[m[1]] = m[3] !== undefined ? `${m[2]}[${m[3]}]` : m[2];
    if ((m = l.match(/^\s*(?:local\s+)?(\w+)\s*=\s*(?:sasl\.)?(?:global|createGlobal)Property\w*\(\s*"([^"]+)"/))) {
      const idx = l.match(/Property\w*ae?\(\s*"[^"]+"\s*,\s*(\d+)\s*\)/);
      props[m[1]] = idx ? `${m[2]}[${idx[1]}]` : m[2];
    }
    if ((m = l.match(/^\s*(?:local\s+)?(\w+)\s*=\s*(?:sasl\.al\.)?loadSample\(\s*moduleDirectory\s*\.\.\s*['"]\/Custom Sounds\/([^'"]+)['"]/)))
      samples[m[1]] = m[2];
    if ((m = l.match(ASSIGN))) (assignAll[m[1]] = assignAll[m[1]] || []).push(m[2]);
  });
  // assignments of the function that contains line i (lines before i), then the file-level ones
  const scoped = i => {
    let k = i;
    while (k >= 0 && !FN.test(L[k])) k--;
    const a = {};
    for (let j = Math.max(k, 0); j < i; j++) { const m = L[j].match(ASSIGN); if (m) (a[m[1]] = a[m[1]] || []).push(m[2]); }
    for (const n in assignAll) if (!a[n]) a[n] = assignAll[n];
    return a;
  };
  const refsOf = (expr, depth, seen, assign) => {
    const out = new Set();
    for (const g of expr.matchAll(/get\(\s*(\w+)\s*(?:,\s*(\d+))?\s*\)/g))
      if (props[g[1]]) out.add(g[2] ? props[g[1]].replace(/\[\d+\]$/, '') + `[${+g[2] - 1}]` : props[g[1]]);
    if (depth <= 0) return out;
    for (const id of expr.matchAll(/\b([A-Za-z_]\w*)\b/g)) {
      const n = id[1];
      if (seen.has(n) || /_last$|_prev$|^last_/.test(n) || !assign[n]) continue;
      seen.add(n);
      for (const rhs of assign[n]) for (const r of refsOf(rhs, depth - 1, seen, assign)) out.add(r);
    }
    return out;
  };
  const base = Object.assign({}, props);
  const insts = instancesOf(mod.split('/').pop());
  for (const inst of insts) {
  for (const k in props) delete props[k];
  Object.assign(props, base, inst);
  L.forEach((l, i) => {
    const m = l.match(/(?:sasl\.al\.)?playSample\(\s*(\w+)\s*(?:,\s*(\w+))?\s*\)/);
    if (!m || !samples[m[1]]) return;
    if (/_R$/.test(m[1]) && samples[m[1].replace(/_R$/, '_L')]) return;   // L/R pair = one L:var
    const loop = m[2] === 'true';
    const ind = l.match(/^\s*/)[0].length;
    let cond = null, inElse = false, elseInd = -1;
    const one = l.match(/^\s*if\b(.*?)\bthen\b.*playSample/);   // one-line "if c then playSample(s) end"
    if (one) cond = one[1].trim();
    for (let k = i - 1; !cond && k >= 0 && k > i - 60; k--) {
      const e = L[k].match(/^(\s*)else\s*$/);
      if (e && e[1].length < ind && elseInd < 0) { inElse = true; elseInd = e[1].length; continue; }
      const c = L[k].match(/^(\s*)(?:if|elseif)\b(.*)\bthen\b/);
      if (c && c[1].length < ind && (elseInd < 0 || c[1].length === elseInd)) { cond = c[2].trim(); break; }
      if (FN.test(L[k])) break;
    }
    const refs = cond ? [...refsOf(cond, 3, new Set(), scoped(i))] : [];
    const c = (cond || '').replace(/\s+/g, '');
    // trigger kind: 0 the sum changed, 1 the sum increased, 2 the sum decreased, 3 a value became 1,
    // 4 a value left 1, 5 a value crossed 0 (became 0 or left 0)
    // 6 a value became 1 or went 1 -> 0 (3-position switch, main sound), 7 the else branch of 6 (other position)
    let kind = 0;
    if (/==1and/.test(c) && /==0and\w+_last==1/.test(c)) kind = inElse ? 7 : 6;
    else if (/==0and\w*_last>0/.test(c)) kind = 5;
    else if (/and\w+_last==1$/.test(c)) kind = 4;
    else if (/and\w+==1$/.test(c)) kind = 3;
    else if (/^\w+_(prev|last)<\w+$/.test(c)) kind = 1;
    else if (/^\w+_(prev|last)>\w+$/.test(c)) kind = 2;
    const skip = /isSamplePlaying|timer|_lit|get\(ext\)==1/.test(c) || (inElse && kind < 6);
    const row = { mod, line: i + 1, sample: samples[m[1]], loop, cond: cond || '', refs, kind };
    if (!refs.length || loop || skip) { if (inst === insts[0]) unresolved.push(row); } else rows.push(row);
  });
  }
}
const key = r => r.mod + '|' + r.sample + '|' + r.kind + '|' + r.refs.slice().sort().join(',');
const uniq = [...new Map(rows.map(r => [key(r), r])).values()];
const q = s => JSON.stringify(s);
const out = [];
out.push('// GENERATED by native/src/sys/sounds/tools/clicks_gen.js from xp154 system modules (read only) - do not edit.');
out.push('// Row: xp154 module:line, sample (xp154 Custom Sounds path, first of an L/R pair), trigger kind (panel_clicks.h),');
out.push('// datarefs of the playSample condition (nullptr-terminated).');
out.push('#include "panel_clicks.h"', 'namespace t154 {', 'namespace snd {', 'const ClickRow kClickRows[] = {');
for (const r of uniq)
  out.push(`  {${q(r.mod + ':' + r.line)}, ${q(r.sample)}, ${r.kind}, {${r.refs.map(q).join(', ')}${r.refs.length ? ', ' : ''}nullptr}},   // ${r.cond.replace(/\s+/g, ' ').slice(0, 90)}`);
out.push('};', `const int kClickRowN = ${uniq.length};`);
out.push('// Not generated (not switch clicks: loops, timers, marker / morse / alarm audio, unresolved; see panel_clicks.cpp):');
for (const r of unresolved) out.push(`//   ${r.mod}:${r.line} ${r.sample}${r.loop ? ' (loop)' : ''}  if ${r.cond.replace(/\s+/g, ' ').slice(0, 100)}`);
out.push('}  // namespace snd', '}  // namespace t154', '');
const maxRefs = Math.max(...uniq.map(r => r.refs.length));
const dst = path.join(__dirname, '..', 'panel_clicks.gen.cpp');
const text = out.join('\n');
if (!fs.existsSync(dst) || fs.readFileSync(dst, 'utf8') !== text) fs.writeFileSync(dst, text);
console.log(`rows ${uniq.length}, not generated ${unresolved.length}, max refs ${maxRefs}`);
if (report) for (const r of uniq) console.log(`${r.mod}:${r.line}\t${r.sample}\tk${r.kind}\t${r.refs.length}\t| ${r.cond}`);
