@echo off
rem BR-SC gate: whole module + bridge files, /MD, linked with SimConnect static lib (no msfs_mock.cpp)
setlocal
call "%~dp0..\..\..\host\build\host\msvc_env.cmd"
node "%~dp0link_check.js" %*
exit /b %ERRORLEVEL%
