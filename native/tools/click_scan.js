// Tu-154M NATIVE, stream CLICKS: who in xp154 reads / writes each cockpit-writable dataref and who handles each command.
// Reads the xp154 sources (read only) with the Lua parser; output native/clicks/scan.json, used by click_inventory.js.
//   node native/tools/click_scan.js
'use strict';
const fs = require('fs'), path = require('path');
const { parse } = require('../../host/tools/ncomp/parse.js');

const XP = process.env.T154_XP_DIR || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M';
const ROOTS = [XP + '/plugins/sasl/data/modules', XP + '/plugins/xtlua/init/scripts'];
const ROOT = path.join(__dirname, '..', '..');
const rel = f => path.relative(XP, f).replace(/\\/g, '/').replace('plugins/sasl/data/modules/Custom Module/', 'sasl/').replace('plugins/xtlua/init/scripts/', 'xtlua/');

function walkFiles(d, out) {
  for (const f of fs.readdirSync(d)) {
    const p = path.join(d, f);
    if (fs.statSync(p).isDirectory()) walkFiles(p, out); else if (f.endsWith('.lua')) out.push(p);
  }
  return out;
}
// fn(node, fname): fname = innermost enclosing named function ('' at chunk level, anon:<line> in an unnamed function there)
function walk(n, fn, fname = '') {
  if (!n || typeof n !== 'object') return;
  if (Array.isArray(n)) { for (const x of n) walk(x, fn, fname); return; }
  if (n.k === "Function" && fname === "") fname = "anon:" + n.line;   // chunk-level anonymous function (table entry ...)
  if (n.k) fn(n, fname);
  let inner = fname;
  if (n.k === 'LocalFunction') inner = n.name;
  for (const k in n) {
    if (k === 'line' || !n[k] || typeof n[k] !== 'object') continue;
    let f = inner;
    if ((n.k === 'Assign' || n.k === 'Local') && k === 'exprs') {
      // name the function expression after its target
      for (let i = 0; i < n[k].length; i++) {
        const e = n[k][i];
        let nm = fname;
        if (e && e.k === 'Function') {
          const t = n.k === 'Local' ? n.names[i] : n.targets[i];
          nm = typeof t === 'string' ? t : (t && t.k === 'Name' ? t.v : (t && t.k === 'Index' && t.key && t.key.k === 'String' ? t.key.v : fname));
        }
        walk(e, fn, nm);
      }
      continue;
    }
    if (n.k === 'Call' && k === 'args') {
      // registerCommandHandler(cmd, 0, function ...) / create_command(name, desc, function) / sasl.createCommand
      const cn = callee(n) || '';
      for (const a of n[k]) walk(a, fn, a && a.k === 'Function' ? 'cmd:' + cn + ':' + n.line : fname);
      continue;
    }
    walk(n[k], fn, f);
  }
}
// literal number value of an expression or 'x' (used for the startup-value inventory)
function val(e) { if (!e) return 'x'; if (e.k === 'Number') return String(e.v); if (e.k === 'Unop' && e.op === '-' && e.e.k === 'Number') return String(-e.e.v); if (e.k === 'True') return '1'; if (e.k === 'False') return '0'; return 'x'; }
const lit = e => e && e.k === 'String' ? e.v : null;
function callee(c) {
  const f = c.fn;
  if (!f) return null;
  if (f.k === 'Name') return f.v;
  if (f.k === 'Index' && f.obj.k === 'Name' && lit(f.key)) return f.obj.v + '.' + lit(f.key);
  return null;
}
const PROP = /^(?:sasl\.)?(?:globalProperty[a-z]*|createGlobalProperty[a-z]*|findDataRef|find_dataref|deferred_dataref|create_dataref|create_dataref_table|xp_dataref)$/;
function drefOf(e) {
  if (!e) return null;
  if (e.k === 'Call') { const cn = callee(e); if (cn && PROP.test(cn)) return lit(e.args[0]); }
  return null;
}

const W = {}, R = {}, CMDH = {};   // dref -> [loc]; cmd -> [{loc, kind}]
const add = (m, k, v) => { (m[k] = m[k] || []).includes(v) || m[k].push(v); };
const files = ROOTS.flatMap(r => walkFiles(r, []));
for (const f of files) {
  let ast;
  try { ast = parse(fs.readFileSync(f, 'latin1'), f); } catch (e) { console.error('PARSE', rel(f), e.message); continue; }
  const rf = rel(f);
  const xt = rf.startsWith('xtlua/');
  const bind = {};     // var -> dref
  const cmdv = {};     // var -> command name
  walk(ast, n => {
    if (n.k === 'Call') {
      const cn = callee(n);
      if (cn === 'defineProperty' && lit(n.args[0])) { const d = drefOf(n.args[1]); if (d) bind[lit(n.args[0])] = d; }
    }
    if ((n.k === 'Local' || n.k === 'Assign')) {
      const names = n.k === 'Local' ? n.names : n.targets.map(t => t.k === 'Name' ? t.v : (t.k === 'Index' && lit(t.key) ? lit(t.key) : null));
      (n.exprs || []).forEach((e, i) => {
        const nm = names[i];
        if (!nm) return;
        const d = drefOf(e);
        if (d) bind[nm] = d;
        if (e && e.k === 'Call') {
          const cn = callee(e);
          if (cn && /(?:findCommand|find_command|createCommand|create_command|deferred_command)$/.test(cn) && lit(e.args[0])) cmdv[nm] = lit(e.args[0]);
        }
      });
    }
  });
  const nameOf = e => e && (e.k === 'Name' ? e.v : (e.k === 'Index' && lit(e.key) ? lit(e.key) : null));
  walk(ast, (n, fname) => {
    const loc = rf + ':' + n.line;
    if (n.k === 'Call') {
      const cn = callee(n);
      if (!cn) return;
      if (/^(?:sasl\.)?(?:set|setDataRef|set_dataref)$/.test(cn)) {
        const a = n.args[0];
        const d = drefOf(a) || bind[nameOf(a)];
        if (d) add(W, d, loc + ' @' + fname + ' =' + val(n.args[1]));
      }
      if (/^(?:sasl\.)?(?:get|getDataRef)$/.test(cn)) {
        const a = n.args[0];
        const d = drefOf(a) || bind[nameOf(a)];
        if (d) add(R, d, rf);
      }
      // command handlers
      if (/registerCommandHandler$/.test(cn)) {
        const a = n.args[0];
        let c = cmdv[nameOf(a)];
        if (!c && a && a.k === 'Call') c = lit(a.args[0]);
        if (c) add(CMDH, c, loc + ' register');
      }
      if (/^(?:replace_command|wrap_command|create_command)$/.test(cn) && lit(n.args[0])) add(CMDH, lit(n.args[0]), loc + ' ' + cn);
      if (/^(?:sasl\.)?createCommand$/.test(cn) && lit(n.args[0])) add(CMDH, lit(n.args[0]), loc + ' create');
    }
    if (xt && n.k === 'Assign' && !(n.exprs.length === 1 && drefOf(n.exprs[0]))) {
      for (const t of n.targets) {
        let b = t;
        if (b.k === 'Index' && b.obj.k === 'Name' && bind[b.obj.v]) { add(W, bind[b.obj.v], loc + ' @' + fname + ' =' + val(n.exprs[0])); continue; }
        if (b.k === 'Name' && bind[b.v]) add(W, bind[b.v], loc + ' @' + fname + ' =' + val(n.exprs[n.targets.indexOf(t)]));
      }
    }
    if (xt && n.k === 'Name' && bind[n.v]) add(R, bind[n.v], rf);
    if (n.k === 'Invoke' && /^(?:once|start|stop)$/.test(n.name) && cmdv[nameOf(n.obj)]) add(CMDH, cmdv[nameOf(n.obj)], loc + ' invoke:' + n.name);
  });
}
fs.mkdirSync(path.join(ROOT, 'native', 'clicks'), { recursive: true });
fs.writeFileSync(path.join(ROOT, 'native', 'clicks', 'scan.json'), JSON.stringify({ writers: W, readers: R, cmdh: CMDH }, null, 1));
console.log(`files ${files.length}: writers ${Object.keys(W).length}, readers ${Object.keys(R).length}, cmd sites ${Object.keys(CMDH).length}`);
