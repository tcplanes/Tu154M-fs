// CLICKS helper: print the source of named functions of an xp154 Lua file.
//   node native/tools/click_fnsrc.js <file relative to xp154 plugins/> name1 name2 ...   (name "*CMDhandler" = suffix match)
'use strict';
const fs = require('fs');
const { parse } = require('../../host/tools/ncomp/parse.js');
const XP = (process.env.T154_XP_DIR || 'C:/Program Files (x86)/Steam/steamapps/common/X-Plane 12/Aircraft$1Tu154M') + '/plugins/';
const [file, ...names] = process.argv.slice(2);
const src = fs.readFileSync(XP + file, 'latin1');
const lines = src.split('\n');
const ast = parse(src, file);
const want = n => names.some(w => w.startsWith('*') ? n.endsWith(w.slice(1)) : w === n);
function walk(n) {
  if (!n || typeof n !== 'object') return;
  if (Array.isArray(n)) return n.forEach(walk);
  let nm = null, f = null;
  if (n.k === 'LocalFunction') { nm = n.name; f = n.func; }
  if (n.k === 'Assign' && n.exprs.length === 1 && n.exprs[0].k === 'Function') { const t = n.targets[0]; nm = t.k === 'Name' ? t.v : (t.key && t.key.v); f = n.exprs[0]; }
  if (nm && want(nm)) console.log(`--- ${file}:${f.line}\n` + lines.slice(f.line - 1, f.endLine).join('\n'));
  for (const k in n) if (k !== 'line' && n[k] && typeof n[k] === 'object') walk(n[k]);
}
walk(ast);
