(function () {
  "use strict";
  const ROW_Y = [0, 758, 720, 684, 646, 608, 570, 533, 495, 457, 418, 379, 342, 305, 267, 229, 193, 154, 117, 80, 44];
  const SEC = [null,
    [0, false, 4, 76, 28, 350, 1, 9], [0, false, 4, 443, 28, 350, 11, 20], [0, true, 207, 71, 28, 91, 1, 3],
    [0, true, 207, 173, 28, 327, 4, 12], [0, true, 207, 513, 28, 289, 13, 13], [1, false, 4, 323, 28, 257, 8, 12],
    [1, false, 4, 590, 28, 213, 15, 19], [1, true, 207, 73, 28, 315, 1, 3], [1, true, 207, 404, 28, 396, 10, 14]];
  const NAMES = [null,
    ["Перед запуском двигателей", "Before engines start", "Przed uruchomieniem silników"],
    ["Перед выруливанием", "Before taxi", "Przed kołowaniem"],
    ["На рулении", "On taxi", "Kołowanie"],
    ["На предварительном старте", "Before line-up", "Przed wejściem na pas"],
    ["На исполнительном старте", "Before take-off", "Na starcie wykonawczym"],
    ["Перед снижением", "On top of descent", "Przed zniżaniem"],
    ["После перехода на давление аэродрома", "After passing transition level", "Po przejściu na QFE"],
    ["Перед 3-м разворотом или на удалении 20-25 км", "Before base turn or 20-25 km before final", "Przed 3. zakrętem lub w odległości 20-25 km"],
    ["До пролёта ДПРМ", "After ILS established", "Przed przelotem DRL"]];
  const SIDES = [["Перед взлётом", "Before take-off", "Przed startem"], ["Перед посадкой", "Before landing", "Przed lądowaniem"]];
  const TX = {
    stop: ["Прекратить чтение", "Stop reading", "Zatrzymaj czytanie"],
    done: ["выполнена", "complete", "wykonana"], reading: ["читается", "being read", "czytana"],
    help: ["Нажмите цветную полосу на карте или карту в списке: экипаж читает её и сдвигает фишку, когда пункт действительно выполнен. Фишку можно сдвинуть и вручную. Заголовок карты переворачивает её.",
      "Click a coloured strip on the card or a checklist in this list: the crew reads it and moves each slider when the item is really done. Sliders can also be moved by hand. The card title turns the card over.",
      "Kliknij kolorowy pasek na karcie lub listę obok: załoga ją czyta i przesuwa suwak, gdy punkt jest naprawdę wykonany. Suwaki można też przesuwać ręcznie. Tytuł karty ją odwraca."],
    vo_off: ["Голоса экипажа выключены (вкладка Sound): карта не читается вслух.", "Crew voices are off (Sound tab): the checklist is not read aloud.",
      "Głosy załogi są wyłączone (zakładka Sound): lista nie jest czytana na głos."],
  };
  let api = null, root = null, cardEl = null, sliders = [], strips = [], listEl = null, langSel = null, lang = -1, K = 0.8;
  const pkgDir = () => {
    const ui = document.querySelector("ingame-ui");
    const native = ui && /T154N/.test(ui.getAttribute("panel-id") || "");
    return native ? "/TU154N/c/panels_2d/" : "/Pages/VCockpit/Instruments/TU154M/SASL/xp/Aircraft/tu154m/plugins/sasl/data/modules/Custom%20Module/panels_2d/";
  };
  const TEX = ["checklist_tex_RUS.png", "checklist_tex.png", "checklist_tex_PL.png"];
  const el = (tag, cls) => { const e = document.createElement(tag); if (cls) e.className = cls; return e; };

  function build(container, a) {
    api = a; root = container;
    const top = el("div", "chk-top");
    const sides = el("div", "seg chk-sides");
    for (let s = 0; s < 2; s++) {
      const b = el("button"); b.setAttribute("data-side", s);
      b.onclick = () => api.cmd(97, 0, 50 + s);
      sides.appendChild(b);
    }
    langSel = el("div", "seg chk-lang");
    ["RU", "EN", "PL"].forEach((t, i) => { const b = el("button"); b.textContent = t; b.onclick = () => { api.prefs.chk_lang = i; api.save(); render(api.S, true); }; langSel.appendChild(b); });
    top.appendChild(sides); top.appendChild(langSel);
    const body = el("div", "chk-body");
    cardEl = el("div", "chk-card");
    const title = el("div", "chk-hit chk-title"); title.onclick = () => api.cmd(97, 0, 51 - side(api.S));
    cardEl.appendChild(title); title.style.cssText = "left:58px;top:" + (850 - 788 - 21) + "px;width:122px;height:27px";
    for (let r = 1; r <= 20; r++) {
      const d = el("div", "chk-sl"); d.style.cssText = "left:35px;top:" + (850 - ROW_Y[r] - 25) + "px;width:166px;height:25px";
      d.onclick = () => api.cmd(97, 0, 20 + r); d.title = "Move the slider";
      cardEl.appendChild(d); sliders[r] = d;
    }
    for (let n = 1; n <= 9; n++) {
      const c = SEC[n], d = el("div", "chk-hit chk-strip");
      d.style.cssText = "left:" + c[2] + "px;top:" + c[3] + "px;width:" + c[4] + "px;height:" + c[5] + "px";
      d.onclick = () => api.cmd(97, 0, n);
      cardEl.appendChild(d); strips[n] = d;
    }
    const wrap = el("div", "chk-cardwrap"); wrap.appendChild(cardEl);
    listEl = el("div", "chk-list");
    body.appendChild(wrap); body.appendChild(listEl);
    root.appendChild(top); root.appendChild(body);
  }
  const side = (S) => Math.floor((S.ST_CHK || 0) / 1048576) % 2;
  const bit = (v, k) => Math.floor(v / Math.pow(2, k)) % 2;
  let lastKey = "";
  function render(S, force) {
    if (!root || !api) return;
    const v = S.ST_CHK || 0, sd = side(S), sel = Math.floor(v / 2097152) % 16;
    const pl = api.prefs.chk_lang;
    const L = pl === 0 || pl === 1 || pl === 2 ? pl : (S.ST_EFB_LANG >= 0 && S.ST_EFB_LANG <= 2 ? S.ST_EFB_LANG : 1);
    const avail = Math.max(300, (root.clientHeight || 600) - 60);
    const k = Math.max(0.45, Math.min(1.3, avail / 850));
    const key = [v, L, k.toFixed(3), S.ST_CREW_VO].join("|");
    if (!force && key === lastKey) return;
    lastKey = key;
    if (k !== K) { K = k; cardEl.parentNode.style.width = 240 * k + "px"; cardEl.parentNode.style.height = 850 * k + "px"; cardEl.style.transform = "scale(" + k + ")"; }
    if (L !== lang) {
      lang = L;
      cardEl.style.backgroundImage = "url('" + pkgDir() + TEX[L] + "')";
      for (let r = 1; r <= 20; r++) sliders[r].style.backgroundImage = "url('" + pkgDir() + TEX[1] + "')";
      const b = root.querySelectorAll(".chk-sides button"); for (let s = 0; s < 2; s++) b[s].textContent = SIDES[s][L];
      for (let n = 1; n <= 9; n++) strips[n].title = NAMES[n][L];
    }
    root.querySelectorAll(".chk-lang button").forEach((b, i) => b.classList.toggle("on", i === L));
    root.querySelectorAll(".chk-sides button").forEach((b, i) => b.classList.toggle("on", i === sd));
    cardEl.style.backgroundPosition = (sd ? -249 : 0) + "px 4px";
    for (let r = 1; r <= 20; r++) sliders[r].style.backgroundPosition = "0px " + (bit(v, r - 1) ? -887 : -858) + "px";
    for (let n = 1; n <= 9; n++) {
      const on = SEC[n][0] === sd;
      strips[n].style.display = on ? "" : "none";
      strips[n].classList.toggle("sel", n === sel);
    }
    const started = (n) => bit(v, 24 + n) === 1 || n === sel;
    let h = "";
    for (let n = 1; n <= 9; n++) {
      const c = SEC[n]; if (c[0] !== sd) continue;
      let d = 0; const t = c[7] - c[6] + 1;
      for (let r = c[6]; r <= c[7]; r++) if (bit(v, r - 1) === (c[1] ? 1 : 0)) d++;
      const st = started(n), done = st && d === t;
      h += '<div class="chk-row' + (n === sel ? " sel" : "") + '" data-n="' + n + '"><b>' + NAMES[n][L] + "</b>" +
        (st ? '<span class="chk-prog' + (done ? " ok" : "") + '">' + d + " / " + t + "</span>" : "") +
        (done ? '<i class="ok">' + TX.done[L] + "</i>" : n === sel ? "<i>" + TX.reading[L] + "</i>" : "") + "</div>";
    }
    if (sel) h += '<button class="btn chk-stop">' + TX.stop[L] + "</button>";
    h += '<div class="hint">' + TX.help[L] + "</div>";
    if (S.ST_CREW_VO !== 1) h += '<div class="hint warn">' + TX.vo_off[L] + "</div>";
    listEl.innerHTML = h;
    listEl.querySelectorAll(".chk-row").forEach((r) => { r.onclick = () => api.cmd(97, 0, Number(r.getAttribute("data-n"))); });
    const sb = listEl.querySelector(".chk-stop"); if (sb) sb.onclick = () => api.cmd(97, 0, 60);
  }
  window.T154M_CHK = { build, render };
})();
