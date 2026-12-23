const fs = require('fs');
const S2020 = process.argv.includes('--sim2020');
const NAMES = new Set(['Cockpit_glass_out_glass', 'Cockpit_glass_out_glass_FO', 'Cockpit_side_glass_out']);
let bad = 0;
for (const f of process.argv.slice(2).filter(a => !a.startsWith('--'))) {
  const j = JSON.parse(fs.readFileSync(f, 'utf8')); let n = 0;
  for (const m of j.materials || []) {
    if (!NAMES.has(m.name)) continue;
    m.pbrMetallicRoughness = { baseColorFactor: S2020 ? [0.03, 0.035, 0.04, 0.5] : [0.55, 0.6, 0.65, 0.12], metallicFactor: 0, roughnessFactor: 0.05 };
    m.alphaMode = 'BLEND';
    delete m.extensions; delete m.normalTexture; delete m.occlusionTexture; delete m.emissiveTexture; delete m.emissiveFactor;
    m.extras = Object.assign(typeof m.extras === 'object' && m.extras ? m.extras : {}, { t154_ext_glass: S2020 ? 4 : 2 });
    n++;
  }
  if (!n) { console.log(`${f}: no exterior glass material`); bad = 3; continue; }
  fs.writeFileSync(f, JSON.stringify(j));
  console.log(`${f}: ${n} glass materials`);
}
process.exit(bad);
