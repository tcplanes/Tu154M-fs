@echo off
rem CLICKS desktop tests (MSVC, same env as host/build/host): native\clicks\test\build.cmd, then out\clicks_test.exe
call "%~dp0..\..\..\host\build\host\msvc_env.cmd"
cd /d "%~dp0"
if not exist out mkdir out
set SYS=..\..\src\sys\clicks
set XT=..\..\src\sys\xt
cl /nologo /O1 /EHsc /std:c++17 /W3 /wd4244 /wd4996 /fp:precise /Foout\ /Feout\clicks_test.exe test_main.cpp stub_core.cpp ..\..\src\gen\drefs.gen.cpp %SYS%\clicks_core.cpp %SYS%\sw_init.cpp %SYS%\init_values.gen.cpp %SYS%\sw_panels.cpp %SYS%\cmd_xtlua.cpp %SYS%\cmd_avionics.cpp %SYS%\cmd_sim.cpp %XT%\*.cpp >out\build.log || (type out\build.log & exit /b 1)
echo build ok
