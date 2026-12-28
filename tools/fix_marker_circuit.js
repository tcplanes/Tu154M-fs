'use strict';
const fs = require('fs'), path = require('path'); const go = process.argv.includes('--go'); let bad = 0, n = 0;
const walk = (d, o = []) => { for (const e of fs.readdirSync(d, { withFileTypes: true })) { const p = path.join(d, e.name); if (e.isDirectory()) walk(p, o); else if (/^systems\.cfg$/i.test(e.name)) o.push(p); } return o; };
for (const f of walk(process.argv[2])) {
  let t = fs.readFileSync(f, 'latin1'); if (!/^Marker\.1\s*=/m.test(t)) { console.log('skip (no marker receiver)', f); continue; } n++;
  if (/CIRCUIT_MARKER_BEACON/.test(t)) { console.log('already done', f); continue; }
  const top = (k) => Math.max(...[...t.matchAll(new RegExp(`^${k}\\.(\\d+)\\s*=`, 'gm'))].map((m) => +m[1])), c = top('circuit') + 1, l = top('line') + 1;
  const o = t.match(/^circuit\.\d+ = Type:CIRCUIT_AUDIO:1#(Connections:[^#\r\n]+#Power:[^#\r\n]+)#Name:Audio[^\r\n]*(\r?\n)/m);
  if (o) { t = t.replace(o[0], `${o[0]}circuit.${c} = Type:CIRCUIT_MARKER_BEACON:1#${o[1]}#Name:Marker${o[2]}`); if (go) fs.writeFileSync(f, t, 'latin1'); console.log(go ? 'written' : 'would write', `circuit.${c} (2020 form)`, f); continue; }
  const m = t.match(/^line\.\d+ = Name:L_Audio #Connection:EssBus,Audio(\r?\n)/m); if (!m || !/ConsumerCfg:ConSmall/.test(t)) { console.log('UNEXPECTED layout', f); bad++; continue; }
  t = t.replace(m[0], `${m[0]}circuit.${c} = Name:Marker #Type:CIRCUIT_MARKER_BEACON #ConsumerCfg:ConSmall${m[1]}line.${l} = Name:L_Marker #Connection:EssBus,Marker${m[1]}`);
  if (go) fs.writeFileSync(f, t, 'latin1'); console.log(go ? 'written' : 'would write', `circuit.${c} line.${l}`, f);
}
if (!n) { console.log('no systems.cfg with a marker receiver'); bad++; } process.exit(bad ? 1 : 0);
