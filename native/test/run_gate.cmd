@echo off
rem TEST stream: node gate of the shipped wasm (native\build\out[_TAG]\tu154_native.wasm, built by bash native/build/build.sh)
rem boot + 3000 frames, no traps, memory stable, update ms per frame; then the click sequence of run_clicks replayed into
rem the wasm for the same frame count, final L:vars compared with the desk twin (TWIN).
rem   native\test\run_gate.cmd          -> native\test\out[_TAG]\gate.json, gate_clicks.json     (NATIVE_TAG=<stream> optional)
setlocal
cd /d "%~dp0..\.."
call native\test\tag.cmd
node native\test\gate\run_wasm.js --frames 3000 --json %TOUT%\gate.json || exit /b 1
if exist %TOUT%\clicks_lvars_end.tsv node native\test\gate\run_wasm.js --seq %TOUT%\clicks_seq.tsv --twin %TOUT%\clicks_lvars_end.tsv --json %TOUT%\gate_clicks.json
exit /b %ERRORLEVEL%
