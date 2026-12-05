@echo off
rem Desktop build of the ANIM + ENV systems + test-only core stand-in (MSVC, same env as host/build/host).
call "%~dp0..\..\..\host\build\host\msvc_env.cmd"
cd /d "%~dp0"
if not exist out mkdir out
set SYS=..\..\src\sys\anim
set ENV=
for %%d in (fire antiice kskv msrp overhead) do if exist ..\..\src\sys\%%d\*.cpp call set ENV=%%ENV%% ..\..\src\sys\%%d\*.cpp
cl /nologo /O2 /EHsc /std:c++17 /W3 /wd4244 /fp:precise /Foout\ /Feout\anim_test.exe test_main.cpp test_core.cpp ..\..\src\gen\drefs.gen.cpp %SYS%\switch_anim.cpp %SYS%\ext_anim.cpp %SYS%\rain_mask.cpp %SYS%\vent.cpp %ENV% /link /LIBPATH:"%MSVC%\lib\x64" /LIBPATH:"%WK%\Lib\%WKV%\ucrt\x64" /LIBPATH:"%WK%\Lib\%WKV%\um\x64" >out\build.log || (type out\build.log & exit /b 1)
