# Reload the Tu-154M avionics / systems Lua while MSFS is running (no sim restart, no package build).
#   powershell -ExecutionPolicy Bypass -File %USERPROFILE%\Documents\Tu154M_MSFS\tools\reload_avionics.ps1 [-NoStage] [-Clear]
# 1. stage    node host\tools\stage_pkg.js --no-nav   xp154 Lua/data + host Lua -> host\build\pkg   (skip: -NoStage)
# 2. overlay  every staged file whose content differs from the INSTALLED package goes to the gauge work folder
#             (%APPDATA%\Microsoft Flight Simulator 2024\WASM\MSFS2024\tu154m-fs\work\dev\<package path>) + dev\index.txt.
#             The host (lua/host/init.lua, gauge.cpp run_file) reads listed files from there instead of the package.
#             WHY: MSFS reads a package file at the size layout.json recorded at sim start - files changed in the Community
#             folder come back truncated (01/12: vfs.lua "unfinished string near <eof>"). The Community package is never
#             written by this script.
# 3. also     the staged files go to project\PackageSources (the next package build includes them)
# 4. reload   L:T154_HOST_RELOAD = 1 over SimConnect: the gauge closes its Lua state and boots again
# -Clear      empties the overlay (back to the installed package) and reloads. build_package.ps1 clears it too.
# Limits: the wasm (C code), the 3D model and the XML click spots still need a package build + sim restart. New files
# (not in the installed package) are served too, but a SASL directory listing may not show them.
param([switch]$NoStage, [switch]$Clear)
$ErrorActionPreference = 'Stop'
$root = '%USERPROFILE%\Documents\Tu154M_MSFS'
$rel  = 'html_ui\Pages\VCockpit\Instruments\TU154M\SASL'
$comm = "$env:APPDATA\Microsoft Flight Simulator 2024\Packages\Community\tu154m-fs\$rel"
$dev  = "$env:APPDATA\Microsoft Flight Simulator 2024\WASM\MSFS2024\tu154m-fs\work\dev"
$lv   = "$root\tools\lvwatch\lvwatch.exe"
if (-not (Get-Process FlightSimulator2024 -ErrorAction SilentlyContinue)) { "MSFS is not running - nothing to reload"; exit 1 }
if (Test-Path $dev) { Remove-Item -Recurse -Force $dev }
if (-not $Clear) {
  if (-not $NoStage) {
    & node "$root\host\tools\stage_pkg.js" --no-nav | Out-Null
    if ($LASTEXITCODE) { throw 'stage_pkg.js failed' }
  }
  $src = "$root\host\build\pkg\$rel"
  robocopy $src "$root\project\PackageSources\$rel" /E /XD nav /NJH /NJS /NP /NDL /NFL | Out-Null
  $list = New-Object System.Collections.Generic.List[string]
  foreach ($f in Get-ChildItem -Recurse -File $src) {
    $r = $f.FullName.Substring($src.Length + 1)
    if ($r -like 'nav\*' -or $f.Extension -in '.ttf', '.otf') { continue }   # fonts: fspackagetool rewrites them, unchanged sources
    $i = Get-Item -LiteralPath (Join-Path $comm $r) -ErrorAction SilentlyContinue
    if ($i -and $i.Length -eq $f.Length -and ([Math]::Abs(($i.LastWriteTimeUtc - $f.LastWriteTimeUtc).TotalSeconds) -lt 2 -or
        (Get-FileHash -LiteralPath $i.FullName -Algorithm MD5).Hash -eq (Get-FileHash -LiteralPath $f.FullName -Algorithm MD5).Hash)) { continue }
    $d = Join-Path $dev $r
    New-Item -ItemType Directory -Force (Split-Path $d) | Out-Null
    Copy-Item -LiteralPath $f.FullName $d
    $list.Add($r.Replace('\', '/'))
    if (-not $i) { Write-Warning "new file (not in the installed package): $r" }
  }
  if ($list.Count) {
    [IO.File]::WriteAllText("$dev\index.txt", ($list -join "`n") + "`n")
    "overlay: $($list.Count) changed file(s)"; $list | Select-Object -First 30 | ForEach-Object { "  $_" }
  } else { "overlay: no changed files (installed package is current)" }
} else { "overlay cleared" }
& $lv set T154_HOST_RELOAD 1
"reload requested - watch: tools\lvwatch\lvwatch.exe 60 T154_HOST_READY T154_HOST_RELOADS T154_HOST_STATE T154_HOST_ERRORS_C"
