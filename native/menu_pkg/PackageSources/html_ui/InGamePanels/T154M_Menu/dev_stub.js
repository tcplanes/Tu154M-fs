// DESKTOP TEST ONLY: never loaded in MSFS (T154M_Menu.js loads it only when window.SimVar is undefined).
// A fake L:var store plus a much simplified model of native/src/sys/efb/menu.cpp, so every page can be clicked in a browser.
"use strict";
(function () {
  const L = {};
  window.SimVar = {
    GetSimVarValue(n) { return L[n.replace(/^L:/, "")] || 0; },
    SetSimVarValue(n, u, v) { L[n.replace(/^L:/, "")] = +v; return Promise.resolve(); },
  };
  const g = (n) => L["T154M_" + n] || 0, s = (n, v) => { L["T154M_" + n] = v; };
  const TMAX = [3300, 6595, 9500, 9500, 5405, 5405], ZMAX = [18, 44, 48, 42, 14];
  const init = { MENU_READY: 1, EXE_VER_A: 0, EXE_VER_B: 0, ST_PAX_1: 10, ST_PAX_2: 30, ST_PAX_3: 32, ST_PAX_4: 28, ST_PAX_5: 6, ST_CARGO_1: 2400, ST_CARGO_2: 1800,
    ST_KITCHEN: 650, ST_CABIN: 5, ST_FUEL_PLAN: 18000, ST_STARTUP_DEFAULT: -1, ST_CAN_APPLY: 1, ST_PARKED: 1, ST_BATT: 1, ST_CHOCKS: 1,
    ST_DOOR_4: 1, ST_STAIRS_1: 1, ST_EFB_SHOWN: 1, ST_AVATARS: 1, ST_CABIN_LIGHT_0: 1, ST_LOADSCREEN: 1, ST_ACFT_VOL: 0.8, ST_CREW_VO: 1,
    ST_EFB_VOL: 0.6, ST_CALLOUT_VOL: 1, ST_FAIL_LEVEL: 0, ST_FLTNO: 0,
    ST_AVIONICS: 4, ST_DEICE_TYPE: 0, ST_DEICE_CAN: 0, ST_THRO_SPREAD: 0.3, ST_REAL_0: 1, ST_REAL_3: 1, ST_AUTOLADDER: 1, ST_ANTENNA: 1 };
  for (const k in init) s(k, init[k]);
  function spread(kg) {   // same order as the module: 1, 4, 2L/2R, 3L/3R
    let r = kg; const t = [0, 0, 0, 0, 0, 0];
    const put = (ix, cap) => { const each = Math.min(cap, r / ix.length); ix.forEach((i) => t[i] = each); r -= each * ix.length; };
    put([2, 3], 9500); put([4, 5], 5405); put([0], 3300); put([1], 6595);
    t.forEach((v, i) => s("ST_TANK_" + (i + 1), Math.round(v)));
  }
  function calc() {
    let pax = 0, mom = 0; const arm = [-14, -6, 4, 10, 15];
    for (let i = 0; i < 5; i++) { const p = g("ST_PAX_" + (i + 1)); pax += p; mom += p * 80 * arm[i]; }
    const cargo = g("ST_CARGO_1") + g("ST_CARGO_2");
    mom += g("ST_CARGO_1") * -8 + g("ST_CARGO_2") * 9;
    let fuel = 0; for (let i = 1; i <= 6; i++) fuel += g("ST_TANK_" + i);
    s("ST_FUEL_PLAN", fuel);
    const zfw = 55300 + pax * 80 + cargo + g("ST_KITCHEN") + g("ST_CABIN") * 75;
    s("ST_ZFW", zfw); s("ST_TOW", zfw + fuel - 600);
    const cgz = 45 + mom / zfw / 0.052845 / 100 * 0.6 - 18;   // toy numbers, only for the screen
    s("ST_CG_ZFW", cgz); s("ST_CG_TO", cgz - fuel / 9000); s("ST_CG_CR", cgz - fuel / 12000); s("ST_CG_LD", cgz - 0.4);
    const to = g("ST_CG_TO"); s("ST_STAB_TO", to < 24 ? 0 : to < 32 ? 1 : 2);
  }
  function live(f) {
    s("LIVE_ZFW", 55300 + (g("ST_ZFW") - 55300) * f); s("LIVE_PAX", Math.round(f * (g("ST_PAX_1") + g("ST_PAX_2") + g("ST_PAX_3") + g("ST_PAX_4") + g("ST_PAX_5"))));
    s("LIVE_CARGO", (g("ST_CARGO_1") + g("ST_CARGO_2")) * f); let fu = 0;
    for (let i = 1; i <= 6; i++) { s("LIVE_TANK_" + i, g("ST_TANK_" + i) * f + 300 * (1 - f)); fu += g("LIVE_TANK_" + i); }
    s("LIVE_FUEL", fu); s("LIVE_TOW", g("LIVE_ZFW") + fu); s("LIVE_CG", g("ST_CG_ZFW") * f + 45 * (1 - f) - 18 * (1 - f));
  }
  spread(18000); calc(); live(0);
  const PRE = [0, 0.25, 0.5, 0.75, 1];
  let board = null, job = null, look = null, di = null;
  function run(c, a, a2) {
    switch (c) {
      case 1: s("ST_PAX_" + (a2 + 1), Math.max(0, Math.min(ZMAX[a2], Math.round(a)))); break;
      case 2: s("ST_CARGO_" + (a2 + 1), Math.max(0, a)); break;
      case 3: s("ST_KITCHEN", a); break;
      case 4: s("ST_CABIN", a); break;
      case 5: ZMAX.forEach((m, i) => s("ST_PAX_" + (i + 1), Math.round(m * PRE[a]))); s("ST_CARGO_1", Math.round(5000 * PRE[a]));
        s("ST_CARGO_2", Math.round(4000 * PRE[a])); s("ST_CABIN", a ? 6 : 0); break;
      case 6: spread(Math.min(a, 39205)); break;
      case 7: s("ST_TANK_" + (a2 + 1), Math.max(0, Math.min(TMAX[a2], a))); break;
      case 8: live(1); break;
      case 9: board = 0; s("ST_BOARDING", 1); break;
      case 20: job = { k: a, p: 0 }; s("ST_STARTUP_BUSY", 1); s("ST_STARTUP_KIND", a); break;
      case 21: job = null; s("ST_STARTUP_BUSY", 0); break;
      case 22: s("ST_STARTUP_DEFAULT", a); break;
      case 23: s("ST_DOOR_" + a2, a); break;
      case 24: s("ST_GPU", a); break;
      case 25: s("ST_CHOCKS", a); break;
      case 26: s("ST_STAIRS_" + a2, a); break;
      case 27: { const p = [[1, 1, 1, 0], [1, 1, 1, 1], [0, 1, 0, 0], [1, 1, 0, 0]][a];
        s("ST_GPU", p[0]); s("ST_CHOCKS", p[1]); s("ST_STAIRS_1", p[2]); s("ST_STAIRS_2", p[3]); s("ST_DOOR_4", p[2]); break; }
      case 28: s("ST_SVC_" + a2, a); break;
      case 40: look = 0; s("ST_LOOK_BUSY", 1); s("ST_LOOK", a); break;
      case 41: s("ST_AVATARS", a); break; case 42: s("ST_EFB_SHOWN", a); break; case 43: s("ST_TABLET", a); break;
      case 44: s("ST_FLTNO", a); break; case 45: s("ST_CABIN_LIGHT_" + a2, a); break; case 46: s("ST_LOADSCREEN", a); break;
      case 60: s("ST_ACFT_VOL", a); break; case 61: s("ST_CREW_VO", a); break; case 62: s("ST_EFB_VOL", a); break;
      case 63: s("ST_CALLOUT_VOL", a); break; case 64: s("ST_VOICE_LANG", a); break; case 80: s("ST_EFB_LANG", a); break;
      case 81: s("ST_FAIL_LEVEL", a); break;
      case 29: if (!g("ST_DEICE_RUN")) s("ST_DEICE_TYPE", a); break;
      case 30: if (g("ST_DEICE_CAN")) { di = 0; s("ST_DEICE_RUN", 1); } break;
      case 47: s("ST_AVIONICS", a); break; case 48: s("ST_SYNC_BARO", a); break; case 49: s("ST_SYNC_LIGHTS", a); break;
      case 50: s("ST_NOSEWHEEL", a); break; case 51: s("ST_THRO_SPREAD", a); break; case 52: s("ST_REAL_" + a2, a); break;
      case 53: s("ST_GND_VEH", a); break; case 54: s("ST_AUTOLADDER", a); break; case 55: s("ST_ANTENNA", a); break;
    }
    calc();
  }
  setInterval(() => {   // the module tick
    const c = g("CMD");
    if (c) { run(c, g("ARG"), g("ARG2")); s("CMD", 0); }
    if (board != null) { board = Math.min(1, board + 0.02); s("ST_PAX_PROG", board * 100); s("ST_CARGO_PROG", Math.min(100, board * 140));
      s("ST_FUEL_PROG", Math.min(100, board * 120)); live(board); if (board >= 1) { board = null; s("ST_BOARDING", 0); } }
    if (job) { job.p = Math.min(1, job.p + 0.01); s("ST_STARTUP_PROG", job.p);
      if (job.p >= 1) { s("ST_ENG_RUN", job.k === 2 ? 3 : 0); s("ST_APU", job.k === 1 ? 1 : 0); s("ST_BATT", job.k ? 1 : 0); s("ST_STARTUP_BUSY", 0); job = null; } }
    s("ST_DEICE_CAN", g("ST_CHOCKS") ? 0 : 1);   // as the module: chocks removed (stopped on ground assumed)
    if (di != null) { di += 0.1; s("ST_DEICE_TIME", Math.round(di / 6) / 10 * 10); if (di > 30) { di = null; s("ST_DEICE_RUN", 0); s("ST_DEICE_WAS", g("ST_DEICE_TYPE") + 1); s("ST_DEICE_HOLD", [20, 35, 40, 80, 75][g("ST_DEICE_TYPE")]); } }
    if (look != null && ++look > 15) { look = null; s("ST_LOOK_BUSY", 0); }
  }, 100);

  // ---- shared cockpit: a toy Tu154M_Systems.exe (share_link.cpp) - DZ ack, commands, crew list, design read-back
  const S = (n) => L["T154SC_" + n] || 0, P = (n, v) => { L["T154SC_" + n] = v; };
  const pk = (str, pre, n) => { const b = []; for (let i = 0; i < n * 3; i++) b.push(i < str.length ? str.charCodeAt(i) : 0);
    for (let i = 0; i < n; i++) { let v = 0, m = 1; for (let k = 0; k < 3; k++, m *= 256) v += b[i * 3 + k] * m; P(pre + i, v); } };
  const sc = { buf: new Uint8Array(4096), lastSeq: 0, name: "Captain Kowalski", host: "", port: 0, pw: 0, design: null, doOff: 0,
    crew: [], ask: null };
  const fnv = (b) => { let h = 0x811c9dc5; for (let i = 0; i < b.length; i++) { h ^= b[i]; h = Math.imul(h, 16777619) >>> 0; } return h >>> 0; };
  P("AV_LOOK", 2); P("AV_SKIN", 0); P("AV_HAIR", 0); P("AV_SEAT", 0); P("AV_TAGRGB", 40 * 65536 + 168 * 256 + 237); P("AV_TAGS", 1);
  P("AV_MYSEAT", 0); P("ST_STATE", 4); P("ST_ERR", 8);
  function scText(n) { let t = ""; for (let i = 0; i < n && sc.buf[i]; i++) t += String.fromCharCode(sc.buf[i]); return t; }
  function scCrew() {
    P("ST_NCREW", sc.crew.length);
    for (let i = 0; i < 6; i++) { const c = sc.crew[i]; P("CR" + i + "_ID", c ? c.id : 0);
      if (!c) continue; P("CR" + i + "_FL", (c.id === 1 ? 1 : 0) | (S("ST_PFID") === c.id ? 2 : 0) | (S("ST_THRID") === c.id ? 4 : 0) | (c.me ? 8 : 0));
      P("CR" + i + "_SEAT", c.seat); pk(c.name, "CR" + i + "_N", 4); }
  }
  function scConfigured() { return sc.host && sc.port; }
  function scStart(role) {
    if (!scConfigured()) { P("ST_STATE", 4); P("ST_ERR", 8); return; }
    P("ST_STATE", 1); P("ST_ERR", 0);
    setTimeout(() => { P("ST_STATE", 2); P("ST_ROLE", role); P("ST_MYID", role === 1 ? 1 : 2); P("ST_CODE", role === 1 ? 482913 : S("ARG"));
      P("ST_PFID", 1); P("ST_THRID", 1); P("ST_PING", 38); P("ST_KBS", 4.2);
      sc.crew = [{ id: 1, seat: 0, name: role === 1 ? sc.name : "Jan Nowak", me: role === 1 }, { id: 2, seat: 1, name: role === 1 ? "Jan Nowak" : sc.name, me: role !== 1 }];
      scCrew();
      if (role === 1) setTimeout(() => { if (S("ST_STATE") === 2) { P("ST_ASK_FROM", 2); P("ST_ASK_GRP", 1); sc.ask = Date.now(); } }, 6000);
    }, 1200);
  }
  function scCmd(c, a) {
    const me = S("ST_MYID"), other = me === 1 ? 2 : 1;
    switch (c) {
      case 1: scStart(1); break;
      case 2: scStart(2); break;
      case 3: P("ST_STATE", scConfigured() ? 0 : 4); P("ST_ROLE", 0); sc.crew = []; scCrew(); break;
      case 4: if (a & 1) P("ST_PFID", me); if (a & 2) P("ST_THRID", me); scCrew(); break;   // toy: the other pilot always gives
      case 5: if (a & 1) P("ST_PFID", other); if (a & 2) P("ST_THRID", other); scCrew(); break;
      case 6: break;
      case 7: if (a) { if (S("ST_ASK_GRP") & 1) P("ST_PFID", S("ST_ASK_FROM")); if (S("ST_ASK_GRP") & 2) P("ST_THRID", S("ST_ASK_FROM")); }
        P("ST_ASK_FROM", 0); P("ST_ASK_GRP", 0); sc.ask = null; scCrew(); break;
      case 8: { const t = scText(96);
        if (a === 1) { sc.name = t; pk(t, "CF_NAME", 8); } if (a === 2) { sc.host = t; pk(t, "CF_HOST", 20); }
        if (a === 3) { sc.port = +t; P("CF_PORT", +t); } if (a === 4) { sc.pw = t ? 1 : 0; P("CF_PWSET", sc.pw); }
        if (scConfigured() && S("ST_STATE") === 4) { P("ST_STATE", 0); P("ST_ERR", 0); } break; }
      case 9: { const f = Math.floor(a / 16777216), v = a % 16777216;
        P(["", "AV_LOOK", "AV_SKIN", "AV_HAIR", "AV_SEAT", "AV_TAGRGB", "AV_TAGS", "AV_PREVIEW"][f], v);
        if (f === 4) P("AV_MYSEAT", v ? v - 1 : 0); break; }
      case 10: sc.design = sc.buf.slice(0, a); P("AV_HASH", fnv(sc.design) & 0xFFFFFF); break;
    }
  }
  setInterval(() => {
    const seq = S("DZ_SEQ");
    if (seq && seq !== sc.lastSeq) {
      const off = S("DZ_OFF"); let sum = 0; const b = [];
      for (let i = 0; i < 16; i++) { let v = S("DZ_" + i); for (let k = 0; k < 3; k++) { b.push(v % 256); v = Math.floor(v / 256); } }
      b.forEach((x) => sum += x);
      if (sum === S("DZ_SUM")) { sc.buf.set(b, off); sc.lastSeq = seq; P("DZ_ACK", seq); }
    }
    const c = S("CMD"); if (c) { scCmd(c, S("ARG")); P("CMD", 0); }
    if (S("DO_WANT") && sc.design) { const off = sc.doOff; for (let i = 0; i < 16; i++) { let v = 0, m = 1; for (let k = 0; k < 3; k++, m *= 256) v += (sc.design[off + i * 3 + k] || 0) * m; P("DO_" + i, v); }
      P("DO_OFF", off); sc.doOff = (off + 48) % (Math.ceil(sc.design.length / 48) * 48); }
    if (sc.ask) { const left = 10 - (Date.now() - sc.ask) / 1000; P("ST_ASK_LEFT", Math.max(0, Math.ceil(left))); if (left <= 0) scCmd(7, 1); }
  }, 50);
  window.T154M_STUB = L;
})();
