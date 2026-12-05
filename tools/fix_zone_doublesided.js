#!/usr/bin/env node
// COORD post-pass (04/12, user: "hsi still not working the clickspots"). MSFS ignores a click quad seen from its back
// face. 569 of the 634 click quads (tu154_cockpit_*_clk) face the pilot, but 65 came out of the conversion with the
// opposite winding, among them all four PNP (HSI) course / heading knob zones m428..m431. The two earlier fixes
// (yoke zones, knob zone depth) were right but could not help while the quads faced away.
// Fix: every click quad that has a component in the interior XML gets the mirrored triangles appended to its index
// list, so it can be picked from both sides whatever its winding. Applied to all click quads (a quad that already faced
// the right way only gains a back face, which is harmless).
// Usage: node tools/fix_zone_doublesided.js [modelDir] [--dry]     (idempotent: a primitive already double-sided is skipped)
'use strict';
const fs = require('fs'), path = require('path');
const DIR = process.argv.slice(2).find(a => !a.startsWith('--')) ||
  path.join(__dirname, '../project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = process.argv.includes('--dry');
const gf = fs.readdirSync(DIR).find(f => /^x0_.*_interior\.gltf$/.test(f));
const GLTF = path.join(DIR, gf), BIN = path.join(DIR, gf.replace(/\.gltf$/, '.bin'));
const XML = path.join(DIR, fs.readdirSync(DIR).find(f => /_interior\.xml$/i.test(f)));
const g = JSON.parse(fs.readFileSync(GLTF, 'utf8'));
let bin = fs.readFileSync(BIN);
const xml = fs.readFileSync(XML, 'utf8');

function readIdx(ai) {
  const a = g.accessors[ai], v = g.bufferViews[a.bufferView], o = (v.byteOffset || 0) + (a.byteOffset || 0);
  const out = [];
  for (let k = 0; k < a.count; k++)
    out.push(a.componentType === 5125 ? bin.readUInt32LE(o + k * 4) : a.componentType === 5123 ? bin.readUInt16LE(o + k * 2) : bin[o + k]);
  return out;
}
function isDoubleSided(idx) {
  const key = (a, b, c) => [a, b, c].sort((x, y) => x - y).join(',');
  const seen = new Map();
  for (let k = 0; k < idx.length; k += 3) { const s = key(idx[k], idx[k + 1], idx[k + 2]); seen.set(s, (seen.get(s) || 0) + 1); }
  return [...seen.values()].every(n => n >= 2);
}

let done = 0, skipped = 0, fixedCount = 0;
const meshDone = new Set();
g.nodes.forEach((n) => {
  if (n.mesh == null || !/_clk$/.test(n.name) || !xml.includes('Node="' + n.name + '"')) return;
  if (meshDone.has(n.mesh)) return;
  meshDone.add(n.mesh);
  for (const prim of g.meshes[n.mesh].primitives) {
    let idx;
    if (prim.indices != null) idx = readIdx(prim.indices);
    else idx = [...Array(g.accessors[prim.attributes.POSITION].count).keys()];
    if (idx.length % 3) continue;
    // compiled MSFS glTF: extras.ASOBO_primitive.PrimitiveCount limits the triangles MSFS uses (04/12: left at 2 after
    // doubling, so the mirrored triangles were ignored and the HSI knobs stayed dead) - keep it equal to the index count
    const ap = prim.extras && prim.extras.ASOBO_primitive;
    if (isDoubleSided(idx)) {
      if (ap && ap.PrimitiveCount !== idx.length / 3) { ap.PrimitiveCount = idx.length / 3; fixedCount++; }
      skipped++; continue;
    }
    if (ap) ap.PrimitiveCount = idx.length * 2 / 3;
    const both = idx.slice();
    for (let k = 0; k < idx.length; k += 3) both.push(idx[k], idx[k + 2], idx[k + 1]);
    done++;
    if (DRY) continue;
    const big = Math.max(...both) > 65535;
    const data = Buffer.alloc(both.length * (big ? 4 : 2));
    both.forEach((v, k) => big ? data.writeUInt32LE(v, k * 4) : data.writeUInt16LE(v, k * 2));
    const pad = (4 - (bin.length % 4)) % 4, off = bin.length + pad;
    bin = Buffer.concat([bin, Buffer.alloc(pad), data]);
    g.buffers[0].byteLength = bin.length;
    g.bufferViews.push({ buffer: 0, byteOffset: off, byteLength: data.length, target: 34963 });
    g.accessors.push({ bufferView: g.bufferViews.length - 1, byteOffset: 0, componentType: big ? 5125 : 5123, count: both.length, type: 'SCALAR', min: [Math.min(...both)], max: [Math.max(...both)] });
    prim.indices = g.accessors.length - 1;
  }
});
if (!DRY && (done || fixedCount)) { fs.writeFileSync(BIN, bin); fs.writeFileSync(GLTF, JSON.stringify(g)); }
console.log(`fix_zone_doublesided: ${done} click primitive(s) made double-sided, ${skipped} already double-sided (${fixedCount} PrimitiveCount fixed)${DRY ? ' (dry)' : ''}`);
