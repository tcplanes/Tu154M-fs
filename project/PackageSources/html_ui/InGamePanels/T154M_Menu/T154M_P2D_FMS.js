(function () {
  const REG = window.T154M_P2D_REG = window.T154M_P2D_REG || [];
  const KEYS = ["key_0", "key_1", "key_2", "key_3", "key_4", "key_5", "key_6", "key_7", "key_8", "key_9",
    "key_A", "key_B", "key_C", "key_D", "key_E", "key_F", "key_G", "key_H", "key_I", "key_J", "key_K", "key_L", "key_M",
    "key_N", "key_O", "key_P", "key_Q", "key_R", "key_S", "key_T", "key_U", "key_V", "key_W", "key_X", "key_Y", "key_Z",
    "lsk_l1", "lsk_l2", "lsk_l3", "lsk_l4", "lsk_l5", "lsk_r1", "lsk_r2", "lsk_r3", "lsk_r4", "lsk_r5",
    "data", "nav", "vnav", "dto", "list", "prev", "fuel", "fpl", "perf", "tune", "menu", "next",
    "back", "msg", "pwr_dim", "plus_minus", "enter", "slash", "dot", "minus"];
  const POP = [
    [26.6, 98.6, 15.4, 12.4, "lsk_l1"], [483.0, 102.0, 16.5, 12.8, "lsk_r1"], [26.3, 138.8, 15.8, 12.8, "lsk_l2"],
    [482.3, 142.5, 16.5, 12.8, "lsk_r2"], [25.9, 178.5, 16.1, 12.8, "lsk_l3"], [480.8, 182.3, 16.5, 12.8, "lsk_r3"],
    [25.9, 217.9, 16.1, 12.4, "lsk_l4"], [480.0, 222.0, 16.5, 12.8, "lsk_r4"], [25.9, 257.3, 16.1, 12.8, "lsk_l5"],
    [478.9, 262.5, 16.1, 12.8, "lsk_r5"],
    [40.5, 303.8, 21.8, 18.0, "data"], [91.5, 304.5, 21.8, 18.0, "nav"], [142.5, 304.5, 21.8, 18.0, "vnav"],
    [193.5, 305.3, 21.8, 18.0, "dto"], [243.8, 306.0, 21.8, 18.0, "list"], [294.8, 306.8, 22.5, 18.0, "prev"],
    [358.1, 307.1, 22.1, 18.4, "key_1"], [410.6, 308.3, 22.9, 18.0, "key_2"], [463.1, 309.4, 22.9, 18.4, "key_3"],
    [40.5, 347.3, 21.8, 18.0, "fuel"], [91.1, 347.6, 21.4, 18.4, "fpl"], [141.8, 348.0, 21.8, 18.0, "perf"],
    [192.8, 348.8, 21.8, 18.0, "tune"], [243.0, 349.5, 21.8, 18.0, "menu"], [294.0, 350.3, 21.8, 18.0, "next"],
    [357.4, 351.4, 22.1, 18.4, "key_4"], [409.9, 352.1, 22.9, 18.4, "key_5"], [462.0, 352.9, 22.5, 18.4, "key_6"],
    [36.8, 396.8, 18.0, 18.0, "key_A"], [80.3, 397.1, 18.0, 17.6, "key_B"], [123.8, 397.5, 18.0, 18.0, "key_C"],
    [167.6, 397.9, 18.4, 17.6, "key_D"], [211.5, 398.3, 18.0, 18.0, "key_E"], [255.0, 399.0, 18.0, 18.0, "key_F"],
    [298.5, 400.1, 18.0, 18.4, "key_G"], [357.0, 394.9, 22.5, 18.4, "key_7"], [409.1, 396.4, 22.9, 18.4, "key_8"],
    [461.3, 397.1, 22.5, 18.4, "key_9"],
    [36.4, 439.9, 18.4, 17.6, "key_H"], [79.9, 440.6, 17.6, 17.6, "key_I"], [123.4, 441.0, 17.6, 18.0, "key_J"],
    [167.3, 441.8, 18.0, 18.0, "key_K"], [210.8, 442.5, 18.0, 18.0, "key_L"], [254.3, 443.3, 18.0, 18.0, "key_M"],
    [298.1, 444.0, 18.4, 18.0, "key_N"], [356.3, 438.8, 22.5, 18.0, "back"], [408.0, 439.9, 22.5, 18.4, "key_0"],
    [460.1, 441.0, 22.9, 18.0, "msg"],
    [79.9, 483.4, 17.6, 17.6, "key_O"], [123.4, 484.1, 17.6, 17.6, "key_P"], [166.5, 484.9, 18.0, 17.6, "key_Q"],
    [210.0, 486.0, 18.0, 18.0, "key_R"], [253.9, 486.8, 17.6, 18.0, "key_S"], [297.8, 487.5, 18.0, 18.0, "key_T"],
    [356.3, 482.6, 22.5, 18.4, "pwr_dim"], [407.6, 483.8, 22.1, 18.0, "plus_minus"],
    [79.9, 525.8, 17.6, 17.3, "key_U"], [123.0, 526.5, 17.3, 17.3, "key_V"], [166.1, 527.6, 17.6, 17.6, "key_W"],
    [209.6, 528.8, 17.6, 17.3, "key_X"], [253.5, 529.5, 18.0, 17.3, "key_Y"], [297.0, 530.6, 18.0, 17.6, "key_Z"],
    [381.0, 532.1, 44.3, 18.4, "enter"]];
  function buildCdu(host, unitOf, ctx) {
    const scr = window.T154M_P2D_SCR.make(host, 251.75 - 179.2, 159 - 112, 358.4, 224, 0.5);
    const bz = document.createElement("div");
    bz.className = "bz"; bz.style.backgroundImage = 'url("./T154M_P2D_FMS_bk.png")';
    host.appendChild(bz);
    for (const k of POP) {
      const i = KEYS.indexOf(k[4]);
      const e = document.createElement("div");
      e.className = "hs";
      e.style.left = (k[0] - k[2] - 2) + "px"; e.style.top = (k[1] - k[3] - 2) + "px";
      e.style.width = (2 * k[2] + 4) + "px"; e.style.height = (2 * k[3] + 4) + "px";
      e.addEventListener("mousedown", () => {
        ctx.cmd(94, unitOf(), i);
        e.classList.add("dn"); setTimeout(() => e.classList.remove("dn"), 180);
      });
      host.appendChild(e);
    }
    return scr;
  }
  window.T154M_P2D_CDU = { build: buildCdu, W: 512, H: 562 };
  let unit = 1, scr = null, ub = [], C = null;
  function setUnit(u, ctx) {
    unit = u;
    for (const b of ub) b.classList.toggle("on", +b.dataset.u === u);
    if (C && C.on) window.T154M_P2D_SCR.start(scr, unit, ctx);
  }
  REG.push({
    id: "uns", label: "FMS", title: "FMS control display unit (FMS 1 / FMS 2)", w: 512, h: 562, lang: false,
    icon: "M6 2h12v20H6zM8.5 4.5h7v6h-7zM9 14h1M12 14h1M15 14h1M9 17h1M12 17h1M15 17h1M9 20h7",
    build(r, ctx) {
      C = this;
      r.classList.add("p2d-scrp");
      scr = buildCdu(r, () => unit, ctx);
      const sw = document.createElement("div");
      sw.className = "unitsel";
      for (const u of [1, 2]) {
        const b = document.createElement("div");
        b.className = "u"; b.dataset.u = u; b.textContent = "FMS " + u;
        b.addEventListener("mousedown", () => {
          if (C.on && u !== unit) window.T154M_P2D_SCR.stop(scr, ctx);
          setUnit(u, ctx);
        });
        sw.appendChild(b); ub.push(b);
      }
      r.appendChild(sw);
      setUnit(1, ctx);
    },
    shown(on, ctx) {
      this.on = on;
      if (on) window.T154M_P2D_SCR.start(scr, unit, ctx); else window.T154M_P2D_SCR.stop(scr, ctx);
    },
    render(S, ctx) { window.T154M_P2D_SCR.beat(ctx); },
  });
})();
