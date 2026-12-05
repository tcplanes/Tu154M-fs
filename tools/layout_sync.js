// layout_sync.js <relpath>... : refresh (or add) entries of the installed Community package layout.json + manifest size
'use strict';
const fs = require('fs'), path = require('path');
const PKG = path.join(process.env.APPDATA, 'Microsoft Flight Simulator 2024/Packages/Community/tu154m-fs');
const L = JSON.parse(fs.readFileSync(path.join(PKG, 'layout.json'), 'utf8'));
for (const r of process.argv.slice(2)) {
  const st = fs.statSync(path.join(PKG, r)); let e = L.content.find(x => x.path === r);
  if (!e) { e = { path: r }; L.content.push(e); }
  e.size = st.size; e.date = Number(BigInt(Math.round(st.mtimeMs)) * 10000n + 116444736000000000n);
  console.log('layout: ' + r + ' ' + st.size);
}
fs.writeFileSync(path.join(PKG, 'layout.json'), JSON.stringify(L, null, 2));
const M = JSON.parse(fs.readFileSync(path.join(PKG, 'manifest.json'), 'utf8'));
M.total_package_size = String(L.content.reduce((a, x) => a + x.size, 0) + fs.statSync(path.join(PKG, 'layout.json')).size).padStart(20, '0');
fs.writeFileSync(path.join(PKG, 'manifest.json'), JSON.stringify(M, null, 2));
