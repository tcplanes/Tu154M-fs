"use strict";
(function () {
  const PW = 917, PH = 597;
  const I = { NAV: 0, LAND: 1, NEEDLES: 2, ROLL_CH: 3, PITCH_CH: 4, SMOOTH: 5, SMOOTH_CAP: 6, PREP: 7, PREP_CAP: 8, ASI: 9,
    SPD_OFF: 10, SPD_OFF_CAP: 11, ZPU: 12, SPD_MODE: 13, THR1: 14, THR2: 15, THR3: 16, ARREST_CAP: 17, TURN: 18,
    ZK: 19, RESET: 20, NVU: 21, AZ1: 22, AZ2: 23, APP: 24, GS: 25, M: 26, V: 27, H: 28, STAB: 29, SPEED: 30, TEST1: 31,
    TEST2: 32, ARREST: 33, SPD_CHG: 34, WHEEL: 35, TOGA: 36 };
  const LO = { 10: -1 };
  const L = { ZK: 0, RESET: 1, NVU: 2, AZ1: 3, AZ2: 4, APP: 5, GS: 6, M: 7, V: 8, H: 9, STAB: 10, SPEED: 11, THR1: 12, THR2: 13,
    THR3: 14, STU_ROLL: 15, STU_PITCH: 16, STU_TOGA: 17, AT1: 18, AT2: 19 };

  let B = null, C = null, root = null, wrap = null, built = false, scale = 0;
  const st = { l: -1, s: [], turn: 0, mode: -1 };
  const upd = [];
  const sw = (k) => st.s[k] || 0;
  const lamp = (b) => st.l >= 0 && Math.floor(st.l / Math.pow(2, b)) % 2 === 1;
  const send = (i, v) => B.cmd(C.P2D, v, i);

  function div(cls, x, y, w, h, title) {
    const e = document.createElement("div");
    e.className = cls;
    e.style.left = x + "px"; e.style.top = y + "px"; e.style.width = w + "px"; e.style.height = h + "px";
    if (title) e.title = title;
    root.appendChild(e);
    return e;
  }
  function spr(x, y, w, h, sx, sy, sw0, sh0) {
    const e = div("spr", x, y, w, h);
    const kx = w / sw0, ky = h / sh0;
    e.style.backgroundSize = (512 * kx) + "px " + (512 * ky) + "px";
    e.style.backgroundPosition = (-sx * kx) + "px " + (-sy * ky) + "px";
    return e;
  }
  function show(e, on) { const v = on ? "" : "none"; if (e.style.display !== v) e.style.display = v; }

  function hold(x, y, w, h, i, v, title) {
    const e = div("hs", x, y, w, h, title);
    let down = false, rep = 0;
    const up = () => { if (!down) return; down = false; clearInterval(rep); e.classList.remove("dn"); send(i, 0); };
    e.addEventListener("mousedown", (ev) => { down = true; e.classList.add("dn"); send(i, v); clearInterval(rep); rep = setInterval(() => { if (down) send(i, v); }, 1000); ev.preventDefault(); });
    e.addEventListener("mouseup", up); e.addEventListener("mouseleave", up);
    return e;
  }
  function click(x, y, w, h, title, fn) {
    const e = div("hs", x, y, w, h, title);
    e.addEventListener("mousedown", (ev) => { e.classList.add("dn"); fn(); ev.preventDefault(); });
    const up = () => e.classList.remove("dn");
    e.addEventListener("mouseup", up); e.addEventListener("mouseleave", up);
    return e;
  }
  function lampBtn(hx, hy, i, lx, ly, sx, sy, bit, title, latch) {
    const lit = spr(lx, ly, 54, 54, sx, sy, 54, 54);
    upd.push(() => show(lit, lamp(bit)));
    if (latch) click(hx, hy, 68, 68, title, () => send(i, sw(i) ? 0 : 1));
    else hold(hx, hy, 68, 68, i, 1, title);
  }
  function toggle(x, y, w, h, i, title, capIdx) {
    const upS = spr(x, y, w, h, 125, 7, 32, 110), dnS = spr(x, y, w, h, 86, 7, 32, 110);
    const hs = click(x, y, w, h, title, () => send(i, sw(i) ? 0 : 1));
    upd.push(() => {
      const vis = capIdx == null || sw(capIdx) === 1;
      show(upS, vis && sw(i) === 1); show(dnS, vis && sw(i) !== 1); show(hs, vis);
    });
  }
  function guard(i, closed, open, title) {
    const c = spr(closed[0], closed[1], closed[2], closed[3], closed[4], closed[5], closed[6], closed[7]);
    const o = spr(open[0], open[1], open[2], open[3], open[4], open[5], open[6], open[7]);
    const hc = click(closed[0], closed[1], closed[2], closed[3], title + " (open the guard)", () => send(i, 1));
    const ho = click(open[0], open[1] - 4, open[2], open[3] + 8, title + " (close the guard)", () => send(i, 0));
    upd.push(() => { const on = sw(i) === 1; show(c, !on); show(hc, !on); show(o, on); show(ho, on); });
  }
  function rotary(x, y, d, sx, sy, sw0, sh0, ang) {
    const k = Math.min(d / sw0, d / sh0), w = sw0 * k, h = sh0 * k;
    const e = spr(x + (d - w) / 2, y + (d - h) / 2, w, h, sx, sy, sw0, sh0);
    let last = null;
    upd.push(() => { const a = ang(); if (a !== last) { last = a; e.style.transform = "rotate(" + a + "deg)"; } });
  }

  function buildPanel() {
    root.innerHTML = "";
    lampBtn(35, 65, I.ZK, 43, 72, 243, 160, L.ZK, "CS - course select (ZK)");
    lampBtn(211, 65, I.RESET, 218, 72, 359, 160, L.RESET, "RESET PROG - program reset");
    lampBtn(35, 153, I.NVU, 43, 161, 243, 217, L.NVU, "NVU - navigation computer");
    lampBtn(123, 153, I.AZ1, 130, 161, 301, 217, L.AZ1, "VOR-I");
    lampBtn(211, 153, I.AZ2, 219, 161, 360, 217, L.AZ2, "VOR-II");
    lampBtn(35, 433, I.APP, 43, 441, 243, 273, L.APP, "APP - approach");
    lampBtn(211, 433, I.GS, 219, 441, 360, 273, L.GS, "GS - glide slope");
    rotary(115, 54, 85, 0, 0, 78, 124, () => -15 + sw(I.ZPU) * 30);
    click(115, 54, 85, 85, "HSI source: left / right", () => send(I.ZPU, sw(I.ZPU) ? 0 : 1));
    toggle(54, 299, 32, 110, I.NAV, "PREPARE NAV");
    toggle(230, 299, 32, 110, I.LAND, "PREPARE LANDING");
    toggle(142, 406, 32, 110, I.NEEDLES, "NEEDLES ON AHZ");
    const modeImg = (x, shift) => {
      const off = spr(x, 86, 83, 68, 6, 342, 85, 69), stab = spr(x, 86, 83, 68, 6, 412, 85, 69);
      upd.push(() => { const m = st.mode < 0 ? 0 : Math.floor(st.mode / shift) % 3; show(off, m === 0); show(stab, m === 2); });
    };
    modeImg(327, 1); modeImg(512, 3);
    lampBtn(340, 210, I.M, 347, 217, 243, 330, L.M, "M - Mach hold");
    lampBtn(428, 210, I.V, 435, 217, 302, 330, L.V, "V - speed hold");
    lampBtn(516, 210, I.H, 523, 217, 361, 330, L.H, "H - altitude hold");
    const stabLit = div("glow cy", 462, 284, 44, 44);
    upd.push(() => show(stabLit, lamp(L.STAB)));
    hold(460, 281, 50, 50, I.STAB, 1, "STAB - pitch / roll stabilisation");
    rotary(341, 328, 112, 2, 132, 196, 196, () => st.turn * 3);
    click(341, 390, 50, 50, "TURNS: left (5 deg steps)", () => send(I.TURN, Math.max(-50, st.turn - 5)));
    click(403, 390, 50, 50, "TURNS: right (5 deg steps)", () => send(I.TURN, Math.min(50, st.turn + 5)));
    click(372, 330, 50, 50, "TURNS: centre (wings level)", () => send(I.TURN, 0));
    const wheel = spr(546, 332, 15, 100, 212, 388, 21, 124);
    let wy = 0, wdir = 0;
    upd.push(() => { if (wdir) { wy = (wy + wdir * 6 + 124) % 124; wheel.style.backgroundPositionY = (-(388 + wy) * (100 / 124)) + "px"; } });
    const w1 = hold(528, 317, 50, 60, I.WHEEL, -1, "DESCEND (hold)"), w2 = hold(528, 387, 50, 60, I.WHEEL, 1, "CLIMB (hold)");
    w1.addEventListener("mousedown", () => { wdir = -1; }); w2.addEventListener("mousedown", () => { wdir = 1; });
    for (const e of [w1, w2]) { e.addEventListener("mouseup", () => { wdir = 0; }); e.addEventListener("mouseleave", () => { wdir = 0; }); }
    toggle(353, 476, 32, 110, I.ROLL_CH, "ROLL channel");
    toggle(534, 476, 32, 110, I.PITCH_CH, "PITCH channel");
    toggle(445, 484, 28, 100, I.SMOOTH, "TURN ON IN ROUGH AIR", I.SMOOTH_CAP);
    guard(I.SMOOTH_CAP, [431, 482, 58, 110, 315, 14, 47, 89], [431, 455, 58, 40, 314, 115, 48, 37], "TURN ON IN ROUGH AIR");
    hold(437, 50, 40, 80, I.ARREST, 1, "ARREST - gyro caging");
    guard(I.ARREST_CAP, [433, 42, 55, 92, 244, 11, 55, 92], [433, 15, 55, 37, 243, 115, 55, 37], "ARREST");
    const small = (y, bit) => { const e = spr(651, y, 23, 23, 167, 9, 31, 31); upd.push(() => show(e, lamp(bit))); };
    small(76, L.STU_ROLL); small(138, L.STU_PITCH); small(200, L.STU_TOGA); small(326, L.AT2); small(386, L.AT1);
    hold(639, 248, 50, 50, I.TEST2, 1, "CONTROL - flight director / AT test (upper)");
    hold(639, 427, 50, 50, I.TEST1, 1, "CONTROL - flight director / AT test (lower)");
    rotary(783, 74, 80, 0, 0, 78, 124, () => -70 + sw(I.SPD_MODE) * 27);
    click(783, 74, 40, 80, "PNP right indication: previous (OFF, NVU, VOR-I, VOR-II, LAND)", () => send(I.SPD_MODE, Math.max(0, sw(I.SPD_MODE) - 1)));
    click(823, 74, 40, 80, "PNP right indication: next", () => send(I.SPD_MODE, Math.min(4, sw(I.SPD_MODE) + 1)));
    lampBtn(704, 214, I.SPEED, 712, 222, 302, 273, L.SPEED, "S - autothrottle speed hold");
    const hnd = spr(817, 217, 30, 65, 445, 13, 52, 114);
    let hv = null;
    upd.push(() => { const v = chg; if (v !== hv) { hv = v; hnd.style.top = (217 - 7 * v) + "px"; } });
    let chg = 0;
    const cu = hold(805, 192, 50, 50, I.SPD_CHG, 1, "SPEED + (hold)"), cd = hold(805, 250, 50, 50, I.SPD_CHG, -1, "SPEED - (hold)");
    cu.addEventListener("mousedown", () => { chg = 1; }); cd.addEventListener("mousedown", () => { chg = -1; });
    for (const e of [cu, cd]) { e.addEventListener("mouseup", () => { chg = 0; }); e.addEventListener("mouseleave", () => { chg = 0; }); }
    const offUp = spr(714, 349, 28, 100, 125, 7, 32, 110), offDn = spr(714, 349, 28, 100, 86, 7, 32, 110), offC = spr(714, 387, 28, 28, 165, 88, 36, 36);
    const oh1 = click(714, 349, 28, 50, "OFF I", () => send(I.SPD_OFF, sw(I.SPD_OFF) + 1 > 1 ? 0 : sw(I.SPD_OFF) + 1));
    const oh2 = click(714, 399, 28, 50, "OFF II", () => send(I.SPD_OFF, sw(I.SPD_OFF) - 1 < -1 ? 0 : sw(I.SPD_OFF) - 1));
    upd.push(() => { const vis = sw(I.SPD_OFF_CAP) === 1, v = sw(I.SPD_OFF); show(offUp, vis && v === 1); show(offDn, vis && v === -1); show(offC, vis && v === 0); show(oh1, vis); show(oh2, vis); });
    guard(I.SPD_OFF_CAP, [700, 347, 56, 100, 374, 14, 56, 86], [700, 327, 58, 40, 374, 114, 56, 37], "AT OFF I / OFF II");
    toggle(782, 349, 28, 100, I.PREP, "AT PREPARE", I.PREP_CAP);
    guard(I.PREP_CAP, [770, 347, 56, 100, 374, 14, 56, 86], [770, 327, 58, 40, 374, 114, 56, 37], "AT PREPARE");
    toggle(842, 349, 28, 100, I.ASI, "ASI LEFT / RIGHT (speed source)");
    lampBtn(653, 476, I.THR1, 659, 486, 243, 388, L.THR1, "DISC T1 - throttle 1 disconnect", true);
    lampBtn(728, 476, I.THR2, 735, 486, 303, 388, L.THR2, "DISC T2 - throttle 2 disconnect", true);
    lampBtn(803, 476, I.THR3, 809, 486, 361, 388, L.THR3, "DISC T3 - throttle 3 disconnect", true);
  }

  const REG = window.T154M_P2D_REG = window.T154M_P2D_REG || [];
  const ABSU = { id: "absu", label: "ABSU", title: "ABSU-154 autopilot + autothrottle panel", w: PW, h: PH, lang: true,
    icon: "M4 6h16v12H4zM8 10a2 2 0 1 0 0 .1M12 9v6M16 10h2M16 14h2",
    build(r) { root = r; root.classList.add("p2d"); buildPanel(); },
    setLang(v) { root.classList.toggle("ru", v === "ru"); },
    render(S) {
      st.l = S.ST_P2D_L || 0; st.turn = S.ST_P2D_TURN || 0; st.mode = S.ST_P2D_MODE || 0;
      for (let h = 0; h < 2; h++) {
        let v = (h ? S.ST_P2D_S2 : S.ST_P2D_S1) || 0;
        for (let k = h * 9; k < h * 9 + 9; k++) { st.s[k] = (v % 8) + (LO[k] || 0); v = Math.floor(v / 8); }
      }
      for (const f of upd) f();
    } };
  let cur = null, sel = null, lastW = 0, lastH = 0;
  const ctx = { B: null, C: null, lang: "en", bus: null, cmd(code, arg, arg2) { ctx.B.cmd(code, arg, arg2); } };

  function fit() {
    if (!cur) return;
    const w = wrap.clientWidth, body = wrap.closest(".t-body");
    if (!w || !body) return;
    const extra = 6 + (sel ? sel.offsetHeight + 4 : 0);
    const hAvail = body.clientHeight - extra;
    const k = Math.max(0.2, Math.min(w / cur.w, hAvail / cur.h));
    if (Math.abs(k - scale) < 0.002 && Math.abs(w - lastW) < 1 && Math.abs(hAvail - lastH) < 1) return;
    scale = k; lastW = w; lastH = hAvail;
    const r = cur.root;
    r.style.transform = "scale(" + k + ")";
    r.style.left = Math.max(0, Math.round((w - cur.w * k) / 2)) + "px";
    wrap.style.height = Math.round(cur.h * k) + "px";
  }
  function getP(key) {
    let v = null;
    try { if (typeof GetStoredData === "function") v = GetStoredData(key); } catch (e) { }
    try { if (!v && window.localStorage) v = localStorage.getItem(key); } catch (e) { }
    return v;
  }
  function setP(key, v) {
    try { if (typeof SetStoredData === "function") SetStoredData(key, v); } catch (e) { }
    try { if (window.localStorage) localStorage.setItem(key, v); } catch (e) { }
  }
  const LANG_KEY = "T154M_P2D_LANG", SEL_KEY = "T154M_P2D_SEL";
  function applyLang(v) {
    ctx.lang = v;
    for (const p of REG) if (p.built && p.setLang) p.setLang(v, ctx);
    const g = document.getElementById("p2d_lang");
    if (g && g.lastChild) g.lastChild.textContent = v === "ru" ? "RU" : "ENG";
  }
  function select(id) {
    const p = REG.find(q => q.id === id) || REG[0];
    if (!p) return;
    if (cur && cur !== p) { cur.root.style.display = "none"; if (cur.shown) cur.shown(false, ctx); }
    if (!p.built) {
      p.root = document.createElement("div");
      p.root.className = "p2d-x";
      p.root.style.width = p.w + "px"; p.root.style.height = p.h + "px";
      wrap.insertBefore(p.root, wrap.firstChild);
      p.build(p.root, ctx);
      p.built = true;
      if (p.setLang) p.setLang(ctx.lang, ctx);
    }
    p.root.style.display = "";
    cur = p; scale = 0;
    if (p.shown) p.shown(true, ctx);
    const g = document.getElementById("p2d_lang");
    if (g) g.style.display = p.lang ? "" : "none";
    setP(SEL_KEY, p.id);
    fit();
  }
  let visible = false;

  window.T154M_P2D = {
    build(b, c) {
      ctx.B = b; ctx.C = c; B = b; C = c;
      wrap = document.getElementById("p2d_wrap"); sel = document.getElementById("p2d_sel");
      if (!wrap || built) return;
      built = true;
      const old = document.getElementById("p2d");
      if (old) old.remove();
      if (!REG.includes(ABSU)) REG.unshift(ABSU);
      if (sel && false) {
        sel.innerHTML = "";
        for (const p of REG) {
          const e = document.createElement("button");
          e.className = "p2d-tab"; e.dataset.p = p.id; e.title = p.title || p.label;
          e.innerHTML = '<svg viewBox="0 0 24 24"><path d="' + (p.icon || "M4 5h16v14H4z") + '"/></svg><span>' + p.label + "</span>";
          e.addEventListener("click", () => select(p.id));
          sel.appendChild(e);
        }
      }
      ctx.lang = getP(LANG_KEY) === "ru" ? "ru" : "en";
      applyLang(ctx.lang);
      const seg = document.getElementById("p2d_lang");
      if (seg) seg.addEventListener("click", () => { const v = ctx.lang === "ru" ? "en" : "ru"; setP(LANG_KEY, v); applyLang(v); });
      window.addEventListener("resize", () => { if (wrap.offsetParent) { scale = 0; fit(); } });
    },
    render(S) {
      if (!built || !cur) return;
      if (!visible) { visible = true; if (cur.shown) cur.shown(true, ctx); }
      fit();
      if (cur.render) cur.render(S, ctx);
    },
    select(id) { if (built && (!cur || cur.id !== id || cur.root.style.display === "none")) select(id); },
    saved() { const v = getP(SEL_KEY); return REG.some(p => p.id === v) || v === "absu" ? v : null; },
    hidden() { if (visible && cur && cur.shown) cur.shown(false, ctx); visible = false; },
  };
})();
