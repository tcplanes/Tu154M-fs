@echo off
rem TEST stream: per-stream tag (set NATIVE_TAG=<stream>, like build.sh). Sets DESK (exe dir) and TOUT (test out dir):
rem   no tag: native\build\desk, native\test\out      tag elec: native\build\desk_elec, native\test\out_elec
set "DESK=native\build\desk"
set "TOUT=native\test\out"
if not "%NATIVE_TAG%"=="" set "DESK=native\build\desk_%NATIVE_TAG%"
if not "%NATIVE_TAG%"=="" set "TOUT=native\test\out_%NATIVE_TAG%"
if not exist "%TOUT%" mkdir "%TOUT%"
