// Tu-154M NATIVE, stream CLICKS: the click inventory, one line per cockpit-writable contract row.
//   node native/tools/click_inventory.js
// Needs: native/clicks/scan.json (click_scan.js), native/clicks/test/out/handlers.txt + covered.txt (clicks_test.exe).
// Writes: native/clicks/clicks.csv, native/clicks/missing_ids.txt.
// Columns:
//   name,kind,idx,lvar,rw,cmd_mode   contract row
//   native      what handles the click in the native module: adopt(core) | sim_set(core) | <kinds from the CLICKS notes>
//   xp154         xp154 file:line of the click logic (CLICKS notes)
//   startup     startup value set by xp154 (load / reset functions) "value@file:line"
//   test        specific (asserted in clicks_test) | adopt-sweep | sim-sweep | none (device: AVI)
//   other_xp   other xp154 writers of the dataref (system logic, for the system streams; not click logic)
//   id          generated id present (yes) or missing (CORE CLICKS-1: handled by name / dyn)
'use strict';
const fs = require('fs'), path = require('path');
const ROOT = path.join(__dirname, '..', '..');
const N = p => path.join(ROOT, p);
const rows = fs.readFileSync(N('contract/ckpt_drefs.csv'), 'utf8').trim().split(/\r?\n/).slice(1).map(l => {
  const c = []; let cur = '', q = false;
  for (const ch of l) { if (ch === '"') q = !q; else if (ch === ',' && !q) { c.push(cur); cur = ''; } else cur += ch; }
  c.push(cur);
  return c;
});
const scan = JSON.parse(fs.readFileSync(N('native/clicks/scan.json'), 'utf8'));
const dj = JSON.parse(fs.readFileSync(N('native/src/gen/drefs.json'), 'utf8'));
const hpath = N('native/clicks/test/out/handlers.txt');
if (!fs.existsSync(hpath)) { console.error('run native\\clicks\\test\\out\\clicks_test.exe first (writes handlers.txt)'); process.exit(1); }
const notes = {};
for (const l of fs.readFileSync(hpath, 'utf8').trim().split(/\r?\n/).slice(1)) {
  const [what, how, xp154] = l.split('\t');
  (notes[what] = notes[what] || []).push({ how, xp154 });
}
const covered = new Set(fs.readFileSync(N('native/clicks/test/out/covered.txt'), 'utf8').split(/\r?\n/).filter(Boolean));
const hasId = (name, kind) => kind === 'cmd' ? (name.startsWith('sim/') || !!dj.commands[name]) : kind === 'sim' ? true : !!dj.custom[name];

const PLAIN = new Set(['init', 'reset']);
const esc = s => /[",]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s;
const out = ['name,kind,idx,lvar,rw,cmd_mode,native,xp154,startup,test,other_xp,id'];
const missing = { dref: new Set(), cmd: new Set() };
const stats = {};
for (const r of rows) {
  const [name, kind, idx, lvar, rw, , , mode] = r;
  const writable = /w/.test(rw);
  if (!(writable || kind === 'cmd')) continue;
  const ns = notes[name] || [];
  const click = ns.filter(n => !PLAIN.has(n.how));
  const start = ns.filter(n => PLAIN.has(n.how));
  let native;
  if (kind === 'cmd') native = click.length ? [...new Set(click.map(n => n.how))].join('+') : 'NONE';
  else if (kind === 'sim') native = 'sim_set(core)';
  else if (kind === 'device') native = 'AVI touch (EFB screen)';
  else native = 'adopt(core)' + (click.length ? '+' + [...new Set(click.map(n => n.how))].join('+') : '');
  const xp154 = [...new Set(click.map(n => n.xp154))].join(' ; ');
  const startup = start.map(n => n.how + '@' + n.xp154).join(' ; ');
  let test;
  if (kind === 'device') test = 'none (device: AVI)';
  else if (covered.has(name)) test = 'specific';
  else if (kind === 'sim') test = 'sim-sweep';
  else if (kind === 'dref') test = 'adopt-sweep';
  else test = 'NONE';
  const known = new Set(ns.map(n => n.xp154.split(' ')[0]));
  const ow = (scan.writers[name] || []).filter(w => {
    const m = w.match(/^(\S+) @(\S*)/);
    if (!m) return false;
    if (known.has(m[1])) return false;
    return !/^(reset_switchers|sw_reset|coldDarkReset|aircraft_load|onModuleInit)$/.test(m[2]) && m[2] !== '';
  }).map(w => w.replace(/ =\S+$/, ''));
  const other = ow.slice(0, 4).join(' ; ') + (ow.length > 4 ? ` (+${ow.length - 4})` : '');
  const id = hasId(name, kind) ? 'yes' : 'missing';
  if (id === 'missing') missing[kind === 'cmd' ? 'cmd' : 'dref'].add(name);
  stats[test] = (stats[test] || 0) + 1;
  out.push([name, kind, idx, lvar, rw, mode, native, xp154, startup, test, other, id].map(x => esc(String(x || ''))).join(','));
}
fs.writeFileSync(N('native/clicks/clicks.csv'), out.join('\n') + '\n');
fs.writeFileSync(N('native/clicks/missing_ids.txt'),
  `# cockpit rows without a generated id (CORE request CLICKS-1); CLICKS handles them by name (dyn() / dispatch_name)\n` +
  `## datarefs (${missing.dref.size})\n` + [...missing.dref].sort().join('\n') + `\n## commands (${missing.cmd.size})\n` + [...missing.cmd].sort().join('\n') + '\n');
console.log(`clicks.csv: ${out.length - 1} rows;`, Object.entries(stats).map(([k, v]) => `${k} ${v}`).join(', '),
  `; missing ids: ${missing.dref.size} datarefs, ${missing.cmd.size} commands`);
