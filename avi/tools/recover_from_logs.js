// Recover scratchpad files (Write + Edit tool calls) from Claude chat logs (*.jsonl), latest state per path.
// usage: node recover_from_logs.js <logdir> <regex on basename> <outdir> [excludeSessionId]
const fs = require('fs'), path = require('path');
const [dir, re, out, excl] = process.argv.slice(2);
const R = new RegExp(re);
const ops = [];
function* readLines(file) {
  const fd = fs.openSync(file, 'r'); const buf = Buffer.alloc(1 << 24); let rest = Buffer.alloc(0), n;
  while ((n = fs.readSync(fd, buf, 0, buf.length, null)) > 0) {
    const data = Buffer.concat([rest, buf.subarray(0, n)]); let st = 0, i;
    while ((i = data.indexOf(10, st)) >= 0) { if (i - st < 4e8) yield data.toString('utf8', st, i); st = i + 1; }
    rest = Buffer.from(data.subarray(st));
  }
  if (rest.length) yield rest.toString('utf8'); fs.closeSync(fd);
}
for (const f of fs.readdirSync(dir).filter(f => f.endsWith('.jsonl'))) {
  if (excl && f.startsWith(excl)) continue;
  for (const ln of readLines(path.join(dir, f))) {
    if (!ln.includes('"tool_use"')) continue;
    let j; try { j = JSON.parse(ln); } catch { continue; }
    const c = j.message && j.message.content; if (!Array.isArray(c)) continue;
    for (const b of c) {
      if (b.type !== 'tool_use' || !b.input || !b.input.file_path) continue;
      const fp = b.input.file_path.replace(/\\/g, '/'); const base = path.basename(fp);
      if (!R.test(base)) continue;
      if (b.name === 'Write') ops.push({ t: j.timestamp, fp, base, kind: 'w', content: b.input.content, sess: f });
      else if (b.name === 'Edit') ops.push({ t: j.timestamp, fp, base, kind: 'e', old: b.input.old_string, neu: b.input.new_string, all: b.input.replace_all, sess: f });
    }
  }
}
ops.sort((a, b) => (a.t < b.t ? -1 : 1));
const state = {}, meta = {};
for (const o of ops) {
  if (o.kind === 'w') { state[o.fp] = o.content; meta[o.fp] = { t: o.t, sess: o.sess, edits: 0, fail: 0 }; }
  else if (state[o.fp] != null) {
    if (state[o.fp].includes(o.old)) { state[o.fp] = o.all ? state[o.fp].split(o.old).join(o.neu) : state[o.fp].replace(o.old, () => o.neu); meta[o.fp].edits++; meta[o.fp].t = o.t; }
    else meta[o.fp].fail++;
  }
}
fs.mkdirSync(out, { recursive: true });
const byBase = {};
for (const fp of Object.keys(state)) { const b = path.basename(fp); if (!byBase[b] || meta[fp].t > meta[byBase[b]].t) byBase[b] = fp; }
const idx = [];
for (const [b, fp] of Object.entries(byBase).sort()) {
  fs.writeFileSync(path.join(out, b), state[fp]);
  idx.push(`${b}\t${meta[fp].t}\t${meta[fp].sess}\tedits=${meta[fp].edits} failed=${meta[fp].fail}\t${fp}`);
}
fs.writeFileSync(path.join(out, '_INDEX.txt'), idx.join('\n') + '\n');
console.log(idx.length + ' files'); console.log(idx.join('\n'));
