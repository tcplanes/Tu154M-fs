// list wasm sections (id, size, custom name)
const b = require('fs').readFileSync(process.argv[2]); let o = 8;
const leb = () => { let r = 0, s = 0, x; do { x = b[o++]; r |= (x & 127) << s; s += 7; } while (x & 128); return r >>> 0; };
while (o < b.length) { const id = b[o++], sz = leb(), st = o; let name = '';
  if (id === 0) { const n = leb(); name = b.slice(o, o + n).toString(); }
  console.log(id, sz, name); o = st + sz; }
