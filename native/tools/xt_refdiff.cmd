@echo off
rem XTLUA stream: TEST's reference diff (native\test\run_ref_diff.cmd) on the private desk build (native\tools\xt_desk.js:
rem core + anim + clicks + xt only) into native\build\desk_xtlua\ref.   native\tools\xt_refdiff.cmd [click filter]
setlocal
cd /d "%~dp0..\.."
set "R=%CD%\native\build\desk_xtlua\ref"
if not exist "%R%" mkdir "%R%"
call "%CD%\host\build\host\msvc_env.cmd"
node native\tools\xt_desk.js || exit /b 2
set "F="
if not "%~1"=="" set "F=--filter %~1"
native\build\desk_xtlua\t154n.exe clicks %F% --out "%R%" --trace "%R%\native_trace.txt" 2> "%R%\native_stderr.txt"
set "T154_SEQ=%R%\clicks_seq.tsv"
set "T154_TRACE=%R%\lua_trace.txt"
set "OUT=%R%\lua"
set QUIET=1
set T154_NAT=0
set T154_GCACHE=0
pushd host
build\host\lua51.exe tests\run_boot.lua 0 ..\native\test\ref\replay_clicks.lua > "%R%\lua_stdout.txt" 2>&1
popd
findstr /c:"replay_clicks" "%R%\lua_stdout.txt"
node native\test\ref\ref_diff.js "%R%\native_trace.txt" "%R%\lua_trace.txt" "%R%\clicks_report.csv" "%R%\ref_diff"
exit /b %ERRORLEVEL%
