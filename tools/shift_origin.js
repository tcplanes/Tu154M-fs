// COORD post-pass (01/12 night, user test 2: "external camera sits too much in front").
// The models keep the X-Plane acf origin (~2.7 m behind the nose); MSFS external cameras (Origin "Center") pivot on the
// visual model origin, so the chase view orbited the nose. Every model's scene root is moved FORWARD by the datum
// offset (LEMAC, 65.302 ft = 19.904 m), i.e. the model origin becomes the datum; flight_model.cfg follows:
//   reference_datum_position -65.302 -> 0 (datum relative to the model origin)
//   aero_center_lift -69.636 -> -4.334 (SDK: relative to the model origin, not the datum)
// Everything else in the cfgs is datum-relative and unchanged. Idempotent (root extras.t154_origin_shift_m).
// Usage: node tools/shift_origin.js <SimObject common dir>
const fs = require('fs'), path = require('path');
const common = process.argv[2];
const SHIFT_FT = 65.302, SHIFT_M = SHIFT_FT * 0.3048;
const mdir = path.join(common, 'model');
for (const f of fs.readdirSync(mdir).filter(f => f.endsWith('.gltf'))) {
  const p = path.join(mdir, f);
  const g = JSON.parse(fs.readFileSync(p, 'utf8'));
  for (const r of g.scenes[g.scene || 0].nodes) {
    const n = g.nodes[r];
    if (n.matrix) throw new Error(f + ': root has a matrix');
    n.extras = n.extras || {};
    const done = n.extras.t154_origin_shift_m || 0;
    const d = SHIFT_M - done;
    if (Math.abs(d) < 1e-9) { console.log(f, 'already shifted'); continue; }
    const t = n.translation || [0, 0, 0];
    t[2] += d;                                  // glTF +z = forward (nose at +z)
    n.translation = t;
    n.extras.t154_origin_shift_m = SHIFT_M;
    console.log(f, 'root', n.name, 'translation z', t[2].toFixed(3));
  }
  fs.writeFileSync(p, JSON.stringify(g));
}
const fm = path.join(common, 'config', 'flight_model.cfg');
let s = fs.readFileSync(fm, 'utf8');
s = s.replace(/^reference_datum_position = -65\.302, 0, 0/m, 'reference_datum_position = 0.000, 0, 0')
     .replace(/^aero_center_lift = -69\.636/m, 'aero_center_lift = ' + (-69.636 + SHIFT_FT).toFixed(3));
s = s.replace(/only aero_center_lift is from the model origin \(= acf origin\)\./, 'only aero_center_lift is from the model origin (= the datum since 01/12, tools/shift_origin.js).');
fs.writeFileSync(fm, s);
console.log(s.match(/^reference_datum_position.*$/m)[0], '|', s.match(/^aero_center_lift.*$/m)[0]);
