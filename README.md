**When updating, please remove "tu154m-fs-native" from Community first.**

<p align="center"><img src="docs/images/banner.png" alt="Tu-154M for Microsoft Flight Simulator 2020 and 2024" width="100%"></p>

<p align="center">
  <b>Tu154M-fs</b> &nbsp;·&nbsp; a free, open-source Tupolev Tu-154M for Microsoft Flight Simulator 2020 and 2024<br>
  <sub>Native package (every system runs inside the simulator) · GPL-3.0 · community project, not affiliated with any manufacturer or airline</sub><br>
  <b>For home flight simulation only.</b>
</p>

---

## Contents

- [What's inside](#whats-inside)
- [Liveries and paint kit](#liveries-and-paint-kit)
- [Requirements](#requirements)
- [Installation](#installation)
- [First flight](#first-flight)
- [Avionics options: FMS or KLN 90B](#avionics-options-fms-or-kln-90b)
- [Navigation data](#navigation-data)
- [FAQ](#faq)
- [Troubleshooting](#troubleshooting)
- [Uninstall](#uninstall)
- [Building from source](#building-from-source)
- [Use of AI](#use-of-ai)
- [Credits](#credits)
- [License](#license)

## What's inside

<p align="center"><img src="docs/images/features.png" alt="Feature overview" width="100%"></p>

The aircraft is one package, **`tu154m-fs-native`**, for MSFS 2024 or MSFS 2020: 3D model, cockpit, the Blank livery
(also with Polish-cockpit and English-cockpit variants), sounds, panel gauges and the simulation of every system (electrics, hydraulics,
fuel, engines, ABSU, FMS, NVU, radios, EFB). Every system runs **inside the simulator** in a WebAssembly gauge, so
there is nothing else to install or start.

Two avionics fits are included: **FMS + KAV-485** (default) and **KLN 90B + GROZA** (KLN 90B GPS, GROZA weather radar
and SRPBZ terrain warning). The KLN 90B unit itself is a separate free download, see
[Avionics options](#avionics-options-fms-or-kln-90b).

## Liveries and paint kit

One livery comes with the aircraft: **Blank**, a plain white base for your own designs, also as **Blank [PL cockpit]** with the beige Polish cockpit and **Blank [EN cockpit]** with English cockpit labels.

The paint kit is a separate download on the release page (`Tu154M-fs_paintkit_<release>.zip`). It has blank 4096 x 4096 textures, UV wireframe overlays for fuselage, wings, engines and gear, a ready-made example livery folder and a short guide.

### Installing a livery

**MSFS 2024:** a livery package drops its folder into `SimObjects\Airplanes\TU154M_NATIVE\liveries\TU154M\<Livery>` of its own
Community package (with `livery.cfg`, `texture.exterior` and `thumbnail`). Install it like any other Community package.

**MSFS 2020:** MSFS 2020 has no modular liveries. A 2020 livery is its own small Community package that points at the
aircraft:

```
my-tu154-livery\
  layout.json, manifest.json                     (the SDK package tool or a layout generator makes it)
  SimObjects\Airplanes\TU154M_NATIVE_MYLIVERY\
    aircraft.cfg                                 [VARIATION] base_container = "..\TU154M_NATIVE"
                                                 [FLTSIM.0] title = "Tupolev Tu-154M My Airline", texture = "MYLIVERY"
    texture.MYLIVERY\
      fuselage.png.dds, wings.png.dds, ...       (DDS from the MSFS 2020 SDK package tool, not plain PNG)
      texture.cfg                                [fltsim] fallback.1 = ..\..\TU154M_NATIVE\texture
```

1. Make the textures with the paint kit and compile them with the MSFS 2020 SDK (`fspackagetool`), or take a livery that
   was already made for 2020.
2. Put the package folder into the MSFS 2020 `Community` folder next to `tu154m-fs-native` and run
   a layout generator on its `layout.json` if you edited files by hand.
3. Restart MSFS. The livery is a separate variation in the aircraft list.

A livery folder made for MSFS 2024 (`liveries\TU154M\...`) does not load in MSFS 2020 as it is: move its textures into a
`texture.<NAME>` folder as above.

### English cockpit for any livery

The English cockpit labels live in the aircraft package (`texture.EN`); a livery only has to point at them. Liveries
that do not offer an `[EN cockpit]` variant get one with a second livery entry that uses the same exterior:

**MSFS 2024:** next to the livery folder `liveries\TU154M\<Livery>`, add a folder `liveries\TU154M\<Livery>_EN`:

```
<Livery>_EN\
  livery.cfg               copy of the livery's livery.cfg, with  name = "<Livery name> [EN cockpit]"
  thumbnail\               copy of the livery's thumbnail folder
  texture.exterior\
    texture.cfg            [fltsim]
                           fallback.1=..\..\<Livery>\texture.exterior
                           fallback.2=..\..\..\..\common\texture
  texture.interior\
    texture.cfg            [fltsim]
                           fallback.1=..\..\..\..\common\texture.EN
                           fallback.2=..\..\..\..\common\texture
```

Run a layout generator on the livery package's `layout.json` and restart MSFS. The new entry shows in the livery menu.

**MSFS 2020:** in the livery package's `aircraft.cfg`, copy the livery's `[FLTSIM.n]` section to the next free number,
give it a new `title` ending in `[EN cockpit]` and `texture = "MYLIVERY_EN"`, then add a folder `texture.MYLIVERY_EN`
with only this `texture.cfg`:

```
[fltsim]
fallback.1=..\texture.MYLIVERY
fallback.2=..\..\TU154M_NATIVE\texture.EN
fallback.3=..\..\TU154M_NATIVE\texture
```

Run a layout generator on its `layout.json` and restart MSFS.

## Requirements

- Microsoft Flight Simulator **2024** or **2020** (Steam or Microsoft Store edition), Windows 10/11 64-bit
- About 3.5 GB of free disk space
- No navigation data subscription needed. The aircraft uses the simulator's own data, or your Navigraph data inside MSFS if you have it.

Each simulator has its own download. Take the zip whose name ends in your simulator:

| Simulator | Download |
|---|---|
| MSFS 2024 | `Tu154M-fs-native_<release>_MSFS2024.zip` |
| MSFS 2020 | `Tu154M-fs-native_<release>_MSFS2020.zip` |

## Installation

1. Download the zip for your simulator from the [Releases page](../../releases) and close MSFS.
2. Extract the zip. You get a `Community` folder with the aircraft in it:

   ```
   Community\
     tu154m-fs-native\     <- the aircraft: goes into your MSFS Community folder
   ```

3. Copy the folder **`tu154m-fs-native`** from the zip's `Community` folder into your MSFS **Community** folder.
   Copy the folder itself, not its contents, and do not rename it. Do not copy the whole extracted zip folder into
   Community.

   | Simulator | Edition | Default Community folder |
   |---|---|---|
   | MSFS 2024 | Steam | `%APPDATA%\Microsoft Flight Simulator 2024\Packages\Community` |
   | MSFS 2024 | Microsoft Store | `%LOCALAPPDATA%\Packages\Microsoft.Limitless_8wekyb3d8bbwe\LocalCache\Packages\Community` |
   | MSFS 2020 | Steam | `%APPDATA%\Microsoft Flight Simulator\Packages\Community` |
   | MSFS 2020 | Microsoft Store | `%LOCALAPPDATA%\Packages\Microsoft.FlightSimulator_8wekyb3d8bbwe\LocalCache\Packages\Community` |

   If you moved your packages, the real location is the `InstalledPackagesPath` line in `UserCfg.opt`.

4. Start MSFS and select **Tu154M for MSFS**.

**Coming from RC-26 or older:** delete the old packages `tu154m-fs` / `tu154m-2024` from Community (they are no longer supported).

## First flight

1. Spawn at a gate (cold and dark) or on a runway.
2. Open the **Tu-154M** toolbar menu (top bar in MSFS) or the **EFB tablet** in the cockpit:
   - **Cold & dark / Turnaround / Ready** set up the aircraft state in one click.
   - The EFB has route tools, SimBrief import (enter *your own* SimBrief username in the EFB settings), load sheet and aircraft setup.
3. Switches react to the **left mouse button** only. Three-position switches show an **up/down arrow** for the half
   you are pointing at. Knobs and selectors also use the mouse wheel.
4. **Thrust reversers** (engines 1 and 3, on the ground and in the air): idle is a detent. Pulling the throttles back stops at idle; once
   they are at idle, a **new** press of **Decrease throttle (F2)** (pause about a second, holding the key does not do it) deploys them and further presses add reverse thrust; **Increase throttle (F3)** takes reverse off and, at reverse
   idle, stows them. The MSFS *Toggle thrust reverse* / *Hold thrust reverse* bindings work too, and *Cut throttle (F1)*
   stows. The same detent applies on the way out: F3 stops at reverse idle and a new press stows. Reverse deploys the spoilers and leaves the **speedbrake lever** extended, as on the real aircraft: stow it
   after landing, before the next takeoff.
5. The yokes hide the HSI course and heading knobs and part of the lower panel from some angles. Untick **Show yokes**
   in the toolbar menu (cockpit options) to hide them.

## Avionics options: FMS or KLN 90B

Choose the fit in the **Tu-154M** toolbar menu, **Cockpit › Avionics**:

- **FMS + KAV-485** (default): two FMS units, the MFD-640 display and the KAV-485 weather radar.
- **KLN 90B + GROZA**: a KLN 90B GPS, the GROZA weather radar and the SRPBZ terrain awareness and warning system.

The choice is saved and used on the next flight too.

### Installing the KLN 90B

The KLN 90B is **not included** in this aircraft. It is the free **KLN 90B** package by falcon71 (LGPL-3.0). Install
the version that matches your simulator into your Community folder, next to `tu154m-fs-native`:

| Simulator | KLN 90B version | Download |
|---|---|---|
| MSFS 2024 | 2.x (latest: 2.3.0) | [KLN 90B 2.3.0 for MSFS 2024](https://github.com/falcon71/kln90b/releases/tag/kln90b_v2.3.0) |
| MSFS 2020 | 1.x (latest: 1.5.2) | [KLN 90B 1.5.2 for MSFS 2020](https://github.com/falcon71/kln90b/releases/tag/v1.5.2) |

All versions are on the [KLN 90B releases page](https://github.com/falcon71/kln90b/releases). Take the newest release of
the line for your simulator (not a beta). Version 2.x does not run in MSFS 2020, and version 1.x does not run in MSFS
2024. With the wrong version the KLN 90B
shows a start-up self-test error. Without the package, the KLN screen says where to download it.

### GROZA weather radar

The GROZA needs to warm up before it shows a picture: switch it on with the mode selector at **0** and wait about
2 to 3 minutes (a little longer in cold air), then select a mode. If you switch it on directly in a working mode, the
warm-up does not run and the screen stays dark.

### SRPBZ (terrain warning)

The SRPBZ warnings and voice are on by default. They also need the SRPBZ power switch on the overhead. You can switch
the warnings off in the toolbar menu: **Cockpit › SRPBZ (TAWS) warnings**.

## Navigation data

<p align="center"><img src="docs/images/navdata.png" alt="Navigation data flow" width="100%"></p>

The aircraft ships **without** any navigation database. It reads airports, fixes, navaids, airways,
SIDs, STARs and approaches **live from MSFS** when they are needed: the native systems module asks the simulator
directly, with no external app and nothing written to disk. You always fly with the same AIRAC cycle as the simulator:
the built-in data, or Navigraph's if you installed it through the Navigraph Hub.

## FAQ

<details>
<summary><b>How do I switch on the tablet (laptop EFB)?</b></summary>

The EFB is the laptop on its mount in the cockpit. Click its **power** button or its **Windows** button. It boots in
about 5 seconds and then shows the sign-in screen (turn on *Auto-Login* in the EFB settings to skip it). Clicking the
**mount** shows or hides the laptop, and **rotate** turns it towards you. You can also show or hide it in the toolbar
menu: **Cockpit › EFB / laptop › Laptop on its mount**. Most EFB functions (load, ground services, aircraft state) are
also in the **Tu-154M** toolbar menu, so you can use the menu instead of the laptop.
</details>

<details>
<summary><b>The yokes are in the way. How do I hide them?</b></summary>

Open the **Tu-154M** toolbar menu, go to **Cockpit › Lights &amp; crew** and untick **Show yokes**. Both yokes disappear,
and you can reach the HSI course and heading knobs and the lower panel. The controls still work the same way.
</details>

<details>
<summary><b>How do I fly a route with the FMS (LNAV through the autopilot)?</b></summary>

The FMS computes the route. The ABSU follows it **laterally** in its НВУ mode. There is no VNAV coupling: you fly
altitude and speed with the ABSU pitch modes and the autothrottle. The PATH VNAV page is advisory only.

**1. Power up and initialise**
- The two FMS units come on by themselves once the 27 V buses and the СНС (GPS) power toggle on the overhead are on.
  **Ready** in the toolbar menu does all of this. **ON/OFF DIM** sets the brightness, or puts a unit to standby.
- On the **INIT** page, check the position and time, then press **ACCEPT**.

**2. Build the flight plan** (on the captain's FMS, or on CDU 2)
- **Fastest:** in the EFB **SimBrief** app, press **Route to the FMS (datalink)**. Then accept the route on the
  FMS when **ROUTE RCVD** appears (the datalink menu, **FPL UPLINK** page).
- **By hand:**
  1. Press **FPL**. Type the departure airport and press the LSK of the first line.
  2. Add each waypoint the same way, ending with the destination airport. Delete any discontinuity.
  3. Press **MENU** on the FPL page to open **FPL MENU**. Under **DEPART**, choose the runway and SID. Under
     **ARRIVE**, choose the STAR and approach.
- Check the route on the MFD-640 map and on the FPL page (the active waypoint is magenta).

**3. Couple the autopilot**
1. Set the **НВУ–СНС** toggle on the main panel to **СНС** (FMS). At **НВУ**, the ABSU follows the old NVU instead.
2. On the pedestal, set the **NVU SOURCE** switch to **FMS 1** or **FMS 2**: the unit that drives the autopilot.
3. Engage the ABSU: the **КРЕН** (roll) and **ТАНГАЖ** (pitch) channel switches on, then **СТАБ**.
4. Switch **НАВИГ** (navigation) on, with the turn handle centred.
5. Press **НВУ**. The aircraft turns onto the active leg, and the **СНС** lamp shows that it follows the FMS. It flies
   fly-by turns, procedure legs, direct-tos and holds.
6. Leave the mode with **ЗК** (heading), the turn handle, **СБРОС ПРОГР**, or by switching **НАВИГ** off.

**4. Approach**
- For an ILS: switch **ПОСАД** (landing) on, tune the ILS on the NAV panels and press **ЗАХОД**. The ABSU captures
  the localiser and then the glide slope (**ГЛИСС**).
- The FMS keeps sequencing the missed approach, so after a go-around you can press **НВУ** again.
</details>

<details>
<summary><b>How do I use the autothrottle?</b></summary>

The autothrottle (АТ) holds the indicated airspeed. Its controls are on the ABSU panel on the centre pedestal.

1. With the ABSU powered, lift the guard and switch **ПОДГОТ АТ** (prepare) on. Wait a second while it tests itself.
2. Release the throttle lock and put the levers above about 10 %.
3. Press **СТАБ СКОР**. The autothrottle now holds the present speed, and the **yellow marker** on the airspeed
   indicator shows the target.
4. Change the target with the **speed switch** (УБАВЬ / ПРИБАВЬ): about 4 km/h for each second you hold it. The
   left/right selector picks the captain's or the F/O's airspeed indicator.
5. The three throttle buttons next to it take an engine out of the autothrottle, for example after an engine failure.

It **disconnects** when you:
- move a throttle more than about 10 % (the hardware axis or a lever),
- press **F2** or **F3** (throttle decrease / increase),
- set the throttle lock,
- or switch **ПОДГОТ АТ** off.

With **ПОСАД** (landing) on, **УХОД** (TOGA) switches the autothrottle to go-around thrust.
</details>

<details>
<summary><b>How do I enter a holding pattern?</b></summary>

On the FMS:
1. Choose the fix in one of two ways:
   - press **DTO**, then **HOLDING** (RSK 4), to open **HOLD FIX**,
   - or on the **FPL** page, select a waypoint and press **HOLD** (RSK 5).
2. On HOLD FIX, type the waypoint's line number or any identifier, or just press ENTER for the active waypoint.
3. The **HOLDING** page shows the published hold if there is one. Otherwise it shows the inbound course of the leg.
   Change what you need:
   - **INBD** course (LSK 2), **TURN** left/right (LSK 4),
   - leg **TIME** or **DIST** (RSK 1 / RSK 2),
   - **ENTRY** (RSK 4: direct, parallel or teardrop; *auto* picks it for you).
4. Press **ARM HOLD** (LSK 5). If the fix is not on the flight plan, press **DTO HOLD** instead: the FMS flies
   directly to it.
5. With the ABSU in **НВУ**, the aircraft flies the entry and then the racetrack (magenta on the map while holding).
6. To leave, press **DISARM HOLD** (LSK 5). The FMS continues to the next waypoint after the fix.

Page 2 of HOLDING shows the phase and the number of laps.
</details>

<details>
<summary><b>How do I switch between the green (Russian) and beige (Polish) cockpit?</b></summary>

The cockpit follows the **livery**. In the MSFS livery menu, choose:
- **Blank** for the standard **green** cockpit with Russian labels,
- **Blank [PL cockpit]** for the **beige** Polish Tu-154M with Polish labels,
- **Blank [EN cockpit]** for the green cockpit with **English** labels.

The toolbar menu (**Cockpit › Cockpit look**) shows which cockpit is loaded. For your own livery, end its name with
`[PL cockpit]` to get the beige cockpit. For English labels on your own livery, see
[English cockpit for any livery](#english-cockpit-for-any-livery).
</details>

<details>
<summary><b>How do I change or switch off the crew callouts?</b></summary>

In the **Tu-154M** toolbar menu, open **Sound**:
- **Crew callouts and checklists:** the crew's voice on or off (speed calls, gear/flaps, minimums, checklists).
- **Crew voice language:** **RU**, **EN** or **PL**. **Auto** uses English in the Polish cockpit, Polish when the EFB
  is set to Polish, and Russian otherwise.
- **Volumes › Crew callouts:** their loudness, from 0 to 200 %.

The same settings are in the EFB (**Settings › Sound**).
</details>

<details>
<summary><b>How do I use Hoppie ACARS / CPDLC with the FMS?</b></summary>

You need a free logon code from hoppie.nl (ACARS, *Request your logon code*).

**Enter the logon code (once):** on the FMS press **DATA**, then **ACARS** (right side), then **SETUP**:
- **LOGON CODE:** press the key next to it, type the code and press **ENTER**. It is shown as stars and is remembered
  for the next flights.
- **FLT NBR:** your callsign, for example TCP123. This is the name other stations see.
- **SIMBRIEF ID** (optional): for **FPL UPLINK**, which loads your SimBrief route.
- Press **ENABLE** at the top right. **STATUS** should change to **HOPPIE ONLINE**.

Instead of typing it, you can put the code alone in a file `uns1_hoppie.txt` in the `work` folder of the package (MSFS 2024 Steam: `%APPDATA%\Microsoft Flight Simulator 2024\WASM\MSFS2024\tu154m-fs-native\work`; MSFS 2020 Steam: `%APPDATA%\Microsoft Flight Simulator\Packages\tu154m-fs-native\work`).

**Using it** (**DATA › ACARS**):
- **PDC REQ:** pre-departure clearance. Enter the ATC station (for example EPWA), stand and ATIS letter, then **SEND**.
- **ATIS/WX:** enter an airport and pick **METAR**, **TAF** or **ATIS**. **VIEW WX** shows the answer.
- **TELEX:** a free-text message to another station or callsign.
- **TERM WX** and **MSG LOG:** received weather and all messages.

**CPDLC** (**DATA › CPDLC**): enter the ATC centre in **ATC** (the logon name the controller gives, for example on
VATSIM) and press **LOGON**. When the controller accepts, the status shows **CPDLC** and the centre name. Requests
(altitude, direct, speed, free text) are sent from the same page; ATC messages appear in the message log, where you
answer them. **LOGOFF** ends the connection.

MSFS needs internet access for this. The logon code is never written to the log.
</details>

<details>
<summary><b>How do I align the TKS heading system (gyros and magnetic compass)?</b></summary>

**Easiest:** the EFB **Ready** state (or a start with the engines running) aligns the TKS for you.

**By hand, from cold and dark:**
1. Power: 27 V and 36 V buses on (PTS-250 inverters running), then both **TKS** power switches and the gyro heating on
   the overhead TKS panel. The gyros need a few minutes to spin up before they hold a heading; the **GA failure**
   lamps must be out.
2. Set the mode switch to **MK** (magnetic correction; the **MK** lamp on the course indicator lights) and switch on the
   **BGMK** correction switches.
3. Hold the **fast align** button (**СОГЛ**). The gyro heading then follows the magnetic compass (KM-5) at about 3° per
   second instead of 0.1°. Release it when the HSI / UShM heading matches the magnetic heading. Fast align only works
   when the aircraft is not turning, so do it on the stand or on a straight taxiway.
4. The main / reserve selector chooses which gyro is corrected and shown. Align both by repeating step 3 with the other
   position.

**GPK mode (gyro only, for high latitudes or when the magnetic heading is unreliable):** set the latitude knob to your
current latitude, which removes the Earth-rotation drift, then switch to **GPK**. In GPK the gyro is no longer corrected
by the compass; use the course-set switch (**ЗК**, left / right) to turn the gyro heading to the value you want. **AK** is
the astro-compass mode.

**Attitude reference gyro (MGV):** if the **MGV failure** lamp stays on after alignment, hold the **arrest**
(**АРРЕТИР**) button for a moment to erect it, then clear the roll comparator (**БКК**) fault by holding the **БКК
КОНТРОЛЬ** test switch until the green OK light shows, or by switching the БКК off and on.
</details>

## Troubleshooting

| Symptom | Fix |
|---|---|
| Cockpit completely dark, nothing reacts | Wait a few seconds after loading. Make sure you picked **Tu154M for MSFS** (not an old `tu154m-fs` aircraft from RC-26 or older). |
| The cockpit stays cold | Press **Ready** in the toolbar menu, or start the aircraft with the checklist. |
| Aircraft not listed in MSFS | The folder must be `Community\tu154m-fs-native` directly: not `Community\Community\tu154m-fs-native`, not `Community\tu154m-fs-native\tu154m-fs-native`, and not renamed. |
| NAV (SD-67) displays blank | They need 115 V AC, 36 V and their SD-75 switches. In a cold cockpit they warm up for up to about half a minute, and they stay blank when the tuned station has no DME. |
| FMS finds no waypoints | Give it a few seconds after loading. |
| KLN 90B shows "Start-up self-test failed" | The KLN 90B version does not match the simulator: MSFS 2024 needs 2.x, MSFS 2020 needs 1.x (see [Installing the KLN 90B](#installing-the-kln-90b)). |
| GROZA screen stays dark | Switch it on at mode **0**, wait 2 to 3 minutes, then select a mode. |
| Something else | The `work` folder of the package (MSFS 2024 Steam: `%APPDATA%\Microsoft Flight Simulator 2024\WASM\MSFS2024\tu154m-fs-native\work`; MSFS 2020 Steam: `%APPDATA%\Microsoft Flight Simulator\Packages\tu154m-fs-native\work`) holds `native_log.txt`. Attach it when you report an issue. |

## Uninstall

Delete `tu154m-fs-native` from your Community folder. Settings and logs are in its `work` folder (see above).

## Building from source

| Folder | Content |
|---|---|
| `project/` | MSFS 2024 package sources (`PackageDefinitions`, `PackageSources`: models, textures, sounds, panels, configuration) |
| `native/src/` | the aircraft systems, avionics and EFB (C++, built as the in-sim wasm module) |
| `native/build/build.sh`, `host/build/` | wasm build and checks |
| `native/menu_project/` | toolbar menu package |
| `tools/` | package builds (`build_package.ps1`, `build_package_2020.ps1` with `port_2020.js`) and the native package (`tools/native`) |
| `native/tools/gen_free_fonts.js` | generates the own 7-segment and Morse display fonts |

Requirements: MSFS 2024 SDK (and the MSFS 2020 SDK for the 2020 package), Node.js, Git Bash, and
[Binaryen](https://github.com/WebAssembly/binaryen) (`wasm-dis.exe` in `host/third_party/binaryen/bin`).

1. Build the base package: `powershell tools/build_package.ps1` (2020: `tools/build_package_2020.ps1`).
2. Build the toolbar menu: `fspackagetool native/menu_project/Tu154N_menu.xml`.
3. Build the wasm module and the final package:
   `T154N_SRC_PKG=project/Packages/tu154m-fs T154N_SPB=native/menu_project/Packages/tu154n-menu/InGamePanels/t154n-menu.spb bash tools/native/build_native.sh`
   (add `--2020` for MSFS 2020).

## Versioning

Releases are numbered release candidates (RC-X) until no known avionics, visual or flight model bugs are left; then the project switches to semantic versioning. See [VERSIONING.md](VERSIONING.md).

## Use of AI

This project was made with the help of AI tools:

- **Code and conversion:** most of the source code, conversion scripts and documentation were written with **Claude**
  (Anthropic), using Claude Code, and then reviewed and tested by the maintainer.
- **Images:** some images (artwork, wallpapers and graphics) were generated with **Gemini** (Google).
- **Crew voices:** the Polish crew voice lines (`t154_v_crew_pol_*.wav`) are synthetic speech made with **Piper**
  (offline neural text-to-speech, pl_PL voices gosia, darkman and mc_speech). They are not recordings of real people.

## Credits

This project stands on the shoulders of the Tu-154 community. Thank you to:

- **Felis**: original author of the Tu-154M (and Tu-154B-2) for X-Plane, which laid the foundation for everything here.
- **Ivan**: one of the main contributors to the Tu-154M over the years.
- **Evgeny**: restored the aircraft for X-Plane 12.
- **Ilya** and **Niko**: continued the development of the TU-154M-CE.
- **Silver** and the **[Tu-154B2-CE](https://github.com/Unicode4all/Tu-154B2-CE)** project: systems scripts from the Tu-154B2.
- **[TU-154M-CE](https://github.com/LincolnCFCruz/TU-154M-CE)** (community conversion of the Felis Tu-154M to SASL3): the
  X-Plane aircraft this MSFS version is ported from.
- **todirbg** and **[kln90b](https://github.com/todirbg/kln90b)**: the KLN 90B GPS in the X-Plane aircraft.
- **falcon71** and **[KLN 90B for MSFS](https://github.com/falcon71/kln90b)**: the KLN 90B unit used in the KLN 90B + GROZA
  fit (a separate download, not included).
- **Adam** for extensive research and deep knowledge of the aircraft characteristics. For test flights and FM feedback.
- **[naderiaminreza4-1381](https://github.com/naderiaminreza4-1381)** for the cockpit seat material fix (black spots in the cockpit).
- **Bartek** for test flying and continoous feedback and QoL improvements.
- The **Tu154M-fs** contributors: the MSFS port, the native systems and the cockpit rework.

## License

Licensed under the **GNU General Public License v3.0**, like the projects it is based on. See [LICENSE](LICENSE).
You may use, copy, modify, fork, re-upload and sell it under the terms of the GPL: keep the licence and the
credits, mark your changes, and pass the source on with it.

**This is a modified version.** Tu154M-fs is a community port to MSFS 2020 and 2024 of the Felis Tu-154M as continued by
the CE projects. It is not an official release by Felis or the CE teams. What was changed is listed in
[NOTICE.md](NOTICE.md); the font licences are in [LICENSES/](LICENSES).

Tupolev, airline names and liveries are the property of their respective owners and are used for identification
only. This is a free community project for flight simulation, not affiliated with or endorsed by any manufacturer or
airline. Not for real-world navigation.
