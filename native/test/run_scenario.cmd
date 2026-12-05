@echo off
rem TEST stream: scenario ref diff. One scripted scenario (native\test\scen\<name>.lua) drives both the native desk twin
rem (t154n scen, MSFS world = host\tests\mock_msfs.lua in embedded Lua) and the tu154-M Lua reference (host harness,
rem test tooling only), then every dataref is compared per traced frame.
rem   native\test\run_scenario.cmd <name> [--stream ELEC|ENG|AIRFRAME|ENV|INST|AVX|XTLUA|GFX|SND] [--only REGEX]
rem   names: smoke, elec, apu, engines, flight (see native\test\scen\*.lua)
rem   env NATIVE_TAG=<stream>: own build + out dirs; T154_DIFF_ONLY=1: only re-run the diff (e.g. with another --stream);
rem       T154_NOBUILD=1: skip the desk build
rem -> native\test\out[_TAG]\scen\<name>\ref_diff.txt / .csv, native_stdout.txt, lua_stdout.txt, marks.txt
setlocal
cd /d "%~dp0..\.."
if "%~1"=="" (echo usage: run_scenario.cmd ^<name^> [--stream S] [--only REGEX] & exit /b 2)
call native\test\tag.cmd
set "NAME=%~n1"
set "SF=%CD%\native\test\scen\%NAME%.lua"
if not exist "%SF%" (echo no scenario %SF% & exit /b 2)
set "R=%CD%\%TOUT%\scen\%NAME%"
if not exist "%R%" mkdir "%R%"
set "RA="
:args
shift
if "%~1"=="" goto run
set "RA=%RA% %1"
goto args
:run
if "%T154_DIFF_ONLY%"=="1" goto diff
if not "%T154_NOBUILD%"=="1" (call native\test\build_desk.cmd --allow-fail > "%R%\build.txt" 2>&1 || (type "%R%\build.txt" & exit /b 2))
if exist "%R%\build.txt" findstr /b /c:"EXCLUDED" "%R%\build.txt"
rem fresh module work folder per run (native\test\desk\compat.h)
set "T154_DESK_WORK=%R%\work"
if exist "%T154_DESK_WORK%" rd /s /q "%T154_DESK_WORK%"
mkdir "%T154_DESK_WORK%"
%DESK%\t154n.exe scen "%SF%" --trace "%R%\native_trace.txt" --marks "%R%\marks.txt" --results "%R%\native_results.txt" > "%R%\native_stdout.txt" 2> "%R%\native_stderr.txt"
set "T154_SCEN=%SF%"
set "T154_TRACE=%R%\lua_trace.txt"
set "T154_MARKS=%R%\lua_marks.txt"
set "T154_RESULTS=%R%\lua_results.txt"
set "OUT=%R%\lua"
set QUIET=1
set DRAW=0
set T154_NAT=0
set T154_GCACHE=0
pushd host
build\host\lua51.exe tests\run_boot.lua 0 ..\native\test\ref\scen_lua.lua > "%R%\lua_stdout.txt" 2>&1
popd
:diff
findstr /b /c:"SCEN" "%R%\native_stdout.txt" "%R%\lua_stdout.txt"
findstr /b /c:"FAIL" "%R%\native_stdout.txt" "%R%\lua_stdout.txt"
node native\test\ref\ref_diff.js "%R%\native_trace.txt" "%R%\lua_trace.txt" - "%R%\ref_diff" --marks "%R%\marks.txt" %RA%
exit /b %ERRORLEVEL%
