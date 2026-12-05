@echo off
rem ABSU stream: compile Tu154M_Systems.exe into native\build\bridge_absu only (never build\bridge)
setlocal
set "T154_BUILD_OUT=%~dp0..\..\build\bridge_absu"
call "%~dp0..\..\build\build_bridge.cmd" %*
exit /b %ERRORLEVEL%
