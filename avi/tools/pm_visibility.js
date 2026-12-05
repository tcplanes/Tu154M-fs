// Plane Maker generic instruments (acf PANEL_3D) -> which ones can be visible in the Tu-154M 3D cockpit.
// 1. static visibility under the fixed M configuration (T154.config_i: kontur_on 0, kontur_90th/70th 1, pa_off 1; UNS show_gns 4)
// 2. conservative panel bbox (POS +- natural image size*SIZE +- max |CORNERS delta|) intersected with the panel area that M-visible
//    ATTR_cockpit triangles sample (contract/panel_tris.csv, tris gates evaluated with the same config)
// usage: node pm_visibility.js  -> avi/pm_panel/pm_inventory.csv + summary
const fs = require('fs'), path = require('path');
const ROOT = '%USERPROFILE%/Documents/Tu154M_MSFS/';
const ACF = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M/';
const GEN = ACF + 'cockpit_3d/generic/', RES = 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Resources/bitmaps/cockpit/';
const inst = JSON.parse(fs.readFileSync(ROOT + 'avi/work/pm_inst.json', 'utf8'));
const M = { 'tu154b2/custom/b2/kontur_on': 0, 'sim/custom/b2/kontur_off': 1, 'sim/custom/b2/kontur_90th': 1, 'sim/custom/b2/kontur_70th': 1,
  'sim/custom/b2/kontur_pa_off': 1, 'tu154b2/custom/anim/show_gns': 4, 'sim/custom/t154cfg/hide_def': 0, 'sim/custom/t154cfg/hide_autoladder': 0,
  'tu154b2/custom/anim/b2_radios': 0 };
// condition -> true (always), false (never), null (depends on a runtime value)
function evalCond(s) {
  const w = s.split(/\s+/), v = +w[1], d = w[2];
  if (!(d in M)) return null;
  const x = M[d];
  if (w[0] === 'SHOW_EQUAL') return x === v; if (w[0] === 'SHOW_GREATER') return x >= v; if (w[0] === 'SHOW_LESS') return x <= v;  // inclusive: SHOW_GREATER 1 tcas_pwr (0/1), SHOW_LESS 0 fl_mode + SHOW_GREATER 0 cas67_screen_test on the default ATC annunciator
  if (w[0] === 'HIDE') return null;
  return null;
}
function evalGate(g) {   // obj gate "hide a..b dref" / "show a..b dref"
  const m = g.trim().match(/^(hide|show) (\S+)\.\.(\S+) (\S+)$/); if (!m) return null;
  if (!(m[4] in M)) return null;
  const inr = M[m[4]] >= +m[2] && M[m[4]] <= +m[3];
  return m[1] === 'hide' ? !inr : inr;
}
const { pmQuad, PM_DY } = require('./pm_visibility_lib.js');
const sizeCache = {};
function imgSize(im) {
  if (!im) return null;
  if (im in sizeCache) return sizeCache[im];
  for (const base of [GEN, RES]) for (const f of [im + '.png', im + '-1.png', im]) {
    const p = base + f;
    if (fs.existsSync(p) && fs.statSync(p).isFile()) { const b = fs.readFileSync(p); if (b.readUInt32BE(12) === 0x49484452) return (sizeCache[im] = [b.readUInt32BE(16), b.readUInt32BE(20)]); }
  }
  return (sizeCache[im] = null);
}
// M-visible cockpit panel rects
const tris = fs.readFileSync(ROOT + 'contract/panel_tris.csv', 'utf8').trim().split(/\r?\n/).slice(1).map(l => l.split(','));
const vis = [];
for (const t of tris) {
  if (t[3] !== 'panel' || t[4] !== '1') continue;
  const gates = (t[11] || '').split(';').filter(x => x.trim());
  if (gates.some(g => evalGate(g) === false)) continue;
  vis.push({ x0: +t[6], y0: +t[7], x1: +t[8], y1: +t[9], region: t[10], line: t[0] });
}
const MASK = fs.readFileSync(ROOT + 'avi/work/m_panel_mask.bin'), MGH = MASK.length / 1024;
const RECTS = fs.readFileSync(ROOT + 'contract/panel_rects.csv', 'utf8').trim().split(String.fromCharCode(10)).slice(2).map(l => l.trim().split(',')).filter(c => c[1] === 'TU154_PANEL').map(c => [+c[4], +c[5], +c[4] + +c[6], +c[5] + +c[7], c[0]]);
const rows = [], stat = { total: 0, static_hidden: 0, no_overlap: 0, candidate: 0 }, byType = {};
for (const [k, i] of inst.entries()) {
  stat.total++;
  const conds = i.gcond.concat(i.cond).map(evalCond);
  const sh = conds.some(c => c === false);
  let bb = null, reg = '';
  if (i.pos) {
    let sz = imgSize(i.image || (i.type === 'EFIS_map_s_HM' ? null : null)) || [64, 64];
    if (i.type === 'gen_LED') sz = [sz[0] / 10 * (+i.DIGITS || 1), sz[1]];
    if (i.type === 'EFIS_map_s_HM') sz = [512, 512];
    const s = i.size || 1;
    const q = pmQuad(i, sz);
    if (q && i.type !== 'EFIS_map_s_HM' && i.type !== 'gen_LED' && i.type !== 'gen_text') { const xs = q.map(v => v[0]), ys = q.map(v => v[1]); bb = [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)]; }
    else { const c = i.corners || []; const cm = c.length ? Math.max(...c.map(Math.abs)) : 0;
      const w = sz[0] * s + cm, h = sz[1] * s + cm; bb = [i.pos[0] - w, i.pos[1] - h + PM_DY, i.pos[0] + w, i.pos[1] + h + PM_DY]; }
    // visible cells of the per-triangle M mask (m_panel_mask.js) inside the bbox, plus the region names of the panel_rects it touches
    let n = 0;
    for (let y = Math.max(0, Math.floor(bb[1] / 4)); y <= Math.min(MGH - 1, Math.floor(bb[3] / 4)); y++)
      for (let x = Math.max(0, Math.floor(bb[0] / 4)); x <= Math.min(1023, Math.floor(bb[2] / 4)); x++) n += MASK[y * 1024 + x];
    if (n > 0) { const hits = new Set(); for (const r of RECTS) if (bb[0] < r[2] && bb[2] > r[0] && bb[1] < r[3] && bb[3] > r[1]) hits.add(r[4]); reg = (hits.size ? [...hits].join(' ') : '?') + ' cells=' + n; }
  }
  let verdict;
  if (sh) { verdict = 'DROP_static_hidden'; stat.static_hidden++; }
  else if (!reg) { verdict = 'DROP_not_on_visible_cockpit_panel'; stat.no_overlap++; }
  else { verdict = 'CANDIDATE'; stat.candidate++; }
  const key = i.type + ' ' + verdict; byType[key] = (byType[key] || 0) + 1;
  rows.push([k, i.type, '"' + i.name + '"', i.image || '', i.dref || '', i.pos ? i.pos.join(' ') : '', bb ? bb.map(Math.round).join(' ') : '', reg, verdict,
    '"' + i.groups.join('/') + '"', '"' + i.gcond.concat(i.cond).join('; ') + '"'].join(','));
}
fs.mkdirSync(ROOT + 'avi/pm_panel', { recursive: true });
fs.writeFileSync(ROOT + 'avi/pm_panel/pm_inventory.csv', 'idx,type,name,image,dataref,pos,bbox,visible_regions,verdict,groups,conditions\n' + rows.join('\n') + '\n');
console.log(JSON.stringify(stat)); console.log('visible panel tris', vis.length);
Object.entries(byType).sort().forEach(e => console.log(e[1], e[0]));
