'use strict';
const fs = require('fs'), path = require('path');
const dir = process.argv[2], CHECK = process.argv.includes('--check');
if (!dir) { console.error('usage: split_own_accessors.js <model dir> [--check]'); process.exit(2); }
const files = fs.readdirSync(dir).filter(f => /^x\d_.*\.gltf$/i.test(f)).sort(); if (!files.length) { console.error('no x*.gltf in ' + dir); process.exit(2); }
let bad = 0;
for (const f of files) {
  const g = JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8')), key = p => JSON.stringify([Object.entries(p.attributes).sort(), p.indices]);
  const names = new Set(g.nodes.map(n => n.name)), uid = 'ASOBO_unique_id', done = [];
  for (let mi = 0, e = g.meshes.length; mi < e; mi++) {
    const m = g.meshes[mi], sets = new Map(); for (const p of m.primitives || []) { const k = key(p); if (!sets.has(k)) sets.set(k, []); sets.get(k).push(p); }
    if (sets.size < 2) continue; done.push(m.name); if (CHECK) continue;
    const users = g.nodes.map((n, i) => i).filter(i => g.nodes[i].mesh === mi); if (users.some(i => g.nodes[i].skin != null)) throw new Error(`${f}: ${m.name} is skinned`);
    const [first, ...rest] = [...sets.values()]; m.primitives = first;
    rest.forEach((prims, k) => { g.meshes.push({ name: `${m.name}_part${k + 2}`, primitives: prims }); const nm = g.meshes.length - 1;
      for (const u of users) { const n = g.nodes[u], name = `${n.name}_part${k + 2}`; if (names.has(name)) throw new Error(`${f}: node ${name} exists`); names.add(name);
        const c = { name, mesh: nm }; if (n.extensions && n.extensions[uid]) c.extensions = { [uid]: { id: `${n.extensions[uid].id}_part${k + 2}` } };
        g.nodes.push(c); (n.children = n.children || []).push(g.nodes.length - 1); } });
  }
  bad += done.length; console.log(f, done.length ? `${CHECK ? 'OWN ACCESSORS' : 'split'}: ${done.join(', ')}` : 'ok');
  if (done.length && !CHECK) fs.writeFileSync(path.join(dir, f), JSON.stringify(g));
}
process.exit(CHECK && bad ? 1 : 0);
