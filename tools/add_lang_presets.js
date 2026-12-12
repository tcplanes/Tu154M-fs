const fs = require('fs'), path = require('path');
const so = process.argv[2], withModel = process.argv.includes('--model');
const base = path.join(so, 'presets/TU154M/TU154M_NATIVE');
if (!fs.existsSync(path.join(base, 'config/aircraft.cfg'))) { console.error('base preset not found'); process.exit(1); }
const UP = '..\\..\\..\\..\\';
const LANGS = [
  { id: 'EN', tex: 'texture.EN', title: 'Tu154M for MSFS [EN cockpit]', vari: 'English cockpit' },
  { id: 'PL', tex: 'texture.PL', title: 'Tu154M for MSFS [PL cockpit]', vari: 'Polish cockpit (beige)' },
];
function copyDir(a, b) {
  fs.mkdirSync(b, { recursive: true });
  for (const e of fs.readdirSync(a, { withFileTypes: true })) {
    const p = path.join(a, e.name), q = path.join(b, e.name);
    e.isDirectory() ? copyDir(p, q) : fs.copyFileSync(p, q);
  }
}
const nl = s => (s.includes('\r\n') ? '\r\n' : '\n');
for (const L of LANGS) {
  if (!fs.existsSync(path.join(so, 'common', L.tex))) { console.error('missing common/' + L.tex); process.exit(2); }
  const dst = base + '_' + L.id;
  fs.rmSync(dst, { recursive: true, force: true });
  copyDir(path.join(base, 'config'), path.join(dst, 'config'));
  if (fs.existsSync(path.join(base, 'thumbnail'))) copyDir(path.join(base, 'thumbnail'), path.join(dst, 'thumbnail'));
  const ac = path.join(dst, 'config/aircraft.cfg');
  let s = fs.readFileSync(ac, 'latin1');
  s = s.replace(/^(\s*title\s*=\s*).*$/m, `$1"${L.title}"`).replace(/^(\s*ui_variation\s*=\s*).*$/m, `$1"${L.vari}"`);
  fs.writeFileSync(ac, s, 'latin1');
  const n = nl(s);
  fs.mkdirSync(path.join(dst, 'texture'), { recursive: true });
  fs.writeFileSync(path.join(dst, 'texture/texture.cfg'),
    ['[fltsim]', `fallback.1=${UP}common\\${L.tex}`, `fallback.2=${UP}common\\texture`, ''].join(n), 'latin1');
  if (withModel) {
    const mc = fs.readFileSync(path.join(so, 'common/model/model.cfg'), 'latin1')
      .replace(/^(\s*(?:normal|interior)\s*=\s*)(\S+\.xml)\s*$/gmi, (m, k, f) => `${k}${UP}common\\model\\${f}`);
    fs.mkdirSync(path.join(dst, 'model'), { recursive: true });
    fs.writeFileSync(path.join(dst, 'model/model.cfg'), mc, 'latin1');
  }
  console.log('preset', path.basename(dst), withModel ? '(texture + model)' : '(texture)');
}
