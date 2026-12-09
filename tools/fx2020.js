const fs = require('fs'), path = require('path');
const SCALE = {
  T154_InstSpot: 0.005, T154_InstSpotS: 0.005, T154_InstSpotL: 0.005,
  T154_FloodSpot: 0.15, T154_ConsoleSpot: 0.15, T154_EngFlood: 0.15, T154_DomeSpot: 0.15, T154_DomeOmni: 0.15,
  T154_StripOmni: 0.15, T154_SmallOmni: 0.15,
};
let bad = 0;
for (const dir of process.argv.slice(2)) {
  let n = 0;
  for (const [name, k] of Object.entries(SCALE)) {
    const p = path.join(dir, name + '.fx');
    if (!fs.existsSync(p)) { console.log(`${p}: missing`); bad = 3; continue; }
    let t = fs.readFileSync(p, 'utf8');
    if (t.includes('; T154_FX2020')) continue;
    let hit = 0;
    t = t.replace(/^(Intensity=)([0-9.]+)/m, (m, a, v) => { hit++; return a + +(parseFloat(v) * k).toPrecision(4); });
    if (!hit) { console.log(`${p}: no Intensity`); bad = 3; continue; }
    t = t.replace(/\s*$/, '') + `\r\n; T154_FX2020 x${k} (tools/fx2020.js: MSFS 2020 renders cockpit lights far brighter than 2024)\r\n`;
    fs.writeFileSync(p, t); n++;
  }
  console.log(`${dir}: ${n} fx scaled`);
}
process.exit(bad);
