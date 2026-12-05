# Tu-154M systems bridge (02/12 18:15) - external-app style external systems app

USER DECISION 02/12 ~18:10: "as little as possible in the wasm. Move everything externally: if you click a button,
the systems app analyses it and sends the result back to the sim (like other external systems apps)". Option A + this = **no wasm at all**.
The old "native WASM only, no bridges" rule is removed. The native C++ core and systems stay the code base
(no Lua, no emulation of tu154). The final install is built only after the user says go.

## Architecture

```
 MSFS 2024                                          Tu154M_Systems.exe (x64, started by exe.xml)
 ---------                                          -----------------------------------------------
 3D model behaviours  --L:T154C_* clicks-------->   SimConnect client (bridge/sc_*)
 SimVars / K events   <--A:/L: writes, K events--      implements the MSFS wasm API the module already uses
                      --A:/E: vars per sim frame->     (fsVars*, gauges.h named vars, execute_calculator_code via rpn,
                                                        key-event hook, fsIO -> disk, fsNetwork -> WinHTTP, TCAS)
                                                     native core + ALL systems (src/core, src/sim, src/sys) unchanged
 VCockpit01/02 = HTML gauges                         gfx (src/gfx) renders both gauges in software (desk_render)
   T154Bridge.html?gauge=panel|efb  <--ws tiles--    view stream (bridge/view_*): 64x64 dirty tiles, QOI, WebSocket
   canvas putImageData, offline overlay  --mouse-->    127.0.0.1:47155 (EFB pop-out mouse -> gfx mouse hook)
 InGamePanel menu (T154M_* L:vars, unchanged)
```

- Clicks: the model writes L:vars (T154C_*, T154_TOUCH_*) exactly as today; the exe reads them through SimConnect,
  the systems react, results go back as L:vars / A:var writes / K events. Nothing evaluates in the sim.
- Sim inputs: every A:/E: var the module registers is subscribed in one data definition (period SIM_FRAME,
  rebuilt when new ids appear); hardware throttle / gear keys through a maskable SimConnect notification group.
- Timing: core_frame runs on the SimConnect frame event (dt from sim time), pause from system state; the same
  load gate (camera state 2..10 for 90 frames) and only while the loaded aircraft is the tu154 Tu-154M.
- Files: read straight from the installed package folder (Community\tu154-tu154m\html_ui\...\SASL), no fsIO.
  Nav data stays private: never logged, never sent anywhere.
- Lifecycle: exe.xml starts the exe with MSFS; single-instance mutex; retries SimConnect open; idles while another
  aircraft is loaded; exits on SIMCONNECT_RECV_ID_QUIT. Logs: %LOCALAPPDATA%\Tu154M_Systems\logs (rotating).
- No connection: the HTML gauges show the panel background + "SYSTEMS OFFLINE"; the aircraft flies as a plain
  airframe. The wasm module files stay in the package (unreferenced) for rollback only.

## Interfaces (fixed - change only through CORE)

- `native/bridge/simlink.h` (CORE): `SimLink` = the only SimConnect boundary (open/close, define/subscribe vars,
  set vars, transmit events, notification group, system state, dispatch). Real impl `sc_link.cpp` (SC), mock
  `test/bridge/mock_link.cpp` (TEST) driven by the desk world/scenarios -> offline twin runs of the exe.
- `native/bridge/sc_api.cpp` (SC): the MSFS wasm API symbols (same set as test/desk/msfs_mock.cpp) on SimLink.
- `native/bridge/view.h` (CORE): `view_frame(gauge, const uint8_t *rgba, int w, int h, int stride)` after each
  gfx draw; `view_mouse_poll()` -> gfx mouse hook. Impl view_*.cpp (VIEW).
- WS protocol (VIEW owns, documented in bridge/PROTOCOL_VIEW.md): binary messages, little endian:
  `u8 type(1=tiles) u8 gauge u16 count, then per tile: u16 x u16 y u16 w u16 h u8 enc(0 raw RGBA, 1 QOI) u32 len, bytes`;
  `type 2 = full-frame request (client)`, `type 3 = mouse (client): u8 gauge u8 kind f32 x f32 y u32 flags`.

## Streams (ownership)

| stream | session | owns | done when |
|---|---|---|---|
| BR-CORE | this (CORE) | BRIDGE.md, bridge/host_main.cpp, simlink.h, view.h, build/build_bridge.cmd, exe.xml + install script, package/panel.cfg switch, final gates | exe builds, offline twin + view gates PASS, install script ready |
| BR-SC | new: bridge-simconnect | bridge/sc_link.cpp, bridge/sc_api.cpp, bridge/sc_keys.cpp, bridge/sc_tcas.cpp, bridge/files_net.cpp | every MSFS API symbol the module imports is implemented over SimLink; no symbol left unresolved |
| BR-VIEW | native-gfx | bridge/view_*.cpp, bridge/PROTOCOL_VIEW.md, project html_ui/Pages/VCockpit/Instruments/TU154M/Bridge/* | tiles at <= 33 ms per panel frame in the exe, HTML gauge renders a recorded stream 1:1 in a browser |
| BR-TEST | native-test | test/bridge/* (mock_link, ws client, gates) | exe vs desk twin 2582/2582 L:vars; ws frames == desk renders; perf + bandwidth report |
| SND/EFB/AVX | existing sessions, on request | their sources only if something needs a non-API path | n/a |

Rules: one owner per file; requests via native/requests_<STREAM>.md; NEVER install/deploy (CORE does it after the
user's go); MSFS sim lock (Documents\MSFS_SIM_LOCK.txt) - streams do not launch MSFS; tu154-M / Aircraft folders are
read-only; Opus 5.5 only.
