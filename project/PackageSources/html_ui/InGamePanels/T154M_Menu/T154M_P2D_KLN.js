(function () {
  const REG = window.T154M_P2D_REG = window.T154M_P2D_REG || [];
  const K = { PWR: 0, BRT_UP: 1, BRT_DN: 2, LCRSR: 3, RCRSR: 4, SCAN: 5, LL_CCW: 6, LS_CCW: 7, LS_CW: 8, LL_CW: 9,
    MSG: 10, ALT: 11, DTO: 12, CLR: 13, ENT: 14, RL_CCW: 15, RS_CCW: 16, RS_CW: 17, RL_CW: 18, LKYBD: 23, RKYBD: 24 };
  const W = 898, H = 296, IMG = "./T154M_P2D_KLN_bk.png", KLN_CSS = "/Pages/VCockpit/Instruments/NavSystems/GPS/KLN90B/KLN90B.css";
  const SX = 249, SY = 26, SW = 399, SH = 202;
  let root = null, ctxRef = null, mirror = null, ic = null, msgEl = null, lastTxt = null, lastAt = 0, listener = null, lastMaps = "";
  let kb = null, kbSide = 0, kbMark = [];
  const ang = { ll: 0, ls: 0, rl: 0, rs: 0 };
  const send = (c) => ctxRef.cmd(96, 0, c);

  function el(cls, x, y, w, h, parent) {
    const e = document.createElement("div"); e.className = cls;
    Object.assign(e.style, { position: "absolute", left: x + "px", top: y + "px", width: w + "px", height: h + "px" });
    (parent || root).appendChild(e); return e;
  }
  function sprite(x, y, w, h, sx, sy) {
    const e = el("ksp", x, y, w, h);
    e.style.backgroundImage = 'url("' + IMG + '")'; e.style.backgroundSize = "898px 501px";
    e.style.backgroundPosition = (-sx) + "px " + (-sy) + "px";
    return e;
  }
  function hs(x, y, w, h, title, onDown, onWheel) {
    const e = el("hs", x, y, w, h); e.title = title;
    if (onDown) e.addEventListener("mousedown", (ev) => {
      const r = e.getBoundingClientRect(); onDown(ev.clientX < r.left + r.width / 2 ? -1 : 1);
      e.classList.add("dn"); setTimeout(() => e.classList.remove("dn"), 150); ev.preventDefault(); ev.stopPropagation();
    });
    if (onWheel) e.addEventListener("wheel", (ev) => { onWheel(ev.deltaY < 0 ? 1 : -1); ev.preventDefault(); ev.stopPropagation(); });
    return e;
  }
  let kLL, kLS, kRL, kRS;
  const rot = () => {
    kLL.style.transform = "rotate(" + ang.ll * 24 + "deg)"; kLS.style.transform = "rotate(" + ang.ls * 24 + "deg)";
    kRL.style.transform = "rotate(" + ang.rl * 24 + "deg)"; kRS.style.transform = "rotate(" + ang.rs * 24 + "deg)";
  };
  const turn = (k, d, ccw, cw) => { ang[k] += d; rot(); send(d > 0 ? cw : ccw); };

  function onScr(data) {
    let d = null; try { d = JSON.parse(data); } catch (e) { return; }
    lastAt = Date.now();
    if (!ic) return;
    ic.style.opacity = d.on ? String(Math.min(1, 0.3 + 1.2 * Math.sqrt(Math.max(0, +(d.o || 1))))) : "0";
    if (ic.innerHTML !== d.h) { ic.innerHTML = d.h || ""; lastMaps = ""; }
    const mj = d.m ? JSON.stringify(d.m) : "";
    if (d.m && mj !== lastMaps) {
      lastMaps = mj;
      ic.querySelectorAll("canvas[data-ki]").forEach((cv) => {
        const m = d.m[+cv.getAttribute("data-ki")]; if (!m) return;
        if (cv.width !== m.w) cv.width = m.w;
        if (cv.height !== m.h) cv.height = m.h;
        const g = cv.getContext("2d"); g.clearRect(0, 0, m.w, m.h);
        for (const o of m.ops || []) {
          try {
            if (o[0] === "s") { g.fillStyle = o[1]; g.font = o[2]; g.textBaseline = o[3]; g.textAlign = o[4]; }
            else if (o[0] === "r") { const r = o[1]; for (let i = 0; i + 3 < r.length; i += 4) g.fillRect(r[i], r[i + 1], r[i + 2], r[i + 3]); }
            else if (o[0] === "t") g.fillText(o[1], o[2], o[3]);
            else if (o[0] === "k") { g.strokeStyle = o[1]; g.lineWidth = o[2]; g.strokeText(o[3], o[4], o[5]); }
            else if (o[0] === "c") g.clearRect(o[1], o[2], o[3], o[4]);
          } catch (e) { }
        }
      });
    }
  }
  function kbMarks() { kbMark.forEach((e, i) => { if (e) e.classList.toggle("kon", kbSide === i); }); }
  function kbEnd(leave) {
    const s = kbSide; kbSide = 0; kbMarks();
    if (leave && s) send(1900);
    if (kb && document.activeElement === kb) kb.blur();
  }
  function kbToggle(side) {
    if (kbSide === side) { kbEnd(true); return; }
    if (kbSide) kbEnd(true);
    kbSide = side; kbMarks(); send(1900 + side);
    setTimeout(() => { if (kbSide && kb) { kb.value = ""; kb.focus(); } }, 50);
  }
  function listen() {
    if (listener) return;
    try { if (typeof RegisterCommBusListener === "function") listener = RegisterCommBusListener(); } catch (e) { }
    try { if (!listener && typeof RegisterViewListener === "function") listener = RegisterViewListener("JS_LISTENER_COMM_BUS"); } catch (e) { }
    if (listener && listener.on) listener.on("T154N_KLN_SCR", onScr);
  }
  function setMsg(t) {
    if (t === lastTxt) return; lastTxt = t;
    msgEl.innerHTML = t || ""; msgEl.style.display = t ? "" : "none";
  }

  REG.push({
    id: "kln", label: "KLN 90B", title: "KLN 90B GPS (falcon71 KLN 90B package)", w: W, h: H, lang: false,
    icon: "M2 6h20v12H2zM6 9h8v6H6zM17 10a1.5 1.5 0 1 0 0 .1M17 14.5h.01",
    build(r, ctx) {
      ctxRef = ctx; root = r; r.classList.add("p2d-kln");
      if (!document.getElementById("t154n_kln_css")) {
        const l = document.createElement("link"); l.id = "t154n_kln_css"; l.rel = "stylesheet"; l.href = KLN_CSS; document.head.appendChild(l);
      }
      const scr = el("kscr", SX, SY, SW, SH);
      mirror = document.createElement("div"); mirror.className = "kmir";
      mirror.style.transform = "scale(" + (SW / 860) + "," + (SH / 388) + ")";
      mirror.innerHTML = '<kln-90b><div id="Mainframe"><div id="Electricity" state="on"><div id="InstrumentsContainer"></div></div></div></kln-90b>';
      scr.appendChild(mirror);
      ic = mirror.querySelector("#InstrumentsContainer");
      msgEl = document.createElement("div"); msgEl.className = "kmsg"; scr.appendChild(msgEl);
      el("kbz", 0, 0, W, H).style.backgroundImage = 'url("' + IMG + '")';
      sprite(762, 32, 48, 47, 425, 71);
      kLL = sprite(58, 167, 111, 111, 30, 39); kRL = sprite(729, 167, 111, 111, 756, 39);
      kLS = sprite(76, 186, 74, 75, 256, 57); kRS = sprite(747, 185, 75, 75, 567, 57);
      hs(77, 105, 70, 40, "CRSR (left)", () => send(K.LCRSR));
      hs(751, 105, 70, 40, "CRSR (right)", () => send(K.RCRSR));
      hs(227, 237, 70, 40, "MSG", () => send(K.MSG)); hs(321, 241, 70, 40, "ALT", () => send(K.ALT));
      hs(414, 241, 70, 40, "Direct to", () => send(K.DTO)); hs(507, 241, 70, 40, "CLR", () => send(K.CLR));
      hs(602, 241, 70, 40, "ENT", () => send(K.ENT));
      hs(736, 25, 100, 62, "Power (click) / brightness (wheel)", () => send(K.PWR), (d) => send(d > 0 ? K.BRT_UP : K.BRT_DN));
      const LL = (d) => turn("ll", d, K.LL_CCW, K.LL_CW), LS = (d) => turn("ls", d, K.LS_CCW, K.LS_CW);
      const RL = (d) => turn("rl", d, K.RL_CCW, K.RL_CW), RS = (d) => turn("rs", d, K.RS_CCW, K.RS_CW);
      hs(14, 162, 70, 120, "Left outer knob (click: left, wheel)", () => LL(-1), LL);
      hs(145, 162, 70, 120, "Left outer knob (click: right, wheel)", () => LL(1), LL);
      hs(84, 162, 60, 120, "Left inner knob (click left / right half, wheel)", LS, LS);
      hs(685, 162, 70, 120, "Right outer knob (click: left, wheel)", () => RL(-1), RL);
      hs(814, 162, 70, 120, "Right outer knob (click: right, wheel)", () => RL(1), RL);
      hs(754, 162, 60, 120, "Right inner knob (click left / right half, wheel)", RS, RS);
      hs(760, 205, 50, 34, "PULL SCAN", () => send(K.SCAN));
      kbMark[1] = hs(SX + 0.04 * SW, SY + 0.80 * SH, 0.20 * SW, 0.20 * SH, "Left CRSR field: keyboard mode (KYBD) on / off", () => kbToggle(1));
      kbMark[2] = hs(SX + 0.76 * SW, SY + 0.80 * SH, 0.20 * SW, 0.20 * SH, "Right CRSR field: keyboard mode (KYBD) on / off", () => kbToggle(2));
      kb = document.createElement("input"); kb.className = "kkb"; kb.id = "t154n_kln_kb"; kb.setAttribute("autocomplete", "off");
      root.appendChild(kb);
      kb.addEventListener("focus", () => { try { Coherent.trigger("FOCUS_INPUT_FIELD", kb.id, "", "", "", false); } catch (e) { } });
      kb.addEventListener("blur", () => { try { Coherent.trigger("UNFOCUS_INPUT_FIELD", kb.id); } catch (e) { } if (kbSide) kbEnd(false); });
      kb.addEventListener("keydown", (ev) => {
        if (!kbSide) return;
        const k = ev.keyCode || ev.which; ev.preventDefault(); ev.stopPropagation(); kb.value = "";
        if (k === 13 || k === 27) return;
        send(1000 + k);
      });
      kb.addEventListener("keypress", (ev) => {
        if (!kbSide) return;
        const k = ev.keyCode || ev.which;
        if (k !== 13 && k !== 27) return;
        ev.preventDefault(); ev.stopPropagation(); kb.value = "";
        if (k === 27) { kbEnd(true); return; }
        send(1000 + k);
      });
      kb.addEventListener("keyup", (ev) => {
        if (kbSide && (ev.keyCode || ev.which) === 27) { ev.preventDefault(); kbEnd(true); }
      });
      rot(); listen();
    },
    render(S) {
      listen();
      let inst = 0;
      try { inst = SimVar.GetSimVarValue("L:KLN90B_Installed", "bool"); } catch (e) { }
      const fresh = Date.now() - lastAt < 4000;
      setMsg(S.ST_AVIONICS !== 0 ? "KLN 90B is not fitted<br>(EFB &gt; Settings &gt; Avionics)"
        : !inst && !fresh ? "KLN 90B package not found<br><br>Get the free KLN 90B from<br>github.com/falcon71/kln90b<br>(Community folder)"
        : !fresh ? "Waiting for the KLN 90B screen..." : "");
      mirror.style.display = fresh ? "" : "none";
    },
  });
})();
