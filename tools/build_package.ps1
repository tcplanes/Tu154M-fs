# COORD: build tu154m-fs and mirror it into Community. Run in a real console (terminal tab).
$ErrorActionPreference = 'Continue'
$root = '%USERPROFILE%\Documents\Tu154M_MSFS'
$so   = "$root\project\PackageSources\SimObjects\Airplanes\TU154M_2024\common"
foreach ($f in "$so\panel\tu154_sasl.wasm","$so\panel\panel.cfg","$so\model\model.cfg","$root\project\PackageSources\SimObjects\Airplanes\TU154M_2024\common\config\aircraft.cfg") {
  if (-not (Test-Path $f)) { Write-Warning "missing: $f" } }
# 01/12 user test: cockpit clicks need the fix_clicks.js post-pass after every convert_tu/gen_model_xml run
if (-not (Select-String -Path "$so\model\TU154M_2024_interior.xml" -Pattern '_clk"' -Quiet)) { "interior model lacks click fix - run: node tools\fix_clicks.js $so\model"; exit 4 }
# 01/12 user test 2: push buttons need the release latch post-pass (tools\fix_hold.js, after fix_clicks.js)
if (-not $env:T154_NOHOLD -and (Select-String -Path "$so\model\TU154M_2024_interior.xml" -Pattern "if\{ 0 \(&gt;L:T154C_" -Quiet)) { "interior model lacks the push-button latch - run: node tools\fix_hold.js $so\model"; exit 6 }
# 03/12 INST: ADI/HSI/needle anims need the extrapolation post-pass (tools\fix_anim_extrap.js, LAST, after fix_hold.js): the
# converter bakes X-Plane's unlimited extrapolation for 2 key spans only (PKP pitch pinned at +-4.5 deg, PNP cards at 3)
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_interior.gltf" -Pattern '"t154_extrap":1' -SimpleMatch -Quiet)) { "interior model lacks the anim extrapolation fix - run: node tools\fix_anim_extrap.js $so\model"; exit 8 }
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_interior.gltf" -Pattern '"t154_avatars"' -SimpleMatch -Quiet)) { "interior model lacks the shared cockpit crew figures - run: node tools\port_avatars.js"; exit 8 }
if (-not (Select-String -Path "$so\model\TU154M_2024_ext.xml" -Pattern 'T154_CABIN_VIS2' -SimpleMatch -Quiet)) { "cabin per-mesh visibility missing - run: node tools\cabin_vis_fix.js"; exit 15 }
# 05/12 user: passenger cabin (tools\port_cabin.js, after port_gse.js; EFB Settings > Cabin toggles L:T154_cabin_hidden)
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_ext.gltf" -Pattern '"t154_cabin"' -SimpleMatch -Quiet)) { "exterior model lacks the passenger cabin - run: node tools\port_cabin.js"; exit 14 }
if (-not (Select-String -Path "$so\model\TU154M_2024_ext.xml" -Pattern 'T154SC_MIR' -SimpleMatch -Quiet)) { "exterior XML lacks the shared cockpit mirror - run: node tools\port_sc_mirror.js"; exit 8 }
# 03/12 user flight: black boxes on the overhead DME-VOR panels = X-Plane-invisible panel-texture tris (tools\fix_panel_holes.js)
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_interior.gltf" -Pattern '"t154_panel_holes":1' -SimpleMatch -Quiet)) { "interior model lacks the panel-hole fix - run: node tools\fix_panel_holes.js $so\model"; exit 9 }
# 03/12 user: ILS frequency windows black = back-face culled quads (tools\fix_ils_facing.js)
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_interior.gltf" -Pattern '"t154_ils_facing":2' -SimpleMatch -Quiet)) { "interior model lacks the ILS window facing fix - run: node tools\fix_ils_facing.js $so\model"; exit 12 }
# 03/12 user: only the left mouse button operates switches, 3-position switches show arrows (tools\fix_left_only.js, after the guard passes)
if (-not (Select-String -Path "$so\model\TU154M_2024_interior.xml" -Pattern 't154_left_only' -SimpleMatch -Quiet)) { "interior model lacks the left-click-only fix - run: node tools\fix_left_only.js $so\model"; exit 13 }
# 03/12 user flight: landing lamps hung out on the ground (GEAR fallback) - tools\fix_ext_lamps.js
if (-not (Select-String -Path "$so\model\TU154M_2024_ext.xml" -Pattern 'L:T154_anim_light_open_left' -SimpleMatch -Quiet)) { "exterior model lacks the landing-lamp fix - run: node tools\fix_ext_lamps.js $so\model"; exit 10 }
# 03/12 user flight: fuel-truck hose under the right wing without its truck = nested hide/show visibility (tools\fix_vis_chain.js, after fix_ext_lamps.js)
if (-not (Select-String -Path "$so\model\TU154M_2024_ext.xml" -Pattern '1 sp9 154 sp7 ' -SimpleMatch -Quiet)) { "exterior model lacks the visibility-chain fix - run: node tools\fix_vis_chain.js $so\model"; exit 11 }
# 06/12 user: MSRP digit wheels = wheel / click counters (tools\fix_msrp_dials.js, after the click passes)
if (-not (Select-String -Path "$so\model\TU154M_2024_interior.xml" -Pattern 'LeftSingle+RightSingle+WheelUp+WheelDown+Leave' -SimpleMatch -Quiet)) { "interior model lacks the MSRP dial fix - run: node tools\fix_msrp_dials.js $so\model"; exit 14 }
if (Test-Path "$so\wasm") { "common\wasm must not exist - the gauge wasm lives in common\panel"; exit 5 }
if (-not ((Get-Content '%USERPROFILE%\Documents\MSFS_SIM_LOCK.txt' -ErrorAction SilentlyContinue) -match 'Tu154M')) { "MSFS lock held: $(Get-Content '%USERPROFILE%\Documents\MSFS_SIM_LOCK.txt')"; exit 3 }
if (Get-Process fspackagetool -ErrorAction SilentlyContinue) { "another fspackagetool is running - wait"; exit 2 }
# 02/12 22:55: fspackagetool -forcesteam exits 1 with no output while Steam still lists MSFS (2537590) as running - an
# add-on that MSFS started (FSUIPC7 stays open after the sim closes) keeps the game "running" for Steam.
if (-not (Get-Process FlightSimulator2024 -ErrorAction SilentlyContinue)) {
  if ((Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).RunningAppID -eq 2537590) {
    foreach ($n in 'FSUIPC7','737MAX_Plugin','MDClient','CP MSFS Bridge','other add-onsBootstrapper') {
      Get-Process $n -ErrorAction SilentlyContinue | ForEach-Object { "closing leftover MSFS add-on $n"; $_.CloseMainWindow() | Out-Null; Start-Sleep 3; if (-not $_.HasExited) { Stop-Process -Id $_.Id -Force } }
    }
    Start-Sleep 5
  }
}
& 'C:\MSFS 2024 SDK\Tools\bin\fspackagetool.exe' "$root\project\Tu154M.xml" -forcesteam -nopause *>&1 | Tee-Object "$root\logs\build_$(Get-Date -f HHmm).log"
$pkgExit = $LASTEXITCODE
"fspackagetool exit: $pkgExit"
if ($pkgExit -ne 0) { "fspackagetool failed (MSFS still closing? retry in a minute) - Community NOT touched"; exit 8 }
if (-not (Test-Path "$root\project\Packages\tu154m-fs\layout.json")) { "build failed (no layout.json) - Community NOT touched"; exit 7 }
$comm = "$env:APPDATA\Microsoft Flight Simulator 2024\Packages\Community\tu154m-fs"
robocopy "$root\project\Packages\tu154m-fs" $comm /MIR /NJH /NJS /NP | Out-Null
"mirrored to $comm"
# 04/12 rename tu154m-2024 -> tu154m-fs: the old folder would load the same aircraft twice - move it out of Community
$old = "$env:APPDATA\Microsoft Flight Simulator 2024\Packages\Community\tu154m-2024"
if (Test-Path $old) { $bk = "$env:USERPROFILE\Documents\Tu154M_MSFS_backup_0410_comp\community_tu154m-2024_$(Get-Date -f MMdd_HHmm)"; Move-Item $old $bk; "old package moved out of Community to $bk" }
# in-sim reload overlay (tools\reload_avionics.ps1) is stale once the package holds the files
$dev = "$env:APPDATA\Microsoft Flight Simulator 2024\WASM\MSFS2024\tu154m-fs\work\dev"
if (Test-Path $dev) { Remove-Item -Recurse -Force $dev; "reload overlay cleared" }
