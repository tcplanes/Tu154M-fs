// Extract every ATTR_cockpit (panel-texture) TRIS of an XP OBJ8 file: UV bbox in panel pixels + anim context.
// usage: node obj_cockpit_rects.js <obj> [panelW panelH] > out.json
const fs = require('fs');
const f = process.argv[2];
const PW = +(process.argv[3] || 4096), PH = +(process.argv[4] || 3096);
const L = fs.readFileSync(f, 'utf8').split(/\r?\n/);
const vt = [], idx = [];
let cockpit = false, drawDisabled = false, manip = null;
const stack = []; // anim blocks: array of {hides:[...]} entries
let cur = [];     // anim context entries for current block
const out = [];
for (let li = 0; li < L.length; li++) {
  const t = L[li].trim().split(/\s+/);
  const k = t[0];
  if (k === 'VT') vt.push([+t[1], +t[2], +t[3], +t[7], +t[8]]);
  else if (k === 'IDX10') for (let i = 1; i < t.length; i++) idx.push(+t[i]);
  else if (k === 'IDX') idx.push(+t[1]);
  else if (k === 'ANIM_begin') { stack.push(cur); cur = cur.slice(); }
  else if (k === 'ANIM_end') { cur = stack.pop() || []; }
  else if (k === 'ANIM_hide' || k === 'ANIM_show') cur.push(`${k === 'ANIM_hide' ? 'hide' : 'show'} ${t[1]}..${t[2]} ${t[3]}`);
  else if (k === 'ANIM_trans' || k === 'ANIM_rotate') { const d = t[t.length - 1]; if (!/^-?[\d.]+$/.test(d) && d !== 'none') cur.push(`${k === 'ANIM_trans' ? 'trans' : 'rot'} ${d}`); }
  else if (k === 'ANIM_trans_begin' || k === 'ANIM_rotate_begin') cur.push(`${k.replace('_begin', '')} ${t[t.length - 1]}`);
  else if (k === 'ATTR_cockpit' || k === 'ATTR_cockpit_region' || k === 'ATTR_cockpit_device') cockpit = true;
  else if (k === 'ATTR_no_cockpit') cockpit = false;
  else if (k === 'ATTR_draw_disable') drawDisabled = true;
  else if (k === 'ATTR_draw_enable') drawDisabled = false;
  else if (k.startsWith('ATTR_manip_') && k !== 'ATTR_manip_none') manip = t.slice(0).join(' ');
  else if (k === 'ATTR_manip_none') manip = null;
  else if (k === 'TRIS' && cockpit) {
    const off = +t[1], n = +t[2];
    let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9, p0 = [1e9, 1e9, 1e9], p1 = [-1e9, -1e9, -1e9];
    for (let i = off; i < off + n; i++) {
      const v = vt[idx[i]];
      const x = v[3] * PW, y = v[4] * PH;
      x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y);
      for (let a = 0; a < 3; a++) { p0[a] = Math.min(p0[a], v[a]); p1[a] = Math.max(p1[a], v[a]); }
    }
    out.push({ line: li + 1, off, n, drawDisabled, manip, rect: [x0, y0, x1, y1].map(v => Math.round(v * 10) / 10),
      pos: [p0.map(v => +v.toFixed(3)), p1.map(v => +v.toFixed(3))], ctx: cur.slice() });
  }
}
console.log(JSON.stringify(out, null, 1));
