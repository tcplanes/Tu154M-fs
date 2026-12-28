#!/usr/bin/env node
const fs = require('fs');
const NAMES = /^cockpit_chairs(_ds)?_n$/;
for (const f of process.argv.slice(2)) {
  const g = JSON.parse(fs.readFileSync(f, 'utf8'));
  const done = [];
  for (const m of g.materials || []) {
    if (!NAMES.test(m.name || '') || (m.alphaMode && m.alphaMode !== 'OPAQUE')) continue;
    m.alphaMode = 'MASK'; m.alphaCutoff = 0.5; done.push(m.name);
  }
  if (done.length) fs.writeFileSync(f, JSON.stringify(g));
  console.log(f, done.length ? 'MASK: ' + done.join(', ') : 'nothing to do');
}
