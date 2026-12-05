// Coverage of the XP panel texture by ATTR_cockpit triangles of tu154_cockpit.obj -> connected regions (panel px, y up)
// usage: node cockpit_coverage.js <obj> <Panel.png> <outdir>
const fs = require('fs'), path = require('path'), png = require('./png');
const [objf, panelf, outdir] = process.argv.slice(2);
const PW = 4096, PH = 3096, S = 4, GW = PW / S, GH = Math.ceil(PH / S);
const L = fs.readFileSync(objf, 'utf8').split(/\r?\n/);
const vt = [], idx = []; let cockpit = false, dis = false; const stack = []; let cur = [];
const tris = [];
for (const line of L) {
  const t = line.trim().split(/\s+/), k = t[0];
  if (k === 'VT') vt.push([+t[7], +t[8]]);
  else if (k === 'IDX10') for (let i = 1; i < t.length; i++) idx.push(+t[i]);
  else if (k === 'IDX') idx.push(+t[1]);
  else if (k === 'ANIM_begin') { stack.push(cur); cur = cur.slice(); }
  else if (k === 'ANIM_end') cur = stack.pop() || [];
  else if (k === 'ANIM_hide' || k === 'ANIM_show') cur.push(`${k.slice(5)} ${+t[1]}..${+t[2]} ${t[3]}`);
  else if (k === 'ATTR_cockpit' || k === 'ATTR_cockpit_region') cockpit = true;
  else if (k === 'ATTR_cockpit_device' || k === 'ATTR_no_cockpit_device') cockpit = false;
  else if (k === 'ATTR_no_cockpit') cockpit = false;
  else if (k === 'ATTR_draw_disable') dis = true; else if (k === 'ATTR_draw_enable') dis = false;
  else if (k === 'TRIS' && cockpit) {
    for (let i = +t[1]; i < +t[1] + +t[2]; i += 3) tris.push({ p: [vt[idx[i]], vt[idx[i + 1]], vt[idx[i + 2]]], dis, ctx: cur.filter(c => /show_gns|uns|efb|kontur|taws|b2_radios|face/.test(c)) });
  }
}
const grid = new Uint8Array(GW * GH), gctx = new Array(GW * GH);
function raster(tr, val) {
  const P = tr.p.map(([u, v]) => [u * GW, v * GH]);
  const minx = Math.max(0, Math.floor(Math.min(...P.map(q => q[0])))), maxx = Math.min(GW - 1, Math.ceil(Math.max(...P.map(q => q[0]))));
  const miny = Math.max(0, Math.floor(Math.min(...P.map(q => q[1])))), maxy = Math.min(GH - 1, Math.ceil(Math.max(...P.map(q => q[1]))));
  const e = (a, b, x, y) => (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
  const area = e(P[0], P[1], P[2][0], P[2][1]);
  for (let y = miny; y <= maxy; y++) for (let x = minx; x <= maxx; x++) {
    // conservative: test cell centre and the 4 corners
    let hit = false;
    for (const [dx, dy] of [[.5, .5], [0, 0], [1, 0], [0, 1], [1, 1]]) {
      const w0 = e(P[1], P[2], x + dx, y + dy), w1 = e(P[2], P[0], x + dx, y + dy), w2 = e(P[0], P[1], x + dx, y + dy);
      if (area === 0) break;
      if ((w0 >= 0 && w1 >= 0 && w2 >= 0) || (w0 <= 0 && w1 <= 0 && w2 <= 0)) { hit = true; break; }
    }
    if (hit) { grid[y * GW + x] |= val; (gctx[y * GW + x] ||= new Set()); tr.ctx.forEach(c => gctx[y * GW + x].add(c)); }
  }
}
const skipped=[];
for (const tr of tris) { const us=tr.p.map(q=>q[0]), vs=tr.p.map(q=>q[1]);
  if ((Math.max(...us)-Math.min(...us))*PW>2000 && (Math.max(...vs)-Math.min(...vs))*PH>1500) { skipped.push(tr); continue; }
  raster(tr, tr.dis ? 2 : 1); }
console.log('skipped full-texture tris', skipped.length, skipped.filter(t=>!t.dis).length, 'visible');
// connected components (8-neighbour, 1-cell dilation)
const lab = new Int32Array(GW * GH).fill(-1); const regs = [];
for (let i = 0; i < GW * GH; i++) {
  if (!grid[i] || lab[i] >= 0) continue;
  const r = { x0: 1e9, y0: 1e9, x1: -1, y1: -1, cells: 0, vis: 0, ctx: new Set() }; const q = [i]; lab[i] = regs.length;
  while (q.length) {
    const c = q.pop(), cx = c % GW, cy = (c / GW) | 0;
    r.cells++; if (grid[c] & 1) r.vis++; r.x0 = Math.min(r.x0, cx); r.x1 = Math.max(r.x1, cx); r.y0 = Math.min(r.y0, cy); r.y1 = Math.max(r.y1, cy);
    if (gctx[c]) gctx[c].forEach(s => r.ctx.add(s));
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) {
      const nx = cx + dx, ny = cy + dy; if (nx < 0 || ny < 0 || nx >= GW || ny >= GH) continue;
      const n = ny * GW + nx; if (grid[n] && lab[n] < 0) { lab[n] = regs.length; q.push(n); }
    }
  }
  regs.push(r);
}
const out = regs.map((r, i) => ({ id: i, x: r.x0 * S, y: r.y0 * S, w: (r.x1 - r.x0 + 1) * S, h: (r.y1 - r.y0 + 1) * S, cells: r.cells, visible: r.vis > 0, ctx: [...r.ctx] }))
  .sort((a, b) => b.w * b.h - a.w * a.h);
fs.mkdirSync(outdir, { recursive: true });
fs.writeFileSync(path.join(outdir, 'cockpit_coverage.json'), JSON.stringify(out, null, 1));
// debug image: Panel.png at 1/4 with coverage tint, y flipped to image orientation
const P = png.decode(panelf), img = { w: GW, h: GH, data: new Uint8Array(GW * GH * 4) };
for (let y = 0; y < GH; y++) for (let x = 0; x < GW; x++) {
  const sx = x * S, sy = PH - 1 - y * S; const s = (Math.min(P.h - 1, Math.max(0, sy)) * P.w + sx) * 4;
  const d = ((GH - 1 - y) * GW + x) * 4, a = P.data[s + 3] / 255;
  let r = P.data[s] * a + 40 * (1 - a), g = P.data[s + 1] * a + 40 * (1 - a), b = P.data[s + 2] * a + 40 * (1 - a);
  const c = grid[y * GW + x]; if (c & 1) { r = r * .5 + 127; } else if (c & 2) { b = b * .5 + 127; }
  img.data[d] = r; img.data[d + 1] = g; img.data[d + 2] = b; img.data[d + 3] = 255;
}
png.encode(img, path.join(outdir, 'cockpit_coverage.png'));
console.log('tris', tris.length, 'regions', out.length);
for (const r of out.slice(0, 80)) console.log(r.id, r.x, r.y, r.w, r.h, r.visible ? '' : 'CLICK-ONLY', r.ctx.join(' ; '));
