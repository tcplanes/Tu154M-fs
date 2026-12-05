#!/usr/bin/env node
// backups go to Documents/Tu154M_MSFS_backup_0410_comp: stray files in PackageSources break the ModularSimObject lister
// fix_device_emi.js <modelDir> [--dry] - screens drawn by the exe into TU154_PANEL (ILS/DME/VHF2 devices etc.) must not
// be multiplied by L:T154_light_no_LIT: in X-Plane "no_LIT" only switches a LIT texture off, the converter applied it as
// an emissive factor, and since panel screens show through emissive only, the devices stayed black (03/12 user report:
// UKF-2 and both DME-VOR windows dark while powered). Rewrites every EMISSIVE_CODE of a TU154_PANEL node to the plain
// screen code the working VHF-1 readout (SCREMI_*) uses. Idempotent.
const fs = require('fs'), path = require('path');
const dir = process.argv[2], dry = process.argv.includes('--dry');
if (!dir) { console.error('usage: fix_device_emi.js <modelDir> [--dry]'); process.exit(1); }
const gltf = JSON.parse(fs.readFileSync(path.join(dir, 'x0_TU154M_2024_interior.gltf')));
const xmlPath = path.join(dir, 'TU154M_2024_interior.xml');
let xml = fs.readFileSync(xmlPath, 'utf8');
const imgOf = t => { const x = gltf.textures[t]; return x.source != null ? x.source : Object.values(x.extensions || {})[0].source; };
const panelImgs = new Set(gltf.images.map((im, i) => [i, im.uri]).filter(([, u]) => /TU154_PANEL\.png$/i.test(u || '')).map(([i]) => i));
const panelNodes = new Set();
gltf.nodes.forEach(n => {
  if (n.mesh == null) return;
  if (gltf.meshes[n.mesh].primitives.some(p => { const s = JSON.stringify(gltf.materials[p.material] || {});
    return [...s.matchAll(/"index":(\d+)/g)].some(m => panelImgs.has(imgOf(+m[1]))); })) panelNodes.add(n.name);
});
const SCREEN = '(L:T154_SCREEN_EMI, number) 0 &gt; if{ (L:T154_SCREEN_EMI, number) } els{ 1 } 0.2 max 1 min';
let fixed = 0; const names = [];
xml = xml.replace(/(<Component ID="[^"]*" Node="([^"]+)">\s*<UseTemplate Name="ASOBO_GT_Material_Emissive_Code">\s*<EMISSIVE_CODE>)([^<]*)(<\/EMISSIVE_CODE>)/g,
  (all, a, node, code, b) => {
    if (!panelNodes.has(node) || !code.includes('T154_light_no_LIT')) return all;
    fixed++; names.push(node); return a + SCREEN + b;
  });
console.log(`fix_device_emi: ${panelNodes.size} TU154_PANEL nodes, ${fixed} emissive code(s) fixed${fixed ? ': ' + names.join(' ') : ' (already applied)'}`);
if (fixed && !dry) {
  const bk = path.join(require('os').homedir(), 'Documents/Tu154M_MSFS_backup_0410_comp/TU154M_2024_interior.xml.pre_device_emi'); if (!fs.existsSync(bk)) fs.copyFileSync(xmlPath, bk);
  fs.writeFileSync(xmlPath, xml);
}
