# Tu-154M COORD: stop the MSFS 2024 run THIS session started. Only with our lock held.
# Never stops: browsers/shell, or fspackagetool builds we didn't start.
param([switch]$Force)
$ErrorActionPreference = 'SilentlyContinue'
$lock = '%USERPROFILE%\Documents\MSFS_SIM_LOCK.txt'
if (-not (Test-Path $lock) -or -not ((Get-Content $lock) -match 'Tu154M')) { "MSFS lock is not held by Tu154M: NOT stopping anything."; return }
if (-not $Force -and (Get-Process fspackagetool)) { "fspackagetool is running: NOT stopping anything (pass -Force only for our own build)."; return }
$rootNames = 'FlightSimulator2024.exe','fspackagetool.exe','fsdevmodelauncher.exe','Tu154SharedCockpit.exe'
$pathLike  = '*\steamapps\common\MSFS2024\*','*\MSFS 2024 SDK\*','*Microsoft.Limitless_*','*\Documents\Tu154M_MSFS\*'
$neverPath = '*\Documents\OTHER_PROJECT\*'
$neverKill = 'chrome.exe','msedge.exe','msedgewebview2.exe','firefox.exe','opera.exe','brave.exe','explorer.exe',
             'updater.exe','chrome-native-host.exe','steam.exe','steamwebhelper.exe','claude.exe','TeamViewer.exe','crashpad_handler.exe'
$all = Get-CimInstance Win32_Process
function Test-Never($p) { ($p.Name -in $neverKill) -or ($p.ExecutablePath -like $neverPath) }
function Test-Ours($p) {
  if (Test-Never $p) { return $false }
  if ($p.Name -in $rootNames) { return $true }
  foreach ($l in $pathLike) { if ($p.ExecutablePath -like $l) { return $true } }
  return $false }
$ids = [Collections.Generic.HashSet[int]]::new()
function Add-Tree($id) {
  if (-not $ids.Add([int]$id)) { return }
  foreach ($c in ($all | Where-Object ParentProcessId -eq $id)) { if (-not (Test-Never $c)) { Add-Tree $c.ProcessId } } }
foreach ($r in @($all | Where-Object { Test-Ours $_ })) { Add-Tree $r.ProcessId }
foreach ($id in $ids) { $p = $all | Where-Object ProcessId -eq $id; "stopping {0} ({1})" -f $p.Name, $id; Stop-Process -Id $id -Force }
Start-Sleep 3
$left = Get-Process FlightSimulator2024,fspackagetool
if ($left) { "LEFTOVER: " + ($left | ForEach-Object { "$($_.Name)($($_.Id))" }) } else { "MSFS stopped." }
