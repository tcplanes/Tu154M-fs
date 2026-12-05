// XTLUA stream: private desktop twin build. Runs TEST's native/test/tools/build_desk.js (always the current version)
// with two changes: the module sources are restricted to the dirs in XT_ONLY (default core,gen,sim,sys/anim,sys/clicks,
// sys/xt, plus the desk renderer gfx/desk_render.cpp that test/desk needs; an entry may be a single .cpp) so sibling streams' work in progress cannot break or change it, and the output goes to
// native/build/desk_xtlua/t154n.exe (NATIVE_TAG=xtlua). Run through native/tools/xt_refdiff.cmd (MSVC environment).
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');
const TOOLS = path.join(__dirname, '..', 'test', 'tools');
const file = path.join(TOOLS, 'build_desk.js');
let src = fs.readFileSync(file, 'utf8');
const ONLY = "(process.env.XT_ONLY || 'core,gen,sim,sys/anim,sys/clicks,sys/xt,gfx/desk_render.cpp').split(',')";
const a = "...walk(path.join(NAT, 'src'), ['.cpp'])";
if (!src.includes(a)) { console.error('xt_desk: build_desk.js changed (source walk not found)'); process.exit(2); }
src = src.replace(a, `...${ONLY}.flatMap(d => d.endsWith('.cpp') ? [path.join(NAT, 'src', d)] : walk(path.join(NAT, 'src', d), ['.cpp']))`);
process.env.NATIVE_TAG = 'xtlua';
const wrapper = vm.runInThisContext('(function (exports, require, module, __filename, __dirname) {' + src + '\n})', { filename: file });
const m = { exports: {} };
wrapper(m.exports, require, m, file, TOOLS);
