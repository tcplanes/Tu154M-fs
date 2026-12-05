// Per-triangle mask of the XP panel texture that can be visible in the Tu-154M 3D cockpit: ATTR_cockpit(_region) triangles of
// tu154_cockpit.obj, drawn, whose ANIM_hide/ANIM_show gates do not statically hide them under the fixed M configuration.
// usage: node m_panel_mask.js -> avi/work/m_panel_mask.bin (Uint8 grid 1024 x 774, 4 px cells, row 0 = panel y 0) + .png preview
const fs = require('fs'), path = require('path'), png = require('./png');
const OBJ = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/tu154_cockpit.obj';
const M = { 'tu154b2/custom/b2/kontur_on': 0, 'sim/custom/b2/kontur_off': 1, 'sim/custom/b2/kontur_90th': 1, 'sim/custom/b2/kontur_70th': 1,
  'sim/custom/b2/kontur_pa_off': 1, 'tu154b2/custom/anim/show_gns': 4, 'sim/custom/t154cfg/hide_def': 0, 'tu154b2/custom/anim/b2_radios': 0 };
const PW = 4096, PH = 3096, S = 4, GW = PW / S, GH = Math.ceil(PH / S);
const L = fs.readFileSync(OBJ, 'utf8').split(/\r?\n/);
const vt = [], idx = []; let cockpit = false, dis = false; const stack = []; let cur = [];
const tris = [];
for (const line of L) {
  const t = line.trim().split(/\s+/), k = t[0];
  if (k === 'VT') vt.push([+t[7], +t[8]]);
  else if (k === 'IDX10') for (let i = 1; i < t.length; i++) idx.push(+t[i]);
  else if (k === 'IDX') idx.push(+t[1]);
  else if (k === 'ANIM_begin') { stack.push(cur); cur = cur.slice(); }
  else if (k === 'ANIM_end') cur = stack.pop() || [];
  else if (k === 'ANIM_hide' || k === 'ANIM_show') cur.push([k, +t[1], +t[2], t[3]]);
  else if (k === 'ATTR_cockpit' || k === 'ATTR_cockpit_region') cockpit = true;
  else if (k === 'ATTR_cockpit_device' || k === 'ATTR_no_cockpit_device' || k === 'ATTR_no_cockpit') cockpit = false;
  else if (k === 'ATTR_draw_disable') dis = true; else if (k === 'ATTR_draw_enable') dis = false;
  else if (k === 'TRIS' && cockpit && !dis) {
    // sequential hide/show semantics with the static values; unknown dref -> "possibly visible"
    let vis = true, known = true;
    for (const [a, v1, v2, d] of cur) {
      if (!(d in M)) { known = false; continue; }
      const inr = M[d] >= Math.min(v1, v2) && M[d] <= Math.max(v1, v2);
      if (inr) vis = a === 'ANIM_show';
    }
    if (!vis && known) continue;
    if (!vis) continue;   // statically hidden by a known gate (later unknown gates could only re-show via show: rare)
    for (let i = +t[1]; i < +t[1] + +t[2]; i += 3) tris.push([vt[idx[i]], vt[idx[i + 1]], vt[idx[i + 2]]]);
  }
}
const grid = new Uint8Array(GW * GH);
const e = (a, b, x, y) => (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
for (const tr of tris) {
  const P = tr.map(([u, v]) => [u * GW, v * GH]);
  const area = e(P[0], P[1], P[2][0], P[2][1]); if (Math.abs(area) < 1e-9) continue;
  const minx = Math.max(0, Math.floor(Math.min(...P.map(q => q[0])))), maxx = Math.min(GW - 1, Math.ceil(Math.max(...P.map(q => q[0]))));
  const miny = Math.max(0, Math.floor(Math.min(...P.map(q => q[1])))), maxy = Math.min(GH - 1, Math.ceil(Math.max(...P.map(q => q[1]))));
  for (let y = miny; y <= maxy; y++) for (let x = minx; x <= maxx; x++) {
    const w0 = e(P[1], P[2], x + .5, y + .5), w1 = e(P[2], P[0], x + .5, y + .5), w2 = e(P[0], P[1], x + .5, y + .5);
    if ((w0 >= 0 && w1 >= 0 && w2 >= 0) || (w0 <= 0 && w1 <= 0 && w2 <= 0)) grid[y * GW + x] = 1;
  }
}
const out = path.join(__dirname, '..', 'work');
fs.writeFileSync(path.join(out, 'm_panel_mask.bin'), grid);
const im = { w: GW, h: GH, data: Buffer.alloc(GW * GH * 4) };
for (let y = 0; y < GH; y++) for (let x = 0; x < GW; x++) { const o = ((GH - 1 - y) * GW + x) * 4, v = grid[y * GW + x] ? 255 : 0; im.data[o] = v; im.data[o + 1] = v; im.data[o + 2] = v; im.data[o + 3] = 255; }
png.encode(im, path.join(out, 'm_panel_mask.png'));
console.log('visible tris', tris.length, 'cells', grid.reduce((a, b) => a + b, 0));
