(function () {
  const REG = window.T154M_P2D_REG = window.T154M_P2D_REG || [];
  const KEYS = ["left_1", "left_2", "left_3", "left_4", "wx", "terr", "traf", "nav", "arc_360", "ext", "menu", "sel", "up",
    "down", "test", "dim", "bright"];
  const POP = [[39, 132, 19, 14, "left_1"], [39, 253, 19, 14, "left_2"], [39, 371, 19, 14, "left_3"], [39, 488, 19, 14, "left_4"],
    [794, 132, 19, 14, "menu"], [794, 253, 19, 14, "sel"], [794, 371, 19, 14, "up"], [794, 488, 19, 14, "down"],
    [145, 594, 19, 14, "wx"], [254, 594, 19, 14, "terr"], [363, 594, 19, 14, "traf"], [469, 594, 19, 14, "nav"],
    [580, 594, 19, 14, "arc_360"], [687, 594, 19, 14, "ext"],
    [166, 26, 30, 14, "test"], [641, 26, 18, 14, "dim"], [678, 26, 18, 14, "bright"]];
  function buildMfd(host, ctx) {
    const scr = window.T154M_P2D_SCR.make(host, 95 + (644 - 768 * 0.815) / 2, 68 + (483 - 576 * 0.815) / 2, 768 * 0.815, 576 * 0.815, 0);
    const bz = document.createElement("div");
    bz.className = "bz"; bz.style.backgroundImage = 'url("./T154M_P2D_MFD_bk.png")';
    host.appendChild(bz);
    for (const k of POP) {
      const i = KEYS.indexOf(k[4]);
      const e = document.createElement("div");
      e.className = "hs";
      e.style.left = (k[0] - k[2] - 3) + "px"; e.style.top = (k[1] - k[3] - 3) + "px";
      e.style.width = (2 * k[2] + 6) + "px"; e.style.height = (2 * k[3] + 6) + "px";
      e.addEventListener("mousedown", () => {
        ctx.cmd(95, 0, i);
        e.classList.add("dn"); setTimeout(() => e.classList.remove("dn"), 180);
      });
      host.appendChild(e);
    }
    scr.el.addEventListener("wheel", (ev) => { ctx.cmd(95, 0, KEYS.indexOf(ev.deltaY < 0 ? "up" : "down")); ev.preventDefault(); });
    return scr;
  }
  const ICON = "M4 4h16v16H4zM7 7h10v10H7zM2 9h2M2 13h2M20 9h2M20 13h2";
  let scr = null;
  REG.push({
    id: "mfd", label: "MFD", title: "Multi-function display (map / plan / flight plan)", w: 834, h: 620, lang: false, icon: ICON,
    build(r, ctx) { r.classList.add("p2d-scrp"); scr = buildMfd(r, ctx); },
    shown(on, ctx) { if (on) window.T154M_P2D_SCR.start(scr, 3, ctx); else window.T154M_P2D_SCR.stop(scr, ctx); },
    render(S, ctx) { window.T154M_P2D_SCR.beat(ctx); },
  });
  const GAP = 6, CK = (834 - GAP) / 2 / 512, CDU_Y = 620 + GAP;
  let all = [];
  REG.push({
    id: "unsmfd", label: "FMS+MFD", title: "MFD + FMS 1 / FMS 2 control display units", w: 834,
    h: Math.ceil(CDU_Y + 562 * CK), lang: false, icon: ICON,
    build(r, ctx) {
      r.classList.add("p2d-scrp");
      const top = document.createElement("div");
      top.style.position = "absolute"; top.style.left = "0px"; top.style.top = "0px";
      top.style.width = "834px"; top.style.height = "620px";
      r.appendChild(top);
      const m = buildMfd(top, ctx); m.unit = 3; all.push(m);
      const CDU = window.T154M_P2D_CDU;
      if (!CDU) return;
      for (const u of [1, 2]) {
        const h = document.createElement("div");
        h.style.position = "absolute"; h.style.left = (u === 1 ? 0 : 834 - 512 * CK) + "px"; h.style.top = CDU_Y + "px";
        h.style.width = "512px"; h.style.height = "562px";
        h.style.transform = "scale(" + CK + ")"; h.style.transformOrigin = "0 0";
        r.appendChild(h);
        const s = CDU.build(h, () => u, ctx);
        s.unit = u;
        const tag = document.createElement("div");
        tag.className = "unitsel";
        tag.innerHTML = '<div class="u on" style="cursor:default">FMS ' + u + "</div>";
        h.appendChild(tag);
        all.push(s);
      }
    },
    shown(on, ctx) {
      const SC = window.T154M_P2D_SCR;
      for (const s of all) if (on) SC.start(s, s.unit, ctx); else SC.stop(s, ctx);
    },
    render(S, ctx) { window.T154M_P2D_SCR.beat(ctx); },
  });
})();
