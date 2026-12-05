# COORD debug: run fspackagetool without Tee (lock taken/released here)
$lock='%USERPROFILE%\Documents\MSFS_SIM_LOCK.txt'
if ((Test-Path $lock) -or (Get-Process FlightSimulator2024,fspackagetool -ErrorAction SilentlyContinue)) { "busy - lock or MSFS/fspackagetool running"; exit 2 }
"Tu154M-coordinator fspackagetool-build $(Get-Date -f HH:mm) $((Get-Date).AddMinutes(20).ToString('HH:mm'))" | Set-Content $lock
& 'C:\MSFS 2024 SDK\Tools\bin\fspackagetool.exe' '%USERPROFILE%\Documents\Tu154M_MSFS\project\Tu154M.xml' -forcesteam -nopause
"RAW EXIT $LASTEXITCODE"
Remove-Item $lock
