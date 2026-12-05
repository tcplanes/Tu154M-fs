// AVX helper: list the datarefs a xp154 Lua file uses (defineProperty / globalProperty* / createGlobalProperty*) with the
// native id (D_/DA_/DS_), "sim" (X-Plane sim dataref -> t154::sim()) or "MISSING". usage: node props.js <lua file>...
const fs = require('fs'), path = require('path');
const j = require('../../src/gen/drefs.json');
const C = j.custom, S = j.sim, CM = j.commands;
for (const f of process.argv.slice(2)) {
  const s = fs.readFileSync(f, 'utf8');
  const seen = new Set();
  console.log('== ' + path.basename(f));
  const re = /(?:(\w+)\s*=\s*|defineProperty\(\s*"(\w+)"\s*,\s*)?(globalProperty\w*|createGlobalProperty\w*|findCommand|sasl\.findCommand|createCommand|sasl\.createCommand)\(\s*"([^"]+)"(?:\s*,\s*(\d+))?/g;
  let m;
  while ((m = re.exec(s))) {
    const v = m[1] || m[2] || '', fn = m[3], name = m[4], idx = m[5];
    const key = v + '|' + name + '|' + (idx || '');
    if (seen.has(key)) continue; seen.add(key);
    let id;
    if (/Command/.test(fn)) id = CM[name] ? (CM[name].id || 'C?') : 'cmd-sim/missing';
    else if (C[name]) id = C[name].id + (C[name].type ? ' (' + C[name].type + (C[name].size ? ' x' + C[name].size : '') + ')' : '');
    else if (S[name] || name.startsWith('sim/') && !name.startsWith('sim/custom')) id = 'sim';
    else id = 'MISSING';
    console.log((v || '-').padEnd(28) + ' ' + name + (idx ? '[' + idx + ']' : '') + '  -> ' + id);
  }
}
