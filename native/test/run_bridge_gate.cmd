@echo off
rem BR-TEST: bridge gate (BRIDGE.md) - run by CORE before the final build. Never starts MSFS (the exe runs on the SimLink mock).
rem   native\test\run_bridge_gate.cmd            FAST (~1 min): TWIN + VIEW in one replay, CRASH, quick PERF, in parallel
rem   native\test\run_bridge_gate.cmd --full     FULL (~13 min): + STANDIN, separate VIEW replay, real-time PERF with engines
rem   other options: [--exe F] [--reuse] [--no-view] [--no-perf] [--no-crash] [--port N (47165)] [--linger S] [--perf-hold S]
rem   TWIN exe on the mock == desk (frames, 2582 L:vars, writes / events) | VIEW_PANEL / VIEW_EFB ws frames pixel-equal to
rem   the desk renders | CRASH handler log + dump | PERF CPU + bandwidth report | LOG_* systems.log checks
rem   -> native\test\out[_TAG]\bridge\gate.txt, perf_report.md        (NATIVE_TAG=<stream> optional; exe: T154_BRIDGE_EXE)
setlocal
cd /d "%~dp0..\.."
node native\test\bridge\run_gate.js %*
exit /b %ERRORLEVEL%
