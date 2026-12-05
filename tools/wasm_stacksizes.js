// dump StackSizesSection (pairs: funcIndex LEB, stackSize LEB) vs function counts
const b = require('fs').readFileSync(process.argv[2]); let o = 8;
const leb = () => { let r = 0, s = 0, x; do { x = b[o++]; r += (x & 127) * 2 ** s; s += 7; } while (x & 128); return r; };
let nImpF = 0, nF = 0;
while (o < b.length) { const id = b[o++], sz = leb(), st = o;
  if (id === 2) { const n = leb(); for (let i = 0; i < n; i++) { let l = leb(); o += l; l = leb(); o += l; const k = b[o++]; if (k === 0) { leb(); nImpF++; } else if (k === 1) { o++; const f = b[o++]; leb(); if (f & 1) leb(); } else if (k === 2) { const f = b[o++]; leb(); if (f & 1) leb(); } else { o += 2; } } }
  if (id === 3) nF = leb();
  if (id === 0) { const n = leb(); const name = b.slice(o, o + n).toString(); o += n;
    if (name === 'StackSizesSection') { const ents = []; while (o < st + sz) { const f = leb(), s = leb(); ents.push([f, s]); }
      const idx = ents.map(e => e[0]); console.log({ nImpF, nF, entries: ents.length, minIdx: Math.min(...idx), maxIdx: Math.max(...idx),
        overDefined: idx.filter(i => i >= nF).length, overTotal: idx.filter(i => i >= nF + nImpF).length, end: o === st + sz }); } }
  o = st + sz; }
