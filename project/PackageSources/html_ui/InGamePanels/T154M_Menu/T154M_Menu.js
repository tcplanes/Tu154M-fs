"use strict";

(function () {
  if (window.Element && !Element.prototype.closest) Element.prototype.closest = function (sel) {
    let e = this; const m = e.matches || e.webkitMatchesSelector || e.msMatchesSelector;
    while (e && e.nodeType === 1) { if ((e.matches || e.webkitMatchesSelector).call(e, sel)) return e; e = e.parentElement; }
    return null;
  };
  const B = {
    get(n) { try { return Number(SimVar.GetSimVarValue("L:" + n, "number")) || 0; } catch (e) { return 0; } },
    set(n, v) { try { return SimVar.SetSimVarValue("L:" + n, "number", v); } catch (e) { return null; } },
    queue: [], busy: false, sent: 0, ack: 0,
    cmd(code, arg, arg2, msg) { this.queue.push([code, arg || 0, arg2 || 0, msg]); this.pump(); },
    pump() {
      if (this.busy) {
        if (this.get("T154M_ACK") !== this.ack || Date.now() - this.sent > 3000) this.busy = false; else return;
      }
      const c = this.queue.shift();
      if (!c) return;
      this.busy = true; this.sent = Date.now(); this.ack = this.get("T154M_ACK");
      this.set("T154M_ARG", c[1]); this.set("T154M_ARG2", c[2]); this.set("T154M_CMD", c[0]);
      if (c[3]) toast(c[3]);
      setTimeout(() => refresh(), 120);
    },
  };
  const C = { PAX: 1, CARGO: 2, KITCHEN: 3, CABIN: 4, PRESET: 5, FUEL: 6, TANK: 7, LOAD_NOW: 8, LOAD_SLOW: 9,
    STARTUP: 20, STARTUP_CANCEL: 21, STARTUP_DEFAULT: 22, DOOR: 23, GPU: 24, CHOCKS: 25, STAIRS: 26, GND_PRESET: 27, SERVICE: 28, DEICE_TYPE: 29, DEICE_START: 30,
    LOOK: 40, AVATARS: 41, EFB_SHOWN: 42, TABLET: 43, FLTNO: 44, CABIN_LIGHT: 45, LOADSCREEN: 46,
    AVIONICS: 47, SYNC_BARO: 48, SYNC_LIGHTS: 49, NOSEWHEEL: 50, THRO_SPREAD: 51, REALISM: 52, GND_VEH: 53, AUTOLADDER: 54, ANTENNA: 55, YOKES: 56, TAWS_WARN: 57, CLIP: 58,
    ACFT_VOL: 60, CREW_VO: 61, EFB_VOL: 62, CALLOUT_VOL: 63, VOICE_LANG: 64, EFB_LANG: 80, FAIL_LEVEL: 81, SAVE_CFG: 82, P2D: 90, CHK: 97 };

  const PREF_KEY = "T154M_MENU_PREFS";
  const P = { units: "kg", accent: 0, tab: "p2d", hdr: 1 };
  function loadPrefs() {
    let s = null;
    try { if (typeof GetStoredData === "function") s = GetStoredData(PREF_KEY); } catch (e) { }
    try { if (!s && window.localStorage) s = localStorage.getItem(PREF_KEY); } catch (e) { }
    try { if (s) Object.assign(P, JSON.parse(s)); } catch (e) { }
  }
  function savePrefs() {
    const s = JSON.stringify(P);
    try { if (typeof SetStoredData === "function") SetStoredData(PREF_KEY, s); } catch (e) { }
    try { if (window.localStorage) localStorage.setItem(PREF_KEY, s); } catch (e) { }
  }
  const ACCENTS = ["#4e7a5c", "#3d8bfd", "#d0602a", "#9a3fb0", "#d24aa8", "#7b8794"];

  const $ = (id) => document.getElementById(id);
  const el = (tag, cls, html) => { const e = document.createElement(tag); if (cls) e.className = cls; if (html != null) e.innerHTML = html; return e; };
  const LB = 2.20462;
  const wu = () => P.units;
  const W = (kg) => P.units === "lb" ? kg * LB : kg;
  const KG = (v) => P.units === "lb" ? v / LB : v;
  function fmtn(v, dec) {
    if (v == null || isNaN(v)) return "-";
    const s = Number(v).toFixed(dec || 0).split(".");
    s[0] = s[0].replace(/\B(?=(\d{3})+(?!\d))/g, " ");
    return s.join(".");
  }
  const fw = (kg) => fmtn(Math.round(W(kg))) + " " + wu();
  function setText(id, t) { const e = typeof id === "string" ? $(id) : id; if (e && e.textContent !== t) e.textContent = t; }
  function setOn(e, on) { if (e && e.classList.contains("on") !== !!on) e.classList.toggle("on", !!on); }
  let toastT = 0;
  function toast(t) { const e = $("toast"); e.textContent = t; e.classList.remove("hidden"); clearTimeout(toastT); toastT = setTimeout(() => e.classList.add("hidden"), 2200); }
  function segPick(id, attr, fn) {
    $(id).addEventListener("click", (ev) => { const b = ev.target.closest("button"); if (b && b.hasAttribute(attr)) fn(b.getAttribute(attr), b); });
  }
  function segShow(id, attr, val) { for (const b of $(id).querySelectorAll("button")) setOn(b, String(b.getAttribute(attr)) === String(val)); }

  function trackDrag(track, onMove, onDone) {
    let drag = false;
    const frac = (ev) => { const r = track.getBoundingClientRect(); return Math.max(0, Math.min(1, (ev.clientX - r.left) / r.width)); };
    track.addEventListener("mousedown", (ev) => { drag = true; onMove(frac(ev)); ev.preventDefault(); });
    window.addEventListener("mousemove", (ev) => { if (drag) onMove(frac(ev)); });
    window.addEventListener("mouseup", (ev) => { if (drag) { drag = false; onDone(frac(ev)); } });
  }

  const S = {};
  const ST = ["MENU_READY", "ST_PAX_1", "ST_PAX_2", "ST_PAX_3", "ST_PAX_4", "ST_PAX_5", "ST_CARGO_1", "ST_CARGO_2", "ST_KITCHEN", "ST_CABIN",
    "ST_TANK_1", "ST_TANK_2", "ST_TANK_3", "ST_TANK_4", "ST_TANK_5", "ST_TANK_6", "ST_FUEL_PLAN", "ST_ZFW", "ST_TOW", "ST_CG_ZFW", "ST_CG_TO",
    "ST_CG_CR", "ST_CG_LD", "ST_STAB_TO", "ST_BOARDING", "ST_PAX_PROG", "ST_CARGO_PROG", "ST_FUEL_PROG",
    "LIVE_ZFW", "LIVE_TOW", "LIVE_FUEL", "LIVE_PAX", "LIVE_CARGO", "LIVE_CG", "LIVE_TANK_1", "LIVE_TANK_2", "LIVE_TANK_3", "LIVE_TANK_4",
    "LIVE_TANK_5", "LIVE_TANK_6", "ST_STARTUP_BUSY", "ST_STARTUP_KIND", "ST_STARTUP_PROG", "ST_STARTUP_DEFAULT", "ST_CAN_APPLY",
    "ST_ENG_RUN", "ST_APU", "ST_BATT", "ST_PARKED", "ST_DOOR_0", "ST_DOOR_1", "ST_DOOR_2", "ST_DOOR_3", "ST_DOOR_4", "ST_DOOR_5", "ST_DOOR_6",
    "ST_GPU", "ST_CHOCKS", "ST_STAIRS_1", "ST_STAIRS_2", "ST_SVC_0", "ST_SVC_1", "ST_SVC_2", "ST_SVC_3",
    "ST_LOOK", "ST_LOOK_BUSY", "ST_AVATARS", "ST_EFB_SHOWN", "ST_TABLET", "ST_FLTNO", "ST_CABIN_LIGHT_0", "ST_CABIN_LIGHT_1", "ST_CABIN_LIGHT_2",
    "ST_LOADSCREEN", "ST_ACFT_VOL", "ST_CREW_VO", "ST_EFB_VOL", "ST_CALLOUT_VOL", "ST_VOICE_LANG", "ST_EFB_LANG", "ST_FAIL_LEVEL",
    "ST_DEICE_TYPE", "ST_DEICE_RUN", "ST_DEICE_TIME", "ST_DEICE_HOLD", "ST_DEICE_CAN", "ST_DEICE_WAS",
    "ST_AVIONICS", "ST_SYNC_BARO", "ST_SYNC_LIGHTS", "ST_NOSEWHEEL", "ST_THRO_SPREAD",
    "ST_REAL_0", "ST_REAL_1", "ST_REAL_2", "ST_REAL_3", "ST_REAL_4", "ST_REAL_5", "ST_GND_VEH", "ST_AUTOLADDER", "ST_ANTENNA", "ST_YOKES",
    "ST_P2D_L", "ST_P2D_S1", "ST_P2D_S2", "ST_P2D_TURN", "ST_P2D_MODE", "ST_STAB_IND", "ST_TAWS_WARN", "ST_CHK", "ST_GROZA"];
  function readAll() { for (const n of ST) S[n] = B.get("T154M_" + n); }

  const ZONES = [["I", 18], ["II", 44], ["IV", 48], ["V", 42], ["VI", 14]];
  const CARGO = [
    ["Hold 1", "ST_CARGO_1", C.CARGO, 0, 12900, 100, true], ["Hold 2", "ST_CARGO_2", C.CARGO, 1, 10400, 100, true],
    ["Galley", "ST_KITCHEN", C.KITCHEN, 0, 2000, 10, true], ["Cabin crew", "ST_CABIN", C.CABIN, 0, 8, 1, false]];
  const TANKS = [["Tank 1", 3300], ["Tank 4", 6595], ["Tank 2 L", 9500], ["Tank 2 R", 9500], ["Tank 3 L", 5405], ["Tank 3 R", 5405]];
  const STATES = [
    ["Cold & dark", "Engines and APU stopped, batteries off, gyros spun down, chocks, covers and plugs fitted, doors closed."],
    ["Turnaround", "APU running with its generator and bleed, navigation lights and radios on, chocks, stairs and service at the doors."],
    ["Ready for departure", "Three engines at idle, generators on line, APU off, hydraulics, ABSU, gyros and navigation powered, doors closed."]];
  const DOORS = [["Front entry door", 4], ["Rear entry door", 5], ["Galley service door", 6], ["Cargo hold 1", 2], ["Cargo hold 2", 3],
    ["Cockpit window L", 0], ["Cockpit window R", 1]];
  const GROUND = [
    ["Ground power (GPU)", "external power unit at the nose", "ST_GPU", C.GPU, 0], ["Wheel chocks", "", "ST_CHOCKS", C.CHOCKS, 0],
    ["Front airstair", "door 1", "ST_STAIRS_1", C.STAIRS, 1], ["Rear airstair", "door 2", "ST_STAIRS_2", C.STAIRS, 2],
    ["Fuel truck", "", "ST_SVC_0", C.SERVICE, 0], ["Catering", "", "ST_SVC_1", C.SERVICE, 1],
    ["Pitot / sensor covers", "", "ST_SVC_2", C.SERVICE, 2], ["Engine covers", "", "ST_SVC_3", C.SERVICE, 3]];
  const EFBOPTS = [["Laptop on its mount", "shown in the cockpit", "ST_EFB_SHOWN", C.EFB_SHOWN, 0]];
  const CKOPTS = [["Show yokes", "hide them to reach the HSI knobs and lower panel", "ST_YOKES", C.YOKES, 0],
    ["Cabin main lights", "", "ST_CABIN_LIGHT_0", C.CABIN_LIGHT, 0], ["Cabin side lights", "", "ST_CABIN_LIGHT_1", C.CABIN_LIGHT, 1],
    ["Cabin standby lights", "", "ST_CABIN_LIGHT_2", C.CABIN_LIGHT, 2]];
  const SNDOPTS = [["Crew callouts and checklists", "voice of the crew", "ST_CREW_VO", C.CREW_VO, 0]];
  const REALOPTS = [["Variometer with delay", "the vertical speed indicators lag like the real ones", "ST_REAL_1", C.REALISM, 1],
    ["Realistic altimeters", "altimeter errors and lag; off: all altimeters show the same altitude (scatter: tablet Settings)", "ST_REAL_3", C.REALISM, 3],
    ["Realistic airflow regulator", "air conditioning flow regulator", "ST_REAL_5", C.REALISM, 5]];
  const GNDOPTS = [["Self-propelled stairs", "offered at the front door", "ST_AUTOLADDER", C.AUTOLADDER, 0],
    ["Antenna", "additional antenna on the fuselage", "ST_ANTENNA", C.ANTENNA, 0]];
  const FLUID = ["I", "II", "III", "IV", "I+IV"];
  const VOLS = [["Aircraft sounds", "ST_ACFT_VOL", C.ACFT_VOL, 1], ["EFB sounds", "ST_EFB_VOL", C.EFB_VOL, 1], ["Crew callouts", "ST_CALLOUT_VOL", C.CALLOUT_VOL, 2]];

  const R = { zones: [], cargo: [], tanks: [], toggles: [], vols: [], states: [] };
  function stepper(parent, label, sub, max, step, getV, send, fmtV) {
    const row = el("div", "stp");
    row.appendChild(el("div", "nm", "<b>" + label + "</b>" + (sub || "")));
    const tr = el("div", "track", "<i></i><em></em>");
    const ctl = el("div", "ctl");
    const m = el("button", null, "-"), v = el("span", "v"), p = el("button", null, "+");
    ctl.appendChild(m); ctl.appendChild(v); ctl.appendChild(p);
    row.appendChild(tr); row.appendChild(ctl); parent.appendChild(row);
    const o = { local: null, upd() { const val = o.local != null ? o.local : getV(); const f = Math.max(0, Math.min(1, val / max));
      tr.children[0].style.width = (f * 100) + "%"; tr.children[1].style.left = (f * 100) + "%"; setText(v, fmtV(val)); } };
    const snap = (x) => Math.round(x / step) * step;
    m.onclick = () => send(Math.max(0, snap(getV() - step)));
    p.onclick = () => send(Math.min(max, snap(getV() + step)));
    trackDrag(tr, (f) => { o.local = snap(f * max); o.upd(); }, (f) => { send(snap(f * max)); setTimeout(() => { o.local = null; }, 400); });
    return o;
  }
  function toggles(parent, list) {
    for (const it of list) {
      const row = el("div", "tg", '<div class="l"><b>' + it[0] + "</b>" + (it[1] ? "<span>" + it[1] + "</span>" : "") + '</div><div class="sw-t"></div>');
      row.onclick = () => B.cmd(it[3], S[it[2]] ? 0 : 1, it[4]);
      parent.appendChild(row);
      R.toggles.push([row, it[2]]);
    }
  }
  function build() {
    if (window.T154M_CHK) window.T154M_CHK.build($("chk_root"), { cmd: (c, a, b) => B.cmd(c, a, b), get S() { return S; }, prefs: P, save: savePrefs });
    for (let i = 0; i < 5; i++) {
      const z = ZONES[i];
      R.zones.push(stepper($("zones"), "Cabin " + z[0], '<small class="hint">' + z[1] + " seats</small>", z[1], 1,
        () => S["ST_PAX_" + (i + 1)], (v) => B.cmd(C.PAX, v, i), (v) => v + "<small>pax</small>".replace(/<[^>]+>/g, " ")));
    }
    for (const c of CARGO) {
      R.cargo.push(stepper($("cargo"), c[0], "", c[4], c[5], () => S[c[1]], (v) => B.cmd(c[2], v, c[3]),
        (v) => c[6] ? fmtn(Math.round(W(v))) + " " + wu() : String(v)));
    }
    for (let i = 0; i < 6; i++) {
      const t = TANKS[i];
      const row = el("div", "tr", "<span>" + t[0] + "</span><span></span><span>" + "</span><span></span><span></span>");
      const pl = row.children[1], mx = row.children[2], now = row.children[3], bt = row.children[4];
      now.innerHTML = '<div></div><div class="lvl"><i></i></div>';
      const m = el("button", "mini", "-"), p = el("button", "mini", "+");
      m.onclick = () => B.cmd(C.TANK, Math.max(0, S["ST_TANK_" + (i + 1)] - 500), i);
      p.onclick = () => B.cmd(C.TANK, Math.min(t[1], S["ST_TANK_" + (i + 1)] + 500), i);
      bt.appendChild(m); bt.appendChild(p);
      $("tanks").appendChild(row);
      R.tanks.push({ pl, mx, now, max: t[1] });
    }
    for (let k = 0; k < 3; k++) {
      const c = el("div", "state", "<h4>" + STATES[k][0] + "</h4><p>" + STATES[k][1] + "</p>");
      const b = el("button", "btn primary", "Apply");
      let armed = 0;
      b.onclick = () => {
        if (Date.now() - armed < 4000) { armed = 0; B.cmd(C.STARTUP, k, 0, STATES[k][0] + ": applying..."); }
        else { armed = Date.now(); }
        renderStates();
      };
      c.appendChild(b); $("states").appendChild(c);
      R.states.push({ c, b, armed: () => Date.now() - armed < 4000 });
    }
    toggles($("doors"), DOORS.map((d) => [d[0], "", "ST_DOOR_" + d[1], C.DOOR, d[1]]));
    toggles($("ground"), GROUND);
    toggles($("efbopts"), EFBOPTS);
    toggles($("ckopts"), CKOPTS);
    toggles($("sndopts"), SNDOPTS);
    toggles($("realopts"), REALOPTS);
    toggles($("gndopts"), GNDOPTS);
    for (const v of VOLS) {
      const row = el("div", "vol", "<label>" + v[0] + '</label><div class="track"><i></i><em></em></div><b></b>');
      $("vols").appendChild(row);
      const o = { row, key: v[1], max: v[3], local: null };
      trackDrag(row.children[1], (f) => { o.local = Math.round(f * v[3] * 20) / 20; renderVols(); },
        (f) => { B.cmd(v[2], Math.round(f * v[3] * 20) / 20); setTimeout(() => { o.local = null; }, 400); });
      R.vols.push(o);
    }
    if (window.T154M_P2D) window.T154M_P2D.build(B, C);
    ACCENTS.forEach((c, k) => { const b = el("button"); b.style.background = c; b.onclick = () => { P.accent = k; savePrefs(); applyAccent(); }; $("accents").appendChild(b); });

    try { if (typeof RegisterToolBarListener === "function" && !window.__t154tb) window.__t154tb = RegisterToolBarListener(); } catch (e) { }
    $("t_close").onclick = () => {
      const ui = document.querySelector("ingame-ui"), id = ui ? ui.getAttribute("panel-id") : "";
      try { if (ui && typeof ui.closePanel === "function") { ui.closePanel(); return; } } catch (e) { }
      try {
        if (typeof RegisterToolBarListener === "function") {
          if (!window.__t154tb) window.__t154tb = RegisterToolBarListener();
          window.__t154tb.setButtonChildActive(id, false);
        }
      } catch (e) { }
    };
    $("hdr_tog").onclick = () => { P.hdr = P.hdr ? 0 : 1; savePrefs(); applyHdr(); render(); };
    segPick("tabs", "data-tab", (t) => { P.tab = t; savePrefs(); showTab(); render(); });
    segPick("presets", "data-preset", (k) => B.cmd(C.PRESET, +k, 0, ["Empty", "25 %", "50 %", "75 %", "100 %"][k] + " load planned"));
    segPick("fuel_quick", "data-f", (f) => { $("fuel_in").value = Math.round(W(+f)); B.cmd(C.FUEL, +f, 0, "Fuel planned: " + fw(+f)); });
    $("fuel_set").onclick = () => { const v = KG(+$("fuel_in").value); if (v > 0) B.cmd(C.FUEL, v, 0, "Fuel planned: " + fw(v)); };
    $("load_now").onclick = () => B.cmd(C.LOAD_NOW, 0, 0, "Loaded");
    $("load_slow").onclick = () => B.cmd(C.LOAD_SLOW, 0, 0, "Boarding started");
    $("job_cancel").onclick = () => B.cmd(C.STARTUP_CANCEL);
    segPick("gpresets", "data-gp", (k) => B.cmd(C.GND_PRESET, +k, 0, ["Arrival", "Full turnaround", "Ready for pushback", "Overnight"][k]));
    $("fltno_set").onclick = () => { const s = $("fltno").value.toUpperCase().replace(/[^A-Z0-9]/g, "").slice(0, 4); $("fltno").value = s; B.cmd(C.FLTNO, packFlt(s), 0, "Flight number " + (s || "cleared")); };
    $("fltno").addEventListener("keydown", (e) => { if (e.keyCode === 13) $("fltno_set").onclick(); });
    const sendText = (s, flag, done) => {
      const code = (ch) => { const c = ch.charCodeAt(0); return c >= 48 && c <= 57 ? 1 + c - 48 : c >= 65 && c <= 90 ? 11 + c - 65 : c >= 97 && c <= 122 ? 37 + c - 97 : 63; };
      const n = Math.max(1, Math.ceil(s.length / 4));
      for (let i = 0; i < n; i++) {
        let v = 0; const part = s.slice(i * 4, i * 4 + 4);
        for (let k = 0; k < 4; k++) v = v * 64 + (k < part.length ? code(part[k]) : 0);
        B.cmd(C.CLIP, v, i | (i === n - 1 ? 16 : 0) | flag, i === n - 1 ? done : null);
      }
    };
    $("hoppie_set").onclick = () => {
      const s = $("hoppie").value.trim().replace(/[^A-Za-z0-9_]/g, ""); $("hoppie").value = s;
      if (s.length > 39) { toast("Logon code too long (max 39 characters)"); return; }
      if (s && s.length < 4) { toast("Logon code too short"); return; }
      sendText(s, 32, s ? "Hoppie logon code set (" + s.length + " chars)" : "Hoppie logon code cleared");
    };
    $("hoppie").addEventListener("keydown", (e) => { if (e.keyCode === 13) $("hoppie_set").onclick(); });
    for (const id of ["fuel_in", "fltno", "hoppie"]) {
      const el = $(id);
      if (!el) continue;
      el.addEventListener("focus", () => { try { Coherent.trigger("FOCUS_INPUT_FIELD", id, "", "", "", false); } catch (e) { } });
      el.addEventListener("blur", () => { try { Coherent.trigger("UNFOCUS_INPUT_FIELD", id); } catch (e) { } });
      el.addEventListener("keydown", (e) => { if (e.keyCode === 13 || e.keyCode === 27) el.blur(); });
    }
    document.addEventListener("mouseleave", () => { const a = document.activeElement; if (a && a.tagName === "INPUT") a.blur(); });
    window.addEventListener("blur", () => { const a = document.activeElement; if (a && a.tagName === "INPUT") a.blur(); });
    segPick("voice", "data-v", (v) => B.cmd(C.VOICE_LANG, +v));
    segPick("units", "data-u", (u) => { P.units = u; savePrefs(); render(); });
    segPick("sdef", "data-d", (d) => B.cmd(C.STARTUP_DEFAULT, +d));
    segPick("efblang", "data-l", (l) => B.cmd(C.EFB_LANG, +l));
    segPick("fails", "data-f", (f) => B.cmd(C.FAIL_LEVEL, +f));
    $("savecfg").onclick = () => B.cmd(C.SAVE_CFG, 0, 0, "Saved for this livery");
    segPick("di_type", "data-t", (t) => B.cmd(C.DEICE_TYPE, +t, 0, "De-icing fluid: type " + FLUID[+t]));
    $("di_start").onclick = () => { if (S.ST_DEICE_CAN > 0 && !(S.ST_DEICE_RUN > 0)) B.cmd(C.DEICE_START, 0, 0, "De-icing started"); else toast("De-icing: aircraft stopped on stand, chocks removed"); };
    segPick("tawswarn", "data-tw", (v) => B.cmd(C.TAWS_WARN, +v, 0, +v ? "SRPBZ warnings: on" : "SRPBZ warnings: off"));
    segPick("avionics", "data-av", (v) => B.cmd(C.AVIONICS, +v, 0, +v === 0 ? "Avionics: KLN 90B + GROZA" : "Avionics: FMS + KAV-485"));
    segPick("sync_baro", "data-s", (v) => B.cmd(C.SYNC_BARO, +v));
    segPick("sync_lights", "data-s", (v) => B.cmd(C.SYNC_LIGHTS, +v));
    segPick("nosewheel", "data-n", (v) => B.cmd(C.NOSEWHEEL, +v));
    $("spr_m").onclick = () => B.cmd(C.THRO_SPREAD, Math.max(0, Math.round(S.ST_THRO_SPREAD * 10 - 1) / 10));
    $("spr_p").onclick = () => B.cmd(C.THRO_SPREAD, Math.min(1, Math.round(S.ST_THRO_SPREAD * 10 + 1) / 10));
    segPick("gveh", "data-g", (v) => B.cmd(C.GND_VEH, +v));
  }
  function packFlt(s) { let v = 0; for (let k = 0; k < 4; k++) { const c = s.charCodeAt(k) || 0; const d = c >= 48 && c <= 57 ? 1 + c - 48 : c >= 65 && c <= 90 ? 11 + c - 65 : 0; v = v * 37 + d; } return v; }
  function unpackFlt(v) { let s = ""; const d = []; for (let k = 0; k < 4; k++) { d.unshift(v % 37); v = Math.floor(v / 37); } for (const x of d) if (x > 0) s += x <= 10 ? String(x - 1) : String.fromCharCode(65 + x - 11); return s; }

  function applyHdr() {
    const a = $("app"); a.classList.toggle("hdr-off", !P.hdr);
    const t = $("hdr_tog"); if (t) t.title = P.hdr ? "Hide the menu header" : "Show the menu header";
  }
  const isP2D = () => String(P.tab).startsWith("p2d");
  function showTab() {
    const p2 = isP2D();
    $("app").classList.toggle("tab-p2d", p2);
    if (!p2 && window.T154M_P2D && window.T154M_P2D.hidden) window.T154M_P2D.hidden();
    if (p2 && window.T154M_P2D && window.T154M_P2D.select) window.T154M_P2D.select(String(P.tab).slice(4));
    for (const b of $("tabs").querySelectorAll("button")) setOn(b, b.getAttribute("data-tab") === P.tab);
    for (const p of document.querySelectorAll(".page")) setOn(p, p.id === "p_" + (p2 ? "p2d" : P.tab));
  }
  function applyAccent() {
    const c = ACCENTS[P.accent] || ACCENTS[0];
    const r = parseInt(c.slice(1, 3), 16), g = parseInt(c.slice(3, 5), 16), b = parseInt(c.slice(5, 7), 16);
    const st = $("app").style;
    st.setProperty("--acc", c);
    st.setProperty("--acc-dk", "rgb(" + Math.round(r * 0.8) + "," + Math.round(g * 0.8) + "," + Math.round(b * 0.8) + ")");
    st.setProperty("--acc-a", "rgba(" + r + "," + g + "," + b + ",0.16)");
    [...$("accents").children].forEach((e, k) => setOn(e, k === P.accent));
  }
  const STAB = ["FWD", "CTR", "AFT"];
  function stabBadge(id, k) { const e = $(id); setText(e, STAB[k] || "-"); e.className = "badge " + (["fwd", "ctr", "aft"][k] || ""); }
  const cgPos = (cg) => Math.max(0, Math.min(100, (cg - 15) / 25 * 100)) + "%";
  function renderStates() {
    const busy = S.ST_STARTUP_BUSY > 0, can = S.ST_CAN_APPLY > 0;
    R.states.forEach((o, k) => {
      setOn(o.c, false); o.c.classList.toggle("def", S.ST_STARTUP_DEFAULT === k);
      const arm = o.armed();
      setText(o.b, arm ? "Tap again to confirm" : "Apply");
      o.b.classList.toggle("armed", arm); o.b.classList.toggle("primary", !arm); o.b.classList.toggle("dis", busy || !can);
    });
  }
  function renderVols() {
    for (const o of R.vols) {
      const v = o.local != null ? o.local : S[o.key];
      const f = Math.max(0, Math.min(1, v / o.max));
      o.row.children[1].children[0].style.width = (f * 100) + "%";
      o.row.children[1].children[1].style.left = (f * 100) + "%";
      setText(o.row.children[2], Math.round(v * 100) + " %");
    }
  }
  function render() {
    const on = S.MENU_READY === 1;
    $("offline").classList.toggle("hidden", on);
    const cn = $("conn"); setText(cn, on ? "connected" : "aircraft module not running"); cn.className = "t-sub" + (on ? " ok" : "");
    for (const e of document.querySelectorAll("[data-unit]")) setText(e, wu());
    if (on) {
      const kln = S.ST_AVIONICS === 0, tb = $("tabs").querySelector('[data-tab="p2d:uns"],[data-tab="p2d:kln"]');
      if (tb && (tb.getAttribute("data-tab") === "p2d:kln") !== kln) {
        tb.setAttribute("data-tab", kln ? "p2d:kln" : "p2d:uns");
        tb.title = kln ? "KLN 90B GPS (falcon71 KLN 90B package)" : "FMS control display unit (FMS 1 / FMS 2)";
        setText(tb.querySelector("span"), kln ? "KLN 90B" : "FMS");
        if (P.tab === (kln ? "p2d:uns" : "p2d:kln")) { P.tab = kln ? "p2d:kln" : "p2d:uns"; showTab(); }
        else setOn(tb, tb.getAttribute("data-tab") === P.tab);
      }
    }
    if (window.T154M_CHK && P.tab === "chk") window.T154M_CHK.render(S);
    setText("k_zfw", fmtn(Math.round(W(S.ST_ZFW) / 100) / 10, 1) + " t".replace("t", P.units === "lb" ? "klb" : "t"));
    setText("k_tow", fmtn(Math.round(W(S.ST_TOW) / 100) / 10, 1) + (P.units === "lb" ? " klb" : " t"));
    setText("k_cg", fmtn(S.ST_CG_TO, 1) + " %");
    stabBadge("k_stab", S.ST_STAB_TO);
    let pax = 0; for (let i = 1; i <= 5; i++) pax += S["ST_PAX_" + i];
    setText("pax_total", pax + " / 166 pax");
    setText("cargo_total", fw(S.ST_CARGO_1 + S.ST_CARGO_2));
    R.zones.forEach((o) => o.upd()); R.cargo.forEach((o) => o.upd());
    setText("fuel_plan", fw(S.ST_FUEL_PLAN));
    if (document.activeElement !== $("fuel_in")) $("fuel_in").value = Math.round(W(S.ST_FUEL_PLAN));
    R.tanks.forEach((t, i) => {
      setText(t.pl, fmtn(Math.round(W(S["ST_TANK_" + (i + 1)])))); setText(t.mx, fmtn(Math.round(W(t.max))));
      const live = S["LIVE_TANK_" + (i + 1)];
      setText(t.now.children[0], fmtn(Math.round(W(live))));
      t.now.children[1].children[0].style.width = Math.max(0, Math.min(100, live / t.max * 100)) + "%";
    });
    setText("w_zfw", fw(S.ST_ZFW)); setText("w_tow", fw(S.ST_TOW));
    $("w_zfw").style.color = S.ST_ZFW > 74000 ? "var(--bad)" : ""; $("w_tow").style.color = S.ST_TOW > 100000 ? "var(--bad)" : "";
    setText("cg_zfw", fmtn(S.ST_CG_ZFW, 2)); setText("cg_to", fmtn(S.ST_CG_TO, 2));
    setText("cg_crld", fmtn(S.ST_CG_CR, 1) + " / " + fmtn(S.ST_CG_LD, 1));
    $("cg_zfw_m").style.left = cgPos(S.ST_CG_ZFW); $("cg_to_m").style.left = cgPos(S.ST_CG_TO);
    stabBadge("stab_to", S.ST_STAB_TO);
    $("boarding").classList.toggle("hidden", !(S.ST_BOARDING > 0));
    $("pb_pax").style.width = Math.min(100, S.ST_PAX_PROG) + "%"; $("pb_cargo").style.width = Math.min(100, S.ST_CARGO_PROG) + "%";
    $("pb_fuel").style.width = Math.min(100, S.ST_FUEL_PROG) + "%";
    setText("l_w", fw(S.LIVE_ZFW) + " / " + fw(S.LIVE_TOW)); setText("l_fuel", fw(S.LIVE_FUEL));
    setText("l_pc", S.LIVE_PAX + " pax / " + fw(S.LIVE_CARGO)); setText("l_cg", fmtn(S.LIVE_CG, 1));
    renderStates();
    const busy = S.ST_STARTUP_BUSY > 0;
    $("job").classList.toggle("hidden", !busy);
    if (busy) { setText("job_txt", (STATES[S.ST_STARTUP_KIND] || ["..."])[0] + " - " + Math.round(S.ST_STARTUP_PROG * 100) + " %"); $("job_bar").style.width = (S.ST_STARTUP_PROG * 100) + "%"; }
    const pk = $("parked"); setText(pk, S.ST_PARKED ? "parked" : "not parked: states need the aircraft stopped on the ground"); pk.className = "pill " + (S.ST_PARKED ? "ok" : "warn");
    setText("s_eng", S.ST_ENG_RUN + " of 3 running"); setText("s_apu", S.ST_APU ? "running" : "off"); setText("s_bat", S.ST_BATT ? "on" : "off");
    setText("s_def", S.ST_STARTUP_DEFAULT < 0 ? "no change" : STATES[S.ST_STARTUP_DEFAULT][0]);
    for (const t of R.toggles) setOn(t[0], S[t[1]] > 0);
    for (const e of $("looks").querySelectorAll(".lk")) setOn(e, +e.getAttribute("data-look") === S.ST_LOOK);
    setText("look_now", S.ST_LOOK === 1 ? "PL beige livery" : "standard livery");
    if (document.activeElement !== $("fltno")) { const f = unpackFlt(S.ST_FLTNO); if ($("fltno").value !== f) $("fltno").value = f; }
    renderVols();
    segShow("voice", "data-v", S.ST_VOICE_LANG);
    segShow("units", "data-u", P.units);
    segShow("sdef", "data-d", S.ST_STARTUP_DEFAULT);
    segShow("efblang", "data-l", S.ST_EFB_LANG);
    segShow("fails", "data-f", S.ST_FAIL_LEVEL);
    const run = S.ST_DEICE_RUN > 0, can = S.ST_DEICE_CAN > 0;
    segShow("di_type", "data-t", S.ST_DEICE_TYPE);
    for (const b of $("di_type").querySelectorAll("button")) b.classList.toggle("dis", run);
    const ds = $("di_state"); setText(ds, run ? "in progress" : S.ST_DEICE_WAS > 0 ? "treated" : "not treated"); ds.className = "pill " + (run ? "warn" : S.ST_DEICE_WAS > 0 ? "ok" : "");
    setText("di_time", run ? fmtn(S.ST_DEICE_TIME, 1) + " min" : "-");
    setText("di_hold", S.ST_DEICE_WAS > 0 ? fmtn(S.ST_DEICE_HOLD) + " min" : "-");
    setText("di_was", S.ST_DEICE_WAS > 0 ? "type " + (FLUID[S.ST_DEICE_WAS - 1] || "?") : "-");
    setText("di_can", can ? "can come" : "not possible");
    $("di_warn").classList.toggle("hidden", can);
    setText("di_start", run ? "De-icing in progress..." : "Start de-icing"); $("di_start").classList.toggle("dis", run || !can);
    segShow("avionics", "data-av", S.ST_AVIONICS === 0 ? 0 : 4);
    {
      const kln = S.ST_AVIONICS === 0, g = S.ST_GROZA || 0, st = Math.floor(g / 10000), sec = Math.max(0, g % 10000);
      const mmss = Math.floor(sec / 60) + ":" + String(sec % 60).padStart(2, "0");
      $("groza_warm").classList.toggle("hidden", !kln);
      const T = ["Off (warm-up " + mmss + ")", "No power", "Warming up: " + mmss + " left", "Waiting for READY mode (" + mmss + ")", "Ready"];
      setText("groza_warm_v", T[st] || "-");
      $("groza_warm_v").className = st === 4 ? "ok" : st === 2 ? "run" : "";
      setText("groza_warm_h", kln ? "GROZA warms up in about 2-2.5 min with its power ON and the mode knob at READY (G); not in the weather modes. The avionics choice is saved for the next flight too." : "The choice is saved and used on the next flight too.");
    }
    segShow("tawswarn", "data-tw", S.ST_TAWS_WARN ? 1 : 0);
    segShow("sync_baro", "data-s", S.ST_SYNC_BARO); segShow("sync_lights", "data-s", S.ST_SYNC_LIGHTS);
    segShow("nosewheel", "data-n", S.ST_NOSEWHEEL); setText("spr_v", fmtn(S.ST_THRO_SPREAD, 1));
    segShow("gveh", "data-g", S.ST_GND_VEH);
    if (isP2D() && window.T154M_P2D) window.T154M_P2D.render(S);
  }
  let lastSz = "";
  function layout() {
    const a = $("app"); if (!a) return;
    const w = a.clientWidth, h = a.clientHeight, k = (w < 560 ? "n" : "") + (w < 400 ? "t" : "") + (h < 520 ? "s" : "");
    if (k === lastSz) return;
    lastSz = k;
    a.classList.toggle("w-narrow", w < 560); a.classList.toggle("w-tiny", w < 400); a.classList.toggle("h-short", h < 520);
  }
  function refresh() { readAll(); layout(); render(); }

  let started = false;
  function start() {
    if (started) return;
    started = true;
    loadPrefs(); { let sv = (window.T154M_P2D && window.T154M_P2D.saved && window.T154M_P2D.saved()) || "absu"; if (sv === "mfd" || sv === "unsmfd") sv = "absu"; P.tab = "p2d:" + sv; }
    build(); applyAccent(); applyHdr(); showTab(); refresh();
    setInterval(refresh, 200);
    setInterval(() => B.pump(), 50);
  }
  const Base = window.TemplateElement || window.UIElement || HTMLElement;
  class T154MPanel extends Base {
    constructor() { super(...arguments); }
    connectedCallback() { if (super.connectedCallback) { try { super.connectedCallback(); } catch (e) { } } setTimeout(start, 0); }
  }
  if (!window.customElements.get("ingamepanel-t154m")) window.customElements.define("ingamepanel-t154m", T154MPanel);
  if (typeof checkAutoload === "function") { try { checkAutoload(); } catch (e) { } }

  if (typeof SimVar === "undefined") {
    document.addEventListener("DOMContentLoaded", () => document.body.classList.add("desk"));
    if (document.body) document.body.classList.add("desk");
    const s = document.createElement("script"); s.src = "./dev_stub.js"; s.onload = () => document.readyState !== "loading" ? start() : document.addEventListener("DOMContentLoaded", start);
    document.head.appendChild(s);
  } else document.addEventListener("DOMContentLoaded", start);
  window.T154M_MENU = { B, S, C, packFlt, unpackFlt };
})();
