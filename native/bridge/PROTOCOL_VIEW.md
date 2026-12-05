# View stream protocol (BR-VIEW, v1, 02/12)

Tu154M_Systems.exe renders the gauges in software (src/gfx/desk_render.cpp) and sends them to the thin HTML gauges
(`html_ui/Pages/VCockpit/Instruments/TU154M/Bridge/T154Bridge.html?gauge=panel|efb`). Implementation:
`bridge/view_ws.cpp` (WebSocket), `bridge/view_stream.cpp` (tiles), decoder `Bridge/T154BridgeCore.js` (gauge + tests).

## Transport
- WebSocket (RFC 6455) on **127.0.0.1:47155**, loopback only, at most 8 clients. Path selects the gauge:
  `/panel` (or anything else) = gauge 0, `/efb` (or `gauge=1`) = gauge 1. A plain HTTP GET gets a one-line status.
- Server frames: unfragmented, unmasked binary. Client frames: masked binary (as browsers send), close, ping.
- All integers little endian. Gauge 0 = panel 4096 x 3096, gauge 1 = EFB 1536 x 1536. Pixel y is down (row 0 = top).

## Server -> client
**HELLO** (on connect, 10 bytes): `u8 0 | u8 gauge | u16 width | u16 height | u16 tile (64) | u8 version (1) | u8 flags (0)`

**TILES** (header 10 bytes, then `count` tile records):
`u8 1 | u8 gauge | u16 count | u32 frame | u8 flags (bit0 = last message of this frame) | u8 0`
tile record: `u16 x | u16 y | u16 w | u16 h | u8 enc | u32 len | len bytes`
- `x, y` multiples of 64; `w, h` = 64 except at the right / bottom edge (panel: last row h = 24).
- Pixels are **straight-alpha RGBA8** (canvas ImageData order).
- `enc 0` RAW: w*h*4 bytes. `enc 1` QOI: the QOI chunk stream for w*h pixels (qoiformat.org) **without** the 14-byte
  header and the 8-byte end marker; decoder state (index, previous pixel = 0,0,0,255) starts fresh per tile.
  `enc 2` SOLID: 4 bytes RGBA, the whole tile.
  `enc 3` PNG: a complete PNG file (RGBA8, straight alpha, filter 0, one fixed-Huffman deflate block), only for
  clients that asked for it (FULL flags bit0). PNG clients get only SOLID and PNG tiles; others only RAW / QOI / SOLID.
- A frame is cut into messages of about 1 MB; only the last one has flags bit0. A frame with no changed tile sends
  nothing.

## Client -> server
- **FULL** `u8 2 | u8 gauge [| u8 flags]`: resend every tile with the next frame (the server also does this for every new
  connection). flags bit0 = send this client PNG tiles (enc 3) from now on (the MSFS gauge: Coherent GT 2.0 ignores
  `putImageData` and cannot `getImageData`). Without the byte: RAW / QOI (test clients, BR-TEST gate).
- **MOUSE** (15 bytes) `u8 3 | u8 gauge | u8 kind | f32 x | f32 y | u32 flags`: gauge px (y down), kind 0 down / 1 up /
  2 move / 3 wheel (informational), flags = MSFS `MOUSE_*` bits (LEFTSINGLE 1<<29, LEFTRELEASE 1<<17, LEFTDRAG 1<<23,
  MOVE 1<<22, RIGHTSINGLE 1<<31, WHEEL_UP 1<<14, WHEEL_DOWN 1<<13). The host reads them with `view_mouse()` and
  calls the gauge mouse callback (right click on the EFB = rotate, as in the wasm build).

## Server behaviour (view.h)
- `view_frame()` hashes every 64x64 tile (64-bit, 4 lanes); a changed hash gets a new generation number. Each
  client keeps the generation it last received per tile and gets the tiles that differ, encoded from the **current**
  frame. Encoded tiles are cached per generation, so N clients cost one encode.
- Back-pressure: a client with more than 4 MB queued skips frames; when it catches up it gets every tile that changed
  meanwhile, from the newest frame (fewer frames, never stale pixels). Sockets are non-blocking; `view_poll()` writes.
- Input buffer: the GFX framebuffer from `stub_fb_premul()` (premultiplied; detected by pointer and un-premultiplied
  per sent tile only) or any straight-alpha RGBA8 buffer (e.g. `stub_read_rgba8()`).
- Tiles are sent only when a frame is rendered: the host renders a gauge at 30 Hz while `view_clients(g) > 0`.

## Gauge behaviour (T154Bridge.js)
- Canvas at texture size. Sends FULL with flags 1 (PNG). SOLID tile: `clearRect` (alpha < 255) + `fillRect`. PNG tile:
  Blob -> object URL -> `Image` -> onload: `clearRect` + `drawImage`, URL revoked. A per-position sequence number keeps
  a late onload from overwriting a newer tile. No ImageData anywhere.
- On connect: FULL request. Until the first tile (and after a disconnect): panel = packaged `SASL/assets/panel_bg.png`
  at its place (0, 1048, 3072 x 2048) + a "Tu-154M Systems not running" banner (also on the PA-3 area); EFB = dark grey + the banner. Reconnects every 2 s.
- Mouse: DOM events of the pop-out window (`isInteractive`), mapped to gauge px, sent as MOUSE.
- Canvas note: a 2D canvas stores premultiplied alpha, so translucent pixels may read back +-1 through getImageData;
  opaque pixels are exact.
