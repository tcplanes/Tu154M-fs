@echo off
rem CLICKS + real core integration check (MSVC): native\clicks\test\core_link.cmd
call "%~dp0..\..\..\host\build\host\msvc_env.cmd"
cd /d "%~dp0"
if not exist out\cl mkdir out\cl
set SYS=..\..\src\sys\clicks
set XT=..\..\src\sys\xt
set CORE=..\..\src\core
set GEN=..\..\src\gen
cl /nologo /O1 /EHsc /std:c++17 /W3 /wd4244 /wd4996 /Foout\cl\ /Feout\core_link.exe core_link.cpp %CORE%\state.cpp %CORE%\lvars.cpp %CORE%\sim.cpp %GEN%\drefs.gen.cpp %GEN%\lvars.gen.cpp %GEN%\simmap.gen.cpp ..\..\src\sim\*.cpp %SYS%\clicks_core.cpp %SYS%\sw_init.cpp %SYS%\init_values.gen.cpp %SYS%\sw_panels.cpp %SYS%\cmd_xtlua.cpp %SYS%\cmd_avionics.cpp %SYS%\cmd_sim.cpp %XT%\*.cpp >out\core_link_build.log || (type out\core_link_build.log & exit /b 1)
out\core_link.exe
