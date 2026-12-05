// Per-TRIS table of every panel-texture / cockpit-device triangle batch in tu154_cockpit.obj (for CKPT material + UV remap
// + click areas). usage: node panel_tris.js <obj> <coverage.json> <out.csv>
const fs = require('fs');
const [objf, covf, outf] = process.argv.slice(2);
const PW = 4096, PH = 3096;
const regs = JSON.parse(fs.readFileSync(covf, 'utf8'));
const L = fs.readFileSync(objf, 'utf8').split(/\r?\n/);
const vt = [], idx = []; let kind = null, dis = false, manip = ''; const st = []; let cur = [];
const rows = [['obj_line', 'tris_offset', 'tris_count', 'kind', 'drawn', 'manip', 'u0px', 'v0px', 'u1px', 'v1px', 'region', 'gates']];
const q = s => /[",]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s;
L.forEach((line, li) => {
  const t = line.trim().split(/\s+/), k = t[0];
  if (k === 'VT') vt.push([+t[7], +t[8]]);
  else if (k === 'IDX10') for (let i = 1; i < t.length; i++) idx.push(+t[i]);
  else if (k === 'IDX') idx.push(+t[1]);
  else if (k === 'ANIM_begin') { st.push(cur); cur = cur.slice(); }
  else if (k === 'ANIM_end') cur = st.pop() || [];
  else if (k === 'ANIM_hide' || k === 'ANIM_show') cur.push(`${k.slice(5)} ${+t[1]}..${+t[2]} ${t[3]}`);
  else if (k === 'ATTR_cockpit' || k === 'ATTR_cockpit_region') kind = 'panel';
  else if (k === 'ATTR_cockpit_device') kind = 'device:' + t[1];
  else if (k === 'ATTR_no_cockpit' || k === 'ATTR_no_cockpit_device') kind = null;
  else if (k === 'ATTR_draw_disable') dis = true; else if (k === 'ATTR_draw_enable') dis = false;
  else if (k === 'ATTR_manip_none') manip = '';
  else if (k.startsWith('ATTR_manip_')) manip = t.slice(0, 6).join(' ').replace('ATTR_manip_', '');
  else if (k === 'TRIS' && kind) {
    const off = +t[1], n = +t[2]; let u0 = 1e9, v0 = 1e9, u1 = -1e9, v1 = -1e9;
    for (let i = off; i < off + n; i++) { const [u, v] = vt[idx[i]]; u0 = Math.min(u0, u); u1 = Math.max(u1, u); v0 = Math.min(v0, v); v1 = Math.max(v1, v); }
    let reg = '';
    if (kind === 'panel') {
      const cx = (u0 + u1) / 2 * PW, cy = (v0 + v1) / 2 * PH;
      const r = regs.find(r => cx >= r.x && cx <= r.x + r.w && cy >= r.y && cy <= r.y + r.h); reg = r ? 'R' + r.id : (u1 - u0 > 0.45 ? 'FULL' : '?');
    }
    const sx = kind === 'panel' ? PW : 1, sy = kind === 'panel' ? PH : 1, f = kind === 'panel' ? 0 : 4;
    rows.push([li + 1, off, n, kind, dis ? 0 : 1, q(manip), (u0 * sx).toFixed(f), (v0 * sy).toFixed(f), (u1 * sx).toFixed(f), (v1 * sy).toFixed(f), reg, q(cur.join(' ; '))]);
  }
});
fs.writeFileSync(outf, rows.map(r => r.join(',')).join('\n') + '\n');
console.log('rows', rows.length - 1);
