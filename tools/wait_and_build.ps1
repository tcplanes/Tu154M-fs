# COORD: wait until the MSFS lock is free and no MSFS/fspackagetool runs, take the lock, build, release.
$lock = '%USERPROFILE%\Documents\MSFS_SIM_LOCK.txt'
while ((Test-Path $lock) -or (Get-Process FlightSimulator2024,fspackagetool -ErrorAction SilentlyContinue)) { Start-Sleep 20 }
"Tu154M-coordinator fspackagetool-build $(Get-Date -f HH:mm) $((Get-Date).AddMinutes(20).ToString('HH:mm'))" | Set-Content $lock
& powershell -ExecutionPolicy Bypass -File %USERPROFILE%\Documents\Tu154M_MSFS\tools\build_package.ps1
if (-not (Get-Process FlightSimulator2024,fspackagetool -ErrorAction SilentlyContinue)) { Remove-Item $lock -ErrorAction SilentlyContinue; "lock released" }
"WAIT_AND_BUILD DONE $(Get-Date -f HH:mm)"
