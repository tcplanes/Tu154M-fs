@echo off
rem TEST stream: click test of the desktop twin -> native\test\out[_TAG]\clicks_report.csv, clicks_summary.txt, clicks_seq.tsv
rem   native\test\run_clicks.cmd [t154n clicks options, e.g. --filter switchers/eng | --hold 0]     (NATIVE_TAG=<stream> optional)
setlocal
cd /d "%~dp0..\.."
call native\test\tag.cmd
call native\test\build_desk.cmd --allow-fail || exit /b 2
rem fresh module work folder per run (\work\ starts empty, like the wasm gate; native\test\desk\compat.h)
set "T154_DESK_WORK=%CD%\%TOUT%\clicks_work"
if exist "%T154_DESK_WORK%" rd /s /q "%T154_DESK_WORK%"
mkdir "%T154_DESK_WORK%"
%DESK%\t154n.exe clicks %* 2> %TOUT%\clicks_stderr.txt
exit /b %ERRORLEVEL%
