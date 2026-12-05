// Tu-154M systems bridge (BR-VIEW): VCockpit gauge that only displays. Tu154M_Systems.exe renders the panel / EFB
// screens and streams changed 64x64 tiles over ws://127.0.0.1:47155/<panel|efb> (native/bridge/PROTOCOL_VIEW.md);
// this gauge draws them on a canvas at texture size (PNG tiles through Image + drawImage, solid tiles with fillRect:
// Coherent GT ignores putImageData), requests a full frame (PNG) on connect, forwards
// the EFB pop-out mouse, shows the panel background + "Tu-154M Systems not running" without a connection and reconnects every 2 s.
class T154Bridge extends BaseInstrument {
    constructor() {
        super();
        this.gaugeIdx = 0;
        this.ws = null;
        this.live = false;          // a frame has been received on the current connection
        this.retryAt = 0;
        this.canvas = null;
        this.ctx = null;
        this.seq = 0;
        this.tileSeq = {};       // newest tile per position: a late PNG onload never overwrites a newer tile
        this.bg = null;
        this.held = false;
        this.stream = null;
    }
    get templateID() { return "T154Bridge_ID"; }
    get isInteractive() { return true; }   // pop-out window mouse -> DOM events

    connectedCallback() {
        super.connectedCallback();
        this.gaugeIdx = this.detectGauge();
        this.canvas = this.querySelector("#T154BridgeScreen") || document.getElementById("T154BridgeScreen");
        this.setSize(this.gaugeIdx ? 1536 : 4096, this.gaugeIdx ? 1536 : 3096);
        if (!this.gaugeIdx) {
            this.bg = new Image();
            this.bg.onload = () => { if (!this.live) this.drawOffline(); };
            this.bg.src = "/Pages/VCockpit/Instruments/TU154M/SASL/assets/panel_bg.png";
        }
        this.drawOffline();
        this.hookMouse();
        this.connect();
    }
    disconnectedCallback() {
        if (this.ws) { try { this.ws.onclose = null; this.ws.close(); } catch (e) { } this.ws = null; }
        if (super.disconnectedCallback) super.disconnectedCallback();
    }
    // PERF 03/12: BaseInstrument (MSFS 2020 code) skips Update() on frames by gauge "quality" (high = every 2nd frame,
    // medium = every 4th ...). Tiles are drawn only inside Update(), so that would cap the screens below the exe's rate.
    // Update() here is cheap (draws the queued tiles), so run it every frame. Harmless if the 2024 base never calls it.
    CanUpdate() { return true; }
    Update() {
        super.Update();
        if (!this.ws && Date.now() >= this.retryAt) this.connect();
        this.flush();
    }
    // Coherent GT re-uploads the canvas texture only for draws made inside the instrument's frame (Update);
    // draws from WebSocket / Image.onload callbacks stay invisible (02/12 live: tiles decoded, screens black or frozen).
    // So callbacks only queue; Update() draws the queue in arrival order.
    flush() {
        const q = this.q;
        if (!q || !q.length || !this.ctx) return;
        this.q = [];
        const c = this.ctx;
        for (const op of q) {
            if (op.ws !== this.ws) continue;
            if (op.img) {
                if (this.tileSeq[op.key] !== op.seq) continue;   // superseded by a newer tile
                c.clearRect(op.x, op.y, op.w, op.h);
                c.drawImage(op.img, op.x, op.y);
            } else {
                if (op.a < 255) c.clearRect(op.x, op.y, op.w, op.h);
                if (op.a > 0) { c.fillStyle = op.style; c.fillRect(op.x, op.y, op.w, op.h); }
            }
        }
        // Coherent GT does not re-render the view for canvas draws alone (02/12 22:05 live: fills only appeared after a
        // CSS change), so every flushed frame flips a style value to mark the view dirty
        this.dirtyTg = !this.dirtyTg;
        this.canvas.style.opacity = this.dirtyTg ? "0.999" : "1";
        window.__t154flush = (window.__t154flush || 0) + 1;
    }

    detectGauge() {
        const urls = [];
        try { urls.push(this.getAttribute("Url")); } catch (e) { }
        try { urls.push(this.getAttribute("url")); } catch (e) { }
        try { urls.push(window.location.href); } catch (e) { }
        for (const u of urls) {
            if (!u) continue;
            if (/gauge=(efb|1)\b/i.test(u)) return 1;
            if (/gauge=(panel|0)\b/i.test(u)) return 0;
        }
        return 0;
    }
    setSize(w, h) {
        if (this.canvas.width === w && this.canvas.height === h) return;
        this.canvas.width = w;
        this.canvas.height = h;
        this.ctx = this.canvas.getContext("2d");
        this.tileSeq = {};
    }

    drawOffline() {
        if (!this.ctx) this.ctx = this.canvas.getContext("2d");
        const c = this.ctx, W = this.canvas.width, H = this.canvas.height;
        c.clearRect(0, 0, W, H);
        let cx = W / 2, cy = H / 2, size = this.gaugeIdx ? 96 : 140;
        if (!this.gaugeIdx) {
            // packaged Panel.png crop (3072 x 2048) sits at the bottom left of the 4096 x 3096 texture, as gfx draws it
            if (this.bg && this.bg.complete && this.bg.naturalWidth) c.drawImage(this.bg, 0, H - 2048, 3072, 2048);
            cx = 1536; cy = H - 1024;
        } else {
            c.fillStyle = "#101010";
            c.fillRect(0, 0, W, H);
        }
        this.banner(cx, cy, size);
        if (!this.gaugeIdx) this.banner(3073, 1026, 110);   // also on the PA-3 / centre screen area of the texture
    }
    // "not running" banner: dark box, amber frame and text, never a black screen
    banner(cx, cy, size) {
        const c = this.ctx, l1 = "Tu-154M Systems not running", l2 = "Tu154M_Systems.exe - retrying every 2 s";
        c.textAlign = "center";
        c.textBaseline = "middle";
        c.font = "bold " + size + "px Arial, sans-serif";
        const bw = Math.min(this.canvas.width - 20, c.measureText(l1).width + size * 1.2), bh = size * 2.6;
        c.fillStyle = "rgba(20,20,20,0.92)";
        c.fillRect(cx - bw / 2, cy - bh / 2, bw, bh);
        c.lineWidth = size / 12;
        c.strokeStyle = "#ffb000";
        c.strokeRect(cx - bw / 2, cy - bh / 2, bw, bh);
        c.fillStyle = "#ffb000";
        c.fillText(l1, cx, cy - size * 0.45);
        c.font = Math.round(size * 0.45) + "px Arial, sans-serif";
        c.fillStyle = "#d0d0d0";
        c.fillText(l2, cx, cy + size * 0.7);
    }

    connect() {
        this.retryAt = Date.now() + 2000;
        let ws;
        try {
            ws = new WebSocket("ws://127.0.0.1:" + T154BridgeCore.PORT + "/" + (this.gaugeIdx ? "efb" : "panel"));
        } catch (e) { this.ws = null; return; }
        ws.binaryType = "arraybuffer";
        this.ws = ws;
        this.live = false;
        this.tileSeq = {};
        this.q = [];
        const self = this;
        const URLc = window.URL || window.webkitURL;
        const first = () => { if (!self.live) { self.live = true; self.ctx.clearRect(0, 0, self.canvas.width, self.canvas.height); } };
        this.stream = new T154BridgeCore.Stream({
            hello(g, w, h) { self.setSize(w, h); },
            buffer(w, h) { return new Uint8Array(w * h * 4); },   // not used: the server sends PNG / SOLID to us
            tile() { },
            solid(x, y, w, h, r, g, b, a) {
                if (self.ws !== ws) return;
                first();
                self.tileSeq[x + "," + y] = ++self.seq;
                self.q.push({ ws: ws, x: x, y: y, w: w, h: h, a: a, style: "rgba(" + r + "," + g + "," + b + "," + (a / 255) + ")" });
            },
            png(x, y, w, h, bytes) {
                if (self.ws !== ws) return;
                const key = x + "," + y, my = ++self.seq;
                self.tileSeq[key] = my;
                let url;
                try { url = URLc.createObjectURL(new Blob([bytes], { type: "image/png" })); } catch (e) { return; }
                const img = new Image();
                img.onload = () => {
                    URLc.revokeObjectURL(url);
                    if (self.ws !== ws || self.tileSeq[key] !== my) return;   // superseded / reconnected
                    first();
                    self.q.push({ ws: ws, img: img, key: key, seq: my, x: x, y: y, w: w, h: h });
                };
                img.onerror = () => { URLc.revokeObjectURL(url); };
                img.src = url;
            },
            frame() { },
        });
        ws.onopen = () => { try { ws.send(T154BridgeCore.fullRequest(this.gaugeIdx, T154BridgeCore.FULL_PNG)); } catch (e) { } };
        ws.onmessage = (e) => { if (this.ws === ws && e.data instanceof ArrayBuffer) this.stream.handle(e.data); };
        ws.onerror = () => { };
        ws.onclose = () => {
            if (this.ws !== ws) return;
            this.ws = null;
            this.live = false;
            this.retryAt = Date.now() + 2000;
            this.drawOffline();
            setTimeout(() => { if (!this.ws && Date.now() >= this.retryAt) this.connect(); }, 2100);
        };
    }

    hookMouse() {
        const M = T154BridgeCore.MOUSE;
        const send = (kind, e, flags) => {
            if (!this.ws || this.ws.readyState !== 1) return;
            const r = this.canvas.getBoundingClientRect();
            if (!r.width || !r.height) return;
            const x = (e.clientX - r.left) * this.canvas.width / r.width, y = (e.clientY - r.top) * this.canvas.height / r.height;
            try { this.ws.send(T154BridgeCore.mouse(this.gaugeIdx, kind, x, y, flags)); } catch (err) { }
        };
        // listen on the whole document (capture): the 3D cockpit cursor targets whatever element of the VCockpit page is
        // under it (02/12 live: canvas-only listeners got 0 events); coordinates come from the canvas rect either way
        const el = document;
        const count = (k) => { window.__t154mouse = window.__t154mouse || {}; window.__t154mouse[k] = (window.__t154mouse[k] || 0) + 1; };
        el.addEventListener("mousedown", (e) => {
            count("down");
            if (e.button === 2) { send(0, e, M.RIGHTSINGLE); return; }
            if (e.button !== 0) return;
            this.held = true;
            send(0, e, M.LEFTSINGLE);
        }, true);
        el.addEventListener("mouseup", (e) => { count("up"); if (e.button === 0 && this.held) { this.held = false; send(1, e, M.LEFTRELEASE); } }, true);
        el.addEventListener("mouseleave", (e) => { if (this.held) { this.held = false; send(1, e, M.LEFTRELEASE); } }, true);
        el.addEventListener("mousemove", (e) => { count("move"); send(2, e, this.held ? M.LEFTDRAG : M.MOVE); }, true);
        el.addEventListener("wheel", (e) => { count("wheel"); send(3, e, e.deltaY < 0 ? M.WHEEL_UP : M.WHEEL_DOWN); }, true);
        el.addEventListener("contextmenu", (e) => e.preventDefault(), true);
    }
}
registerInstrument("t154-bridge", T154Bridge);
