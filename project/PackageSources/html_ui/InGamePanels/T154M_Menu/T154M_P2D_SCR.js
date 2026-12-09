(function () {
  const S = window.T154M_P2D_SCR = {};
  let listener = null, hb = Date.now() % 100000;
  const active = new Set();
  const BIT = { 1: 1, 2: 2, 3: 4 };
  function mask() { let m = 0; for (const a of active) m |= BIT[a.which] || 0; return m; }
  function onMsg(txt) {
    let d;
    try { d = JSON.parse(txt); } catch (e) { return; }
    if (d) for (const a of active) if (a.which === d.s) a.apply(d);
  }
  function listen() {
    if (listener) return;
    try { if (typeof RegisterCommBusListener === "function") listener = RegisterCommBusListener(); } catch (e) { }
    try { if (!listener && typeof RegisterViewListener === "function") listener = RegisterViewListener("JS_LISTENER_COMM_BUS"); } catch (e) { }
    if (listener && listener.on) listener.on("T154M_P2D_SCR", onMsg);
  }
  S.make = function (host, x, y, w, h, rot) {
    const el = document.createElement("div");
    el.className = "scr";
    el.style.left = x + "px"; el.style.top = y + "px"; el.style.width = w + "px"; el.style.height = h + "px";
    if (rot) el.style.transform = "rotate(" + rot + "deg)";
    const tiles = document.createElement("div");
    tiles.className = "tiles";
    const msg = document.createElement("div");
    msg.className = "msg";
    const glass = document.createElement("div");
    glass.className = "glass";
    el.appendChild(tiles); el.appendChild(msg); el.appendChild(glass);
    host.appendChild(el);
    const o = { el, which: 0, nx: 0, ny: 0, w: 0, h: 0, cells: [], got: 0 };
    o.msg = (t) => { msg.textContent = t || ""; msg.style.display = t ? "" : "none"; };
    o.clear = () => { tiles.innerHTML = ""; o.cells = []; o.w = 0; o.got = 0; };
    o.apply = (d) => {
      if (d.off) { o.clear(); o.msg((o.which === 3 ? "MFD" : "FMS") + " is not fitted (EFB > Settings > Avionics)"); return; }
      if (d.w !== o.w || d.h !== o.h || !o.cells.length) {
        tiles.innerHTML = ""; o.cells = [];
        o.w = d.w; o.h = d.h; o.nx = Math.round(d.w / d.tw); o.ny = Math.round(d.h / d.th);
        for (let k = 0; k < o.nx * o.ny; k++) {
          const c = document.createElement("div");
          c.className = "tile";
          c.style.left = ((k % o.nx) * d.tw / d.w * 100) + "%"; c.style.top = (Math.floor(k / o.nx) * d.th / d.h * 100) + "%";
          c.style.width = (d.tw / d.w * 100 + 0.05) + "%"; c.style.height = (d.th / d.h * 100 + 0.05) + "%";
          c.seq = 0;
          tiles.appendChild(c); o.cells.push(c);
        }
      }
      for (const t of d.t || []) {
        const c = o.cells[t[0]];
        if (!c) continue;
        const seq = ++c.seq;
        if (t[1] === 0) { c.style.backgroundColor = "#" + t[2]; if (c.img) c.img.style.display = "none"; continue; }
        const im = new Image();
        im.onload = () => {
          if (c.seq !== seq) return;
          if (c.img) c.removeChild(c.img);
          c.img = im; c.appendChild(im);
        };
        im.src = "data:image/png;base64," + t[2];
      }
      o.got = Date.now();
      o.msg("");
    };
    o.msg("");
    return o;
  };
  S.start = function (scr, which, ctx) {
    listen();
    if (scr.which !== which) scr.clear();
    scr.which = which;
    scr.t0 = Date.now();
    active.add(scr);
    ctx.B.set("T154M_P2D_SCR", mask());
    ctx.B.set("T154M_P2D_FULL", 1);
    ctx.B.set("T154M_P2D_HB", ++hb);
    if (!listener) scr.msg("Screen link not available in this simulator version");
  };
  S.beat = function (ctx) {
    if (!active.size) return;
    ctx.B.set("T154M_P2D_SCR", mask());
    for (const a of active) {
      if (!a.got && Date.now() - (a.full || 0) > 3000) { a.full = Date.now(); ctx.B.set("T154M_P2D_FULL", 1); }
      if (!a.got && listener && Date.now() - a.t0 > 4000) a.msg("Waiting for the screen picture...");
    }
    ctx.B.set("T154M_P2D_HB", ++hb);
  };
  S.stop = function (scr, ctx) {
    if (!active.delete(scr)) return;
    ctx.B.set("T154M_P2D_SCR", mask());
  };
})();
