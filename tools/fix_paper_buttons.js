#!/usr/bin/env node
'use strict';
const fs = require('fs'), path = require('path');
const DRY = process.argv.includes('--dry');
const DIR = process.argv.slice(2).find(a => !a.startsWith('--'));
if (!DIR) { console.error('usage: fix_paper_buttons.js <model dir> [--dry]'); process.exit(2); }
const SHEET = 'tu154_cockpit_m1021', PROXY = SHEET + '_clk';
const GAP = 0.001;
const TEX = [4096, 3096];
const RECT = [3080, 1700, 1008, 604.8], DEV = [2160, 1296];
const BTN = { x0: 195, step: 120, w: 90, y: 1222, h: 60 };
const MX = 14, MY = 22;
const ZONES = [['prev', 'Kneeboard: previous page'], ['next', 'Kneeboard: next page'], ['remove', 'Kneeboard: remove the sheet']];
const die = m => { console.error('fix_paper_buttons: ' + m); process.exit(1); };

const gf = fs.readdirSync(DIR).find(f => /^x0_.*_interior\.gltf$/.test(f)), xf = fs.readdirSync(DIR).find(f => /_interior\.xml$/i.test(f));
if (!gf || !xf) die('no interior model in ' + DIR);
const GLTF = path.join(DIR, gf), XML = path.join(DIR, xf);
const g = JSON.parse(fs.readFileSync(GLTF, 'utf8')), BIN = path.join(DIR, g.buffers[0].uri);
let bin = fs.readFileSync(BIN), xml = fs.readFileSync(XML, 'utf8');
const find = n => g.nodes.findIndex(x => x.name === n);
const si = find(SHEET), pi = find(PROXY);
if (si < 0 || pi < 0) die('sheet or proxy node missing');
const CLK = g.materials.findIndex(m => m.name === 'TU154_CLICK'); if (CLK < 0) die('TU154_CLICK missing');

const half = h => { const e = (h >> 10) & 31, m = h & 1023, s = h & 0x8000 ? -1 : 1; return s * (e ? 2 ** (e - 15) * (1 + m / 1024) : m * 2 ** -24); };
const at = (a, k) => { const v = g.bufferViews[a.bufferView]; return (v.byteOffset || 0) + (a.byteOffset || 0) + k * (v.byteStride || { VEC3: 12, VEC2: 8 }[a.type]); };
const sp = g.meshes[g.nodes[si].mesh].primitives[0], aP = g.accessors[sp.attributes.POSITION], aT = g.accessors[sp.attributes.TEXCOORD_0];
const P = [], T = [];
for (let k = 0; k < aP.count; k++) {
  const p = at(aP, k), t = at(aT, k);
  P.push([0, 4, 8].map(o => bin.readFloatLE(p + o)));
  T.push(aT.componentType === 5126 ? [bin.readFloatLE(t), bin.readFloatLE(t + 4)] : [half(bin.readUInt16LE(t)), half(bin.readUInt16LE(t + 2))]);
}
const sub = (a, b) => a.map((x, i) => x - b[i]);
const [t1, t2] = [sub(T[1], T[0]), sub(T[2], T[0])], [p1, p2] = [sub(P[1], P[0]), sub(P[2], P[0])], det = t1[0] * t2[1] - t1[1] * t2[0];
const pos = (u, v) => { const d = [u - T[0][0], v - T[0][1]], a = (d[0] * t2[1] - d[1] * t2[0]) / det, b = (t1[0] * d[1] - t1[1] * d[0]) / det; return P[0].map((x, i) => x + a * p1[i] + b * p2[i]); };
P.forEach((p, k) => { if (Math.hypot(...sub(pos(...T[k]), p)) > 2e-4) die('sheet UVs are not affine'); });
if (Math.max(...P.map(p => p[1])) - Math.min(...P.map(p => p[1])) > 1e-5) die('sheet is not horizontal');
const devPos = (dx, dy) => pos((RECT[0] + dx * RECT[2] / DEV[0]) / TEX[0], (TEX[1] - (RECT[1] + (DEV[1] - dy) * RECT[3] / DEV[1])) / TEX[1]);

function grow(vi, data) {
  const v = g.bufferViews[vi], end = (v.byteOffset || 0) + v.byteLength;
  if (data.length % 4 || end % 4) die('unaligned buffer view');
  for (const w of g.bufferViews) if (w !== v) { const o = w.byteOffset || 0; if (o >= end) w.byteOffset = o + data.length; else if (o + w.byteLength > end) die('overlapping buffer views'); }
  bin = Buffer.concat([bin.subarray(0, end), data, bin.subarray(end)]);
  const at0 = v.byteLength; v.byteLength += data.length; g.buffers[0].byteLength = bin.length; return at0;
}
const IDX = [0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2];
const pp = g.meshes[g.nodes[pi].mesh].primitives[0], vOf = k => g.accessors[pp.attributes[k]], ia = g.accessors[pp.indices];
const VB = vOf('POSITION').bufferView, STR = g.bufferViews[VB].byteStride, base = at(vOf('POSITION'), 0);
if (STR !== 36 || Object.keys(pp.attributes).some(k => vOf(k).bufferView !== VB) || ia.componentType !== 5123) die('unexpected proxy vertex layout');
const rec = Buffer.from(bin.subarray(base, base + STR));
let geo = 0; const fr = Math.fround;
const table = [];
ZONES.forEach(([z], b) => {
  const x0 = BTN.x0 + b * BTN.step - MX, x1 = BTN.x0 + b * BTN.step + BTN.w + MX, y0 = BTN.y - MY, y1 = BTN.y + BTN.h + MY;
  const Q = [[x0, y0], [x0, y1], [x1, y1], [x1, y0]].map(c => { const p = devPos(...c); p[1] += GAP; return p.map(fr); });
  const mn = [0, 1, 2].map(c => Math.min(...Q.map(p => p[c]))), mx = [0, 1, 2].map(c => Math.max(...Q.map(p => p[c])));
  table.push(`${z}: x ${mn[0].toFixed(4)}..${mx[0].toFixed(4)} y ${mn[1].toFixed(4)} z ${mn[2].toFixed(4)}..${mx[2].toFixed(4)} (${((mx[0] - mn[0]) * 1000).toFixed(1)} x ${((mx[2] - mn[2]) * 1000).toFixed(1)} mm)`);
  const name = 'T154N_paper_' + z; let ni = find(name);
  if (ni >= 0) {
    const a = g.accessors[g.meshes[g.nodes[ni].mesh].primitives[0].attributes.POSITION];
    const same = Q.every((p, k) => p.every((v, c) => Math.abs(bin.readFloatLE(at(a, k) + c * 4) - v) < 1e-6));
    if (!same) { Q.forEach((p, k) => p.forEach((v, c) => bin.writeFloatLE(v, at(a, k) + c * 4))); a.min = mn; a.max = mx; geo++; }
    return;
  }
  const vb = Buffer.concat(Q.map(p => { const r = Buffer.from(rec); p.forEach((v, c) => r.writeFloatLE(v, c * 4)); return r; }));
  const ib = Buffer.alloc(IDX.length * 2); IDX.forEach((v, k) => ib.writeUInt16LE(v, k * 2));
  const vo = grow(VB, vb), io = grow(ia.bufferView, ib), o0 = vOf('POSITION').byteOffset || 0;
  const prim = { attributes: {}, indices: 0, material: CLK, mode: 4, extras: JSON.parse(JSON.stringify(pp.extras || {})) };
  for (const k of Object.keys(pp.attributes)) {
    const s = vOf(k), a = { bufferView: VB, byteOffset: vo + (s.byteOffset || 0) - o0, componentType: s.componentType, count: 4, type: s.type, name: `${name}_vertices#0_${k}` };
    if (s.normalized) a.normalized = true;
    if (k === 'POSITION') { a.min = mn; a.max = mx; }
    g.accessors.push(a); prim.attributes[k] = g.accessors.length - 1;
  }
  g.accessors.push({ bufferView: ia.bufferView, byteOffset: io, componentType: 5123, count: IDX.length, type: 'SCALAR', name: `${name}_indices#0` });
  prim.indices = g.accessors.length - 1;
  const ap = prim.extras.ASOBO_primitive; if (ap) { ap.PrimitiveCount = IDX.length / 3; if (ap.VertexCount != null) ap.VertexCount = 4; }
  g.meshes.push({ name, primitives: [prim] });
  g.nodes.push({ mesh: g.meshes.length - 1, extensions: { ASOBO_unique_id: { id: 'x0_' + name } }, name });
  ni = g.nodes.length - 1; (g.nodes[si].children = g.nodes[si].children || []).push(ni);
  geo++;
});

const comps = [...xml.matchAll(new RegExp(`<Component ID="[^"]*" Node="${SHEET}">[\\s\\S]*?</Component>`, 'g'))].map(m => m[0]).join('');
const vis = [...comps.matchAll(/<VISIBILITY_CODE>([\s\S]*?)<\/VISIBILITY_CODE>/g)].map(m => m[1]);
if (vis.length !== 1 || !vis[0].includes('T154_efb_win_kb_vis')) die('sheet visibility code not found');
const nb = (xml.match(/<Component ID="CLICK_tu154_cockpit_m1020"[\s\S]*?<\/Component>/) || [''])[0];
const modern = nb.includes('<IMDrag>');
const comp = ([z, tip]) => {
  const node = 'T154N_paper_' + z, lv = 'L:T154C_tu154b2_custom_efb_win_kb_' + z;
  const code = ev => `(M:Event) &apos;${ev}&apos; scmi 0 == if{ (${lv}, number) 1 + (&gt;${lv}, number) quit }`;
  const dr = s => modern ? `<IMDrag>${s}</IMDrag>` : '';
  return ['<Component ID="CLICK_' + node + '" Node="' + node + '"><!-- GitHub #176 tools/fix_paper_buttons.js -->',
    '\t<MouseRect>',
    `\t\t<IMCursorsInstances><IMDefault><Cursor>Hand</Cursor></IMDefault>${dr('<Cursor>Hand</Cursor>')}</IMCursorsInstances>`,
    `\t\t<IMMouseFlagsInstances><IMDefault>LeftSingle</IMDefault>${dr('Lock+Unlock')}</IMMouseFlagsInstances>`,
    `\t\t<IMTooltipsInstances><IMDefault><TooltipID>${tip}</TooltipID></IMDefault></IMTooltipsInstances>`,
    ...(modern ? ['\t\t<Lock>False</Lock>'] : []),
    `\t\t<CallbackCode><IMCodeInstances><IMDefault>${code('LeftSingle')}</IMDefault>${dr(code('Lock'))}</IMCodeInstances></CallbackCode>`,
    '\t</MouseRect>',
    '\t<UseTemplate Name="ASOBO_GT_Visibility_Code">',
    `\t\t<VISIBILITY_CODE>${vis[0]}</VISIBILITY_CODE>`,
    '\t</UseTemplate>',
    '</Component>'].map((l, i) => (i ? '\t\t' : '') + l).join('\n');
};
let xn = 0;
const cmt = 'PAPER touch proxy hidden; the buttons are the T154N_paper_* zones (tools/fix_paper_buttons.js)';
const xml0 = xml;
xml = xml.replace(/(<Component ID="HIDE_CLICK_tu154_cockpit_m1021"[^>]*><!-- GitHub #176: )[^>]*?( -->)/, (a, p, s) => p + cmt + s);
if (!/<Component ID="HIDE_CLICK_tu154_cockpit_m1021"/.test(xml)) die('HIDE_CLICK component of the page proxy missing');
for (const z of ZONES) {
  const id = 'CLICK_T154N_paper_' + z[0], re = new RegExp(`<Component ID="${id}"[\\s\\S]*?</Component>`), b = comp(z), old = (xml.match(re) || [])[0];
  if (old === b) continue;
  if (old) xml = xml.replace(re, () => b);
  else xml = xml.replace(/[ \t]*<Component ID="HIDE_CLICK_tu154_cockpit_m1021"/, a => '\t\t' + b + '\n' + a);
  xn++;
}
const par = new Map(); g.nodes.forEach((n, i) => (n.children || []).forEach(c => par.set(c, i)));
const org = i => { let t = [0, 0, 0]; for (let k = i; k != null; k = par.get(k)) { if (g.nodes[k].rotation) return null; t = t.map((v, j) => v + (g.nodes[k].translation || [0, 0, 0])[j]); } return t; };
const visOf = n => [...xml.matchAll(new RegExp(`<Component ID="[^"]*" Node="${n}">[\\s\\S]*?</Component>`, 'g'))].flatMap(m => [...m[0].matchAll(/<VISIBILITY_CODE>([\s\S]*?)<\/VISIBILITY_CODE>|<Visibility>/g)]).map(m => m[1]);
const so = org(si), slo = aP.min.map((v, j) => v + so[j]), shi = aP.max.map((v, j) => v + so[j]), gated = [];
g.nodes.forEach((n, i) => {
  if (n.mesh == null || /^T154N_paper_/.test(n.name) || i === pi || !/^TU154_(CLICK|INVISIBLE)$/.test(g.materials[g.meshes[n.mesh].primitives[0].material].name)) return;
  const o = org(i), a = g.accessors[g.meshes[n.mesh].primitives[0].attributes.POSITION]; if (!o || !par.has(i)) return;
  const lo = a.min.map((v, j) => v + o[j]), hi = a.max.map((v, j) => v + o[j]);
  if (hi[0] < slo[0] || lo[0] > shi[0] || hi[2] < slo[2] - 0.02 || lo[2] > shi[2] || hi[1] < slo[1] - 0.005 || lo[1] > slo[1] + 0.03) return;
  const re = new RegExp(`(<Component ID="CLICK_[^"]*" Node="${n.name}">[\\s\\S]*?</MouseRect>)`);
  if (!re.test(xml) || visOf(n.name).length) return;
  const pv = visOf(g.nodes[par.get(i)].name); if (pv.length !== 1 || !pv[0]) return;
  xml = xml.replace(re, a0 => a0 + `\n\t\t\t<!-- #176 --><UseTemplate Name="ASOBO_GT_Visibility_Code">\n\t\t\t\t<VISIBILITY_CODE>${pv[0]}</VISIBILITY_CODE>\n\t\t\t</UseTemplate>`);
  gated.push(n.name);
});
console.log(`fix_paper_buttons ${DIR}${DRY ? ' (dry)' : ''}\n  ${table.join('\n  ')}\n  geometry: ${geo} zones written, XML: ${xn} components written${xml !== xml0 && !xn ? ' (comment)' : ''}${modern ? ', with IMDrag' : ''}, ${gated.length} covered zones gated ${gated.join(' ')}`);
if (DRY) process.exit(0);
if (geo) { fs.writeFileSync(BIN, bin); fs.writeFileSync(GLTF, JSON.stringify(g)); }
if (xml !== xml0) fs.writeFileSync(XML, xml);
