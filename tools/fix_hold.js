// COORD post-pass (01/12 user test 2: "push buttons do not work, FMS / MFD buttons do not work, only up/down switches").
// Push buttons wrote 1 on press and 0 on release; a click shorter than one host frame (or two, the host runs at <= 30 Hz)
// never reached the host. The release now LATCHES (host lvar_bus.lua CLICK LATCH):
//   L:T154C_* (commands)          release -> -1          (host: begin + end after MIN HOLD, clears to 0)
//   L:T154_* / L:T154X_* (datarefs) release -> -77 (RELEASE_MARK; host: 1 for MIN HOLD frames, then 0)
// Only while the L:var reads > 0 (a 'Leave' without a press writes nothing). Only press 1 / release 0 pairs on the same
// L:var are changed. Idempotent. Usage: node tools/fix_hold.js <model dir>
const fs = require('fs'), path = require('path');
const dir = process.argv[2];
const X = path.join(dir, 'TU154M_2024_interior.xml');
const bk = path.join(__dirname, '..', 'backup_fixclicks', 'TU154M_2024_interior.pre_hold.xml');
let xml = fs.readFileSync(X, 'utf8');
if (!fs.existsSync(bk)) fs.copyFileSync(X, bk);
let n = 0, nc = 0, nd = 0;
xml = xml.replace(/<(IMDefault|IMDrag)>([^<]*)<\/\1>/g, (all, tag, code) => {
  const press = code.match(/'(?:LeftSingle|Lock)' scmi 0 == if\{ 1 \(&gt;L:(T154[A-Z]*_[A-Za-z0-9_]+), number\) quit \}/);
  if (!press) return all;
  const v = press[1];
  const isCmd = v.startsWith('T154C_');
  const mark = isCmd ? '-1' : '-77';
  const rel = `if{ 0 (&gt;L:${v}, number) quit }`;
  if (!code.includes(rel)) return all;
  const neu = `if{ (L:${v}, number) 0 &gt; if{ ${mark} (&gt;L:${v}, number) } quit }`;
  n++; if (isCmd) nc++; else nd++;
  return `<${tag}>${code.split(rel).join(neu)}</${tag}>`;
});
fs.writeFileSync(X, xml);
console.log(`fix_hold: ${n} callbacks latched (${nc} command, ${nd} dataref)`);
