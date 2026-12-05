@echo off
rem GFX stream: offline renderer build -> native\build\gfx_desk\gfx_shot.exe
setlocal
call "%~dp0..\..\host\build\host\msvc_env.cmd"
node "%~dp0tools\build_shot.js" %*
exit /b %ERRORLEVEL%
