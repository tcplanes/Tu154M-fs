// Port the recovered UNS tests (avi/tests/recovered) to the AVI stub: rewrite the stub / wind_push dofile paths.
const fs = require('fs'), path = require('path');
const T = path.join(__dirname, '..', 'tests');
const S = 'STUB_WAIT_NAVDB = true; dofile([[' + path.join(T, 'uns_stub.lua') + ']])';
const WP = 'dofile([[' + path.join(T, 'ported', 'wind_push.lua') + ']])';
const out = path.join(T, 'ported'); fs.mkdirSync(out, { recursive: true });
for (const f of fs.readdirSync(path.join(T, 'recovered'))) {
  if (!f.endsWith('.lua')) continue;
  let t = fs.readFileSync(path.join(T, 'recovered', f), 'utf8');
  if (!/uns_stub/.test(t) && f !== 'wind_push.lua') continue;
  t = t.replace(/dofile\((\[\[[^\]]*uns_stub(_m)?\.lua\]\]|SCR \.\. "uns_stub(_m)?\.lua")\)/g, () => S)
       .replace(/dofile\((\[\[[^\]]*wind_push\.lua\]\]|SCR \.\. "wind_push\.lua")\)/g, () => WP)
       .replace(/%USERPROFILE%\\AppData\\Local\\Temp\\claude\\[^\\]+\\[^\\]+\\scratchpad\\/g, () => path.join(T, '..', 'work', 'out') + '\\');
  fs.mkdirSync(path.join(T, '..', 'work', 'out'), { recursive: true });
  fs.writeFileSync(path.join(out, f), t);
}
console.log(fs.readdirSync(out).length + ' files');
