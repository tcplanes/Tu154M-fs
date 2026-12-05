// GUARDS offline check for fix_guard_zones.js (read-only). Checks the model dir:
//  1. XML well-formed (tag stack), Component / MouseRect balance, every Component Node exists in the glTF
//  2. glTF: node names unique, children / mesh / accessor / bufferView references valid, buffer length matches the bin
//  3. every guard click zone: callbacks run in a small RPN interpreter for mouse (IMDefault) and lock / VR (IMDrag) event
//     sequences; expected: shut cover -> any zone opens it, lever untouched; open -> lever zone switches, cover zone shuts it;
//     right click toggles the cover; buttons: press 1 + release -77; spring: press +-1, release 0 / -77; flags allow the events
//  4. 3-position lever anims keep -1 and map the -77 release mark to 0
// Usage: node tools/check_guard_zones.js <model dir>     exit 0 = all PASS
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
const xml = fs.readFileSync(path.join(dir, 'TU154M_2024_interior.xml'), 'utf8');
const g = JSON.parse(fs.readFileSync(path.join(dir, 'x0_TU154M_2024_interior.gltf'), 'utf8'));
const binLen = fs.statSync(path.join(dir, g.buffers[0].uri)).size;
const fails = []; const F = m => fails.push(m);
// ---- 1. XML
{
  const st = []; const re = /<!--[\s\S]*?-->|<\?[\s\S]*?\?>|<(\/?)([A-Za-z_][\w.:-]*)([^>]*?)(\/?)>/g; let m;
  while ((m = re.exec(xml))) {
    if (!m[2]) continue;
    if (m[4] === '/') continue;
    if (m[1]) { const t = st.pop(); if (t !== m[2]) { F(`XML: </${m[2]}> closes <${t}> at ${m.index}`); break; } } else st.push(m[2]);
  }
  if (st.length) F('XML: unclosed ' + st.slice(-3).join(','));
  const cnt = r => (xml.match(r) || []).length;
  if (cnt(/<Component\b/g) !== cnt(/<\/Component>/g)) F('Component open/close mismatch');
  if (cnt(/<MouseRect>/g) !== cnt(/<\/MouseRect>/g)) F('MouseRect open/close mismatch');
  if (/&(?!(amp|lt|gt|quot|apos);)/.test(xml.replace(/<!--[\s\S]*?-->/g, ''))) F('XML: bare &');
}
const names = new Map(); g.nodes.forEach((n, i) => { if (names.has(n.name)) F('glTF duplicate node name ' + n.name); names.set(n.name, i); });
for (const m of xml.matchAll(/<Component ID="([^"]+)" Node="([^"]+)"/g)) if (!names.has(m[2])) F(`Component ${m[1]}: node ${m[2]} missing in glTF`);
// ---- 2. glTF refs
g.nodes.forEach((n, i) => {
  (n.children || []).forEach(c => { if (!(c >= 0 && c < g.nodes.length)) F(`node ${n.name}: bad child ${c}`); });
  if (n.mesh !== undefined && !(n.mesh < g.meshes.length)) F(`node ${n.name}: bad mesh`);
});
const parents = new Map(); g.nodes.forEach((n, i) => (n.children || []).forEach(c => { if (parents.has(c)) F(`node ${g.nodes[c].name} has two parents`); parents.set(c, i); }));
g.meshes.forEach(me => me.primitives.forEach(p => { for (const a of [...Object.values(p.attributes), p.indices]) if (a !== undefined && !(a < g.accessors.length)) F(`mesh ${me.name}: bad accessor`); if (!(p.material < g.materials.length)) F(`mesh ${me.name}: bad material`); }));
g.accessors.forEach((a, i) => { const v = g.bufferViews[a.bufferView]; if (!v) F(`accessor ${i}: bad view`); });
g.bufferViews.forEach((v, i) => { if (v.byteOffset + v.byteLength > binLen) F(`bufferView ${i} beyond bin`); });
if (g.buffers[0].byteLength !== binLen) F(`buffer byteLength ${g.buffers[0].byteLength} != bin ${binLen}`);
const T154G = g.nodes.filter(n => n.name.startsWith('T154G_'));
T154G.forEach(n => { if (n.mesh === undefined) F(n.name + ' without mesh'); else if (g.materials[g.meshes[n.mesh].primitives[0].material].name !== 'TU154_CLICK') F(n.name + ' not TU154_CLICK'); if (!parents.has(names.get(n.name))) F(n.name + ' not in the scene'); });
// ---- 3. RPN
function run(code, ev, L) {
  const toks = code.replace(/&gt;/g, '>').replace(/&lt;/g, '<').replace(/&amp;/g, '&').match(/\(>?[A-Z]:[^)]*\)|'[^']*'|if\{|els\{|\}|[^\s]+/g);
  const st = []; let i = 0;
  const skip = () => { let d = 1; while (d && i < toks.length) { const t = toks[i++]; if (t === 'if{' || t === 'els{') d++; else if (t === '}') d--; } };
  const ctl = [];
  while (i < toks.length) {
    const t = toks[i++];
    if (t === 'quit') return;
    if (t === 'if{') { const c = st.pop(); if (c) ctl.push('if'); else { skip(); if (toks[i] === 'els{') { i++; ctl.push('els'); } } continue; }
    if (t === 'els{') { skip(); continue; }   // reached after a taken if-branch
    if (t === '}') { ctl.pop(); continue; }
    let m;
    if ((m = t.match(/^\(>L:([^,]+), number\)$/))) { L[m[1]] = st.pop(); continue; }
    if ((m = t.match(/^\(L:([^,]+), number\)$/))) { st.push(L[m[1]] || 0); continue; }
    if (t === '(M:Event)') { st.push(ev); continue; }
    if (t[0] === "'") { st.push(t.slice(1, -1)); continue; }
    const b = () => st.pop();
    switch (t) {
      case 'scmi': { const y = b(), x = b(); st.push(x === y ? 0 : 1); break; }
      case '==': { const y = b(), x = b(); st.push(x === y ? 1 : 0); break; }
      case '<': { const y = b(), x = b(); st.push(x < y ? 1 : 0); break; }
      case '>': { const y = b(), x = b(); st.push(x > y ? 1 : 0); break; }
      case 'or': { const y = b(), x = b(); st.push(x || y ? 1 : 0); break; }
      case 'and': { const y = b(), x = b(); st.push(x && y ? 1 : 0); break; }
      case '*': { const y = b(), x = b(); st.push(x * y); break; }
      case '-': { const y = b(), x = b(); st.push(x - y); break; }
      case '/': { const y = b(), x = b(); st.push(x / y); break; }
      case 'max': { const y = b(), x = b(); st.push(Math.max(x, y)); break; }
      case 'min': { const y = b(), x = b(); st.push(Math.min(x, y)); break; }
      case 'd': { const x = b(); st.push(x, x); break; }
      default: if (/^-?[\d.]+$/.test(t)) st.push(+t); else throw new Error('RPN token ' + t);
    }
  }
}
const comps = [...xml.matchAll(/<Component ID="(CLICK_[^"]+)" Node="(T154G_[^"]+)">([\s\S]*?)<\/Component>/g)].map(m => ({ id: m[1], node: m[2], body: m[3] }));
const rows = [];
const blk = (b, tag, inst) => { const m = b.match(new RegExp(`<${tag}>[\\s\\S]*?<${inst}>([^<]*)</${inst}>`)); return m ? m[1] : ''; };
for (const c of comps) {
  const kind = (c.body.match(/T154G kind=(\w+)/) || [])[1];
  const codeD = blk(c.body, 'IMCodeInstances', 'IMDefault'), codeG = blk(c.body, 'IMCodeInstances', 'IMDrag');
  const flD = blk(c.body, 'IMMouseFlagsInstances', 'IMDefault').split('+'), flG = blk(c.body, 'IMMouseFlagsInstances', 'IMDrag').split('+');
  const cap = (codeD.match(/\(L:([^,]+), number\) 0 == \(&gt;L:/) || [])[1];
  const sw = (codeD.match(/els\{ (?:\(L:([^,]+), number\)|-?1 \(&gt;L:([^,]+), number\))/) || []).slice(1).find(Boolean);
  const sub = c.node.match(/_(cov|sw|p|m)$/)[1];
  const res = { zone: c.node.replace('T154G_', ''), kind, ok: true, notes: [] };
  const bad = msg => { res.ok = false; res.notes.push(msg); F(`${c.node}: ${msg}`); };
  // 03/12: fix_left_only.js removes the IMDrag (lock) instances (IMDefault then serves both models) -> no lock mode to check
  const modes = [['mouse', codeD, flD, 'LeftSingle', 'LeftRelease']];
  if (codeG) modes.push(['lock', codeG, flG, 'Lock', 'Unlock']);
  for (const [mode, code, fl, P, R] of modes) {
    if (!fl.includes(P)) bad(`${mode}: flag ${P} missing`);
    const click = (L0, ...evs) => { const L = Object.assign({}, L0); for (const e of evs) run(code, e, L); return L; };
    if (sub === 'cov') {
      let L = click({ [cap]: 0 }, P, R); if (L[cap] !== 1) bad(`${mode}: shut cover click did not open`);
      L = click({ [cap]: 1 }, P, R); if (L[cap] !== 0) bad(`${mode}: open cover click did not shut`);
    } else {
      const s0 = sub === 'm' ? 0 : 0;
      let L = click({ [cap]: 0, [sw]: s0 }, P, R);
      if (L[cap] !== 1 || (L[sw] || 0) !== s0) bad(`${mode}: shut cover + lever click: cap ${L[cap]} sw ${L[sw]}`);
      const exp = { tog: [[0, 1], [1, 0]], pos: sub === 'p' ? [[0, 1], [1, 0], [-1, 1]] : [[0, -1], [-1, 0], [1, -1]] }[kind];
      if (exp) for (const [a, e] of exp) { L = click({ [cap]: 1, [sw]: a }, P, R); if (L[sw] !== e || L[cap] !== 1) bad(`${mode}: ${a} -> ${L[sw]} (want ${e})`); }
      if (kind === 'btn' || (kind === 'spr' && sub === 'p')) {
        if (!fl.includes(R)) bad(`${mode}: flag ${R} missing`);
        L = click({ [cap]: 1, [sw]: 0 }, P); if (L[sw] !== 1) bad(`${mode}: press -> ${L[sw]}`);
        run(code, R, L); if (L[sw] !== -77) bad(`${mode}: release -> ${L[sw]} (want -77)`);
      }
      if (kind === 'spr' && sub === 'm') {
        if (!fl.includes(R)) bad(`${mode}: flag ${R} missing`);
        L = click({ [cap]: 1, [sw]: 0 }, P); if (L[sw] !== -1) bad(`${mode}: press -> ${L[sw]}`);
        run(code, R, L); if (L[sw] !== 0) bad(`${mode}: release -> ${L[sw]} (want 0)`);
      }
    }
  }
  // right click (mouse) toggles the cover from any zone, lever untouched
  if (!flD.includes('RightSingle')) bad('RightSingle flag missing');
  for (const c0 of [0, 1]) { const L = { [cap]: c0, [sw]: 0 }; run(codeD, 'RightSingle', L); if (L[cap] !== 1 - c0 || (sw && L[sw] !== 0)) bad(`right click cap ${c0} -> ${L[cap]}`); }
  const tt = (c.body.match(/<TooltipID>([^<]*)/) || [])[1]; if (!tt) bad('no tooltip');
  res.cap = cap; res.sw = sw; res.tt = tt; rows.push(res);
}
// ---- 4. 3-position anims
if (xml.includes('number) 0 max d -1.5')) F('3-position lever anim re-clamped by fix_button_anim (rerun fix_guard_zones.js last)');
let nAnim = 0;
for (const m of xml.matchAll(/<ANIM_CODE>(\(L:[^,]+, number\) d -1\.5 &gt; \* [^<]*)<\/ANIM_CODE>/g)) {
  const lv = m[1].match(/\(L:([^,]+),/)[1]; nAnim++;
  const val = x => { const L = { [lv]: x }; const code = m[1].replace(/\(L:[^)]*\)/, '(L:' + lv + ', number)'); const st = []; let out; run(code + ' (>L:__out, number)', '', L); return L.__out; };
  const a = val(-1), z = val(0), r = val(-77);
  if (!(a < z) || r !== z) F(`anim ${lv}: -1 -> ${a}, 0 -> ${z}, -77 -> ${r}`);
}
fs.writeFileSync(path.join(__dirname, '..', 'logs', 'guard_zones_check.json'), JSON.stringify(rows, null, 1));
console.log(`check_guard_zones: ${comps.length} guard zones, ${T154G.length} T154G nodes, ${nAnim} 3-pos anims, ${fails.length ? fails.length + ' FAIL' : 'all PASS'}`);
if (fails.length) { console.log(fails.slice(0, 40).join('\n')); process.exit(1); }
