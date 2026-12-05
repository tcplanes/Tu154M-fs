<p align="center"><img src="docs/images/banner.png" alt="Tu-154M for Microsoft Flight Simulator 2020 and 2024" width="100%"></p>

<p align="center">
  <b>Tu154M-fs</b> by <b>tcplanes</b> &nbsp;·&nbsp; a free, open-source Tupolev Tu-154M for Microsoft Flight Simulator 2020 and 2024<br>
  <sub>Release <b>RC-13-MSFS</b> · GPL-3.0 · community project, not affiliated with any manufacturer or airline</sub>
</p>

---

## Contents

- [What's inside](#whats-inside)
- [Liveries and paint kit](#liveries-and-paint-kit)
- [Requirements](#requirements)
- [Installation](#installation)
- [Starting the systems app](#starting-the-systems-app)
- [First flight](#first-flight)
- [Navigation data](#navigation-data)
- [Shared cockpit](#shared-cockpit)
- [FAQ](#faq)
- [Troubleshooting](#troubleshooting)
- [Uninstall](#uninstall)
- [Building from source](#building-from-source)
- [Credits](#credits)
- [License](#license)

## What's inside

<p align="center"><img src="docs/images/features.png" alt="Feature overview" width="100%"></p>

The aircraft is made of two parts that work together:

| Part | What it is | Where it goes |
|---|---|---|
| **Aircraft package** `tu154m-fs` | 3D model, cockpit, 2 liveries (each also with a Polish-cockpit variant), sounds, panel gauges | your MSFS **Community** folder |
| **Systems app** `Tu154M_Systems.exe` | the simulation of every system (electrics, hydraulics, fuel, engines, ABSU, UNS-1, NVU, radios, EFB, shared cockpit), connected to MSFS through SimConnect | anywhere on your PC (folder `SystemsApp`) |

**Without the systems app running, the cockpit is dead.** Screens stay black and switches do nothing. Start it each
time you fly (see [Starting the systems app](#starting-the-systems-app)).

### Native package (MSFS 2024, no systems app)

**`tu154m-fs-native`** (`Tu154M-fs-native_<release>_MSFS2024.zip`) is a second, separate package for MSFS 2024 only.
Every system runs inside the simulator in a WebAssembly gauge, so there is **no systems app to start**. Copy the folder
`tu154m-fs-native` into your Community folder and pick **Tupolev Tu-154M native (tcplanes)**. It can be installed next
to `tu154m-fs`. Not in the native package yet: the shared cockpit and the systems app key bindings. The normal package's
variant shows *REQUIRES EXTERNAL EXE RUNNING* in the aircraft selector so the two are easy to tell apart.

## Liveries and paint kit

One livery comes with the aircraft: **Blank**, a plain white base for your own designs, also as **Blank [PL cockpit]** with the beige Polish cockpit.

The paint kit is a separate download on the release page (`Tu154M-fs_paintkit_<release>.zip`). It has blank 4096 x 4096 textures, UV wireframe overlays for fuselage, wings, engines and gear, a ready-made example livery folder and a short guide.

## Requirements

- Microsoft Flight Simulator **2024** or **2020** (Steam or Microsoft Store edition), Windows 10/11 64-bit
- About 3.5 GB of free disk space
- No navigation data subscription needed. The aircraft uses the simulator's own data, or your Navigraph data inside MSFS if you have it.

Each simulator has its own download. Take the zip whose name ends in your simulator:

| Simulator | Download |
|---|---|
| MSFS 2024 | `Tu154M-fs_<release>_MSFS2024.zip` |
| MSFS 2020 | `Tu154M-fs_<release>_MSFS2020.zip` |

## Installation

1. Download the zip for your simulator from the [Releases page](../../releases) (about 590 MB) and close MSFS.
2. Extract the zip. You get two folders:

   ```
   Community\
     tu154m-fs\            <- the aircraft: goes into your MSFS Community folder
   SystemsApp\
     Tu154M_Systems.exe    <- the systems app: keep this folder anywhere you like
   ```

3. **Aircraft:** copy the folder **`tu154m-fs`** from the zip's `Community` folder into your MSFS **Community** folder. Copy the
   `tu154m-fs` folder itself, not its contents, and do not rename it. Do not copy the whole extracted zip folder into Community.

   | Simulator | Edition | Default Community folder |
   |---|---|---|
   | MSFS 2024 | Steam | `%APPDATA%\Microsoft Flight Simulator 2024\Packages\Community` |
   | MSFS 2024 | Microsoft Store | `%LOCALAPPDATA%\Packages\Microsoft.Limitless_8wekyb3d8bbwe\LocalCache\Packages\Community` |
   | MSFS 2020 | Steam | `%APPDATA%\Microsoft Flight Simulator\Packages\Community` |
   | MSFS 2020 | Microsoft Store | `%LOCALAPPDATA%\Packages\Microsoft.FlightSimulator_8wekyb3d8bbwe\LocalCache\Packages\Community` |

   If you moved your packages, the real location is the `InstalledPackagesPath` line in `UserCfg.opt`, which sits in
   the same folder as `exe.xml` (see below).

   **Updating from a release before 04/12/2026:** the package folder used to be called `tu154m-2024`. Delete the old
   `tu154m-2024` folder from Community, otherwise MSFS lists the aircraft twice.

4. **Systems app:** put the `SystemsApp` folder anywhere, for example `Documents\Tu154M-fs\SystemsApp`. Nothing has
   to be installed. A desktop shortcut to `Tu154M_Systems.exe` is handy.
5. Start MSFS, select **Tupolev Tu-154M (tcplanes)** and start **`Tu154M_Systems.exe`**
   (see [Starting the systems app](#starting-the-systems-app)).

   If the app shows **"package not found"**, answer *Yes* and select your `tu154m-fs` folder (or your Community folder).
   The app remembers it and restarts by itself.

> Windows SmartScreen may warn about the exe because it is not code-signed. Choose *More info → Run anyway*.
> Everything is open source in this repository.

## Starting the systems app

Double-click **`Tu154M_Systems.exe`** each time you fly. Start it before or after loading the aircraft; the order does
not matter. It waits for MSFS, connects through SimConnect, finds the aircraft in your Community folder by itself, and
wakes the cockpit as soon as the Tu-154M is loaded.

While it runs, the app shows a **TY tray icon**:
- **left click:** open or hide the log window
- **right click → Quit:** stop the app

If you quit the app or it stops during a flight, start it again. The cockpit resyncs within a few seconds.

<details>
<summary>Optional: let MSFS start it for you (exe.xml)</summary>

Open `exe.xml` with Notepad:

| Simulator | Edition | exe.xml |
|---|---|---|
| MSFS 2024 | Steam | `%APPDATA%\Microsoft Flight Simulator 2024\exe.xml` |
| MSFS 2024 | Microsoft Store | `%LOCALAPPDATA%\Packages\Microsoft.Limitless_8wekyb3d8bbwe\LocalCache\exe.xml` |
| MSFS 2020 | Steam | `%APPDATA%\Microsoft Flight Simulator\exe.xml` |
| MSFS 2020 | Microsoft Store | `%LOCALAPPDATA%\Packages\Microsoft.FlightSimulator_8wekyb3d8bbwe\LocalCache\exe.xml` |

Add this block just before the last line `</SimBase.Document>`. Change the path to where your `SystemsApp` folder is,
replacing `USER` with your Windows user name:

```xml
	<Launch.Addon>
		<Disabled>False</Disabled>
		<ManualLoad>False</ManualLoad>
		<Name>Tu154M Systems</Name>
		<Path>C:\Users\USER\Documents\Tu154M-fs\SystemsApp\Tu154M_Systems.exe</Path>
		<CommandLine>auto</CommandLine>
		<NewConsole>False</NewConsole>
	</Launch.Addon>
```

If you have no `exe.xml` yet, create it with this content:

```xml
<?xml version="1.0" encoding="Windows-1252"?>
<SimBase.Document Type="SimConnect" version="1,0">
	<Descr>Auto launch external applications on MSFS start</Descr>
	<Filename>exe.xml</Filename>
	<Disabled>False</Disabled>
	<Launch.Addon>
		<Disabled>False</Disabled>
		<ManualLoad>False</ManualLoad>
		<Name>Tu154M Systems</Name>
		<Path>C:\Users\USER\Documents\Tu154M-fs\SystemsApp\Tu154M_Systems.exe</Path>
		<CommandLine>auto</CommandLine>
		<NewConsole>False</NewConsole>
	</Launch.Addon>
</SimBase.Document>
```

MSFS sometimes skips unsigned `exe.xml` add-ons. If the cockpit stays dark, just start the exe by hand. Only one
copy ever runs, so starting it by hand as well does no harm.

</details>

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

## Navigation data

<p align="center"><img src="docs/images/navdata.png" alt="Navigation data flow" width="100%"></p>

The aircraft ships **without** any navigation database. The systems app reads airports, fixes, navaids, airways,
SIDs, STARs and approaches **live from MSFS** through SimConnect, when they are needed. You always fly with the same
AIRAC cycle as the simulator: the built-in data, or Navigraph's if you installed it through the Navigraph Hub.

## Shared cockpit

Two (or more) pilots can fly the same Tu-154M. One PC is the **host**, which runs the flight model. The others join as
**crew**. Everything stays in sync:
- every switch, knob, screen and system
- the engines and APU, including their sounds
- flaps and slats, gear, spoilers, control surfaces, reversers, doors and exterior lights
- the aircraft position and motion
- the time of day

The yoke and the throttles can be handed over separately in flight. Weather cannot be synced in MSFS, so every pilot
should fly with **live weather**.

The shared cockpit has two server modes (toolbar menu, **Shared** > **Server** > **Mode**):

- **Locally hosted:** the host's systems app is the server; nothing else to run. The Server tab shows the host's IP
  address and port (default 47154, can be changed there). The crew enter the host's IP address there. Windows asks the
  host once to allow `Tu154M_Systems.exe` through the firewall, only when hosting in this mode. For crew outside the
  host's home network, forward that TCP port in the host's router to the host's PC and give the crew the public IP
  address.
- **Remote server:** everyone connects to a relay server (below).

The remote mode needs a small **relay server** that both pilots can reach. It is included in `sc/relay`: one Node.js
script, no dependencies.

**Run a relay (once, on any server or PC with an open TCP port):**

```bash
cd sc/relay
cp relay.cfg.example relay.cfg      # set the port; keep the public key that is already in the example
./start.sh                          # ./status.sh, ./stop.sh; watchdog.sh can go into cron
```

The relay needs no password from the pilots: sessions are protected by their 6-digit codes.

**On every pilot's PC (remote mode):** open the Tu-154M toolbar menu, pick **Shared**, then the **Server** tab, and enter:
- your name
- the relay server address
- its port

Press **Set** next to each field. The settings are used until the systems app closes. They are never saved, so enter
them again after each start.

**Fly together** (toolbar menu, **Shared**):
- **Host a session** gives you a 6-digit code. Send it to the other pilot.
- The other pilot types the code and presses **Join as crew**.
- **Controls:** the **YOKE** and **THROTTLES** tiles show who has what (green = you, red = the other pilot).
  - Click your own tile to give it away.
  - Click the other pilot's tile to ask for it. The other pilot gets **GIVE** / **KEEP**; no answer in 10 seconds
    gives it to you.
- **Resync** pulls the full state again. **Leave** ends the session.

**Avatars:** with **Crew avatars** on, the other crew members sit in the cockpit as figures. You set up your own figure on
the **Avatar** tab:
- look (moustache or beard, sweater or shirt), skin and hair tone
- name tag colour, and the seat (captain, first officer, navigator, engineer, or automatic)
- whether name tags are shown

**Paint clothing...** opens a painter for your clothes. Its design codes are the same as in the X-Plane Tu-154 shared
cockpit, so you can export and import designs.

You see only the other crew members, never your own figure, and nobody when you fly alone. Their heads turn
where they look and move when they lean. Switching **Crew avatars** off hides the figures completely.

Every pilot needs the **same release**. The menu's **Info** tab shows the version (the commit the release was built
from) of the aircraft package and of the systems app: compare it with the other pilots before you connect.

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
<summary><b>How do I bind joystick or yoke buttons to cockpit functions (systems app key bindings)?</b></summary>

**MSFS bindings** work for the usual commands: throttles (F1 to F4), reversers, flaps, gear, trim and brakes. Every
other cockpit switch, knob or button can be put on a controller button or hat direction in the systems app. This works
for game controllers (yokes, joysticks, throttle quadrants, button boxes), not for keyboard keys.

**Bind a button:**
1. With the systems app running, left-click its **tray icon** to open the log window, then press **KEY BINDINGS** (top
   right). The *Key bindings* window opens.
2. Find the function. Type part of its name in the search box (for example `СТАБ`, `ЗК`, `spoiler`, `landing light`) or
   pick a panel in the group list. The most used functions come first: ABSU modes (СТАБ Н, СТАБ V, ЗК, НВУ, ЗАХОД ...),
   the turn handle, the autothrottle speed, the spoilers and the stabiliser. Then every cockpit control, sorted by panel.
3. Select it in the list. The bottom panel shows the function and its action. Change the action if you want:
   - **Command:** press = begin, release = end (cockpit buttons such as the ABSU mode buttons).
   - **Hold:** the switch is at **Value** while you hold the button and back at 0 when you let go.
   - **Toggle:** each press flips between off and on (or the two ends of a switch).
   - **Set:** each press sets the control to **Value** (for example a selector position).
   - **Step:** each press adds **Value** (negative = the other way). Tick **Repeat while held** to keep stepping while
     you hold the button, useful for knobs.
4. Press **Bind...** (or double-click the function), then press the button or hat direction on your controller. The
   **Binding** column shows it. **Esc** cancels.
5. Done: the binding works at once, no restart needed.

**Tips:**
- The top of the window shows your controllers and what you are pressing right now, so you can find a button's number.
- **Bound only** lists just the functions you have bound. **Clear** (or **Del**) removes the selected binding, **Clear
  all** removes every binding.
- Plugged a controller in after starting the app? Press **Rescan controllers**.
- If the same button is also bound in MSFS, both act on it. Remove it from the MSFS controls settings.
- Two bindings put the autothrottle speed on buttons: *ABSU AT speed UP / DOWN*.
- Bindings are saved in `%LOCALAPPDATA%\Tu154M_Systems\work\keybinds.json` (copy it to keep them when you reinstall).
  In a shared cockpit, each pilot binds their own buttons and the crew's presses are sent to the host.
</details>

<details>
<summary><b>How do I fly a route with the UNS-1 (LNAV through the autopilot)?</b></summary>

The UNS-1 computes the route. The ABSU follows it **laterally** in its НВУ mode. There is no VNAV coupling: you fly
altitude and speed with the ABSU pitch modes and the autothrottle. The PATH VNAV page is advisory only.

**1. Power up and initialise**
- The two UNS-1 units come on by themselves once the 27 V buses and the СНС (GPS) power toggle on the overhead are on.
  **Ready** in the toolbar menu does all of this. **ON/OFF DIM** sets the brightness, or puts a unit to standby.
- On the **INIT** page, check the position and time, then press **ACCEPT**.

**2. Build the flight plan** (on the captain's UNS, or on CDU 2)
- **Fastest:** in the EFB **SimBrief** app, press **Route to the UNS-1 (datalink)**. Then accept the route on the
  UNS-1 when **ROUTE RCVD** appears (the datalink menu, **FPL UPLINK** page).
- **By hand:**
  1. Press **FPL**. Type the departure airport and press the LSK of the first line.
  2. Add each waypoint the same way, ending with the destination airport. Delete any discontinuity.
  3. Press **MENU** on the FPL page to open **FPL MENU**. Under **DEPART**, choose the runway and SID. Under
     **ARRIVE**, choose the STAR and approach.
- Check the route on the MFD-640 map and on the FPL page (the active waypoint is magenta).

**3. Couple the autopilot**
1. Set the **НВУ–СНС** toggle on the main panel to **СНС** (UNS). At **НВУ**, the ABSU follows the old NVU instead.
2. On the pedestal, set the **NVU SOURCE** switch to **UNS 1** or **UNS 2**: the unit that drives the autopilot.
3. Engage the ABSU: the **КРЕН** (roll) and **ТАНГАЖ** (pitch) channel switches on, then **СТАБ**.
4. Switch **НАВИГ** (navigation) on, with the turn handle centred.
5. Press **НВУ**. The aircraft turns onto the active leg, and the **СНС** lamp shows that it follows the UNS-1. It flies
   fly-by turns, procedure legs, direct-tos and holds.
6. Leave the mode with **ЗК** (heading), the turn handle, **СБРОС ПРОГР**, or by switching **НАВИГ** off.

**4. Approach**
- For an ILS: switch **ПОСАД** (landing) on, tune the ILS on the NAV panels and press **ЗАХОД**. The ABSU captures
  the localiser and then the glide slope (**ГЛИСС**).
- The UNS-1 keeps sequencing the missed approach, so after a go-around you can press **НВУ** again.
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

Two bindable functions in KEY BINDINGS, *ABSU AT speed UP / DOWN*, put the speed on controller buttons.
</details>

<details>
<summary><b>How do I enter a holding pattern?</b></summary>

On the UNS-1:
1. Choose the fix in one of two ways:
   - press **DTO**, then **HOLDING** (RSK 4), to open **HOLD FIX**,
   - or on the **FPL** page, select a waypoint and press **HOLD** (RSK 5).
2. On HOLD FIX, type the waypoint's line number or any identifier, or just press ENTER for the active waypoint.
3. The **HOLDING** page shows the published hold if there is one. Otherwise it shows the inbound course of the leg.
   Change what you need:
   - **INBD** course (LSK 2), **TURN** left/right (LSK 4),
   - leg **TIME** or **DIST** (RSK 1 / RSK 2),
   - **ENTRY** (RSK 4: direct, parallel or teardrop; *auto* picks it for you).
4. Press **ARM HOLD** (LSK 5). If the fix is not on the flight plan, press **DTO HOLD** instead: the UNS-1 flies
   directly to it.
5. With the ABSU in **НВУ**, the aircraft flies the entry and then the racetrack (magenta on the map while holding).
6. To leave, press **DISARM HOLD** (LSK 5). The UNS-1 continues to the next waypoint after the fix.

Page 2 of HOLDING shows the phase and the number of laps.
</details>

<details>
<summary><b>How do I switch between the green (Russian) and beige (Polish) cockpit?</b></summary>

The cockpit follows the **livery**. In the MSFS livery menu, choose:
- **Blank** for the standard **green** cockpit with Russian labels,
- **Blank [PL cockpit]** for the **beige** Polish Tu-154M with Polish labels.

The toolbar menu (**Cockpit › Cockpit look**) shows which cockpit is loaded. For your own livery, end its name with
`[PL cockpit]` to get the beige cockpit.
</details>

<details>
<summary><b>How do I change or switch off the crew callouts?</b></summary>

In the **Tu-154M** toolbar menu, open **Sound**:
- **Crew callouts and checklists:** the crew's voice on or off (speed calls, gear/flaps, minimums, checklists).
- **Crew voice language:** **RU**, **EN** or **PL**. **Auto** uses English in the Polish cockpit, Polish when the EFB
  is set to Polish, and Russian otherwise.
- **Volumes › Crew callouts:** their loudness, from 0 to 200 %.

The same settings are in the EFB (**Settings › Sound**). Callouts only play in single-pilot flights, not in a shared
cockpit.
</details>

<details>
<summary><b>How do I fly shared cockpit without a relay server (locally hosted mode)?</b></summary>

**Host:**
1. Start `Tu154M_Systems.exe` and MSFS and load the Tu-154M.
2. In the **Tu-154M** toolbar menu open **Shared › Server**, enter your name and set **Mode** to **Locally hosted**.
   Change the **Port** only if 47154 is taken.
3. On the **Session** tab press **Host a session**. If Windows asks, allow `Tu154M_Systems.exe` through the
   firewall. It asks only the first time you host in this mode.
4. The **Server** tab shows your IP address and port. Send the crew the IP address and the 6-digit code.

**Crew:**
1. **Shared › Server**: enter your name, set **Mode** to **Locally hosted**, enter the host's IP address in
   **Host's IP** (and the port, if the host changed it) and press **Set**.
2. On the **Session** tab type the code and press **Join as crew**.

On the same home network, use the IP address the host's Server tab shows (for example 192.168.0.10). Over the
internet, the host must forward that TCP port in the router to their PC, and the crew enter the host's **public** IP
address. If forwarding isn't possible, use **Remote server** mode with a relay.
</details>

<details>
<summary><b>How do I use Hoppie ACARS / CPDLC with the UNS-1?</b></summary>

You need a free logon code from hoppie.nl (ACARS, *Request your logon code*).

**Enter the logon code (once):** on the UNS-1 press **DATA**, then **ACARS** (right side), then **SETUP**:
- **LOGON CODE:** press the key next to it, type the code and press **ENTER**. It is shown as stars and is remembered
  for the next flights.
- **FLT NBR:** your callsign, for example TCP123. This is the name other stations see.
- **SIMBRIEF ID** (optional): for **FPL UPLINK**, which loads your SimBrief route.
- Press **ENABLE** at the top right. **STATUS** should change to **HOPPIE ONLINE**.

Instead of typing it, you can put the code alone in `%LOCALAPPDATA%\Tu154M_Systems\work\uns1_hoppie.txt`.

**Using it** (**DATA › ACARS**):
- **PDC REQ:** pre-departure clearance. Enter the ATC station (for example EPWA), stand and ATIS letter, then **SEND**.
- **ATIS/WX:** enter an airport and pick **METAR**, **TAF** or **ATIS**. **VIEW WX** shows the answer.
- **TELEX:** a free-text message to another station or callsign.
- **TERM WX** and **MSG LOG:** received weather and all messages.

**CPDLC** (**DATA › CPDLC**): enter the ATC centre in **ATC** (the logon name the controller gives, for example on
VATSIM) and press **LOGON**. When the controller accepts, the status shows **CPDLC** and the centre name. Requests
(altitude, direct, speed, free text) are sent from the same page; ATC messages appear in the message log, where you
answer them. **LOGOFF** ends the connection.

The systems app needs internet access for this. The logon code is never written to the log.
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
| Cockpit completely dark, nothing reacts | The systems app is not running. Look for the TY tray icon; if it is missing, start `Tu154M_Systems.exe` by hand. |
| The app runs but the cockpit stays cold | Press **Ready** in the toolbar menu, or start the aircraft with the checklist. |
| Aircraft not listed in MSFS | The folder must be `Community\tu154m-fs` directly: not `Community\Community\tu154m-fs`, not `Community\tu154m-fs\tu154m-fs`, and not renamed. |
| EFB, UNS-1 and MFD screens blank (no text, icons or wallpaper) | The systems app cannot reach the package files. Use the current `Tu154M_Systems.exe` (older builds failed on long Community folder paths and on a package inside a subfolder). If the app shows *package not found*, answer *Yes* and select your `tu154m-fs` folder or your Community folder; it saves the choice in `%LOCALAPPDATA%Tu154M_Systemsworkpackage_path.txt` and restarts. The log `%LOCALAPPDATA%Tu154M_Systemslogssystems.log` shows the folder used (`package files ...`) or, when none was found, every folder it searched. |
| UNS-1 finds no waypoints | Give it a few seconds after the first connection. The app log lines starting with `nav data:` show what was loaded. |
| Something else | The log window (left-click the tray icon) and `%LOCALAPPDATA%\Tu154M_Systems\logs` tell you what the app is doing. Attach them when you report an issue. |

## Uninstall

Delete `tu154m-fs` from your Community folder and the `SystemsApp` folder. If you added the `exe.xml` entry, remove
the `Tu154M Systems` block from `exe.xml`. Settings and logs are in `%LOCALAPPDATA%\Tu154M_Systems` (safe to delete).

## Building from source

This repository holds the full source:

| Folder | Content |
|---|---|
| `project/` | MSFS package sources (`PackageDefinitions`, `PackageSources`) for the MSFS SDK `fspackagetool` (2024; the 2020 package is derived from it) |
| `native/` | the systems app (C++), its tests and build scripts (`native\build\build_bridge.cmd`, MSVC 2022) |
| `avi/` | avionics drawing sources and generators |
| `sc/` | shared cockpit tools and the relay server |
| `tools/` | model post-processing passes (`tools\*.js`) and package build (`tools\build_package.ps1`) |
| `ext/`, `ckpt/` | OBJ → glTF converters (Blender) for the exterior and the cockpit, flight model generator |
| `xp_source/` | the X-Plane OBJ models the glTF models are converted from (see `xp_source/README.md`) |
| `native/tools/gen_free_fonts.js` | generates the own 7-segment and Morse display fonts |

Textures are kept as PNG in `project/PackageSources`; the glTF / DDS files that `fspackagetool` builds and the
compiled `Tu154M_Systems.exe` are built from what is in this repository plus the MSFS 2024 SDK (and the MSFS 2020 SDK for the 2020 package).

Some build tools read the original X-Plane aircraft (TU-154M-CE) for generated data. Its folder is a local setting:
`%LOCALAPPDATA%\Tu154M_Systems\work\xp_source.txt` or the environment variable `T154_XP_AIRCRAFT`.

## Credits

This project stands on the shoulders of the Tu-154 community. Thank you to:

- **Felis**: original author of the Tu-154M (and Tu-154B-2) for X-Plane, which laid the foundation for everything here.
- **Ivan**: one of the main contributors to the Tu-154M over the years.
- **Evgeny**: restored the aircraft for X-Plane 12.
- **Ilya** and **Niko**: continued the development of the TU-154M-CE.
- **Silver** and the **[Tu-154B2-CE](https://github.com/Unicode4all/Tu-154B2-CE)** project: systems scripts from the Tu-154B2.
- **[TU-154M-CE](https://github.com/LincolnCFCruz/TU-154M-CE)** (community conversion of the Felis Tu-154M to SASL3): the
  X-Plane aircraft this MSFS version is ported from.
- **todirbg** and **[kln90b](https://github.com/todirbg/kln90b)**: the KLN 90B GPS.
- **Adam** for extensive research and deep knowledge of the aircraft characteristics. For test flights and FM feedback.
- **Bartek** for test flying and continoous feedback and QoL improvements.
- The **Tu154M-fs** contributors: the MSFS port, the native systems app, the shared cockpit and the cockpit rework.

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
