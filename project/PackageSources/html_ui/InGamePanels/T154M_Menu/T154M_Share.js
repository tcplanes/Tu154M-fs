// Tu-154M toolbar menu - "Shared" page: shared cockpit session, relay settings, yoke / throttle hand-over, crew list,
// avatar editor and clothing painter. Talks only to Tu154M_Systems.exe (native/bridge/share_link.cpp) through L:vars:
//   commands : L:T154SC_ARG, then L:T154SC_CMD = 1 host | 2 join (ARG = 6-digit code) | 3 leave | 4 request controls (ARG groups:
//              1 yoke, 2 throttles) | 5 give controls (ARG groups) | 6 resync | 7 answer a request (ARG 1 give, 0 keep) |
//              8 setting from the text buffer (ARG 1 name, 2 relay host, 3 port, 4 password) | 9 avatar field (ARG = field*2^24 +
//              value: 1 look, 2 skin, 3 hair, 4 seat, 5 tag rgb, 6 name tags, 7 preview) | 10 design from the text buffer
//              (ARG = 2093 bytes: 45 palette + 2048 nibbles). The exe writes T154SC_CMD = 0.
//   text buffer: L:T154SC_DZ_OFF, _DZ_0.._15 (6 bytes per L:var), _DZ_SUM (byte sum), then _DZ_SEQ; the exe acks in _DZ_ACK.
//   design read-back: L:T154SC_DO_WANT = 1 -> the exe cycles _DO_OFF / _DO_0.._15 / _DO_SEQ; _AV_HASH = FNV-1a of the bytes.
//   status   : T154SC_ST_* (state, role, code, members, PF / PFID / THR / THRID, MYID, ERR, PING, KBS, ASK_*, DECL_*, NCREW),
//              T154SC_CR<i>_ID / _FL (1 host 2 yoke 4 throttles 8 me) / _SEAT / _N0..3, T154SC_CF_* (host, name, port, PWSET),
//              T154SC_AV_* (my look, skin, hair, seat, tag rgb, tags, preview, MYSEAT, HASH).
// The password is only ever sent to the exe (sc_server.cfg); the exe never publishes it back.
(function () {
  "use strict";
  const get = n => { try { return Number(SimVar.GetSimVarValue("L:" + n, "number")) || 0; } catch (e) { return 0; } };
  const set = (n, v) => { try { SimVar.SetSimVarValue("L:" + n, "number", v); } catch (e) { } };
  const $ = id => document.getElementById(id);
  const ERR = ["", "Relay server not reachable", "Relay rejected the password", "No session with that code",
    "Session is full", "The host ended the session", "The host runs a different Tu154M_Systems version", "Session is for another aircraft",
    "Server not set: enter it on the Server tab",
    "Cannot host: the port is in use or blocked (Server tab)"];
  const STATE = { "-1": "error", 0: "off", 1: "connecting...", 2: "connected", 3: "waiting for host", 4: "not configured" };
  const SEATS = ["Captain", "First officer", "Navigator", "Engineer"];
  const SKIN = [[237, 189, 153], [246, 212, 192], [196, 146, 104], [112, 74, 52]];
  const HAIR = [[84, 56, 36], [36, 33, 31], [226, 190, 118], [176, 174, 170]];
  const TAGS = [[40, 168, 237], [53, 196, 106], [239, 90, 90], [240, 166, 58], [170, 110, 240], [240, 120, 170], [40, 200, 200], [120, 130, 150], [250, 206, 40], [30, 80, 200]];
  const DEF_PAL = [[255, 255, 255], [190, 196, 204], [96, 102, 112], [20, 22, 26], [214, 40, 40], [245, 128, 32], [250, 206, 40], [60, 170, 70],
    [24, 96, 52], [90, 170, 235], [30, 80, 200], [20, 32, 80], [130, 60, 170], [240, 120, 170], [120, 76, 40]];
  const DW = 64, DH = 64, DBYTES = 45 + DW * DH / 2;
  let entry = "";

  // ---------------------------------------------------------------- packing / transfers
  // 3 bytes per L:var (04/12: exact even through a 32-bit float; 6 bytes per var lost bits and settings never arrived)
  const BPV = 3, CH = 16 * BPV;   // CH = bytes per transfer chunk (16 L:vars)
  const pack6 = (b, o) => { let v = 0, m = 1; for (let i = 0; i < BPV; i++, m *= 256) v += (b[o + i] || 0) * m; return v; };
  function unpack6(v, out, o) { v = Math.max(0, Math.floor(v)); for (let i = 0; i < BPV; i++) { out[o + i] = v % 256; v = Math.floor(v / 256); } }
  function vtext(prefix, n) {
    const b = new Uint8Array(n * BPV);
    for (let i = 0; i < n; i++) unpack6(get(prefix + i), b, i * BPV);
    let s = ""; for (const c of b) { if (!c) break; s += String.fromCharCode(c); }
    return s;
  }
  function fnv(b) { let h = 0x811c9dc5; for (let i = 0; i < b.length; i++) { h ^= b[i]; h = Math.imul(h, 16777619) >>> 0; } return h >>> 0; }
  // one queue for everything that goes to the exe: commands are spaced (the exe clears CMD), buffers chunk + ack
  const Q = [];
  let qBusy = false, dzSeq = Math.floor(Math.random() * 1e6) + 1;
  function cmd(c, arg) { Q.push({ c, arg }); pump(); }
  function sendBuf(bytes, c, arg) { Q.push({ bytes, c, arg }); pump(); }
  const sleep = ms => new Promise(r => setTimeout(r, ms));
  async function pump() {
    if (qBusy) return;
    qBusy = true;
    try {
      while (Q.length) {
        const j = Q.shift();
        if (j.bytes) {
          let failed = false;
          for (let off = 0; off < j.bytes.length && !failed; off += CH) {
            let ok = false;
            for (let tries = 0; tries < 8 && !ok; tries++) {
              let sum = 0;
              for (let i = 0; i < 16; i++) { const o = off + i * BPV; set("T154SC_DZ_" + i, pack6(j.bytes, o)); for (let k = 0; k < BPV; k++) sum += j.bytes[o + k] || 0; }
              set("T154SC_DZ_OFF", off); set("T154SC_DZ_SUM", sum);
              const seq = ++dzSeq; set("T154SC_DZ_SEQ", seq);
              for (let w = 0; w < 20 && !ok; w++) { await sleep(40); ok = get("T154SC_DZ_ACK") === seq; }
            }
            if (!ok) { failed = true; status("The systems app did not answer - is Tu154M_Systems.exe running?"); }
          }
          if (failed) continue;
        }
        for (let w = 0; w < 30 && get("T154SC_CMD") !== 0; w++) await sleep(50);
        set("T154SC_ARG", j.arg || 0); set("T154SC_CMD", j.c);
        await sleep(250);
      }
    } finally { qBusy = false; }
  }
  function textBytes(s) { const b = new Uint8Array(Math.ceil((s.length + 1) / CH) * CH); for (let i = 0; i < s.length; i++) b[i] = s.charCodeAt(i) & 127; return b; }

  // ---------------------------------------------------------------- small helpers
  function txt(id, t) { const e = $(id); if (e && e.textContent !== t) e.textContent = t; }
  function show(id, on) { const e = $(id); if (e) e.style.display = on ? "" : "none"; }
  function segSet(id, v) { const e = $(id); if (!e) return; for (const b of e.children) b.classList.toggle("on", String(b.dataset.v) === String(v)); }
  function segOn(id, fn) { const e = $(id); if (!e) return; for (const b of e.children) b.addEventListener("click", () => { segSet(id, b.dataset.v); fn(b.dataset.v); }); }
  const rgbs = c => "rgb(" + c[0] + "," + c[1] + "," + c[2] + ")";
  function status(t) { txt("sc_p_state", t); }
  function focusable(el) {   // MSFS: keyboard into the field, not the sim
    if (!el) return;
    el.addEventListener("focus", () => { try { Coherent.trigger("FOCUS_INPUT_FIELD", el.id, "", "", "", false); } catch (e) { } });
    el.addEventListener("blur", () => { try { Coherent.trigger("UNFOCUS_INPUT_FIELD", el.id); } catch (e) { } });
  }
  const avatar = (field, v) => cmd(9, field * 16777216 + v);

  // ---------------------------------------------------------------- design (X-Plane tsd1 format)
  const D = { px: new Uint8Array(DW * DH), pal: DEF_PAL.map(c => c.slice()), loaded: false };
  const undo = [];
  function designBytes() {
    const b = new Uint8Array(DBYTES);
    for (let i = 0; i < 15; i++) for (let k = 0; k < 3; k++) b[i * 3 + k] = D.pal[i][k];
    for (let i = 0; i < DW * DH / 2; i++) b[45 + i] = ((D.px[2 * i] & 15) << 4) | (D.px[2 * i + 1] & 15);
    return b;
  }
  function fromBytes(b) {
    for (let i = 0; i < 15; i++) D.pal[i] = [b[i * 3], b[i * 3 + 1], b[i * 3 + 2]];
    for (let i = 0; i < DW * DH / 2; i++) { D.px[2 * i] = b[45 + i] >> 4; D.px[2 * i + 1] = b[45 + i] & 15; }
  }
  let pushT = 0;
  function designChanged() { drawCanvas(); drawPreview(); clearTimeout(pushT); pushT = setTimeout(pushDesign, 900); status("sending..."); }
  function pushDesign() { const b = designBytes(); const pad = new Uint8Array(Math.ceil(b.length / CH) * CH); pad.set(b); sendBuf(pad, 10, DBYTES); setTimeout(() => status("saved - sent to the crew"), 2500); }
  // read the exe's design once (the exe keeps it in work\sc_avatar.cfg)
  let pull = null;
  function startPull() { if (pull) return; pull = { b: new Uint8Array(Math.ceil(DBYTES / CH) * CH), got: new Set(), t: Date.now() }; set("T154SC_DO_WANT", 1); }
  function pollPull() {
    if (!pull) return;
    const off = get("T154SC_DO_OFF");
    for (let i = 0; i < 16; i++) unpack6(get("T154SC_DO_" + i), pull.b, off + i * BPV);
    pull.got.add(off);
    if (pull.got.size >= Math.ceil(DBYTES / CH)) {
      const b = pull.b.subarray(0, DBYTES);
      if ((fnv(b) & 0xFFFFFF) === get("T154SC_AV_HASH")) { fromBytes(b); D.loaded = true; set("T154SC_DO_WANT", 0); pull = null; drawCanvas(); drawPreview(); status("loaded"); return; }
      pull.got.clear();
    }
    if (Date.now() - pull.t > 8000) { set("T154SC_DO_WANT", 0); pull = null; D.loaded = true; status("new design"); drawCanvas(); drawPreview(); }
  }
  // zlib: stored blocks out, any block type in (small inflate)
  function adler(b) { let a = 1, c = 0; for (let i = 0; i < b.length; i++) { a = (a + b[i]) % 65521; c = (c + a) % 65521; } return ((c << 16) | a) >>> 0; }
  function zlibStore(raw) {
    const out = [0x78, 0x01];
    for (let o = 0; o < raw.length; o += 65535) {
      const n = Math.min(65535, raw.length - o), last = o + n >= raw.length ? 1 : 0;
      out.push(last, n & 255, n >> 8, ~n & 255, (~n >> 8) & 255);
      for (let i = 0; i < n; i++) out.push(raw[o + i]);
    }
    const a = adler(raw); out.push(a >>> 24, (a >>> 16) & 255, (a >>> 8) & 255, a & 255);
    return new Uint8Array(out);
  }
  function inflate(src) {   // zlib stream -> Uint8Array (throws on errors)
    let pos = 2, bit = 0, bb = 0; const out = [];
    const need = n => { while (bit < n) { if (pos >= src.length) throw new Error("eof"); bb |= src[pos++] << bit; bit += 8; } };
    const bits = n => { if (!n) return 0; need(n); const v = bb & ((1 << n) - 1); bb >>>= n; bit -= n; return v; };
    function table(lens) {
      const cnt = new Uint16Array(16), offs = new Uint16Array(16), sym = new Uint16Array(lens.length);
      for (const l of lens) cnt[l]++;
      cnt[0] = 0;
      for (let i = 1; i < 16; i++) offs[i] = offs[i - 1] + cnt[i - 1];
      lens.forEach((l, s) => { if (l) sym[offs[l]++] = s; });
      return { cnt, sym };
    }
    function decode(t) { let code = 0, first = 0, idx = 0; for (let l = 1; l < 16; l++) { code |= bits(1); const c = t.cnt[l]; if (code - c < first) return t.sym[idx + code - first]; idx += c; first = (first + c) << 1; code <<= 1; } throw new Error("code"); }
    const LB = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258], LX = [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0];
    const DB = [1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577], DX = [0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13];
    let last = 0;
    while (!last) {
      last = bits(1); const type = bits(2);
      if (type === 0) { bb = 0; bit = 0; const n = src[pos] | (src[pos + 1] << 8); pos += 4; for (let i = 0; i < n; i++) out.push(src[pos++]); continue; }
      let lt, dt;
      if (type === 1) { const l = []; for (let i = 0; i < 288; i++) l.push(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8); lt = table(l); dt = table(new Array(30).fill(5)); }
      else if (type === 2) {
        const hl = bits(5) + 257, hd = bits(5) + 1, hc = bits(4) + 4, ord = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15];
        const cl = new Array(19).fill(0); for (let i = 0; i < hc; i++) cl[ord[i]] = bits(3);
        const ct = table(cl), L = [];
        while (L.length < hl + hd) {
          const s = decode(ct);
          if (s < 16) L.push(s); else if (s === 16) { const p = L[L.length - 1]; for (let r = 3 + bits(2); r--;) L.push(p); }
          else if (s === 17) { for (let r = 3 + bits(3); r--;) L.push(0); } else { for (let r = 11 + bits(7); r--;) L.push(0); }
        }
        lt = table(L.slice(0, hl)); dt = table(L.slice(hl));
      } else throw new Error("type");
      for (;;) {
        const s = decode(lt);
        if (s < 256) out.push(s); else if (s === 256) break;
        else { const li = s - 257, len = LB[li] + bits(LX[li]), di = decode(dt), dist = DB[di] + bits(DX[di]); for (let i = 0; i < len; i++) out.push(out[out.length - dist]); }
      }
    }
    return new Uint8Array(out);
  }
  const B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  function b64(b) { let s = ""; for (let i = 0; i < b.length; i += 3) { const n = (b[i] << 16) | ((b[i + 1] || 0) << 8) | (b[i + 2] || 0); s += B64[n >> 18] + B64[(n >> 12) & 63] + (i + 1 < b.length ? B64[(n >> 6) & 63] : "=") + (i + 2 < b.length ? B64[n & 63] : "="); } return s; }
  function unb64(s) { s = s.replace(/\+/g, "-").replace(/\//g, "_").replace(/[^A-Za-z0-9\-_]/g, ""); const out = []; let n = 0, k = 0; for (const c of s) { n = (n << 6) | B64.indexOf(c); if (++k === 4) { out.push(n >> 16, (n >> 8) & 255, n & 255); n = k = 0; } } if (k === 2) out.push(n >> 4); if (k === 3) out.push(n >> 10, (n >> 2) & 255); return new Uint8Array(out); }
  function exportCode() {
    if (!D.px.some(v => v)) return "";
    const raw = new Uint8Array(2 + 45 + DW * DH); raw[0] = 68; raw[1] = 49;
    for (let i = 0; i < 15; i++) for (let k = 0; k < 3; k++) raw[2 + i * 3 + k] = D.pal[i][k];
    raw.set(D.px, 47);
    return "tsd1:" + b64(zlibStore(raw));
  }
  function importCode(code) {
    code = (code || "").trim();
    if (!code.startsWith("tsd1:")) return false;
    try {
      const raw = inflate(unb64(code.slice(5)));
      if (raw[0] !== 68 || raw[1] !== 49 || raw.length !== 2 + 45 + DW * DH) return false;
      pushUndo();
      for (let i = 0; i < 15; i++) D.pal[i] = [raw[2 + i * 3], raw[3 + i * 3], raw[4 + i * 3]];
      for (let i = 0; i < DW * DH; i++) D.px[i] = Math.min(15, raw[47 + i]);
      return true;
    } catch (e) { return false; }
  }

  // ---------------------------------------------------------------- the look of a pixel (as the exe paints the figure)
  function baseRgb(look, x, y) {
    const sweater = look === 0 || look === 1, lx = x % 32;
    if (y >= 57) return [22, 22, 24];
    if (y >= 31) return [38, 42, 52];
    if (sweater) { if (x < 32 && y >= 3 && y <= 7 && lx >= 12 && lx <= 19 && (y - 3) >= (lx < 16 ? 15 - lx : lx - 16) - 1) return [236, 238, 242]; return [34, 52, 92]; }
    if (x < 32 && y >= 4 && y <= 22 && lx >= 15 && lx <= 16) return [28, 34, 70];
    return [214, 228, 244];
  }
  // the standing figure's silhouette on one side of the canvas (tools/port_avatars.js maps the same 32 x 64 grid)
  function inBody(lx, y) {
    if (y < 3) return false;
    if (y <= 30) return (lx >= 6 && lx <= 25) || ((lx <= 4 || lx >= 27) && y <= 28 && (y >= 5 || (lx >= 3 && lx <= 28)));
    if (y <= 56) return (lx >= 8 && lx <= 15) || (lx >= 16 && lx <= 23);
    return (lx >= 7 && lx <= 15) || (lx >= 16 && lx <= 24);
  }
  const my = { look: 2, skin: 0, hair: 0 };
  function pixRgb(x, y) { const i = D.px[y * DW + x]; return i ? D.pal[i - 1] : baseRgb(my.look, x, y); }

  // ---------------------------------------------------------------- painter
  let tool = "pen", size = 1, cur = 1, painting = false;
  const CS = 6;   // canvas px per design pixel
  function drawCanvas() {
    const c = $("sc_cv"); if (!c) return;
    const g = c.getContext("2d");
    g.fillStyle = "#111821"; g.fillRect(0, 0, c.width, c.height);
    for (let y = 0; y < DH; y++) for (let x = 0; x < DW; x++) {
      const inside = inBody(x % 32, y), i = D.px[y * DW + x];
      if (!inside && !i) continue;
      const c3 = pixRgb(x, y);
      g.fillStyle = inside ? rgbs(c3) : "rgba(" + c3[0] + "," + c3[1] + "," + c3[2] + ",0.35)";
      g.fillRect(x * CS, y * CS, CS, CS);
    }
    g.fillStyle = "rgba(255,255,255,0.35)"; g.fillRect(32 * CS - 1, 0, 2, c.height);
    g.fillStyle = "rgba(255,255,255,0.10)"; for (const r of [3, 31, 57]) g.fillRect(0, r * CS, c.width, 1);
  }
  function pushUndo() { undo.push({ px: D.px.slice(), pal: D.pal.map(c => c.slice()) }); if (undo.length > 30) undo.shift(); }
  function setPx(x, y, v) { if (x >= 0 && x < DW && y >= 0 && y < DH) D.px[y * DW + x] = v; }
  function fill(x, y, v) {
    const side = x < 32 ? 0 : 32, t = D.px[y * DW + x];
    if (t === v) return;
    const st = [[x, y]];
    while (st.length) {
      const [a, b] = st.pop();
      if (a < side || a >= side + 32 || b < 0 || b >= DH || D.px[b * DW + a] !== t) continue;
      D.px[b * DW + a] = v; st.push([a + 1, b], [a - 1, b], [a, b + 1], [a, b - 1]);
    }
  }
  const FONT = { A: "eaeaa", B: "caeac", C: "e888e", D: "caaac", E: "e8c8e", F: "e8c88", G: "e8aae", H: "aaeaa", I: "e444e", J: "2222c", K: "aacaa", L: "8888e",
    M: "aeeaa", N: "aeeea", O: "eaaae", P: "eae88", Q: "eaae2", R: "eacaa", S: "e8e2e", T: "e4444", U: "aaaae", V: "aaaa4", W: "aaeea", X: "aa4aa", Y: "aa444",
    Z: "e248e", 0: "eaaae", 1: "4c44e", 2: "e2e8e", 3: "e2e2e", 4: "aae22", 5: "e8e2e", 6: "e8eae", 7: "e2222", 8: "eaeae", 9: "eae2e", "-": "00e00", ".": "00004", " ": "00000" };
  function stamp(x, y, s, v) {
    for (const ch of (s || "").toUpperCase()) {
      const f = FONT[ch]; if (!f) { x += 4; continue; }
      for (let r = 0; r < 5; r++) { const m = parseInt(f[r], 16); for (let c = 0; c < 3; c++) if (m & (8 >> c)) setPx(x + c, y + r, v); }
      x += 4;
    }
  }
  function at(e) { const c = $("sc_cv"), r = c.getBoundingClientRect(); return [Math.floor((e.clientX - r.left) / r.width * DW), Math.floor((e.clientY - r.top) / r.height * DH)]; }
  function paintAt(x, y) {
    const v = tool === "erase" ? 0 : cur, h = size - 1;
    for (let dy = -Math.floor(h / 2); dy <= Math.ceil(h / 2); dy++) for (let dx = -Math.floor(h / 2); dx <= Math.ceil(h / 2); dx++) {
      const xx = x + dx; if ((xx < 32) !== (x < 32)) continue; setPx(xx, y + dy, v);
    }
  }
  function canvasDown(e) {
    const [x, y] = at(e);
    if (x < 0 || x >= DW || y < 0 || y >= DH) return;
    if (tool === "pick") { cur = D.px[y * DW + x] || cur; buildPal(); return; }
    pushUndo();
    if (tool === "fill") { fill(x, y, cur); designChanged(); return; }
    if (tool === "text") { stamp(x, y, ($("sc_txt").value || "").slice(0, 10), cur); designChanged(); return; }
    painting = true; paintAt(x, y); drawCanvas();
  }
  function canvasMove(e) { if (!painting) return; const [x, y] = at(e); paintAt(x, y); drawCanvas(); }
  function canvasUp() { if (painting) { painting = false; designChanged(); } }
  function buildPal() {
    const p = $("sc_pal"); if (!p) return;
    p.innerHTML = "";
    D.pal.forEach((c, i) => { const s = document.createElement("i"); s.style.background = rgbs(c); if (cur === i + 1) s.className = "on"; s.title = "colour " + (i + 1);
      s.addEventListener("click", () => { cur = i + 1; if (tool === "erase" || tool === "pick") { tool = "pen"; segSet("sc_tool", "pen"); } buildPal(); }); p.appendChild(s); });
  }
  function hsv(h, s, v) { const i = Math.floor(h * 6), f = h * 6 - i, p = v * (1 - s), q = v * (1 - f * s), t = v * (1 - (1 - f) * s);
    return [[v, t, p], [q, v, p], [p, v, t], [p, q, v], [t, p, v], [v, p, q]][i % 6].map(x => Math.round(x * 255)); }
  function buildMix() {   // click = replace the selected palette colour
    const m = $("sc_mix"); if (!m || m.childNodes.length) return;
    const cols = [];
    for (let h = 0; h < 12; h++) for (const [sat, val] of [[0.85, 0.95], [0.75, 0.65], [0.5, 0.35]]) cols.push(hsv(h / 12, sat, val));
    for (let k = 0; k <= 5; k++) { const v = Math.round(k * 51); cols.push([v, v, v]); }
    for (const c of cols) { const s = document.createElement("i"); s.style.background = rgbs(c); s.addEventListener("click", () => { pushUndo(); D.pal[cur - 1] = c.slice(); buildPal(); designChanged(); }); m.appendChild(s); }
  }
  let tplN = 0;
  function template() {
    pushUndo();
    const k = tplN++ % 4;
    if (k === 0) { for (let x = 0; x < DW; x++) for (const y of [13, 14]) if (inBody(x % 32, y)) setPx(x, y, cur); }               // chest stripe
    else if (k === 1) { for (let i = 0; i < 6; i++) { setPx(10 + i, 9 + i, cur); setPx(21 - i, 9 + i, cur); } }                     // chevron
    else if (k === 2) { for (const lx of [1, 2, 3, 28, 29, 30]) for (const y of [24, 26]) { setPx(lx, y, 7); setPx(32 + lx, y, 7); } } // sleeve bars
    else stamp(32 + 10, 10, "154", cur);                                                                                               // number on the back
    designChanged();
  }

  // ---------------------------------------------------------------- preview (front of the standing figure)
  function drawPreview() {
    const c = $("sc_prev"); if (!c) return;
    const g = c.getContext("2d"), P = 3, ox = 52, oy = 40;
    g.clearRect(0, 0, c.width, c.height);
    const sk = SKIN[my.skin], hr = HAIR[my.hair], beard = my.look === 1 || my.look === 3;
    g.fillStyle = rgbs(sk); g.fillRect(ox + 11 * P, oy - 30, 10 * P, 30); g.fillRect(ox + 13 * P, oy, 6 * P, 3 * P);
    g.fillStyle = rgbs(hr); g.fillRect(ox + 11 * P, oy - 32, 10 * P, 9); g.fillRect(ox + 10 * P, oy - 27, 3, 12); g.fillRect(ox + 21 * P - 3, oy - 27, 3, 12);
    if (beard) { g.fillRect(ox + 11 * P, oy - 10, 10 * P, 10); g.fillStyle = rgbs(sk); g.fillRect(ox + 14 * P, oy - 9, 4 * P, 3); }
    else g.fillRect(ox + 13 * P, oy - 11, 6 * P, 3);
    g.fillStyle = "#1c2430"; g.fillRect(ox + 13 * P, oy - 21, 3, 3); g.fillRect(ox + 18 * P, oy - 21, 3, 3);
    for (let y = 0; y < DH; y++) for (let x = 0; x < 32; x++) {
      if (!inBody(x, y)) continue;
      const hand = (x <= 4 || x >= 27) && y >= 27 && y <= 30;
      g.fillStyle = rgbs(hand ? sk : pixRgb(x, y));
      g.fillRect(ox + x * P, oy + (y - 3) * P + 6, P, P);
    }
  }

  // ---------------------------------------------------------------- page
  function buildPad() {
    const pad = $("sc_pad");
    if (!pad || pad.childNodes.length) return;
    pad.style.display = "flex"; pad.style.flexWrap = "wrap"; pad.style.padding = "6px 0";
    for (const k of ["1", "2", "3", "4", "5", "6", "7", "8", "9", "<", "0", "C"]) {
      const b = document.createElement("button");
      b.className = "btn"; b.textContent = k; b.style.flex = "1 1 30%"; b.style.margin = "3px"; b.style.fontSize = "16px";
      b.addEventListener("click", () => {
        if (k === "<") entry = entry.slice(0, -1); else if (k === "C") entry = ""; else if (entry.length < 6) entry += k;
        txt("sc_entry", (entry + "______").slice(0, 6));
      });
      pad.appendChild(b);
    }
  }
  function swatches(id, list, field, key) {
    const e = $(id); if (!e || e.childNodes.length) return;
    list.forEach((c, i) => {
      const s = document.createElement("i"); s.style.background = rgbs(c);
      s.addEventListener("click", () => {
        if (field === 5) avatar(5, c[0] * 65536 + c[1] * 256 + c[2]); else { my[key] = i; avatar(field, i); drawPreview(); }
        for (const x of e.children) x.classList.toggle("on", x === s);
      });
      e.appendChild(s);
    });
  }
  function markSw(id, idx) { const e = $(id); if (!e) return; [...e.children].forEach((x, i) => x.classList.toggle("on", i === idx)); }
  const esc = s => s.replace(/[&<>]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;" }[c]));
  function name(id) {
    for (let i = 0; i < get("T154SC_ST_NCREW"); i++) if (get("T154SC_CR" + i + "_ID") === id) return vtext("T154SC_CR" + i + "_N", 8) || ("crew #" + id);
    return id === 1 ? "host" : "crew #" + id;
  }
  const grpTxt = g => g === 3 ? "yoke and throttles" : g === 2 ? "throttles" : "yoke";
  let painterOpen = false;
  // Info tab: package version (T154M_Version.js) and the systems app's (L:T154M_EXE_VER_A / _B), both = release commit
  function renderInfo() {
    const pkg = String(window.T154M_VERSION || "dev0000");
    const pv = /^0*$|^dev/.test(pkg) ? "local build" : pkg;
    const ready = get("T154M_MENU_READY") > 0;
    const a = get("T154M_EXE_VER_A"), b = get("T154M_EXE_VER_B");
    const ev = !ready ? "not running" : (a || b) ? (a.toString(16).padStart(4, "0") + b.toString(16).padStart(3, "0")) : "local build";
    txt("inf_pkg", pv); txt("inf_exe", ev);
    const same = ready && ev === pv;
    txt("inf_state", !ready ? "systems app not running" : same ? "versions match" : "versions differ");
    const st = $("inf_state"); if (st) { st.classList.toggle("ok", same); st.classList.toggle("warn", ready && !same); }
    txt("inf_hint", !ready ? "Start Tu154M_Systems.exe to see its version." : same ? "The aircraft and the systems app come from the same release. Every shared cockpit crew member needs this version too."
      : "The aircraft package and the systems app are from different releases: install both from the same release zip.");
  }
  function render() {
    const st = get("T154SC_ST_STATE"), role = get("T154SC_ST_ROLE"), code = get("T154SC_ST_CODE");
    const err = get("T154SC_ST_ERR"), live = st === 2 || st === 3, me = get("T154SC_ST_MYID");
    txt("sc_state", STATE[st] || "-");
    const b = $("sc_state"); if (b) b.className = "badge " + (st === 2 ? "ctr" : st === -1 || st === 4 ? "aft" : "");
    txt("sc_code", code ? String(code).padStart(6, "0") : "-");
    txt("sc_role", role === 1 ? "HOST (reference aircraft)" : role === 2 ? "CREW (follows the host)" : "-");
    txt("sc_link", role ? get("T154SC_ST_PING") + " ms - " + get("T154SC_ST_KBS") + " KB/s" : "-");
    txt("sc_err", ERR[err] || "");
    show("sc_err_row", !!ERR[err]);
    show("sc_start", role === 0);
    show("sc_live", role !== 0);
    show("sc_ctl", live);
    show("sc_crew_box", live);
    const r = $("sc_resync"); if (r) r.style.display = role === 2 ? "" : "none";
    // crew list
    const n = get("T154SC_ST_NCREW");
    txt("sc_members", live ? n + " connected" : "-");
    const box = $("sc_crew");
    if (box) {
      let h = "";
      for (let i = 0; i < n; i++) {
        const fl = get("T154SC_CR" + i + "_FL"), seat = get("T154SC_CR" + i + "_SEAT");
        h += '<div class="cr"><b>' + esc(vtext("T154SC_CR" + i + "_N", 8) || "crew") + (fl & 8 ? " (you)" : "") + "</b>" +
          (fl & 1 ? '<span class="pill">host</span>' : "") + (seat >= 0 ? '<span class="hint">' + SEATS[seat] + "</span>" : "") +
          (fl & 2 ? '<span class="pill ok">yoke</span>' : "") + (fl & 4 ? '<span class="pill ok">throttles</span>' : "") + "</div>";
      }
      if (box.innerHTML !== h) box.innerHTML = h;
    }
    // control tiles
    const pfid = get("T154SC_ST_PFID"), thid = get("T154SC_ST_THRID");
    for (const [id, holder] of [["sc_t_yoke", pfid], ["sc_t_thr", thid]]) {
      const t = $(id); if (!t) continue;
      const mine = live && holder === me;
      t.className = "sc-tile " + (!live ? "" : mine ? "me" : "other");
      t.disabled = st !== 2;
      txt(id + "_s", !live ? "-" : mine ? "you have it - click to give" : name(holder) + " - click to ask");
    }
    const af = get("T154SC_ST_ASK_FROM");
    show("sc_ask", af > 0);
    if (af) txt("sc_ask_t", name(af) + " asks for the " + grpTxt(get("T154SC_ST_ASK_GRP")) + " (" + get("T154SC_ST_ASK_LEFT") + " s)");
    const db = get("T154SC_ST_DECL_BY");
    txt("sc_decl", db ? name(db) + " keeps the " + grpTxt(get("T154SC_ST_DECL_GRP")) + "." : "");
    // settings (fields not being edited)
    const fillF = (id, v) => { const e = $(id); if (e && document.activeElement !== e && e.dataset.dirty !== "1" && e.value !== v) e.value = v; };
    fillF("sc_f_name", vtext("T154SC_CF_NAME", 8));
    fillF("sc_f_host", vtext("T154SC_CF_HOST", 20));
    fillF("sc_f_port", get("T154SC_CF_PORT") ? String(get("T154SC_CF_PORT")) : "");
    const mode = get("T154SC_CF_MODE"), lport = get("T154SC_CF_LPORT");
    segSet("sc_mode", mode); show("sc_m_remote", mode !== 1); show("sc_m_local", mode === 1);
    fillF("sc_f_lport", lport ? String(lport) : "");
    fillF("sc_f_lip", vtext("T154SC_CF_LIP", 7));
    const hosting = get("T154SC_CF_HOSTING"), myip = vtext("T154SC_CF_MYIP", 7);
    txt("sc_hosting", hosting ? "your IP " + (myip || "?") + "  port " + lport + "  (" + (hosting - 1) + " connected)" : "not hosting - your IP " + (myip || "?") + "  port " + lport);
    // avatar
    const look = get("T154SC_AV_LOOK"), skin = get("T154SC_AV_SKIN"), hair = get("T154SC_AV_HAIR");
    if (look !== my.look || skin !== my.skin || hair !== my.hair) { my.look = look; my.skin = skin; my.hair = hair; drawPreview(); if (painterOpen) drawCanvas(); }
    segSet("sc_look", look); markSw("sc_skin", skin); markSw("sc_hair", hair);
    const tr = get("T154SC_AV_TAGRGB"); markSw("sc_tag", TAGS.findIndex(c => c[0] * 65536 + c[1] * 256 + c[2] === tr));
    segSet("sc_seat", get("T154SC_AV_SEAT")); segSet("sc_tags", get("T154SC_AV_TAGS"));
    const ms = get("T154SC_AV_MYSEAT");
    txt("sc_myseat", live && ms >= 0 ? "the crew sees you in the " + SEATS[ms] + " seat" : "seen by the crew in a session");
    pollPull();
  }
  function init() {
    if (!$("p_sc")) return setTimeout(init, 300);
    buildPad();
    $("sc_host").addEventListener("click", () => cmd(1));
    $("sc_join").addEventListener("click", () => { if (entry.length === 6) cmd(2, parseInt(entry, 10)); });
    $("sc_leave").addEventListener("click", () => cmd(3));
    $("sc_resync").addEventListener("click", () => cmd(6));
    const me = () => get("T154SC_ST_MYID");
    $("sc_t_yoke").addEventListener("click", () => cmd(get("T154SC_ST_PFID") === me() ? 5 : 4, 1));
    $("sc_t_thr").addEventListener("click", () => cmd(get("T154SC_ST_THRID") === me() ? 5 : 4, 2));
    $("sc_give_ok").addEventListener("click", () => cmd(7, 1));
    $("sc_keep").addEventListener("click", () => cmd(7, 0));
    // settings
    const fields = { 1: "sc_f_name", 2: "sc_f_host", 3: "sc_f_port", 5: "sc_f_lip", 6: "sc_f_lport" };
    segOn("sc_mode", v => cmd(11, +v));
    for (const [f, id] of Object.entries(fields)) {
      const el = $(id); focusable(el);
      el.addEventListener("input", () => { el.dataset.dirty = "1"; });
      const go = () => { const v = el.value.trim(); if (!v) return; sendBuf(textBytes(v), 8, +f); el.dataset.dirty = "0"; el.blur(); };
      el.addEventListener("keydown", e => { if (e.keyCode === 13) go(); });
      document.querySelector('#p_sc button[data-f="' + f + '"]').addEventListener("click", go);
    }
    // avatar
    swatches("sc_skin", SKIN, 2, "skin"); swatches("sc_hair", HAIR, 3, "hair"); swatches("sc_tag", TAGS, 5);
    segOn("sc_look", v => { my.look = +v; avatar(1, +v); drawPreview(); if (painterOpen) drawCanvas(); });
    segOn("sc_seat", v => avatar(4, +v));
    segOn("sc_tags", v => avatar(6, +v));
    // painter
    show("sc_paint", false);
    $("sc_paint_open").addEventListener("click", () => {
      painterOpen = !painterOpen; show("sc_paint", painterOpen);
      $("sc_paint_open").textContent = painterOpen ? "Close the painter" : "Paint clothing...";
      if (painterOpen) { buildPal(); buildMix(); drawCanvas(); }
    });
    segOn("sc_tool", v => { tool = v; });
    segOn("sc_size", v => { size = +v; });
    const cv = $("sc_cv");
    cv.addEventListener("mousedown", canvasDown);
    cv.addEventListener("mousemove", canvasMove);
    window.addEventListener("mouseup", canvasUp);
    cv.addEventListener("mouseleave", canvasUp);
    focusable($("sc_txt")); focusable($("sc_code_io"));
    $("sc_undo").addEventListener("click", () => { const u = undo.pop(); if (!u) return; D.px.set(u.px); D.pal = u.pal; buildPal(); designChanged(); });
    $("sc_mirror").addEventListener("click", () => { pushUndo(); for (let y = 0; y < DH; y++) for (let x = 0; x < 32; x++) D.px[y * DW + 32 + (31 - x)] = D.px[y * DW + x]; designChanged(); });
    $("sc_tpl").addEventListener("click", template);
    $("sc_clear").addEventListener("click", () => { pushUndo(); D.px.fill(0); designChanged(); });
    $("sc_export").addEventListener("click", () => { $("sc_code_io").value = exportCode(); status(D.px.some(v => v) ? "code ready - select it and copy (Ctrl+A, Ctrl+C)" : "nothing painted"); });
    $("sc_import").addEventListener("click", () => { if (importCode($("sc_code_io").value)) { buildPal(); designChanged(); status("design imported"); } else status("not a valid design code (tsd1:...)"); });
    startPull();
    drawPreview();
    render();
    // Shared sub-tabs: Session / Avatar / Server
    segOn("sc_sub", (v) => { for (const t of document.querySelectorAll("#p_sc .sc-tab")) t.style.display = t.dataset.sct === v ? "" : "none"; });
    setInterval(render, 300);
    setInterval(renderInfo, 1000);
    renderInfo();
  }
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", init); else init();
  window.T154SC_TEST = { exportCode, importCode, inflate, zlibStore, D, designBytes, fnv };
})();
