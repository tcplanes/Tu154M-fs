$ErrorActionPreference = 'Continue'
$root = '%USERPROFILE%\Documents\Tu154M_MSFS'
$so   = "$root\project\PackageSources\SimObjects\Airplanes\TU154M_2024\common"
foreach ($f in "$so\panel\tu154_sasl.wasm","$so\panel\panel.cfg","$so\model\model.cfg","$root\project\PackageSources\SimObjects\Airplanes\TU154M_2024\common\config\aircraft.cfg") {
  if (-not (Test-Path $f)) { Write-Warning "missing: $f" } }
if (-not (Select-String -Path "$so\model\TU154M_2024_interior.xml" -Pattern '_clk"' -Quiet)) { "interior model lacks click fix - run: node tools\fix_clicks.js $so\model"; exit 4 }
if (-not $env:T154_NOHOLD -and (Select-String -Path "$so\model\TU154M_2024_interior.xml" -Pattern "if\{ 0 \(&gt;L:T154C_" -Quiet)) { "interior model lacks the push-button latch - run: node tools\fix_hold.js $so\model"; exit 6 }
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_interior.gltf" -Pattern '"t154_extrap":1' -SimpleMatch -Quiet)) { "interior model lacks the anim extrapolation fix - run: node tools\fix_anim_extrap.js $so\model"; exit 8 }
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_interior.gltf" -Pattern '"t154_avatars"' -SimpleMatch -Quiet)) { "interior model lacks the shared cockpit crew figures - run: node tools\port_avatars.js"; exit 8 }
if (-not (Select-String -Path "$so\model\TU154M_2024_ext.xml" -Pattern 'T154_CABIN_VIS2' -SimpleMatch -Quiet)) { "cabin per-mesh visibility missing - run: node tools\cabin_vis_fix.js"; exit 15 }
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_ext.gltf" -Pattern '"t154_cabin"' -SimpleMatch -Quiet)) { "exterior model lacks the passenger cabin - run: node tools\port_cabin.js"; exit 14 }
if (-not (Select-String -Path "$so\model\TU154M_2024_ext.xml" -Pattern 'T154SC_MIR' -SimpleMatch -Quiet)) { "exterior XML lacks the shared cockpit mirror - run: node tools\port_sc_mirror.js"; exit 8 }
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_interior.gltf" -Pattern '"t154_panel_holes":1' -SimpleMatch -Quiet)) { "interior model lacks the panel-hole fix - run: node tools\fix_panel_holes.js $so\model"; exit 9 }
if (-not (Select-String -Path "$so\model\x0_TU154M_2024_interior.gltf" -Pattern '"t154_ils_facing":2' -SimpleMatch -Quiet)) { "interior model lacks the ILS window facing fix - run: node tools\fix_ils_facing.js $so\model"; exit 12 }
if (-not (Select-String -Path "$so\model\TU154M_2024_interior.xml" -Pattern 't154_left_only' -SimpleMatch -Quiet)) { "interior model lacks the left-click-only fix - run: node tools\fix_left_only.js $so\model"; exit 13 }
if (-not (Select-String -Path "$so\model\TU154M_2024_ext.xml" -Pattern 'L:T154_anim_light_open_left' -SimpleMatch -Quiet)) { "exterior model lacks the landing-lamp fix - run: node tools\fix_ext_lamps.js $so\model"; exit 10 }
if (-not (Select-String -Path "$so\model\TU154M_2024_ext.xml" -Pattern '1 sp9 154 sp7 ' -SimpleMatch -Quiet)) { "exterior model lacks the visibility-chain fix - run: node tools\fix_vis_chain.js $so\model"; exit 11 }
if (-not (Select-String -Path "$so\model\TU154M_2024_interior.xml" -Pattern 'LeftSingle+RightSingle+WheelUp+WheelDown+Leave' -SimpleMatch -Quiet)) { "interior model lacks the MSRP dial fix - run: node tools\fix_msrp_dials.js $so\model"; exit 14 }
if (Test-Path "$so\wasm") { "common\wasm must not exist - the gauge wasm lives in common\panel"; exit 5 }
if (-not ((Get-Content '%USERPROFILE%\Documents\MSFS_SIM_LOCK.txt' -ErrorAction SilentlyContinue) -match 'Tu154M')) { "MSFS lock held: $(Get-Content '%USERPROFILE%\Documents\MSFS_SIM_LOCK.txt')"; exit 3 }
if (Get-Process fspackagetool -ErrorAction SilentlyContinue) { "another fspackagetool is running - wait"; exit 2 }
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
$old = "$env:APPDATA\Microsoft Flight Simulator 2024\Packages\Community\tu154m-2024"
if (Test-Path $old) { $bk = "$env:USERPROFILE\Documents\Tu154M_MSFS_backup_0410_comp\community_tu154m-2024_$(Get-Date -f MMdd_HHmm)"; Move-Item $old $bk; "old package moved out of Community to $bk" }
$dev = "$env:APPDATA\Microsoft Flight Simulator 2024\WASM\MSFS2024\tu154m-fs\work\dev"
if (Test-Path $dev) { Remove-Item -Recurse -Force $dev; "reload overlay cleared" }
