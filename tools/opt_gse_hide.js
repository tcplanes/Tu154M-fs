#!/usr/bin/env node
'use strict';
const fs = require('fs'), path = require('path');
const ADD = ' (L:T154_opt_gse_hide, number) 0.5 &lt; and';
for (const dir of process.argv.slice(2)) {
  const cfg = fs.readFileSync(path.join(dir, fs.readdirSync(dir).find((f) => f.toLowerCase() === 'model.cfg')), 'latin1');
  const p = path.join(dir, /normal\s*=\s*(\S+)/i.exec(cfg)[1]), s = fs.readFileSync(p, 'utf8');
  let n = 0, had = 0;
  const o = s.replace(/<Component ID="[^"]*" Node="gse_[^"]*">[\s\S]*?<\/Component>/g, (c) => c.replace(/(<VISIBILITY_CODE>)([\s\S]*?)(<\/VISIBILITY_CODE>)/, (m, a, b, z) => {
    if (b.includes('T154_opt_gse_hide')) { had++; return m; } n++; return a + b.trimEnd() + ADD + z; }));
  if (n + had === 0) throw new Error(p + ': no gse_* visibility component');
  if (n) fs.writeFileSync(p, o);
  console.log(p, 'changed', n, 'already', had);
}
