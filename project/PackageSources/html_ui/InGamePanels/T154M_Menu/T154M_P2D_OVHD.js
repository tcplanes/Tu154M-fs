"use strict";
(function () {
  const PW = 1458, PH = 1013, SX0 = 1458, SHW = 590, SHH = 544;
  const CMD_SET = 91, CMD_STEP = 92, NPUB = 102;
  const T = [
    ["auasp_on", 0, 1], ["agr_on", 0, 1], ["kln_on", 0, 1], ["rv5_1_on", 0, 1], ["rv5_2_on", 0, 1], ["vhf_1_on", 0, 1],
    ["vhf_2_on", 0, 1], ["vbe_2_on", 0, 1],
    ["var_left", 0, 1], ["uvid_on", 0, 1], ["eup_on", 0, 1], ["bkk_on", 0, 1], ["sau_stu_on", 0, 1], ["pkp_left_on", 0, 1],
    ["pkp_right_on", 0, 1], ["mgv_contr", 0, 1], ["tks_on_1", 0, 1], ["tks_on_2", 0, 1], ["tks_heat", 0, 1], ["tks_corr_1", 0, 1],
    ["tks_corr_2", 0, 1], ["curs_pnp_mode_1", 0, 1], ["curs_pnp_mode_2", 0, 1], ["svs_on", 0, 1], ["svs_heat", 0, 1],
    ["var_right", 0, 1], ["tcas_on", 0, 1], ["emerg_light_on", 0, 1], ["vbe_1_on", 0, 1], ["curs_np_on_1", 0, 1],
    ["curs_np_on_2", 0, 1], ["tra_67_on", 0, 1], ["rsbn_on", 0, 1], ["rsbn_recon", 0, 1], ["stabil_ga_main", 0, 1],
    ["stabil_ga_reserv", 0, 1], ["micron_1_on", 0, 1], ["micron_2_on", 0, 1], ["spu_on", 0, 1], ["sgs_on", 0, 1],
    ["sd75_1_on", 0, 1], ["sd75_2_on", 0, 1], ["mars_on", 0, 1], ["diss_on", 0, 1], ["diss_mode", 0, 1], ["vent_1", 0, 1],
    ["vent_2", 0, 1], ["sign_belts", 0, 1], ["sign_nosmoke", 0, 1], ["sign_exit", 0, 1], ["arm406", 0, 1],
    ["ushdb_mode_1", 0, 1], ["ushdb_mode_2", 0, 1], ["egpws_alarm_1", 0, 1], ["egpws_alarm_2", 0, 1], ["egpws_relief", 0, 1],
    ["egpws_mode", 0, 1],
    ["bkk_contr_cap", 0, 1], ["bkk_on_cap", 0, 1], ["sau_stu_cap", 0, 1], ["pkp_left_cap", 0, 1], ["pkp_right_cap", 0, 1],
    ["mgv_contr_cap", 0, 1], ["emerg_light_cap", 0, 1], ["egpws_alarm_1_cap", 0, 1], ["egpws_alarm_2_cap", 0, 1],
    ["transponder_emerg_cap", 0, 1],
    ["nav_1_mile_km", 0, 1], ["nav_2_mile_km", 0, 1], ["ark_1_channel", 0, 1], ["ark_2_channel", 0, 1], ["tks_mode_left", 0, 1],
    ["tks_mode_right", 0, 1],
    ["nvu_calc_set", -1, 1], ["window_heat_1", -1, 1], ["window_heat_2", -1, 1], ["window_heat_3", -1, 1],
    ["pitot_heat_1", -1, 1], ["pitot_heat_2", -1, 1], ["pitot_heat_3", -1, 1],
    ["auasp_contr", -1, 1], ["bkk_contr", -1, 1], ["tks_course_set", -1, 1],
    ["tks_mode", 0, 2], ["ark_1_mode", 0, 3], ["ark_2_mode", 0, 3], ["transponder_mode", 0, 6], ["rsbn_ch_ten", 0, 4],
    ["rsbn_ch_one", 0, 9],
    ["ark_1_hundr_left", 1, 17], ["ark_1_tens_left", 1, 10], ["ark_1_ones_left", 0, 9],
    ["ark_1_hundr_right", 1, 17], ["ark_1_tens_right", 1, 10], ["ark_1_ones_right", 0, 9],
    ["ark_2_hundr_left", 1, 17], ["ark_2_tens_left", 1, 10], ["ark_2_ones_left", 0, 9],
    ["ark_2_hundr_right", 1, 17], ["ark_2_tens_right", 1, 10], ["ark_2_ones_right", 0, 9],
    ["tks_lat_set", -90, 90],
    ["tks_signal_off", 0, 1], ["svs_contr", 0, 1], ["egpws_control", 0, 1], ["egpws_contr_gs", 0, 1], ["rsbn_control_strobe", 0, 1],
    ["rsbn_control_azimuth", 0, 1], ["rsbn_control_distance", 0, 1], ["nav_1_but_1", 0, 1], ["nav_1_but_2", 0, 1],
    ["nav_1_but_3", 0, 1], ["nav_2_but_1", 0, 1], ["nav_2_but_2", 0, 1], ["nav_2_but_3", 0, 1], ["ark_1_ramka", 0, 1],
    ["ark_2_ramka", 0, 1], ["tks_corrr_button", 0, 1], ["transponder_but_1", 0, 1], ["transponder_but_2", 0, 1],
    ["transponder_but_3", 0, 1], ["transponder_but_4", 0, 1], ["transponder_sign", 0, 1], ["transponder_control", 0, 1],
    ["transponder_emerg", 0, 1],
    ["nav_1_left", -1e9, 1e9], ["nav_1_right", -1e9, 1e9], ["nav_2_left", -1e9, 1e9], ["nav_2_right", -1e9, 1e9],
    ["vhf_1_left", -1e9, 1e9], ["vhf_1_right", -1e9, 1e9], ["vhf_2_left", -1e9, 1e9], ["vhf_2_right", -1e9, 1e9],
  ];
  const I = {};
  T.forEach((t, k) => { I[t[0]] = k; });
  const PK = [];
  let NW = 0;
  (function () {
    let w = 0, sh = 0;
    for (let k = 0; k < NPUB; k++) {
      let bits = 0;
      while (Math.pow(2, bits) <= T[k][2] - T[k][1]) bits++;
      if (sh + bits > 52) { w++; sh = 0; }
      PK.push([w, Math.pow(2, sh), Math.pow(2, bits)]);
      sh += bits;
    }
    NW = w + 1;
  })();
  const LAMP = { BKK: 0, HEAT1: 1, HEAT2: 2, HEAT3: 3, TKS_MAIN: 4, TKS_CONTR: 5, SO72: 6 };

  const R = {
    SW_DN: [1831, 15, 39, 100], SW_UP: [1871, 12, 39, 100], SW_CTR: [1916, 42, 36, 36],
    SW_L: [1624, 288, 100, 36], SW_R: [1624, 328, 100, 36], BIG_DN: [1956, 13, 39, 102], BIG_UP: [2000, 12, 39, 102],
    RED_UP: [1466, 134, 56, 42], BLUE_UP: [1524, 236, 56, 42], BLACK_UP: [1466, 285, 56, 42],
    CAP_EMERG: [1467, 182, 56, 95], CAP_MGV: [1523, 134, 56, 95], CAP_PKPR: [1578, 134, 56, 95], CAP_PKPL: [1634, 134, 56, 95],
    CAP_SAU: [1692, 134, 56, 95], CAP_BKK: [1750, 134, 56, 95], CAP_BKKT: [1805, 134, 56, 95], CAP_TAWS1: [1467, 334, 56, 95],
    CAP_TAWS2: [1525, 334, 56, 95],
    ROT_BIG: [1788, 19, 27, 80], ROT_SMALL: [1740, 19, 38, 80],
    ARK_BIG: [1473, 5, 108, 108], ARK_MID: [1594, 23, 72, 72], ARK_SMALL: [1676, 34, 50, 50],
    SCALE: [1889, 155, 159, 159], TKS_HND: [1866, 319, 47, 47],
    LAMP_S: [1825, 299, 19, 19], LAMP_TKS1: [1935, 329, 32, 32], LAMP_TKS2: [1982, 329, 32, 32],
    XCAP_OPEN: [1469, 449, 46, 32], XCAP_CLOSED: [1469, 487, 46, 49],
  };

  const CSS = ".ovh > div { position: absolute; }" +
    ".ovh .bg { background-image: url(\"./T154M_P2D_OVHD_bk.png\"); background-size: 100% 100%; pointer-events: none; }" +
    ".ovh .bgru { display: none; background-image: url(\"./T154M_P2D_OVHD_bk_ru.png\"); background-size: 100% 100%; pointer-events: none; }" +
    ".ovh.ru .bgru { display: block; }" +
    ".ovh .spr { pointer-events: none; background-image: url(\"./T154M_P2D_OVHD_ess.png\"); background-repeat: no-repeat; }" +
    ".ovh.ru .spr { background-image: url(\"./T154M_P2D_OVHD_ess_ru.png\"); }" +
    ".ovh .txt { pointer-events: none; font-family: Consolas, \"Roboto Mono\", monospace; font-size: 24px; line-height: 24px;" +
    " font-style: italic; white-space: nowrap; letter-spacing: 1px; }" +
    ".ovh .txt.red { color: rgb(255, 77, 51); text-shadow: 0 0 6px rgba(255, 77, 51, 0.7); }" +
    ".ovh .txt.grn { color: rgb(51, 255, 51); text-shadow: 0 0 6px rgba(51, 255, 51, 0.6); }" +
    ".ovh .txt.so { font-style: normal; letter-spacing: 3px; }";

  let ctx = null, root = null;
  const st = { s: [], l: 0, nav1: 0, nav2: 0, com1: 0, com2: 0, xpdr: 0 };
  const upd = [];
  const sw = (k) => st.s[k] || 0;
  const lamp = (b) => Math.floor(st.l / Math.pow(2, b)) % 2 === 1;
  const set = (k, v) => ctx.cmd(CMD_SET, v, k);
  const step = (k, d) => ctx.cmd(CMD_STEP, d, k);

  function div(cls, L, title) {
    const e = document.createElement("div");
    e.className = cls;
    e.style.left = L[0] + "px"; e.style.top = (PH - L[1] - L[3]) + "px";
    e.style.width = L[2] + "px"; e.style.height = L[3] + "px";
    if (title) e.title = title;
    root.appendChild(e);
    return e;
  }
  function spr(L, r) {
    const e = div("spr", L);
    const kx = L[2] / r[2], ky = L[3] / r[3];
    e.style.backgroundSize = (SHW * kx) + "px " + (SHH * ky) + "px";
    e.style.backgroundPosition = (-(r[0] - SX0) * kx) + "px " + (-r[1] * ky) + "px";
    return e;
  }
  function show(e, on) { const v = on ? "" : "none"; if (e.style.display !== v) e.style.display = v; }
  function needle(L, r, ang) {
    const m = Math.max(r[2], r[3]), w = r[2] / m * L[2], h = r[3] / m * L[3];
    const e = spr([L[0] + (L[2] - w) / 2, L[1] + (L[3] - h) / 2, w, h], r);
    let last = null;
    upd.push(() => { const a = ang(); if (a !== last) { last = a; e.style.transform = "rotate(" + a + "deg)"; } });
    return e;
  }
  function click(L, title, fn) {
    const e = div("hs", L, title);
    e.addEventListener("mousedown", (ev) => { e.classList.add("dn"); fn(); ev.preventDefault(); });
    const up = () => e.classList.remove("dn");
    e.addEventListener("mouseup", up); e.addEventListener("mouseleave", up);
    return e;
  }
  function hold(L, k, v, title) {
    const e = div("hs", L, title);
    let down = false;
    const up = () => { if (!down) return; down = false; e.classList.remove("dn"); set(k, 0); };
    e.addEventListener("mousedown", (ev) => { down = true; e.classList.add("dn"); set(k, v); ev.preventDefault(); });
    e.addEventListener("mouseup", up); e.addEventListener("mouseleave", up);
    return e;
  }
  function tog(x, y, name, title, big, opt) {
    const k = I[name], L = big ? [x, y, 40, 100] : [x, y, 25, 65];
    const u = spr(L, big ? R.BIG_UP : R.SW_UP), d = spr(L, big ? R.BIG_DN : R.SW_DN);
    const cap = opt && opt.cap != null ? I[opt.cap] : null, gate = opt && opt.gate != null ? I[opt.gate] : null;
    const h = click(L, title, () => { if (gate == null || sw(gate) === 1) set(k, 1 - sw(k)); });
    upd.push(() => { const vis = cap == null || sw(cap) === 1; show(u, vis && sw(k) === 1); show(d, vis && sw(k) !== 1); show(h, vis); });
  }
  function side(L, name, title) {
    const k = I[name], r = spr(L, R.SW_R), l = spr(L, R.SW_L);
    click(L, title, () => set(k, 1 - sw(k)));
    upd.push(() => { show(r, sw(k) === 1); show(l, sw(k) !== 1); });
  }
  function tri(x, y, name, mode, title, cap) {
    const k = I[name], c = cap != null ? I[cap] : null;
    const u = spr([x, y, 25, 65], R.SW_UP), d = spr([x, y, 25, 65], R.SW_DN), m = spr([x, y + 20, 25, 25], R.SW_CTR);
    const LU = [x, y + 35, 25, 32], LD = [x, y, 25, 32];
    let hu, hd;
    if (mode === "mom") { hu = hold(LU, k, 1, title + " (up, hold)"); hd = hold(LD, k, -1, title + " (down, hold)"); }
    else {
      hu = click(LU, title + " (up)", () => { const a = sw(k) + 1; set(k, a > 1 ? 0 : a); });
      if (mode === "pitot") hd = hold(LD, k, -1, title + " (TEST, hold)");
      else hd = click(LD, title + " (down)", () => { const a = sw(k) - 1; set(k, a < -1 ? 0 : a); });
    }
    upd.push(() => {
      const v = sw(k), vis = c == null || sw(c) === 1;
      show(u, vis && v === 1); show(d, vis && v === -1); show(m, v === 0); show(hu, vis); show(hd, vis);
    });
  }
  function guard(name, LD, rd, LU, ru, title) {
    const k = I[name];
    const c = spr(LD, rd), o = spr(LU, ru);
    const x0 = Math.min(LD[0], LU[0]), y0 = Math.min(LD[1], LU[1]);
    const x1 = Math.max(LD[0] + LD[2], LU[0] + LU[2]), y1 = Math.max(LD[1] + LD[3], LU[1] + LU[3]);
    const hc = click([x0, y0, x1 - x0, y1 - y0], title + " (open the guard)", () => set(k, 1));
    const ho = click(LU, title + " (close the guard)", () => set(k, 0));
    upd.push(() => { const on = sw(k) === 1; show(c, !on); show(hc, !on); show(o, on); show(ho, on); });
  }
  function lampImg(L, r, bit) { const e = spr(L, r); upd.push(() => show(e, lamp(bit))); }
  function text(x, y, cls, fn) {
    const e = document.createElement("div");
    e.className = "txt " + cls;
    e.style.left = x + "px"; e.style.top = (PH - y - 20) + "px";
    root.appendChild(e);
    let last = null;
    upd.push(() => { const s = fn(); if (s !== last) { last = s; e.textContent = s; show(e, s !== ""); } });
  }
  function knob(L, r, name, ang, prev, next, title) {
    const k = I[name];
    needle(L, r, () => ang(sw(k)));
    const hw = L[2] / 2;
    click([L[0], L[1], hw, L[3]], title + ": previous", () => set(k, prev(sw(k))));
    click([L[0] + hw, L[1], hw, L[3]], title + ": next", () => set(k, next(sw(k))));
  }
  const clampF = (lo, hi) => [(v) => Math.max(lo, v - 1), (v) => Math.min(hi, v + 1)];
  const wrapF = (lo, hi) => [(v) => (v - 1 < lo ? hi : v - 1), (v) => (v + 1 > hi ? lo : v + 1)];
  function fmtFreq(v) {
    if (!(v > 0)) return "";
    const khz = Math.round(v * 10), mhz = Math.floor(khz / 1000), r = khz - mhz * 1000;
    return mhz + "." + (r < 10 ? "00" : r < 100 ? "0" : "") + r;
  }

  function ark(n, dx) {
    const a = "ark_" + n + "_";
    for (const [side0, ox] of [["left", 0], ["right", 131]]) {
      const H = a + "hundr_" + side0, TE = a + "tens_" + side0, O = a + "ones_" + side0, x = 313 + dx + ox;
      const lbl = "ARK-15 No " + n + " " + side0 + " channel ";
      const [hp, hn] = wrapF(1, 17), [tp, tn] = clampF(1, 10), [op, on] = wrapF(0, 9);
      click([x, 340, 24, 12], lbl + "hundreds -", () => set(I[H], hp(sw(I[H]))));
      click([x + 24, 340, 24, 12], lbl + "hundreds +", () => set(I[H], hn(sw(I[H]))));
      click([x, 328, 24, 12], lbl + "tens -", () => set(I[TE], tp(sw(I[TE]))));
      click([x + 24, 328, 24, 12], lbl + "tens +", () => set(I[TE], tn(sw(I[TE]))));
      click([x, 316, 24, 12], lbl + "ones -", () => set(I[O], op(sw(I[O]))));
      click([x + 24, 316, 24, 12], lbl + "ones +", () => set(I[O], on(sw(I[O]))));
    }
    side([371 + dx, 392, 53, 20], a + "channel", "ARK-15 No " + n + " channel 1 / 2");
    hold([293 + dx, 402, 30, 30], I[a + "ramka"], 1, "ARK-15 No " + n + " FRAME (hold)");
    const [mp, mn] = clampF(0, 3);
    knob([419 + dx, 412.5, 70, 70], R.ROT_SMALL, a + "mode", (v) => v * 30 - 45, mp, mn, "ARK-15 No " + n + " mode (OFF, COMP, ANT, FRAME)");
  }

  function build() {
    root.innerHTML = "";
    for (const [n, dx] of [[1, 0], [2, 655]]) {
      const a = "ark_" + n + "_";
      for (const [s, ox] of [["left", 0], ["right", 130]]) {
        const H = I[a + "hundr_" + s], TE = I[a + "tens_" + s], O = I[a + "ones_" + s];
        needle([282 + dx + ox, 250, 108, 108], R.ARK_BIG, () => -(sw(H) - 1) * 21.176470588235294);
        needle([300 + dx + (s === "left" ? 0 : 131), 267, 72, 72], R.ARK_MID, () => (sw(TE) - 1) * 20 - 90);
        needle([311 + dx + ox, 278, 50, 50], R.ARK_SMALL, () => sw(O) * 36);
      }
    }
    needle([977, 572, 159, 159], R.SCALE, () => -sw(I.tks_lat_set) * 1.78);
    div("bg", [0, 0, PW, PH]); div("bgru", [0, 0, PW, PH]);

    tog(75, 902, "auasp_on", "AOA IND (AUASP) power", true);
    tog(303, 902, "agr_on", "AHZ AUX (AGR) power", true);
    tog(1350, 902, "kln_on", "GPS power", true);
    tog(623, 808, "rv5_1_on", "RADIO-ALT No 1", true);
    tog(682, 808, "rv5_2_on", "RADIO-ALT No 2", true);
    tog(739, 808, "vhf_1_on", "VHF No 1", true);
    tog(795, 808, "vhf_2_on", "VHF No 2", true);
    tog(1399, 808, "vbe_2_on", "VBE No 2", true);
    tog(30, 917, "var_left", "VSI LEFT");
    tog(189, 917, "uvid_on", "UVID");
    tog(256, 917, "eup_on", "TURN IND (EUP)");
    tog(532, 917, "bkk_on", "BKK power", false, { cap: "bkk_on_cap" });
    tog(597, 917, "sau_stu_on", "AP / FD (SAU-STU)", false, { cap: "sau_stu_cap" });
    tog(663, 917, "pkp_left_on", "FDI LEFT (PKP)", false, { cap: "pkp_left_cap" });
    tog(706, 917, "pkp_right_on", "FDI RIGHT (PKP)", false, { cap: "pkp_right_cap" });
    tog(750, 917, "mgv_contr", "VG REF (MGV control)", false, { cap: "mgv_contr_cap" });
    tog(797, 917, "tks_on_1", "COMPASS SYSTEM power No 1");
    tog(841, 917, "tks_on_2", "COMPASS SYSTEM power No 2");
    tog(901, 917, "tks_heat", "COMPASS SYSTEM gyro heat");
    tog(1039, 917, "tks_corr_1", "Magnetic correction No 1");
    tog(1085, 917, "tks_corr_2", "Magnetic correction No 2");
    tog(1130, 917, "curs_pnp_mode_1", "VOR/ILS HDI LEFT: DG / MAG");
    tog(1173, 917, "curs_pnp_mode_2", "VOR/ILS HDI RIGHT: DG / MAG");
    tog(1266, 917, "svs_on", "IAS SYSTEM (SVS) power");
    tog(1311, 917, "svs_heat", "IAS SYSTEM (SVS) heat");
    tog(1401, 917, "var_right", "VSI RIGHT");
    tog(31, 823, "tcas_on", "TCAS");
    tog(113, 823, "emerg_light_on", "EMERG LIGHTS", false, { cap: "emerg_light_cap" });
    tog(191, 823, "vbe_1_on", "VBE No 1");
    tog(268, 823, "curs_np_on_1", "COURSE MP No 1");
    tog(342, 823, "curs_np_on_2", "COURSE MP No 2");
    tog(404, 823, "tra_67_on", "TRA 67A");
    tog(522, 823, "rsbn_on", "RSBN power");
    tog(567, 823, "rsbn_recon", "RSBN recon");
    tog(941, 823, "stabil_ga_main", "GYRO ROLL STAB main");
    tog(1040, 823, "stabil_ga_reserv", "GYRO ROLL STAB ref");
    tog(1084, 823, "micron_1_on", "HF RADIO No 1");
    tog(1130, 823, "micron_2_on", "HF RADIO No 2");
    tog(1177, 823, "spu_on", "INT (SPU)");
    tog(1221, 823, "sgs_on", "AUDIO (SGS)");
    tog(1266, 823, "sd75_1_on", "DME No 1");
    tog(1310, 823, "sd75_2_on", "DME No 2");
    tog(1359, 823, "mars_on", "V. REC (MARS)");
    tog(27, 587, "diss_on", "DOPPLER power");
    tog(70, 587, "diss_mode", "DOPPLER: SEA / GROUND");
    tog(25, 471, "vent_1", "FAN (captain)");
    tog(1295, 471, "vent_2", "FAN (first officer)");
    tog(71, 471, "sign_belts", "FASTEN SEAT BELTS sign");
    tog(114, 471, "sign_nosmoke", "NO SMOKING sign");
    tog(171, 471, "sign_exit", "EXIT sign");
    tog(1248, 471, "arm406", "ARM 406P");
    tog(1340, 471, "ushdb_mode_1", "Intercom No 1: ADF / VOR");
    tog(1399, 471, "ushdb_mode_2", "Intercom No 2: ADF / VOR");
    tog(1251, 407, "egpws_alarm_1", "TAWS sound alarm (main)", false, { gate: "egpws_alarm_1_cap" });
    tog(1295, 407, "egpws_alarm_2", "TAWS sound alarm (36 deg)", false, { gate: "egpws_alarm_2_cap" });
    tog(1339, 407, "egpws_relief", "TAWS terrain");
    tog(1253, 340, "egpws_mode", "TAWS QFE / QNH");
    tri(138, 917, "auasp_contr", "mom", "AOA IND (AUASP) test / reset");
    tri(476, 917, "bkk_contr", "mom", "BKK test-control", "bkk_contr_cap");
    tri(126, 584, "nvu_calc_set", "latch", "NAV: NVU by Doppler / NVU by TAS / Doppler in-flight test");
    tri(1281, 712, "window_heat_1", "latch", "WINDSHIELD HEAT left (HIGH / OFF / LOW)");
    tri(1335, 712, "window_heat_2", "latch", "WINDSHIELD HEAT center (HIGH / OFF / LOW)");
    tri(1387, 712, "window_heat_3", "latch", "WINDSHIELD HEAT right (HIGH / OFF / LOW)");
    tri(1308, 639, "pitot_heat_1", "pitot", "PITOT TUBES HEAT left");
    tri(1352, 639, "pitot_heat_2", "pitot", "PITOT TUBES HEAT right");
    tri(1397, 639, "pitot_heat_3", "pitot", "PITOT TUBES HEAT AFCS");
    hold([475, 843, 27, 27], I.tks_signal_off, 1, "Compass system: warning interlock cut-out (hold)");
    hold([1220, 935, 27, 27], I.svs_contr, 1, "IAS SYSTEM (SVS) control (hold)");
    hold([1296, 360, 27, 27], I.egpws_control, 1, "TAWS TEST (hold)");
    hold([1340, 360, 27, 27], I.egpws_contr_gs, 1, "TAWS GS OFF (hold)");
    guard("emerg_light_cap", [107, 828, 37, 64], R.CAP_EMERG, [107, 878, 37, 25], R.RED_UP, "EMERG LIGHTS");
    guard("egpws_alarm_1_cap", [1244, 406, 37, 64], R.CAP_TAWS1, [1244, 456, 37, 25], R.BLACK_UP, "TAWS sound alarm (main)");
    guard("egpws_alarm_2_cap", [1289, 406, 37, 64], R.CAP_TAWS2, [1289, 456, 37, 25], R.BLACK_UP, "TAWS sound alarm (36 deg)");
    guard("bkk_contr_cap", [471, 918, 37, 64], R.CAP_BKKT, [471, 903, 37, 25], R.BLUE_UP, "BKK test-control");
    guard("bkk_on_cap", [525, 918, 37, 64], R.CAP_BKK, [525, 903, 37, 25], R.BLUE_UP, "BKK power");
    guard("sau_stu_cap", [590, 918, 37, 64], R.CAP_SAU, [590, 903, 37, 25], R.BLUE_UP, "AP / FD (SAU-STU)");
    guard("pkp_left_cap", [656, 918, 37, 64], R.CAP_PKPL, [656, 903, 37, 25], R.BLUE_UP, "FDI LEFT (PKP)");
    guard("pkp_right_cap", [700, 918, 37, 64], R.CAP_PKPR, [700, 903, 37, 25], R.BLUE_UP, "FDI RIGHT (PKP)");
    guard("mgv_contr_cap", [743, 918, 37, 64], R.CAP_MGV, [743, 903, 37, 25], R.BLUE_UP, "VG REF (MGV control)");
    const [tp, tn] = clampF(0, 4), [op, on] = clampF(0, 9);
    knob([314, 574, 62, 62], R.ROT_BIG, "rsbn_ch_ten", (v) => -60 + v * 30, tp, tn, "RSBN channel tens");
    knob([415, 574, 62, 62], R.ROT_BIG, "rsbn_ch_one", (v) => -150 + v * 30, op, on, "RSBN channel ones");
    hold([302, 694, 30, 30], I.rsbn_control_strobe, 1, "RSBN STROBE CHECK (hold)");
    hold([390, 694, 30, 30], I.rsbn_control_azimuth, 1, "RSBN ZERO CHECK azimuth (hold)");
    hold([470, 694, 30, 30], I.rsbn_control_distance, 1, "RSBN ZERO CHECK distance (hold)");
    text(282, 149, "red", () => fmtFreq(st.nav1));
    text(1064, 149, "red", () => fmtFreq(st.nav2));
    for (const [n, x1, x2] of [[1, 229, 386], [2, 1013, 1170]]) {
      const lk = I["nav_" + n + "_left"], rk = I["nav_" + n + "_right"];
      click([x1, 25, 30, 60], "COURSE MP No " + n + " MHz -", () => step(lk, -1));
      click([x1 + 30, 25, 30, 60], "COURSE MP No " + n + " MHz +", () => step(lk, 1));
      click([x2, 25, 30, 60], "COURSE MP No " + n + " kHz -", () => step(rk, -1));
      click([x2 + 30, 25, 30, 60], "COURSE MP No " + n + " kHz +", () => step(rk, 1));
    }
    side([306, 89, 62, 20], "nav_1_mile_km", "COURSE MP No 1: MILES / KM");
    side([1090, 89, 62, 20], "nav_2_mile_km", "COURSE MP No 2: MILES / KM");
    for (const [n, x0] of [[1, 293], [2, 1077]])
      [0, 29, 60].forEach((ox, j) => hold([x0 + ox, 39, 30, 30], I["nav_" + n + "_but_" + (j + 1)], 1, "COURSE MP No " + n + " CONTROL button " + (j + 1) + " (hold)"));
    text(670, 283, "grn", () => fmtFreq(st.com1));
    text(670, 125, "grn", () => fmtFreq(st.com2));
    for (const [n, y] of [[1, 207], [2, 51]]) {
      const lk = I["vhf_" + n + "_left"], rk = I["vhf_" + n + "_right"];
      click([630, y, 30, 60], "VHF No " + n + " MHz -", () => step(lk, -1));
      click([660, y, 30, 60], "VHF No " + n + " MHz +", () => step(lk, 1));
      click([771, y, 30, 60], "VHF No " + n + " kHz -", () => step(rk, -1));
      click([801, y, 30, 60], "VHF No " + n + " kHz +", () => step(rk, 1));
    }
    ark(1, 0); ark(2, 655);
    const tmL = spr([1036, 684, 40, 16], R.SW_L), tmR = spr([1036, 684, 40, 16], R.SW_R), tmC = spr([1048, 684, 16, 16], R.SW_CTR);
    upd.push(() => { const v = sw(I.tks_mode); show(tmL, v === 0); show(tmR, v === 2); show(tmC, v === 1); });
    click([1025, 677, 30, 30], "Compass mode: MAG / DG / AK (left)", () => { const a = sw(I.tks_mode) - 1; set(I.tks_mode, a < 0 ? 1 : a); });
    click([1055, 677, 30, 30], "Compass mode: MAG / DG / AK (right)", () => { const a = sw(I.tks_mode) + 1; set(I.tks_mode, a > 2 ? 1 : a); });
    const csL = spr([1036, 632, 40, 16], R.SW_L), csR = spr([1036, 632, 40, 16], R.SW_R), csC = spr([1048, 632, 16, 16], R.SW_CTR);
    upd.push(() => { const v = sw(I.tks_course_set); show(csL, v === -1); show(csR, v === 1); show(csC, v === 0); });
    hold([1025, 624, 30, 30], I.tks_course_set, -1, "COURSE SET left (hold)");
    hold([1055, 624, 30, 30], I.tks_course_set, 1, "COURSE SET right (hold)");
    hold([1042, 589, 30, 30], I.tks_corrr_button, 1, "ADJUSTMENT (sync, hold)");
    for (const [name, x, cx, t] of [["tks_mode_left", 951, 941, "USERS: MAIN / REF"], ["tks_mode_right", 1145, 1136, "CORRECTION: MAIN / REF"]]) {
      const k = I[name], u = spr([x, 639, 17, 17], R.SW_CTR), d = spr([x, 626, 17, 17], R.SW_CTR);
      upd.push(() => { show(u, sw(k) === 1); show(d, sw(k) === 0); });
      click([cx, 622, 35, 35], t, () => set(k, 1 - sw(k)));
    }
    needle([1121, 670, 47, 47], R.TKS_HND, () => sw(I.tks_lat_set) * 5);
    click([1116, 670, 30, 47], "LATITUDE -1 deg", () => set(I.tks_lat_set, Math.max(-90, Math.floor(sw(I.tks_lat_set) - 1))));
    click([1146, 670, 30, 47], "LATITUDE +1 deg", () => set(I.tks_lat_set, Math.min(90, Math.ceil(sw(I.tks_lat_set) + 1))));
    lampImg([362, 939, 19, 19], R.LAMP_S, LAMP.BKK);
    lampImg([1313, 600, 19, 19], R.LAMP_S, LAMP.HEAT1);
    lampImg([1357, 600, 19, 19], R.LAMP_S, LAMP.HEAT2);
    lampImg([1401, 600, 19, 19], R.LAMP_S, LAMP.HEAT3);
    lampImg([937, 575, 32, 32], R.LAMP_TKS1, LAMP.TKS_MAIN);
    lampImg([1142, 575, 32, 32], R.LAMP_TKS2, LAMP.TKS_CONTR);
    text(685, 627, "red so", () => {
      if (!lamp(LAMP.SO72)) return "";
      const c = Math.max(0, Math.min(7777, Math.round(st.xpdr)));
      return ("000" + c).slice(-4);
    });
    const [xp, xn] = clampF(0, 6);
    knob([698, 673, 60, 60], R.ROT_BIG, "transponder_mode", (v) => v * 30 - 90, xp, xn, "SO-72 mode");
    [663, 696, 729, 762].forEach((x, j) => hold([x, 567, 33, 33], I["transponder_but_" + (j + 1)], 1, "SO-72 code digit " + (j + 1) + " (hold)"));
    hold([796, 599, 33, 33], I.transponder_sign, 1, "SO-72 IDENT (hold)");
    hold([631, 656, 33, 33], I.transponder_control, 1, "SO-72 TEST (hold)");
    const em = hold([631, 601, 33, 33], I.transponder_emerg, 1, "SO-72 EMERGENCY (hold)");
    upd.push(() => show(em, sw(I.transponder_emerg_cap) === 1));
    guard("transponder_emerg_cap", [624, 590, 46, 49], R.XCAP_CLOSED, [624, 627, 46, 32], R.XCAP_OPEN, "SO-72 EMERGENCY");
  }

  function readStatus(B) {
    for (let w = 0; w < NW; w++) {
      const v = B.get("T154M_ST_OVH_S" + w);
      for (let k = 0; k < NPUB; k++) {
        const p = PK[k];
        if (p[0] === w) st.s[k] = Math.floor(v / p[1]) % p[2] + T[k][1];
      }
    }
    st.l = B.get("T154M_ST_OVH_L");
    st.nav1 = B.get("T154M_ST_OVH_NAV1"); st.nav2 = B.get("T154M_ST_OVH_NAV2");
    st.com1 = B.get("T154M_ST_OVH_COM1"); st.com2 = B.get("T154M_ST_OVH_COM2");
    st.xpdr = B.get("T154M_ST_OVH_XPDR");
  }

  const REG = window.T154M_P2D_REG = window.T154M_P2D_REG || [];
  REG.push({
    id: "ovhd", label: "OVHD", title: "Overhead panel", w: PW, h: PH, lang: true,
    icon: "M3 4h18v7H3zM6.5 7.5h.01M10 7.5h.01M14 7.5h.01M17.5 7.5h.01M5 11l2 9h10l2-9M9 15h6",
    build(r, c) {
      ctx = c; root = r;
      root.classList.add("ovh");
      if (!document.getElementById("t154m_ovhd_css")) {
        const s = document.createElement("style");
        s.id = "t154m_ovhd_css"; s.textContent = CSS;
        document.head.appendChild(s);
      }
      build();
    },
    setLang(v) { if (root) root.classList.toggle("ru", v === "ru"); },
    render(S, c) {
      ctx = c;
      readStatus(c.B);
      for (const f of upd) f();
    },
  });
  if (typeof module !== "undefined") module.exports = { T, NPUB, NW, PK, I };
})();
