@echo off
call "%USERPROFILE%\Documents\Tu154M_MSFS\host\build\host\msvc_env.cmd" >nul
cl /nologo /O2 /MD /EHsc lprobe.cpp /I"C:\MSFS 2024 SDK\SimConnect SDK\include" "C:\MSFS 2024 SDK\SimConnect SDK\lib\static\SimConnect.lib" ws2_32.lib shlwapi.lib user32.lib advapi32.lib ole32.lib shell32.lib
