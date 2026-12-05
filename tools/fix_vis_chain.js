// fix_vis_chain.js - model post-pass (03/12 user flight report: "refuelling hose" hanging under the right wing, no truck).
// X-Plane evaluates ANIM_hide/ANIM_show as one sequence down the nested ANIM_begin blocks: start visible, every hide/show
// whose range matches sets the state, inner commands can re-show what an outer hide removed. The converter puts each
// nesting level on its own node and starts every node's code at "1 sp9", so a node whose code is only ANIM_show
// (e.g. xp154 ground_def fuel hose: hide fuel_tanker 499..1000 > hide -501..501 > show -2..2) became
// "1 sp9 ... if{ 1 sp9 } l9" = always visible, regardless of its ancestors.
// The flight also showed the truck body hidden while its hose showed: visibility on the mesh-less group nodes does not
// reach their children. This pass therefore rewrites every visibility code below an ancestor that has one as the full
// X-Plane sequence: all ancestor nodes' clauses root->leaf, then its own. Exact X-Plane semantics whether or not MSFS
// propagates parent visibility.
//   node tools\fix_vis_chain.js [model dir] [--ext|--int|--both] [--dry]     default --ext; idempotent (marker comment)
'use strict';
const fs = require('fs'), path = require('path');
const args = process.argv.slice(2);
const DIR = args.find(a => !a.startsWith('--')) || path.join(__dirname, '..', 'project/PackageSources/SimObjects/Airplanes/TU154M_2024/common/model');
const DRY = args.includes('--dry');
const which = args.includes('--both') ? ['ext', 'interior'] : args.includes('--int') ? ['interior'] : ['ext'];
const MARK = '154 sp7 ';   // marker after the leading '1 sp9 ': stores 154 into the unused register 7 and pops it = stack no-op

function clauses(code) {   // "1 sp9 <c1> <c2> ... l9" -> [c1, c2, ...] (each "... if{ N sp9 }")
  const m = code.match(/^1 sp9 (?:154 sp7 )?(.*) l9$/);
  if (!m) return null;
  return m[1].match(/.*?if\{ [01] sp9 \}/g);
}
let total = 0;
for (const w of which) {
  const XML = path.join(DIR, `TU154M_2024_${w}.xml`), GL = path.join(DIR, `x0_TU154M_2024_${w}.gltf`);
  let xml = fs.readFileSync(XML, 'utf8');
  const g = JSON.parse(fs.readFileSync(GL, 'utf8'));
  const parent = {}; g.nodes.forEach((n, i) => (n.children || []).forEach(c => parent[c] = i));
  const idx = {}; g.nodes.forEach((n, i) => { if (!(n.name in idx)) idx[n.name] = i; });
  const re = /(<Component ID="VIS_[^"]*" Node="([^"]+)">\s*<UseTemplate Name="ASOBO_GT_Visibility_Code">\s*<VISIBILITY_CODE>)([^<]*)(<\/VISIBILITY_CODE>)/g;
  const vis = {};   // node name -> original code
  for (const m of xml.matchAll(re)) vis[m[2]] = m[3];
  let n = 0, nShow = 0, done = 0, odd = 0;
  xml = xml.replace(re, (all, a, node, code, z) => {
    if (code.startsWith('1 sp9 ' + MARK)) { done++; return all; }
    const own = clauses(code);
    if (!own) { odd++; return all; }
    const showFirst = /if\{ 1 sp9 \}$/.test(own[0]);   // starts with a show: always 1 on its own (the hose bug)
    const chain = [];
    for (let i = parent[idx[node]]; i !== undefined; i = parent[i]) {
      const pc = vis[g.nodes[i].name];
      if (pc) { const c = clauses(pc); if (c) chain.unshift(...c); }
    }
    if (!chain.length) return all;   // lone show at top level = always visible in X-Plane too
    n++; if (showFirst) nShow++;
    const nc = `1 sp9 ${MARK}${chain.concat(own).join(' ')} l9`;
    if ((showFirst || process.env.V) && (DRY || n <= 3)) console.log(`  ${w} ${node}:\n    ${code}\n -> ${nc}`);
    return a + nc + z;
  });
  console.log(`${w}: codes chained ${n} (show-first ${nShow}), already done ${done}, unparsed ${odd}` + (DRY ? ' (dry run)' : ''));
  total += n;
  if (!DRY && n) fs.writeFileSync(XML, xml);
}
