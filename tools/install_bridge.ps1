# CORE - install / remove the Tu-154M systems bridge (native\BRIDGE.md). Run only after the user's go, MSFS closed.
#   powershell -ExecutionPolicy Bypass -File tools\install_bridge.ps1            install (exe + exe.xml + bridge panel.cfg + package)
#   powershell -ExecutionPolicy Bypass -File tools\install_bridge.ps1 -Remove    rollback (exe.xml entry off, wasm panel.cfg, package)
param([switch]$Remove)
$ErrorActionPreference = 'Stop'
$root    = '%USERPROFILE%\Documents\Tu154M_MSFS'
$exeSrc  = "$root\native\build\bridge\Tu154M_Systems.exe"
$binDir  = "$env:LOCALAPPDATA\Tu154M_Systems\bin"
$exeDst  = "$binDir\Tu154M_Systems.exe"
$exeXml  = "$env:APPDATA\Microsoft Flight Simulator 2024\exe.xml"
$panel   = "$root\project\PackageSources\SimObjects\Airplanes\TU154M_2024\common\panel\panel.cfg"
$panelBr = "$root\project\staging\panel_bridge.cfg"          # BR-VIEW: html gauges T154Bridge.html?gauge=panel|efb
$panelWa = "$root\project\staging\panel_wasm.cfg"            # the wasm panel.cfg, kept for -Remove
$bak     = "%USERPROFILE%\Documents\Tu154M_MSFS_backup_0410_comp\bridge_install_$(Get-Date -f MMdd_HHmm)"
$name    = 'Tu154M Systems'

if (Get-Process | Where-Object { $_.Name -match 'FlightSimulator|fspackagetool' }) { 'MSFS or fspackagetool is running - close it first'; exit 1 }
Get-Process Tu154M_Systems -ErrorAction SilentlyContinue | Stop-Process -Force   # our own exe only
New-Item -ItemType Directory -Force $bak | Out-Null
Copy-Item $exeXml "$bak\exe.xml"; Copy-Item $panel "$bak\panel.cfg"
"backup: $bak"

# exe.xml: remove any old entry of ours, then (install) add one before </SimBase.Document>; other add-ons untouched
$x = [IO.File]::ReadAllText($exeXml)
$x = [regex]::Replace($x, '\s*<Launch\.Addon>(?:(?!</Launch\.Addon>)[\s\S])*?<Name>' + [regex]::Escape($name) + '</Name>[\s\S]*?</Launch\.Addon>', '')
if (-not $Remove) {
  if (-not (Test-Path $exeSrc)) { "missing $exeSrc - build it first (native\build\build_bridge.cmd)"; exit 1 }
  New-Item -ItemType Directory -Force $binDir | Out-Null
  Copy-Item $exeSrc $exeDst -Force
  $entry = "`r`n`t<Launch.Addon>`r`n`t`t<Disabled>False</Disabled>`r`n`t`t<ManualLoad>False</ManualLoad>`r`n`t`t<Name>$name</Name>`r`n`t`t<Path>$exeDst</Path>`r`n`t`t<CommandLine>auto</CommandLine>`r`n`t`t<NewConsole>False</NewConsole>`r`n`t</Launch.Addon>"
  $i = $x.LastIndexOf('</SimBase.Document>')
  if ($i -lt 0) { 'exe.xml has no </SimBase.Document> - not touched'; exit 1 }
  $x = $x.Substring(0, $i).TrimEnd() + $entry + "`r`n" + $x.Substring($i)
}
[xml]$check = $x                                              # must still parse
[IO.File]::WriteAllText($exeXml, $x, (New-Object Text.UTF8Encoding $false))
"exe.xml: " + ($(if ($Remove) { 'entry removed' } else { "entry '$name' -> $exeDst" }))

# panel.cfg: html bridge gauges (install) or the wasm gauges (remove)
if (-not (Test-Path $panelWa)) { Copy-Item $panel $panelWa }
if ($Remove) { Copy-Item $panelWa $panel -Force } else {
  if (-not (Test-Path $panelBr)) { "missing $panelBr (BR-VIEW)"; exit 1 }
  Copy-Item $panelBr $panel -Force
}
'panel.cfg switched'

# package build + Community mirror (the lock is taken by the caller per Documents\MSFS_SIM_LOCK.txt rules)
& powershell -ExecutionPolicy Bypass -File "$root\tools\build_package.ps1"
exit $LASTEXITCODE
