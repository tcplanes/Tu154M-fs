# MSFS 2020 package: tools\port_2020.js (project -> project2020, classic SimObject) + the MSFS 2020 SDK fspackagetool.
# Output: project2020\Packages\tu154m-fs (not copied into any Community folder). Run with both simulators closed.
$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot -Parent
$sdk = if ($env:MSFS_SDK) { $env:MSFS_SDK } else { 'C:\MSFS SDK' }
if (-not (Test-Path "$sdk\Tools\bin\fspackagetool.exe")) { "MSFS 2020 SDK not found ($sdk) - set MSFS_SDK"; exit 2 }
if (Get-Process FlightSimulator,FlightSimulator2024,fspackagetool -ErrorAction SilentlyContinue) { "a simulator or another package build is running - close it first"; exit 3 }
node "$root\tools\port_2020.js"
if ($LASTEXITCODE -ne 0) { "port_2020.js failed"; exit 4 }
New-Item -ItemType Directory -Force "$root\logs" | Out-Null
& "$sdk\Tools\bin\fspackagetool.exe" "$root\project2020\Tu154M.xml" -forcesteam -nopause *>&1 | Tee-Object "$root\logs\build2020_$(Get-Date -f HHmm).log"
"fspackagetool exit: $LASTEXITCODE"
if (-not (Test-Path "$root\project2020\Packages\tu154m-fs\layout.json")) { "build failed (no layout.json)"; exit 7 }
"built: $root\project2020\Packages\tu154m-fs"
