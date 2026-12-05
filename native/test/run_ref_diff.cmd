@echo off
rem TEST stream: native vs Lua reference on the same click sequence, per dataref per frame.
rem   native\test\run_ref_diff.cmd [filter]      (filter = t154n clicks --filter; empty = every row, ~11 min of Lua)
rem 1. t154n clicks (dt 1/30 like the Lua harness) -> out\ref\clicks_seq.tsv + native_trace.txt
rem 2. host Lua harness (test tooling only) replays the sequence -> out\ref\lua_trace.txt  (native\test\ref\replay_clicks.lua)
rem 3. node native\test\ref\ref_diff.js -> out\ref\ref_diff.txt / .csv, summary line "REFDIFF ..."
setlocal
cd /d "%~dp0..\.."
call native\test\tag.cmd
set "R=%CD%\%TOUT%\ref"
if not exist "%R%" mkdir "%R%"
call native\test\build_desk.cmd --allow-fail || exit /b 2
set "F="
if not "%~1"=="" set "F=--filter %~1"
%DESK%\t154n.exe clicks %F% --out "%R%" --trace "%R%\native_trace.txt" 2> "%R%\native_stderr.txt"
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
