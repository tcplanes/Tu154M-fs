// Where does Plane Maker draw on the panel? Diff Panel_Preview_0.png (PM render of panel x 0..3071, y 0..2047, bottom-left
// aligned) against Panel.png, intersect with the cockpit coverage (work/cockpit_coverage.json), print boxes (panel px, y up).
// usage: node preview_diff.js [preview.png]   -> work/preview_diff.png (red = differs), work/preview_diff.json
const fs = require('fs'), path = require('path'), png = require('./png.js');
const ACF = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/cockpit_3d/-PANELS-/';
const prev = png.decode(process.argv[2] || ACF + 'Panel_Preview_0.png');
const pan = png.decode(ACF + 'Panel.png');
const W = prev.w, H = prev.h, S = 4;
const gw = Math.ceil(W / S), gh = Math.ceil(H / S);
const grid = new Uint8Array(gw * gh);
const out = { w: W, h: H, data: Buffer.alloc(W * H * 4) };
for (let r = 0; r < H; r++) {
  const y = H - 1 - r;                 // panel y (up)
  const pr = pan.h - 1 - y;            // Panel.png row
  for (let x = 0; x < W; x++) {
    const a = (r * W + x) * 4, b = (pr * pan.w + x) * 4;
    // composite Panel.png over white (PM preview background) for a fair compare
    const al = pan.data[b + 3] / 255;
    let d = 0;
    for (let k = 0; k < 3; k++) { const pv = pan.data[b + k] * al + 255 * (1 - al); d = Math.max(d, Math.abs(prev.data[a + k] - pv)); }
    const o = a;
    if (d > 40) { out.data[o] = 255; out.data[o + 1] = 0; out.data[o + 2] = 0; out.data[o + 3] = 255; grid[Math.floor(y / S) * gw + Math.floor(x / S)] = 1; }
    else { const g = (prev.data[a] + prev.data[a + 1] + prev.data[a + 2]) / 6; out.data[o] = out.data[o + 1] = out.data[o + 2] = g; out.data[o + 3] = 255; }
  }
}
fs.mkdirSync(path.join(__dirname, '..', 'work'), { recursive: true });
png.encode(out, path.join(__dirname, '..', 'work', 'preview_diff.png'));
// connected components on the grid (8-neighbour, 2-cell dilation)
const seen = new Uint8Array(gw * gh), boxes = [];
for (let i = 0; i < gw * gh; i++) {
  if (!grid[i] || seen[i]) continue;
  const st = [i]; seen[i] = 1; let x0 = 1e9, y0 = 1e9, x1 = -1, y1 = -1, n = 0;
  while (st.length) {
    const j = st.pop(); const x = j % gw, y = (j / gw) | 0; n++;
    x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y);
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) {
      const xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= gw || yy >= gh) continue;
      const k = yy * gw + xx; if (grid[k] && !seen[k]) { seen[k] = 1; st.push(k); }
    }
  }
  if (n >= 4) boxes.push({ x: x0 * S, y: y0 * S, w: (x1 - x0 + 1) * S, h: (y1 - y0 + 1) * S, cells: n });
}
let cov = [];
try { cov = JSON.parse(fs.readFileSync(path.join(__dirname, '..', 'work', 'cockpit_coverage.json'), 'utf8')).regions || []; } catch (e) {}
for (const b of boxes) {
  b.region = null;
  for (const r of cov) if (b.x < r.x + r.w && b.x + b.w > r.x && b.y < r.y + r.h && b.y + b.h > r.y) { b.region = r.id; break; }
}
boxes.sort((a, b) => b.cells - a.cells);
fs.writeFileSync(path.join(__dirname, '..', 'work', 'preview_diff.json'), JSON.stringify(boxes, null, 1));
for (const b of boxes.slice(0, 60)) console.log(`${b.x},${b.y} ${b.w}x${b.h} cells=${b.cells} region=${b.region}`);
console.log(boxes.length + ' boxes, ' + boxes.filter(b => b.region != null).length + ' in cockpit coverage');
