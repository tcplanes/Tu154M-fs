@echo off
rem TEST stream: desktop twin build (MSVC /O2) -> native\build\desk\t154n.exe   (native\test\build_desk.cmd [--clean])
setlocal
call "%~dp0..\..\host\build\host\msvc_env.cmd"
node "%~dp0tools\build_desk.js" %*
exit /b %ERRORLEVEL%
