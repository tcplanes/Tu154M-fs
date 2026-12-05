@echo off
rem BR-TEST: build + run the SimLink mock self-test (mock_link.cpp + desk world store, no module) -> native\test\out_bridge
setlocal
cd /d "%~dp0..\..\.."
call host\build\host\msvc_env.cmd
set "O=native\test\out_bridge\selftest"
if not exist "%O%" mkdir "%O%"
cl /nologo /O2 /std:c++20 /EHsc /MT /utf-8 /W3 /wd4996 /D_CRT_SECURE_NO_WARNINGS /Fo"%O%\\" /Fe"%O%\mock_selftest.exe" native\test\tools\mock_selftest.cpp native\test\bridge\mock_link.cpp native\test\desk\store.cpp > "%O%\build.txt" 2>&1 || (type "%O%\build.txt" & exit /b 2)
"%O%\mock_selftest.exe" "%O%"
exit /b %ERRORLEVEL%
