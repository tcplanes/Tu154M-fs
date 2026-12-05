// Tu-154M systems bridge (BR-VIEW): view stream protocol + tile decoder (native/bridge/PROTOCOL_VIEW.md).
// Shared by the MSFS gauge (T154Bridge.js) and the offline tests (node: native/gfx/tools/view_replay.js).
// No DOM, no MSFS APIs here.
var T154BridgeCore = (function () {
  "use strict";
  var MSG_HELLO = 0, MSG_TILES = 1, MSG_FULL = 2, MSG_MOUSE = 3;
  var ENC_RAW = 0, ENC_QOI = 1, ENC_SOLID = 2, ENC_PNG = 3;

  // headerless QOI chunk stream -> out (RGBA bytes, n pixels)
  function qoi(src, p, end, out, n) {
    var idx = new Uint8Array(256), r = 0, g = 0, b = 0, a = 255, run = 0, o = 0, n4 = n * 4;
    while (o < n4) {
      if (run > 0) run--;
      else if (p < end) {
        var b1 = src[p++];
        if (b1 === 0xfe) { r = src[p++]; g = src[p++]; b = src[p++]; }
        else if (b1 === 0xff) { r = src[p++]; g = src[p++]; b = src[p++]; a = src[p++]; }
        else {
          var tag = b1 & 0xc0;
          if (tag === 0x00) { var k = b1 << 2; r = idx[k]; g = idx[k + 1]; b = idx[k + 2]; a = idx[k + 3]; }
          else if (tag === 0x40) { r = (r + ((b1 >> 4) & 3) - 2) & 255; g = (g + ((b1 >> 2) & 3) - 2) & 255; b = (b + (b1 & 3) - 2) & 255; }
          else if (tag === 0x80) {
            var b2 = src[p++], vg = (b1 & 0x3f) - 32;
            r = (r + vg - 8 + ((b2 >> 4) & 15)) & 255; g = (g + vg) & 255; b = (b + vg - 8 + (b2 & 15)) & 255;
          } else run = b1 & 0x3f;
        }
        var h = ((r * 3 + g * 5 + b * 7 + a * 11) & 63) << 2;
        idx[h] = r; idx[h + 1] = g; idx[h + 2] = b; idx[h + 3] = a;
      }
      out[o] = r; out[o + 1] = g; out[o + 2] = b; out[o + 3] = a;
      o += 4;
    }
  }

  // sink: { hello(gauge, w, h, tile), buffer(w, h) -> RGBA byte array (length >= w*h*4),
  //         tile(x, y, w, h, buf), frame(gauge, frameNo) }  (frame = last message of a frame applied)
  // optional: png(x, y, w, h, bytes) for enc 3 (a complete PNG file, a view into the message) and
  //           solid(x, y, w, h, r, g, b, a) for enc 2 - when present, these tiles are not decoded into buffer()
  function Stream(sink) { this.sink = sink; this.gauge = -1; this.w = 0; this.h = 0; this.messages = 0; this.tiles = 0; this.bytes = 0; }
  Stream.prototype.handle = function (ab) {
    var u8 = ab instanceof Uint8Array ? ab : new Uint8Array(ab), dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength);
    this.messages++; this.bytes += u8.length;
    if (u8.length < 2) return;
    var type = u8[0];
    if (type === MSG_HELLO) {
      this.gauge = u8[1]; this.w = dv.getUint16(2, true); this.h = dv.getUint16(4, true);
      this.sink.hello(this.gauge, this.w, this.h, dv.getUint16(6, true), u8[8]);
      return;
    }
    if (type !== MSG_TILES || u8.length < 10) return;
    var count = dv.getUint16(2, true), frame = dv.getUint32(4, true), last = u8[8] & 1, p = 10;
    for (var i = 0; i < count && p + 13 <= u8.length; i++) {
      var x = dv.getUint16(p, true), y = dv.getUint16(p + 2, true), w = dv.getUint16(p + 4, true), h = dv.getUint16(p + 6, true);
      var enc = u8[p + 8], len = dv.getUint32(p + 9, true);
      p += 13;
      if (enc === ENC_PNG || (enc === ENC_SOLID && this.sink.solid)) {
        if (enc === ENC_PNG) { if (this.sink.png) this.sink.png(x, y, w, h, u8.subarray(p, p + len)); }
        else this.sink.solid(x, y, w, h, u8[p], u8[p + 1], u8[p + 2], u8[p + 3]);
        p += len;
        this.tiles++;
        continue;
      }
      var buf = this.sink.buffer(w, h), n = w * h;
      if (enc === ENC_SOLID) {
        var c0 = u8[p], c1 = u8[p + 1], c2 = u8[p + 2], c3 = u8[p + 3];
        for (var o = 0; o < n * 4; o += 4) { buf[o] = c0; buf[o + 1] = c1; buf[o + 2] = c2; buf[o + 3] = c3; }
      } else if (enc === ENC_QOI) qoi(u8, p, p + len, buf, n);
      else for (var q = 0; q < n * 4; q++) buf[q] = u8[p + q];
      p += len;
      this.sink.tile(x, y, w, h, buf);
      this.tiles++;
    }
    if (last) this.sink.frame(u8[1], frame);
  };
  // flags bit0 = send tiles as PNG (enc 3) - the MSFS gauge: Coherent GT ignores putImageData
  function fullRequest(gauge, flags) { return flags ? new Uint8Array([MSG_FULL, gauge, flags]) : new Uint8Array([MSG_FULL, gauge]); }
  // kind: 0 down, 1 up, 2 move, 3 wheel (informational); flags = MSFS MOUSE_* bits; x, y gauge px, y down
  function mouse(gauge, kind, x, y, flags) {
    var b = new ArrayBuffer(15), dv = new DataView(b);
    dv.setUint8(0, MSG_MOUSE); dv.setUint8(1, gauge); dv.setUint8(2, kind);
    dv.setFloat32(3, x, true); dv.setFloat32(7, y, true); dv.setUint32(11, flags >>> 0, true);
    return b;
  }
  var MOUSE = { LEFTSINGLE: 1 << 29, LEFTRELEASE: 1 << 17, LEFTDRAG: 1 << 23, MOVE: 1 << 22, RIGHTSINGLE: 1 << 31, WHEEL_UP: 1 << 14, WHEEL_DOWN: 1 << 13 };
  return { Stream: Stream, qoi: qoi, ENC_PNG: ENC_PNG, FULL_PNG: 1, fullRequest: fullRequest, mouse: mouse, MOUSE: MOUSE, PORT: 47155 };
})();
if (typeof module !== "undefined") module.exports = T154BridgeCore;
