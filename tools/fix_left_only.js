#!/usr/bin/env node
// backups go to Documents/Tu154M_MSFS_backup_0410_comp: stray files in PackageSources break the ModularSimObject lister
// fix_left_only.js [modelDir] [--dry] - Tu-154M MSFS interior post-pass (03/12 user: "all mouse buttons now turn the
// switches, only left click should click switches. In case of 3 position switches there should be arrow").
//  1. Guards ("guard: click to open / shut") and guarded switches ("... right-click: guard"): the RightSingle flag and
//     its code branch are removed. The guard is operated by a left click on the guard itself (unchanged); a guarded
//     switch still opens a shut guard on its first left click (unchanged).
//  2. Switches made of two click halves writing the same L:var to opposite targets (3-position "to -1 / to 1",
//     "hold: -1 / +1", and every other pair still showing the Hand) get UpArrow / DownArrow (LeftArrow / RightArrow when
//     the halves sit side by side). "Up" is decided from the half's geometry: higher on a vertical panel, further
//     forward on a horizontal one (overhead / pedestal), so it matches what the switch does on screen.
// Knobs (transponder, TurnLeft/TurnRight, Grab + wheel) keep their mouse handling. Run after fix_clicks / fix_guard_*.
// Idempotent: a processed MouseRect carries the comment <!--t154_left_only-->.
'use strict';
const fs = require('fs'), path = require('path'), os = require('os');
const DIR = process.argv.slice(2).find(a => !a.startsWith('--')) ||
  path.join(__dirname, '../project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = process.argv.includes('--dry');
const pick = (re) => fs.readdirSync(DIR).map(f => path.join(DIR, f)).find(f => re.test(path.basename(f)));
const XML = pick(/^[^x].*_interior\.xml$/), GLTF = pick(/^x0_.*_interior\.gltf$/), BIN = pick(/^x0_.*_interior\.bin$/);
const g = JSON.parse(fs.readFileSync(GLTF, 'utf8')), bin = fs.readFileSync(BIN);
let xml = fs.readFileSync(XML, 'utf8');

// ---- node centroid + plane normal in the cockpit frame (parent chain translations/rotations ignored: halves share a parent)
function acc3(i) {
  const a = g.accessors[i], v = g.bufferViews[a.bufferView], o = (v.byteOffset || 0) + (a.byteOffset || 0), st = v.byteStride || 12;
  const r = []; for (let k = 0; k < a.count; k++) r.push([0, 1, 2].map(j => bin.readFloatLE(o + k * st + 4 * j))); return r;
}
const nodeByName = new Map(g.nodes.map(n => [n.name, n]));
function geo(name) {
  const n = nodeByName.get(name); if (!n || n.mesh == null) return null;
  const P = acc3(g.meshes[n.mesh].primitives[0].attributes.POSITION);
  const c = [0, 1, 2].map(k => P.reduce((s, p) => s + p[k], 0) / P.length);
  // plane normal from the first triangle-ish triple
  const a = P[0], b = P[1], d = P[2] || P[1];
  const u = [0, 1, 2].map(k => b[k] - a[k]), w = [0, 1, 2].map(k => d[k] - a[k]);
  let nn = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]];
  const l = Math.hypot(...nn) || 1; nn = nn.map(x => x / l);
  if (n.translation) for (let k = 0; k < 3; k++) c[k] += n.translation[k];
  return { c, n: nn };
}

const RE = /(<Component ID="CLICK_[^"]*" Node="([^"]*)">\s*<MouseRect>)([\s\S]*?)(<\/MouseRect>)/g;
const zones = [];
xml.replace(RE, (all, a, node, body, z, off) => { zones.push({ node, body, off }); return all; });
const tip = (b) => (b.match(/TooltipID>([^<]*)/) || [])[1] || '';
const codeOf = (b) => (b.match(/<IMCodeInstances><IMDefault>([^<]*)/) || [])[1] || '';
const lvOf = (b) => { const m = [...codeOf(b).matchAll(/&gt;L:([A-Za-z0-9_]+)/g)].map(q => q[1]).filter(v => !/_cap$|^T154C_/.test(v)); return m[0]; };

// ---- 2. arrow cursors for two-half switches
const byLv = {};
for (const zz of zones) {
  if (/<!--t154_left_only-->/.test(zz.body) || /guard: click to open/.test(tip(zz.body))) continue;
  const cur = (zz.body.match(/<Cursor>([^<]*)/) || [])[1];
  if (cur !== 'Hand') continue;
  const lv = lvOf(zz.body); if (!lv) continue;
  (byLv[lv] = byLv[lv] || []).push(zz);
}
const cursorFor = new Map();   // node -> cursor
let pairs = 0;
for (const [lv, a] of Object.entries(byLv)) {
  if (a.length !== 2) continue;
  const tt = a.map(z => tip(z.body));
  const threePos = tt.some(t => /to -1|to 1 \/|hold: [+-]1/.test(t));
  const same = tt[0] === tt[1];
  if (!threePos && !same) continue;
  const G = a.map(z => geo(z.node)); if (G.some(x => !x)) continue;
  const n = G[0].n, d = [0, 1, 2].map(k => G[1].c[k] - G[0].c[k]);
  // in-plane "up": world up projected on the panel; on horizontal panels use forward (+z in the cockpit frame)
  const vert = Math.abs(n[1]) < 0.7;
  const up = vert ? [0, 1, 0] : [0, 0, 1];
  const dot = (p, q) => p[0] * q[0] + p[1] * q[1] + p[2] * q[2];
  const along = dot(d, up);
  const side = Math.hypot(d[0], vert ? d[2] : d[1]);
  let c0, c1;
  if (Math.abs(along) >= side * 0.5) { c0 = along > 0 ? 'DownArrow' : 'UpArrow'; c1 = along > 0 ? 'UpArrow' : 'DownArrow'; }
  else { c0 = d[0] > 0 ? 'RightArrow' : 'LeftArrow'; c1 = d[0] > 0 ? 'LeftArrow' : 'RightArrow'; }   // glTF -x = aircraft right
  cursorFor.set(a[0].node, c0); cursorFor.set(a[1].node, c1); pairs++;
}

// ---- rewrite
let guards = 0, guarded = 0, arrows = 0;
xml = xml.replace(RE, (all, a, node, body, z) => {
  if (/<!--t154_left_only-->/.test(body)) return all;
  const t = tip(body); let b = body, ch = false;
  if (/guard: click to open|right-click: guard/.test(t)) {
    b = b.replace(/(<IMMouseFlagsInstances><IMDefault>)([^<]*)/, (m, p, f) => p + f.split('+').filter(x => x !== 'RightSingle').join('+'));
    b = b.replace(/\(M:Event\) 'RightSingle' scmi 0 == if\{ [^{}]*(?:\{[^{}]*\}[^{}]*)*quit \} ?/g, '');
    b = b.replace(/;? ?right-click: guard\)/, ')').replace(/ \(guard shut: opens it\)/, ' (guard shut: opens it)');
    if (/guard: click to open/.test(t)) guards++; else guarded++;
    ch = true;
  }
  const cur = cursorFor.get(node);
  if (cur) { b = b.replace(/<Cursor>Hand<\/Cursor>/g, `<Cursor>${cur}</Cursor>`); arrows++; ch = true; }
  return ch ? a + '<!--t154_left_only-->' + b + z : all;
});
// ---- 3. (03/12 evening, user: "middle click and even the mouse back button do weird stuff") every zone also had an
// <IMDrag> instance (modern / lock interaction) acting on Lock / Unlock, which MSFS 2024 raises from the cockpit-lock
// bindings - other mouse buttons included. The IMDrag instances are removed: per the SDK (animation-xml-properties)
// the IMDefault definition then serves both interaction models (left click / release / drag, wheel, right click on knobs).
let imdrag = 0;
xml = xml.replace(/<IMDrag>[\s\S]*?<\/IMDrag>/g, () => { imdrag++; return ''; });
const leftRight = (xml.match(/'RightSingle'/g) || []).length;
if (process.argv.includes('--list')) { const s = new Set(); xml.replace(RE, (all, a, node, body) => { if (/'RightSingle'/.test(body)) s.add(tip(body).replace(/[0-9]+/g, '#')); return all; }); console.log([...s].join(' | ')); }
console.log(`fix_left_only: guards ${guards}, guarded switches ${guarded}, two-half switches ${pairs} (${arrows} zones -> arrows); IMDrag (lock) instances removed: ${imdrag}; RightSingle branches left: ${leftRight} (knobs)${DRY ? ' (dry)' : ''}`);
if (!DRY && (guards || guarded || arrows || imdrag)) {
  const bk = path.join(os.homedir(), 'Documents/Tu154M_MSFS_backup_0410_comp', path.basename(XML) + '.pre_left_only');
  if (!fs.existsSync(bk)) fs.copyFileSync(XML, bk);
  fs.writeFileSync(XML, xml);
}
