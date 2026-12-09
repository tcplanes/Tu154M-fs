'use strict';

const KW = new Set(['and', 'break', 'do', 'else', 'elseif', 'end', 'false', 'for', 'function', 'if', 'in', 'local', 'nil', 'not',
  'or', 'repeat', 'return', 'then', 'true', 'until', 'while']);

function lex(src) {
  const T = [];
  let i = 0, line = 1;
  const n = src.length;
  const isAlpha = c => (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c === '_' || c.charCodeAt(0) >= 0x80;
  const isDigit = c => c >= '0' && c <= '9';
  function longBracket(start) {
    let j = start + 1, lv = 0;
    while (src[j] === '=') { lv++; j++; }
    return src[j] === '[' ? lv : -1;
  }
  function readLong(start, lv) {
    let j = start + lv + 2;
    if (src[j] === '\r') { j++; if (src[j] === '\n') j++; } else if (src[j] === '\n') { j++; if (src[j] === '\r') j++; }
    const close = ']' + '='.repeat(lv) + ']';
    const e = src.indexOf(close, j);
    if (e < 0) throw new Error('unfinished long string/comment at line ' + line);
    const s = src.slice(j, e);
    for (const ch of src.slice(start, e + close.length)) if (ch === '\n') line++;
    return [s, e + close.length];
  }
  if (src.startsWith('#')) { while (i < n && src[i] !== '\n') i++; }
  while (i < n) {
    const c = src[i];
    if (c === '\n') { line++; i++; continue; }
    if (c === ' ' || c === '\t' || c === '\r' || c === '\f' || c === '\v') { i++; continue; }
    if (c === '-' && src[i + 1] === '-') {
      if (src[i + 2] === '[') { const lv = longBracket(i + 2); if (lv >= 0) { i = readLong(i + 2, lv)[1]; continue; } }
      while (i < n && src[i] !== '\n') i++;
      continue;
    }
    const ln = line;
    if (isAlpha(c)) {
      let j = i + 1;
      while (j < n && (isAlpha(src[j]) || isDigit(src[j]))) j++;
      const w = src.slice(i, j);
      T.push(KW.has(w) ? { t: w, line: ln } : { t: 'name', v: w, line: ln });
      i = j; continue;
    }
    if (isDigit(c) || (c === '.' && isDigit(src[i + 1]))) {
      let j = i;
      if (c === '0' && (src[i + 1] === 'x' || src[i + 1] === 'X')) { j += 2; while (/[0-9a-fA-F]/.test(src[j])) j++; }
      else {
        while (isDigit(src[j]) || src[j] === '.') j++;
        if (src[j] === 'e' || src[j] === 'E') { j++; if (src[j] === '+' || src[j] === '-') j++; while (isDigit(src[j])) j++; }
      }
      const txt = src.slice(i, j);
      T.push({ t: 'number', v: txt, line: ln });
      i = j; continue;
    }
    if (c === '"' || c === "'") {
      let j = i + 1, out = '';
      while (src[j] !== c) {
        if (j >= n || src[j] === '\n') throw new Error('unfinished string at line ' + ln);
        if (src[j] === '\\') {
          j++;
          const e = src[j];
          const map = { n: '\n', t: '\t', r: '\r', a: '\x07', b: '\b', f: '\f', v: '\v', '\\': '\\', '"': '"', "'": "'", '\n': '\n' };
          if (e in map) { out += map[e]; if (e === '\n') line++; j++; }
          else if (isDigit(e)) { let k = 0, v = 0; while (k < 3 && isDigit(src[j])) { v = v * 10 + (src.charCodeAt(j) - 48); j++; k++; } out += String.fromCharCode(v); }
          else { out += e; j++; }
        } else { out += src[j]; j++; }
      }
      T.push({ t: 'string', v: out, line: ln });
      i = j + 1; continue;
    }
    if (c === '[') {
      const lv = longBracket(i);
      if (lv >= 0) { const [s, e] = readLong(i, lv); T.push({ t: 'string', v: s, line: ln }); i = e; continue; }
    }
    const three = src.slice(i, i + 3), two = src.slice(i, i + 2);
    if (three === '...') { T.push({ t: '...', line: ln }); i += 3; continue; }
    if (['==', '~=', '<=', '>=', '..', '::'].includes(two)) { T.push({ t: two, line: ln }); i += 2; continue; }
    if ('+-*/%^#<>=(){}[];:,.'.includes(c)) { T.push({ t: c, line: ln }); i++; continue; }
    throw new Error(`unexpected character '${c}' at line ${ln}`);
  }
  T.push({ t: 'eof', line });
  return T;
}

function parse(src, chunkName) {
  const T = lex(src);
  let p = 0;
  const peek = () => T[p], next = () => T[p++];
  const check = t => T[p].t === t;
  function expect(t) { if (T[p].t !== t) throw new Error(`${chunkName}:${T[p].line}: '${t}' expected near '${T[p].v || T[p].t}'`); return T[p++]; }
  function accept(t) { if (T[p].t === t) { p++; return true; } return false; }

  function block() {
    const body = [];
    for (;;) {
      const t = peek().t;
      if (t === 'return') {
        const line = next().line;
        let exprs = [];
        if (!['end', 'else', 'elseif', 'until', 'eof', ';'].includes(peek().t)) exprs = exprlist();
        accept(';');
        body.push({ k: 'Return', exprs, line });
        break;
      }
      if (t === 'break') { const line = next().line; accept(';'); body.push({ k: 'Break', line }); break; }
      if (['end', 'else', 'elseif', 'until', 'eof'].includes(t)) break;
      const s = statement();
      if (s) body.push(s);
      accept(';');
    }
    return body;
  }
  function statement() {
    const tk = peek(), line = tk.line;
    switch (tk.t) {
      case 'if': {
        next();
        const clauses = [];
        const c = expr(); expect('then'); clauses.push({ cond: c, body: block() });
        let orelse = null;
        for (;;) {
          if (accept('elseif')) { const c2 = expr(); expect('then'); clauses.push({ cond: c2, body: block() }); }
          else if (accept('else')) { orelse = block(); expect('end'); break; }
          else { expect('end'); break; }
        }
        return { k: 'If', clauses, orelse, line };
      }
      case 'while': { next(); const cond = expr(); expect('do'); const body = block(); expect('end'); return { k: 'While', cond, body, line }; }
      case 'do': { next(); const body = block(); expect('end'); return { k: 'Do', body, line }; }
      case 'for': {
        next();
        const n1 = expect('name').v;
        if (accept('=')) {
          const a = expr(); expect(','); const b = expr(); let c = null;
          if (accept(',')) c = expr();
          expect('do'); const body = block(); expect('end');
          return { k: 'Fornum', v: n1, a, b, c, body, line };
        }
        const names = [n1];
        while (accept(',')) names.push(expect('name').v);
        expect('in'); const exprs = exprlist(); expect('do'); const body = block(); expect('end');
        return { k: 'Forin', names, exprs, body, line };
      }
      case 'repeat': { next(); const body = block(); expect('until'); const cond = expr(); return { k: 'Repeat', body, cond, line }; }
      case 'function': {
        next();
        let target = { k: 'Name', v: expect('name').v, line };
        let method = false;
        while (check('.') || check(':')) {
          const sep = next().t;
          const key = expect('name').v;
          target = { k: 'Index', obj: target, key: { k: 'String', v: key }, line };
          if (sep === ':') { method = true; break; }
        }
        const f = funcbody(line, method);
        f.name = nameOf(target);
        return { k: 'Assign', targets: [target], exprs: [f], line, fnStat: true };
      }
      case 'local': {
        next();
        if (accept('function')) {
          const name = expect('name').v;
          const f = funcbody(line, false);
          f.name = name;
          return { k: 'LocalFunction', name, func: f, line };
        }
        const names = [expect('name').v];
        while (accept(',')) names.push(expect('name').v);
        let exprs = [];
        if (accept('=')) exprs = exprlist();
        return { k: 'Local', names, exprs, line };
      }
      case '::': { next(); const name = expect('name').v; expect('::'); return { k: 'Label', name, line }; }
      default: {
        if (tk.t === 'name' && tk.v === 'goto' && T[p + 1].t === 'name') { next(); return { k: 'Goto', name: next().v, line }; }
        const e = suffixedexp();
        if (check('=') || check(',')) {
          const targets = [e];
          while (accept(',')) targets.push(suffixedexp());
          expect('=');
          const exprs = exprlist();
          for (const t of targets) if (t.k !== 'Name' && t.k !== 'Index') throw new Error(`${chunkName}:${line}: syntax error (cannot assign)`);
          return { k: 'Assign', targets, exprs, line };
        }
        if (e.k !== 'Call' && e.k !== 'Invoke') throw new Error(`${chunkName}:${line}: syntax error near '${peek().v || peek().t}'`);
        return { k: 'CallStat', call: e, line };
      }
    }
  }
  function nameOf(t) { return t.k === 'Name' ? t.v : nameOf(t.obj) + '.' + t.key.v; }
  function funcbody(line, method) {
    expect('(');
    const params = method ? ['self'] : [];
    let vararg = false;
    if (!check(')')) {
      for (;;) {
        if (accept('...')) { vararg = true; break; }
        params.push(expect('name').v);
        if (!accept(',')) break;
      }
    }
    expect(')');
    const body = block();
    const endLine = expect('end').line;
    return { k: 'Function', params, vararg, body, line, endLine };
  }
  function exprlist() { const l = [expr()]; while (accept(',')) l.push(expr()); return l; }
  function primaryexp() {
    const tk = peek();
    if (tk.t === 'name') { next(); return { k: 'Name', v: tk.v, line: tk.line }; }
    if (tk.t === '(') { next(); const e = expr(); expect(')'); return { k: 'Paren', e, line: tk.line }; }
    throw new Error(`${chunkName}:${tk.line}: unexpected symbol near '${tk.v || tk.t}'`);
  }
  function suffixedexp() {
    let e = primaryexp();
    for (;;) {
      const tk = peek();
      if (tk.t === '.') { next(); e = { k: 'Index', obj: e, key: { k: 'String', v: expect('name').v }, line: tk.line }; }
      else if (tk.t === '[') { next(); const key = expr(); expect(']'); e = { k: 'Index', obj: e, key, line: tk.line }; }
      else if (tk.t === ':') { next(); const name = expect('name').v; const args = callargs(); e = { k: 'Invoke', obj: e, name, args, line: tk.line }; }
      else if (tk.t === '(' || tk.t === 'string' || tk.t === '{') { e = { k: 'Call', fn: e, args: callargs(), line: tk.line }; }
      else return e;
    }
  }
  function callargs() {
    const tk = peek();
    if (tk.t === 'string') { next(); return [{ k: 'String', v: tk.v }]; }
    if (tk.t === '{') return [table()];
    expect('(');
    if (accept(')')) return [];
    const l = exprlist(); expect(')'); return l;
  }
  function table() {
    const line = expect('{').line;
    const items = [];
    while (!check('}')) {
      if (check('[')) { next(); const key = expr(); expect(']'); expect('='); items.push({ type: 'keyed', key, value: expr() }); }
      else if (check('name') && T[p + 1].t === '=') { const key = next().v; next(); items.push({ type: 'keyed', key: { k: 'String', v: key }, value: expr() }); }
      else items.push({ type: 'pos', value: expr() });
      if (!accept(',') && !accept(';')) break;
    }
    expect('}');
    return { k: 'Table', items, line };
  }
  function simpleexp() {
    const tk = peek();
    switch (tk.t) {
      case 'number': next(); return { k: 'Number', v: luaNumber(tk.v), line: tk.line };
      case 'string': next(); return { k: 'String', v: tk.v, line: tk.line };
      case 'nil': next(); return { k: 'Nil', line: tk.line };
      case 'true': next(); return { k: 'True', line: tk.line };
      case 'false': next(); return { k: 'False', line: tk.line };
      case '...': next(); return { k: 'Vararg', line: tk.line };
      case '{': return table();
      case 'function': next(); return funcbody(tk.line, false);
      default: return suffixedexp();
    }
  }
  const BIN = { '+': [6, 6], '-': [6, 6], '*': [7, 7], '/': [7, 7], '%': [7, 7], '^': [10, 9], '..': [5, 4],
    '==': [3, 3], '~=': [3, 3], '<': [3, 3], '<=': [3, 3], '>': [3, 3], '>=': [3, 3], and: [2, 2], or: [1, 1] };
  const UNARY = 8;
  function subexpr(limit) {
    let e;
    const tk = peek();
    if (tk.t === 'not' || tk.t === '-' || tk.t === '#') { next(); e = { k: 'Unop', op: tk.t, e: subexpr(UNARY), line: tk.line }; }
    else e = simpleexp();
    for (;;) {
      const op = peek().t;
      const pr = BIN[op];
      if (!pr || pr[0] <= limit) break;
      const line = next().line;
      const r = subexpr(pr[1]);
      e = { k: 'Binop', op, l: e, r, line };
    }
    return e;
  }
  function expr() { return subexpr(0); }
  const body = block();
  if (!check('eof')) throw new Error(`${chunkName}:${peek().line}: '<eof>' expected near '${peek().v || peek().t}'`);
  return { k: 'Chunk', body };
}

function luaNumber(s) {
  if (/^0[xX]/.test(s)) return parseInt(s, 16);
  return Number(s);
}

module.exports = { lex, parse };
