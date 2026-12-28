#!/usr/bin/env node
const fs = require('fs'), path = require('path');
const POS = 'PositionX="0" PositionY="3.73" PositionZ="18.8"';
const RMS = { t154_s_inverters: -34, t154_s_inverters_res_l: -38, t154_s_new_snds_po_run: -37, t154_s_new_snds_pts_run: -38,
  t154_s_engines_inn_apu_left: -28 };
for (const dir of process.argv.slice(2)) {
  const f = path.join(dir, 'sound.xml'); let s = fs.readFileSync(f, 'utf8'), n = [0, 0]; const s0 = s;
  s = s.replace(/<Sound\b[^>]*FileName="t154_ce_kvd_start_[lr]"[^>]*>\s*<VolumeCurve[\s\S]*?<\/VolumeCurve>/g, m => { n[0]++;
    return m.replace(/<VolumeCurve[\s\S]*/, '<VolumeCurve LocalVar="T154SND_eng_mix"><Point SimValue="0" Output="0"/><Point SimValue="1" Output="0.5"/></VolumeCurve>'); });
  const a = s.indexOf('<SimVarSounds>'), b = s.indexOf('</SimVarSounds>'); if (a < 0 || b < a || n[0] !== 3) throw new Error(f + ': unexpected layout ' + n);
  s = s.slice(0, a) + s.slice(a, b).replace(/<Sound\b[^>]*>/g, m => { if (/PositionX=|NodeName=/.test(m) || !(/ViewPoint="Inside"/.test(m) || /LocalVar="T154VO_[AB]"/.test(m))) return m;
    n[1]++; return m.replace(/ (FadeOutType=|\/?>)/, ` ${POS} $1`).replace(/^(<Sound(?:(?! PositionX)[^>])*?)(\/?>)$/, `$1 ${POS}$2`); }) + s.slice(b);
  if (s !== s0) fs.writeFileSync(f, s);
  console.log(dir.slice(-60), 'light-off', n[0], 'positioned', n[1], s !== s0 ? 'written' : 'no change');
  for (const [k, t] of Object.entries(RMS)) {
    const w = path.join(dir, k + '.wav'), d = fs.readFileSync(w); let o = 12; while (d.toString('latin1', o, o + 4) !== 'data') o += 8 + d.readUInt32LE(o + 4) + (d.readUInt32LE(o + 4) & 1);
    const len = d.readUInt32LE(o + 4), at = o + 8; let q = 0, pk = 0; for (let i = 0; i < len; i += 2) { const v = d.readInt16LE(at + i); q += v * v; pk = Math.max(pk, Math.abs(v)); }
    const r = 20 * Math.log10(Math.sqrt(q / (len / 2)) / 32768), g = Math.min(Math.pow(10, (t - r) / 20), 30000 / pk);
    if (g > 1.05) { for (let i = 0; i < len; i += 2) d.writeInt16LE(Math.round(d.readInt16LE(at + i) * g), at + i); fs.writeFileSync(w, d); }
    console.log(' ', k, r.toFixed(1), 'dB', g > 1.05 ? '-> +' + (20 * Math.log10(g)).toFixed(1) : 'ok');
  }
}
