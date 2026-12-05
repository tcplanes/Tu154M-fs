// Count LuaJIT/5.2 string escapes (\xHH, \z, \u{}) inside quoted Lua string literals (comments and long strings skipped).
// usage: node scan_escapes.js <dir> [<dir>...]
const fs = require('fs'), path = require('path');
const tot = { x: 0, z: 0, u: 0 }, files = [];
function scan(src) {
  const c = { x: 0, z: 0, u: 0 }; let i = 0; const n = src.length;
  while (i < n) {
    const ch = src[i];
    if (ch === '-' && src[i + 1] === '-') {
      const m = src.slice(i + 2, i + 40).match(/^\[(=*)\[/);
      if (m) { const e = src.indexOf(']' + m[1] + ']', i + 4); i = e < 0 ? n : e + m[1].length + 2; }
      else { const e = src.indexOf('\n', i); i = e < 0 ? n : e + 1; }
    } else if (ch === '[' && /^\[=*\[/.test(src.slice(i, i + 40))) {
      const m = src.slice(i, i + 40).match(/^\[(=*)\[/); const e = src.indexOf(']' + m[1] + ']', i + 2); i = e < 0 ? n : e + m[1].length + 2;
    } else if (ch === '"' || ch === "'") {
      let j = i + 1;
      while (j < n && src[j] !== ch && src[j] !== '\n') {
        if (src[j] === '\\') {
          const d = src[j + 1];
          if (d === 'x' && /^[0-9a-fA-F]{2}$/.test(src.slice(j + 2, j + 4))) c.x++;
          else if (d === 'z') c.z++;
          else if (d === 'u' && src[j + 2] === '{') c.u++;
          j += 2;
        } else j++;
      }
      i = j + 1;
    } else i++;
  }
  return c;
}
function walk(d) {
  for (const f of fs.readdirSync(d)) {
    const p = path.join(d, f); const s = fs.statSync(p);
    if (s.isDirectory()) walk(p);
    else if (f.endsWith('.lua')) {
      const c = scan(fs.readFileSync(p, 'latin1'));
      if (c.x + c.z + c.u) { files.push([c.x + c.z + c.u, p, c]); for (const k in c) tot[k] += c[k]; }
    }
  }
}
for (const d of process.argv.slice(2)) walk(d);
files.sort((a, b) => b[0] - a[0]);
for (const [n, p, c] of files) console.log(`${String(n).padStart(4)}  x=${c.x} z=${c.z} u=${c.u}  ${p}`);
console.log(`TOTAL files=${files.length} \\x=${tot.x} \\z=${tot.z} \\u{}=${tot.u}`);
