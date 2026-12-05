// 05/12 (user: the EFB cabin switch had no effect, cabin always shown). Post-pass after tools/port_cabin.js:
// MSFS did not hide the cabin through the parent-group visibility components, so every cabin MESH node gets its own
// ASOBO_GT_Visibility_Code = (its ancestors' frozen hides, evaluated now) AND (L:T154_cabin_hidden) < 0.5.
// Idempotent (marker T154_CABIN_VIS2 in the XML). Usage: node tools/cabin_vis_fix.js [model dir]
'use strict';
const fs = require('fs');
const path = require('path');
const dir = process.argv[2] || path.join(__dirname, '..', 'project', 'PackageSources', 'SimObjects', 'Airplanes', 'TU154M_2024', 'common', 'model');
const xp = path.join(dir, 'TU154M_2024_ext.xml');
const gp = path.join(dir, 'x0_TU154M_2024_ext.gltf');
let xml = fs.readFileSync(xp, 'utf8');
if (xml.includes('T154_CABIN_VIS2')) { console.log('cabin_vis_fix: already applied'); process.exit(0); }
const g = JSON.parse(fs.readFileSync(gp, 'utf8'));
const unesc = s => s.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&amp;/g, '&');

// existing cabin visibility codes by node
const codes = {};
for (const m of xml.matchAll(/<Component ID="VIS_(cab_[^"]+)" Node="([^"]+)">\s*<UseTemplate Name="ASOBO_GT_Visibility_Code">\s*<VISIBILITY_CODE>([^<]*)<\/VISIBILITY_CODE>/g))
  codes[m[2]] = unesc(m[3]);
// constant part of a converter code: "1 sp9 (<src> sp8 l8 a >= l8 b <= and if{ s sp9 })* l9 ..."; null = depends on an L:var
function constVis(code) {
  let v = 1;
  for (const m of code.matchAll(/(\(L:[^)]+\)|-?[\d.]+) sp8 l8 (-?[\d.]+) >= l8 (-?[\d.]+) <= and if\{ ([01]) sp9 \}/g)) {
    if (m[1].startsWith('(L:')) continue;          // the live cabin switch, handled below
    const x = +m[1];
    if (x >= +m[2] && x <= +m[3]) v = +m[4];
  }
  return v;
}
const parent = {};
g.nodes.forEach((n, i) => (n.children || []).forEach(c => { parent[c] = i; }));
const isCab = i => /^cab_/.test(g.nodes[i].name || '');
const out = [];
let hidden = 0;
g.nodes.forEach((n, i) => {
  if (n.mesh === undefined || !isCab(i) || codes[n.name]) return;
  let vis = 1;
  for (let p = parent[i]; p !== undefined; p = parent[p]) {
    const c = codes[g.nodes[p].name];
    if (c && constVis(c) === 0) vis = 0;
  }
  if (!vis) hidden++;
  const code = vis ? '(L:T154_cabin_hidden) 0.5 &lt;' : '0';
  out.push(`\t\t<Component ID="VIS2_${n.name}" Node="${n.name}">\n\t\t\t<UseTemplate Name="ASOBO_GT_Visibility_Code">\n\t\t\t\t<VISIBILITY_CODE>${code}</VISIBILITY_CODE>\n\t\t\t</UseTemplate>\n\t\t</Component>`);
});
const end = '<!-- T154_CABIN end -->';
if (!xml.includes(end)) throw new Error('no T154_CABIN block - run tools/port_cabin.js first');
xml = xml.replace(end, `<!-- T154_CABIN_VIS2: per-mesh visibility (tools/cabin_vis_fix.js) -->\n${out.join('\n')}\n\t\t${end}`);
fs.writeFileSync(xp, xml);
console.log(`cabin_vis_fix: ${out.length} mesh nodes (${hidden} frozen hidden)`);
