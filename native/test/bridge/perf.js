// BR-TEST - perf / bandwidth report of Tu154M_Systems.exe: per-frame host stats (exe --stats) split by the scenario's
// marks (scen/perf.lua: perf_idle / perf_powered / perf_taxi / perf_busy), plus the view clients' own counts.
//   node native/test/bridge/perf.js --stats stats.tsv --marks marks.txt [--view v0.json --view v1.json] [--dt 0.0333]
//        [--md report.md] [--json report.json]
// stats.tsv: tab separated, first line = column names (any order; '#' allowed): frame, core_ms, draw_ms_panel,
// draw_ms_efb, view_ms, tiles, bytes. Unknown columns are reported too. marks.txt: "<core frame>\t<label>" (SC.mark).
'use strict';
const fs = require('fs');
const av = process.argv.slice(2), opt = { view: [], dt: 1 / 30 };
for (let i = 0; i < av.length; i++) {
  const a = av[i];
  if (a === '--stats') opt.stats = av[++i]; else if (a === '--marks') opt.marks = av[++i]; else if (a === '--view') opt.view.push(av[++i]);
  else if (a === '--dt') opt.dt = +av[++i]; else if (a === '--boot-frames') opt.boot = +av[++i]; else if (a === '--host-frames') opt.hostFrames = true; else if (a === '--md') opt.md = av[++i]; else if (a === '--json') opt.json = av[++i];
  else { console.error('unknown option ' + a); process.exit(2); }
}
if (!opt.stats) { console.error('usage: perf.js --stats F [--marks F] [--view F]... [--md F] [--json F]'); process.exit(2); }

const lines = fs.readFileSync(opt.stats, 'utf8').split(/\r?\n/).filter(l => l.trim());
const cols = lines[0].replace(/^#\s*/, '').split(/\t|,/).map(s => s.trim());
const rows = lines.slice(1).filter(l => l[0] !== '#').map(l => l.split(/\t|,/).map(Number));
const ci = n => cols.indexOf(n);
const fcol = ci('frame') >= 0 ? ci('frame') : 0;
// exe --stats counts host frames (boot included); marks are core frames -> --host-frames subtracts --boot-frames
if (opt.hostFrames) for (const r of rows) r[fcol] -= opt.boot || 0;
const marks = opt.marks && fs.existsSync(opt.marks) ? fs.readFileSync(opt.marks, 'utf8').split(/\r?\n/).filter(Boolean).map(l => { const [f, n] = l.split('\t'); return { f: +f, n }; }) : [];
const phases = marks.length ? marks.map((m, i) => ({ name: m.n, a: m.f, b: i + 1 < marks.length ? marks[i + 1].f : Infinity })).filter(p => p.name.startsWith('perf_') && p.name !== 'perf_end')
  : [{ name: 'all', a: -Infinity, b: Infinity }];
const st = v => { if (!v.length) return null; const s = v.slice().sort((x, y) => x - y), sum = v.reduce((x, y) => x + y, 0); return { avg: sum / v.length, p95: s[Math.floor(s.length * 0.95)], max: s[s.length - 1], sum }; };
const num = cols.filter((c, i) => i !== fcol);
const res = { stats: opt.stats, columns: cols, frames: rows.length, phases: [] };
for (const p of phases) {
  const r = rows.filter(x => x[fcol] >= p.a && x[fcol] < p.b);
  const ph = { name: p.name, a: p.a, b: p.b, frames: r.length, simSeconds: +(r.length * opt.dt).toFixed(1) };
  for (const c of num) ph[c] = st(r.map(x => x[ci(c)]).filter(Number.isFinite));
  const secs = r.length * opt.dt;
  if (ph.tiles) ph.tilesPerSec = +(ph.tiles.sum / secs).toFixed(1);
  if (ph.bytes) ph.kbPerSec = +(ph.bytes.sum / secs / 1024).toFixed(1);
  const cpu = ['core_ms', 'draw_ms_panel', 'draw_ms_efb', 'view_ms'].filter(c => ph[c]);
  if (cpu.length) ph.cpuMsPerFrame = +cpu.reduce((s, c) => s + ph[c].avg, 0).toFixed(3); else if (ph.frame_ms) ph.cpuMsPerFrame = +ph.frame_ms.avg.toFixed(3);
  res.phases.push(ph);
}
// view clients' per-second bins (wall seconds since connect = sim seconds when the run is paced, mock pace=1): phase
// frames -> seconds = (boot frames + core frame) * dt; first and last second of a phase dropped (partial bins)
res.view = opt.view.filter(f => fs.existsSync(f)).map(f => JSON.parse(fs.readFileSync(f, 'utf8')));
for (const v of res.view) for (const p of res.phases) {
  if (!v.perSec || !Number.isFinite(p.a)) continue;
  const s0 = Math.ceil(((opt.boot || 0) + p.a) * opt.dt) + 1, s1 = Math.floor(((opt.boot || 0) + Math.min(p.b, p.a + p.frames)) * opt.dt) - 1;
  const bins = v.perSec.slice(s0, Math.max(s0, s1));
  if (!bins.length) continue;
  p['view' + v.gauge] = { tilesPerSec: +(bins.reduce((x, b) => x + b.tiles, 0) / bins.length).toFixed(1), kbPerSec: +(bins.reduce((x, b) => x + b.bytes, 0) / bins.length / 1024).toFixed(1),
    kbPerSecMax: +(Math.max(...bins.map(b => b.bytes)) / 1024).toFixed(1), seconds: bins.length };
}
for (const v of res.view) delete v.perSec;
if (opt.json) fs.writeFileSync(opt.json, JSON.stringify(res, null, 1));
const f2 = (o, k = 'avg') => (o ? o[k].toFixed(2) : '-');
const md = ['| phase | frames | core ms avg / p95 / max | draw panel ms | draw EFB ms | view ms | frame ms avg / p95 / max | CPU ms/frame | tiles/s | KB/s | panel ws tiles/s, KB/s (max) | EFB ws tiles/s, KB/s (max) |', '|---|---|---|---|---|---|---|---|---|---|---|---|'];
for (const p of res.phases) md.push(`| ${p.name} | ${p.frames} | ${f2(p.core_ms)} / ${f2(p.core_ms, 'p95')} / ${f2(p.core_ms, 'max')} | ${f2(p.draw_ms_panel)} / ${f2(p.draw_ms_panel, 'p95')} | ${f2(p.draw_ms_efb)} / ${f2(p.draw_ms_efb, 'p95')} | ${f2(p.view_ms)} | ${f2(p.frame_ms)} / ${f2(p.frame_ms, 'p95')} / ${f2(p.frame_ms, 'max')} | ${p.cpuMsPerFrame ?? '-'} | ${p.tilesPerSec ?? '-'} | ${p.kbPerSec ?? '-'} | ${p.view0 ? `${p.view0.tilesPerSec}, ${p.view0.kbPerSec} (${p.view0.kbPerSecMax})` : '-'} | ${p.view1 ? `${p.view1.tilesPerSec}, ${p.view1.kbPerSec} (${p.view1.kbPerSecMax})` : '-'} |`);
for (const v of res.view) md.push(`\nview client gauge ${v.gauge}: ${v.tiles} tiles in ${v.seconds} s wall (${v.tilesPerSec} tiles/s, ${(v.bytesPerSec / 1024).toFixed(1)} KB/s), wire/raw ${v.ratio}, errors ${v.errors.length}`);
const out = `# Bridge perf / bandwidth (${new Date().toISOString().slice(0, 16)})\n\nstats ${opt.stats}, ${rows.length} frames, columns: ${cols.join(', ')}\n\n` + md.join('\n') + '\n';
if (opt.md) fs.writeFileSync(opt.md, out);
console.log(out);
