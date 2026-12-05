// SND stream, build-time helper (never shipped, never run by the build): translates the very regular xp154 crew voice
// files (sounds/voice_talk.lua, sounds/chk_*.lua) into C++ for src/sys/sounds/crew_*.gen.cpp. The generated C++ is
// committed and reviewed; at run time there is no Lua. Only the Lua subset those files use is accepted; anything else
// throws, so nothing is silently mistranslated.
//   node l2c.js <file.lua> <namespace> > out.inc
const fs = require('fs');

function lex(src) {
  const T = [];
  let i = 0, line = 1;
  const isId = c => /[A-Za-z0-9_]/.test(c);
  while (i < src.length) {
    const c = src[i];
    if (c === '\n') { line++; i++; continue; }
    if (/\s/.test(c)) { i++; continue; }
    if (src.startsWith('--[[', i) || src.startsWith('--[==[', i)) {
      const close = src.startsWith('--[==[', i) ? ']==]' : ']]';
      const e = src.indexOf(close, i + 4); if (e < 0) throw new Error('unterminated block comment');
      for (let k = i; k < e; k++) if (src[k] === '\n') line++;
      i = e + close.length; continue;
    }
    if (src.startsWith('--', i)) { while (i < src.length && src[i] !== '\n') i++; continue; }
    if (/[0-9]/.test(c) || (c === '.' && /[0-9]/.test(src[i + 1]))) {
      let j = i; while (j < src.length && /[0-9.eE]/.test(src[j])) j++;
      T.push({ t: 'num', v: src.slice(i, j), line }); i = j; continue;
    }
    if (/[A-Za-z_]/.test(c)) {
      let j = i; while (j < src.length && isId(src[j])) j++;
      T.push({ t: 'id', v: src.slice(i, j), line }); i = j; continue;
    }
    if (c === '"' || c === "'") {
      let j = i + 1, s = '';
      while (src[j] !== c) { if (src[j] === '\\') { s += src[j] + src[j + 1]; j += 2; } else s += src[j++]; }
      T.push({ t: 'str', v: s, line }); i = j + 1; continue;
    }
    const ops = ['==', '~=', '<=', '>=', '..', '<', '>', '=', '+', '-', '*', '/', '%', '^', '(', ')', '[', ']', '{', '}', ',', ';', '.', '#', ':'];
    const op = ops.find(o => src.startsWith(o, i));
    if (!op) throw new Error(`lex: '${c}' line ${line}`);
    T.push({ t: 'op', v: op, line }); i += op.length;
  }
  T.push({ t: 'eof', v: '', line });
  return T;
}

const isSim = p => p.startsWith('sim/') && !p.startsWith('sim/custom/');
function translate(src, ns, globalBinds) {
  const T = lex(src);
  let p = 0;
  const pk = (o = 0) => T[p + o];
  const is = (v, o = 0) => T[p + o].v === v && T[p + o].t !== 'str';
  const nx = () => T[p++];
  const ex = v => { const t = nx(); if (t.v !== v || t.t === 'str') throw new Error(`expected '${v}' got '${t.v}' line ${t.line}`); return t; };
  const binds = [];        // defineProperty
  const fileVars = [];     // file-scope locals
  const vkeys = new Set(); // v_var keys
  const funcs = [];
  const tables = new Set();
  const BIN = { or: [1, '||'], and: [2, '&&'], '<': [3, '<'], '>': [3, '>'], '<=': [3, '<='], '>=': [3, '>='], '==': [3, '=='], '~=': [3, '!='],
    '..': [4, '..'], '+': [5, '+'], '-': [5, '-'], '*': [6, '*'], '/': [6, '/'], '%': [6, '%'] };
  const TB = { cpt_tbl: 'CPT', cop_tbl: 'COP', nav_tbl: 'NAV', eng_tbl: 'ENG', gnd_tbl: 'GND' };
  const MATH = { abs: 'std::fabs', floor: 'std::floor', ceil: 'std::ceil', sqrt: 'std::sqrt', min: 'std::fmin', max: 'std::fmax', pow: 'std::pow' };

  function primary() {
    const t = nx();
    if (t.t === 'num') return { c: t.v.includes('.') || t.v.includes('e') ? t.v : t.v + '.0' };
    if (t.t === 'str') return { c: JSON.stringify(t.v), str: t.v };
    if (t.v === 'true') return { c: '1.0' };
    if (t.v === 'false') return { c: '0.0' };
    if (t.v === 'nil') return { c: '0.0' };
    if (t.v === '(') { const e = expr(0); ex(')'); return { c: '(' + e.c + ')' }; }
    if (t.v === '{') {   // {a, b} only as phrase entry
      const a = expr(0); ex(','); const b = expr(0); ex('}');
      return { pair: [a.c, b.c] };
    }
    if (t.t !== 'id') throw new Error(`primary '${t.v}' line ${t.line}`);
    let name = t.v;
    if (name === 'math' && is('.')) {
      nx(); const f = nx().v;
      ex('(');
      const args = []; if (!is(')')) { do { args.push(expr(0).c); } while (is(',') && nx()); } ex(')');
      if (f === 'random') return { c: `(double)lua_random(${args.map(a => `(int)(${a})`).join(', ')})` };
      if (!MATH[f]) throw new Error('math.' + f);
      return { c: `${MATH[f]}(${args.join(', ')})` };
    }
    if (TB[name] && is('[')) {   // X_tbl[key][lang]
      nx();
      const k = expr(0);
      ex(']'); ex('['); const l = nx(); ex(']');
      if (l.v !== 'lang') throw new Error('table index not lang line ' + l.line);
      if (k.str !== undefined) return { c: `PH(${TB[name]}, ${JSON.stringify(k.str)})` };
      if (k.fail) return { c: `PHF(${TB[name]}, ${k.fail})` };
      throw new Error('dynamic phrase key line ' + t.line);
    }
    if (name === 'v_var' && is('[')) {
      nx(); const k = nx(); ex(']');
      if (k.t !== 'str') throw new Error('v_var key');
      vkeys.add(k.v);
      return { c: 'VV.' + k.v, lv: true };
    }
    if (name === 'phrases_tbl' && is('[')) {
      nx(); const i = expr(0); ex(']');
      if (is('[')) { nx(); const k = nx(); ex(']'); return { c: k.v === '1' ? `q_id(${i.c})` : `q_time(${i.c})` }; }
      return { c: `PHRASE(${i.c})`, phr: i.c };
    }
    if (is('(')) {
      nx();
      const args = []; if (!is(')')) { do { args.push(expr(0)); } while (is(',') && nx()); } ex(')');
      if (name === 'interpolate') return { c: `SND_INTERP(${args[0].c}, ${args[1].c})` };
      if (name === 'get') return { c: `G(${args[0].c})` };
      if (name === 'set') return { c: `SET(${args[0].c}, ${args[1].c})` };
      if (name === 'print') return { c: `LOG(${args.map(a => a.c).join(', ')})` };
      return { c: `${name}(${args.map(a => a.pair ? `Phr{(double)(${a.pair[0]}), (double)(${a.pair[1]})}` : a.c).join(', ')})` };
    }
    if (name === 'lang') return { c: 'lang' };
    return { c: name, lv: true, id: name };
  }
  function unary() {
    if (is('not')) { nx(); return { c: '!(' + unary2().c + ')' }; }
    if (is('-')) { nx(); return { c: '-' + unary2().c }; }
    return unary2();
  }
  function unary2() { return primary(); }
  function expr(minp) {
    let l = unary();
    for (;;) {
      const t = pk();
      const b = t.t !== 'str' && BIN[t.v];
      if (!b || b[0] <= minp) break;
      nx();
      const r = expr(b[0]);
      if (b[1] === '..') {
        if (l.str === 'fail_' && /lua_random\(\(int\)\(1\.0\), \(int\)\(5\.0\)\)/.test(r.c)) { l = { fail: 5 }; continue; }
        throw new Error('string concat line ' + t.line);
      }
      if (b[1] === '%') l = { c: `lua_mod(${l.c}, ${r.c})` };
      else l = { c: `${l.c} ${b[1]} ${r.c}` };
    }
    return l;
  }

  let ind = 1;
  const out = [];
  const emit = s => out.push('  '.repeat(ind) + s);
  function block(enders) {
    while (!enders.includes(pk().v) || pk().t === 'str') stmt();
  }
  function stmt() {
    const t = pk();
    if (t.v === ';') { nx(); return; }
    if (t.v === 'if') {
      nx(); const c = expr(0); ex('then');
      emit(`if (${c.c}) {`); ind++; block(['elseif', 'else', 'end']);
      for (;;) {
        if (is('elseif')) { nx(); const c2 = expr(0); ex('then'); ind--; emit(`} else if (${c2.c}) {`); ind++; block(['elseif', 'else', 'end']); continue; }
        if (is('else')) { nx(); ind--; emit('} else {'); ind++; block(['end']); }
        break;
      }
      ex('end'); ind--; emit('}'); return;
    }
    if (t.v === 'while') { nx(); const c = expr(0); ex('do'); emit(`while (${c.c}) {`); ind++; block(['end']); ex('end'); ind--; emit('}'); return; }
    if (t.v === 'for') {
      nx(); const v = nx().v; ex('='); const a = expr(0); ex(','); const b = expr(0);
      let s = '1.0'; if (is(',')) { nx(); s = expr(0).c; }
      ex('do');
      emit(`for (double ${v} = ${a.c}; (${s}) > 0 ? ${v} <= ${b.c} : ${v} >= ${b.c}; ${v} += ${s}) {`); ind++; block(['end']); ex('end'); ind--; emit('}'); return;
    }
    if (t.v === 'return') { nx(); if (is('end')) { emit('return;'); return; } const e = expr(0); emit(`return ${e.c};`); return; }
    if (t.v === 'local') {
      nx(); const v = nx().v;
      if (is('=')) { nx(); const e = expr(0); emit(`double ${v} = ${e.c};`); } else emit(`double ${v} = 0;`);
      return;
    }
    const lhs = expr(0);
    if (is('=')) {
      nx(); const r = expr(0);
      if (lhs.phr !== undefined) { if (!r.pair) throw new Error('phrase assign line ' + t.line); emit(`put(${lhs.phr}, ${r.pair[0]}, ${r.pair[1]});`); return; }
      if (!lhs.lv) throw new Error('assign to non-lvalue line ' + t.line);
      emit(`${lhs.c} = ${r.c};`); return;
    }
    emit(lhs.c + ';');
  }

  // top level
  while (pk().t !== 'eof') {
    const t = pk();
    if (t.v === 'defineProperty') {
      nx(); ex('('); const n = nx().v; ex(','); const kind = nx().v; ex('('); const path = nx().v; ex(')'); ex(')');
      binds.push({ n, path, kind }); continue;
    }
    if (t.v === 'local' && pk(1).t === 'id' && pk(2).v === '=' && pk(3).v === '{' && pk(4).v === '{') {
      nx(); const v = nx().v; nx(); ex('{');
      const rows = [];
      while (is('{')) {
        nx(); const a = []; do { const neg = is('-') ? (nx(), '-') : ''; a.push(neg + nx().v); } while (is(',') && nx()); ex('}');
        rows.push('{' + a.join(', ') + '}'); if (is(',')) nx();
      }
      ex('}');
      fileVars.push(`static const double ${v}[][2] = {${rows.join(', ')}};`); tables.add(v); continue;
    }
    if (t.v === 'local' && pk(1).t === 'id' && pk(2).v === '=') {
      nx(); const v = nx().v; nx(); const e = expr(0); fileVars.push(`static double ${v} = ${e.c};`); continue;
    }
    if (t.v === 'function') {
      nx(); const name = nx().v; ex('('); const args = []; while (!is(')')) { const a = nx(); if (a.v !== ',') args.push(a.v); } ex(')');
      out.length = 0; ind = 1;
      block(['end']); ex('end');
      funcs.push({ name, args, body: out.slice() });
      continue;
    }
    throw new Error(`top level '${t.v}' line ${t.line}`);
  }
  let o = `// ---- ${ns}: generated by src/sys/sounds/tools/l2c.js from xp154 sounds/${ns}.lua (reviewed; do not hand edit) ----\n`;
  o += `namespace ${ns} {\n`;
  const seen = new Set();
  if (!globalBinds) for (const b of binds) {
    if (seen.has(b.n)) continue; seen.add(b.n);
    o += `${isSim(b.path) ? 'SREF' : 'DREF'}(${b.n}, ${JSON.stringify(b.path)});\n`;
  }
  for (const v of fileVars) o += v + '\n';
  for (const f of funcs) {
    o += `double ${f.name}(${f.args.map(a => 'double ' + a).join(', ')}) {\n${f.body.join('\n')}\n  return 0;\n}\n`;
  }
  o += `}  // namespace ${ns}\n`;
  return { code: o, vkeys: [...vkeys], funcs: funcs.map(f => f.name), binds };
}

if (require.main === module) {
  const [, , file, ns] = process.argv;
  const r = translate(fs.readFileSync(file, 'utf8'), ns);
  process.stdout.write(r.code);
  process.stderr.write('vkeys ' + r.vkeys.join(' ') + '\n');
}
module.exports = { translate, isSim };
