# Tu-154M toolbar menu (MSFS 2024 InGamePanel)

A modern toolbar panel with five pages: Load & Balance, Aircraft, Cockpit, Sound and Settings.
It is plain HTML, CSS and JS for Coherent GT, so it uses flexbox only: no CSS grid, no `gap`, no tables and no emoji.
The panel talks to the aircraft **only through `T154M_*` L:vars**. The module side is `native/src/sys/efb/menu.cpp`
(`T154_SYSTEM efb_menu`, order 284). It reuses the EFB logic:

- load & balance and LOAD NOW in `lb.cpp`;
- startup states in `startup.cpp`;
- ground services, prefs, sound and language in `efb_state.cpp` / `menu.cpp`;
- failures in `fail.cpp`.

Staged here only. Nothing in `project/` was touched; the coordinator integrates and deploys.

## Files

```
PackageSources/
  InGamePanels/t154m-menu.xml                    panel definition (PANEL_T154M_MENU, 760 x 820)
  html_ui/icons/toolbar/ICON_TOOLBAR_T154M.svg   toolbar icon
  html_ui/InGamePanels/T154M_Menu/
    T154M_Menu.html / .css / .js                 the panel
    dev_stub.js                                  DESKTOP TEST ONLY (see below)
```

### Install notes (for the coordinator)

- Copy `InGamePanels/` and `html_ui/` into the package's PackageSources.
- Add an asset group of type `SPB` for `InGamePanels/` (source `PackageSources/InGamePanels/`, output `InGamePanels/`).
- `html_ui/` goes through the existing Copy group.
- **FIXED 03/12:** MSFS reads the panel definition from ATTRIBUTES (`id`, `Name`, `url="html_ui/..."` without coui://, `icon`, sizes in screen-height % units); the child-element form showed the button but never loaded the page. Old note: the format of `t154m-menu.xml` follows the classic `<ToolBarItem>`/`<InGamePanel>` layout of the SDK
  samples. No SDK schema could be checked offline, and the stock `.spb` files are compressed. If fspackagetool rejects
  it, compare it with the SDK sample `InGamePanels` project (`MyInGamePanel`) and keep the PanelID / Url / Icon values.
- `dev_stub.js` can ship. It is loaded **only when `window.SimVar` is undefined**, which never happens in the sim
  because the panel loads `/JS/simvar.js` first. Leaving it out of the copy is also fine.

## L:var contract

### Commands (panel → module)

1. The panel writes `L:T154M_ARG` and `L:T154M_ARG2`.
2. It then writes `L:T154M_CMD = code`.
3. The module reads all three in one tick, runs the command once, and writes `L:T154M_CMD = 0`.
4. The panel queues further commands until it reads 0. After 1.5 s it gives up and sends the next one anyway.

Weights are always kg. The panel converts them for its lb display.

| code | command | ARG | ARG2 |
|---|---|---|---|
| 1 | PAX | passengers | cabin zone 0..4 (I, II, IV, V, VI: 18/44/48/42/14 seats) |
| 2 | CARGO | kg | hold 0/1 (max 12 900 / 10 400) |
| 3 | KITCHEN | galley kg | – |
| 4 | CABIN | cabin crew 0..8 | – |
| 5 | PRESET | 0 empty, 1 25 %, 2 50 %, 3 75 %, 4 100 % | – |
| 6 | FUEL | block fuel kg (planned into tanks, 3 000..39 750) | – |
| 7 | TANK | kg | tank 0..5 = 1, 4, 2L, 2R, 3L, 3R |
| 8 | LOAD_NOW | – | – |
| 9 | LOAD_SLOW | progressive boarding (load_panel slow button) | – |
| 20 | STARTUP | 0 cold & dark, 1 turnaround, 2 ready | – |
| 21 | STARTUP_CANCEL | – | – |
| 22 | STARTUP_DEFAULT | −1 none, 0..2 state applied on load | – |
| 23 | DOOR | 0/1 | door 0..6 (custom_slider index) |
| 24 | GPU | 0/1 | – |
| 25 | CHOCKS | 0/1 | – |
| 26 | STAIRS | 0/1 | 1 front, 2 rear |
| 27 | GND_PRESET | 0 arrival, 1 full turnaround, 2 ready for pushback, 3 overnight | – |
| 28 | SERVICE | 0/1 | 0 fuel truck, 1 catering, 2 sensor covers, 3 engine covers |
| 29 | DEICE_TYPE | fluid 0..4 = I, II, III, IV, I+IV (ignored while running) | – |
| 30 | DEICE_START | – (only stopped on ground, chocks removed) | – |
| 40 | LOOK | 0 standard, 1 PL beige | – |
| 41 | AVATARS | 0/1 | – |
| 42 | EFB_SHOWN | 0/1 | – |
| 43 | TABLET | 0/1 (old iPad instead of the laptop) | – |
| 44 | FLTNO | flight number packed in base 37 (see below) | – |
| 45 | CABIN_LIGHT | 0/1 | 0 main, 1 side, 2 standby |
| 46 | LOADSCREEN | 0/1 | – |
| 47 | AVIONICS | 0 KLN 90B, 3 GTN 750 + KAV-485, 4 UNS-1 + KAV-485 (`show_gns`) | – |
| 48 | SYNC_BARO | 0 off, 1 from captain, 2 from F/O (closed-loop `t154cfg/changesyncbaro`) | – |
| 49 | SYNC_LIGHTS | same, `t154cfg/changesynclights` | – |
| 50 | NOSEWHEEL | 0 yaw axis, 1 tiller axis (`have_pedals`) | – |
| 51 | THRO_SPREAD | 0..1, step 0.1 | – |
| 52 | REALISM | 0/1 | 0 ear effect, 1 slow vario, 2 camera shake, 3 altimeters, 4 door icing, 5 airflow regulator |
| 53 | GND_VEH | 0 default, 1 Soviet, 2 military (closed-loop `t154cfg/changetech`) | – |
| 54 | AUTOLADDER | 0/1 | – |
| 55 | ANTENNA | 0/1 | – |
| 60 | ACFT_VOL | 0..1 | – |
| 61 | CREW_VO | 0/1 | – |
| 62 | EFB_VOL | 0..1 | – |
| 63 | CALLOUT_VOL | 0..2 | – |
| 64 | VOICE_LANG | 0 auto, 1 RU, 2 EN, 3 PL | – |
| 80 | EFB_LANG | 0 RU, 1 EN, 2 PL | – |
| 81 | FAIL_LEVEL | 0 off, 1 low, 2 medium, 3 high | – |
| 82 | SAVE_CFG | save livery options (`t154cfg/savecfg`) | – |

**FLTNO packing.** The flight number has up to 4 characters, the same as the xp154 pedestal flight card. Each
character is a base-37 digit: 0 = blank, 1..10 = '0'..'9', 11..36 = 'A'..'Z'. The most significant character comes
first and the value is right-padded with blanks.

### Status (module → panel)

The module publishes the status L:vars at 5 Hz and writes each one only when its value changes. Their names are in
`ST_N[]` in `menu.cpp`.

- **Link**
  - `T154M_MENU_READY`: 1 while the module runs. The panel shows "aircraft module not running" otherwise.
- **Plan**
  - `ST_PAX_1..5`, `ST_CARGO_1/2`, `ST_KITCHEN`, `ST_CABIN`.
  - `ST_TANK_1..6` (same order as TANK) and `ST_FUEL_PLAN`.
  - `ST_ZFW`, `ST_TOW`.
  - `ST_CG_ZFW / TO / CR / LD` in % MAC.
  - `ST_STAB_TO`: 0 fwd (< 24 %), 1 ctr, 2 aft (≥ 32 %).
- **Boarding**
  - `ST_BOARDING`.
  - `ST_PAX_PROG / CARGO_PROG / FUEL_PROG` in 0..100.
- **Live** (what the simulator actually holds)
  - `LIVE_ZFW / TOW / FUEL / PAX / CARGO / CG`.
  - `LIVE_TANK_1..6`.
- **Startup**
  - `ST_STARTUP_BUSY / KIND / PROG` (PROG is 0..1).
  - `ST_STARTUP_DEFAULT`, `ST_CAN_APPLY`.
  - `ST_ENG_RUN` (count), `ST_APU`, `ST_BATT`, `ST_PARKED`.
- **Ground**
  - `ST_DOOR_0..6`, `ST_GPU`, `ST_CHOCKS`, `ST_STAIRS_1/2`, `ST_SVC_0..3`.
- **Cockpit**
  - `ST_LOOK`, `ST_LOOK_BUSY`.
  - `ST_AVATARS`, `ST_EFB_SHOWN`, `ST_TABLET`.
  - `ST_FLTNO` (packed), `ST_CABIN_LIGHT_0..2`, `ST_LOADSCREEN`.
- **Sound and settings**
  - `ST_ACFT_VOL`, `ST_CREW_VO`, `ST_EFB_VOL`, `ST_CALLOUT_VOL`, `ST_VOICE_LANG`.
  - `ST_EFB_LANG`, `ST_FAIL_LEVEL`.
- **Added 03/12**
  - `ST_DEICE_TYPE / RUN / TIME` (treatment min) `/ HOLD` (holdover min) `/ CAN / WAS` (last fluid 1..5).
  - `ST_AVIONICS` (0/3/4), `ST_SYNC_BARO`, `ST_SYNC_LIGHTS`, `ST_NOSEWHEEL`, `ST_THRO_SPREAD`, `ST_REAL_0..5`, `ST_GND_VEH`, `ST_AUTOLADDER`, `ST_ANTENNA`.

All CG values follow the xp154 real-CG rules: empty aircraft at 45 % MAC, and
% MAC = 45 + cg_offset_z / 0.052845 (`lb.cpp`).

## Panel-only prefs

The weight unit (kg/lb), the accent colour and the last tab are panel-only prefs. They are stored with
`SetStoredData("T154M_MENU_PREFS")`, with `localStorage` as the fallback. Everything else lives in the aircraft:

- EFB prefs: `\work\efb_win.txt`;
- avatars: `\work\t154m_menu.txt`;
- startup default: `\work\efb_startup.txt`.

## Desktop test

Serve `PackageSources/html_ui/` over http (any static server) and open `/InGamePanels/T154M_Menu/T154M_Menu.html` at
760 x 820. With no `SimVar`, `dev_stub.js` provides a fake L:var store and a toy module. It implements every command
and animates boarding, startup and the look switch. Its CG numbers are **not** the aircraft's; it exists only so that
every control can be clicked.

Tested on 02/12 in a Chromium pane at 760 x 820. All five pages rendered. These worked:

- the preset fill;
- the over-limit ZFW shown in red;
- progressive boarding bars;
- the two-tap state Apply, then job progress and Cancel;
- the toggles;
- the flight number and look switch;
- the volume sliders;
- the kg/lb switch and accent colour, both persisting across a reload.

Not tested in Coherent GT / MSFS: rules forbid sim use for this stream.
