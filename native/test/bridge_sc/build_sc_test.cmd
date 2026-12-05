@echo off
rem BR-SC offline test: native\test\bridge_sc\build_sc_test.cmd -> native\build\bridge_sc\sc_test.exe (built + run)
rem Needs the desk SDK header copy (native\build\desk\inc, made by native\test\build_desk.cmd).
setlocal
call "%~dp0..\..\..\host\build\host\msvc_env.cmd"
set "NAT=%~dp0..\.."
set "OUT=%NAT%\build\bridge_sc"
if not exist "%OUT%" mkdir "%OUT%"
set "SC=C:\MSFS 2024 SDK\SimConnect SDK"
set FL=/nologo /c /O2 /std:c++20 /EHsc /MT /utf-8 /W3 /wd4244 /wd4267 /wd4996 /wd4305 /wd4005 /D__INTELLISENSE__ /DT154_DESK /DT154_BRIDGE /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /FIinitializer_list /FIcstdint
set INC=/I"%NAT%\build\desk\inc" /I"%NAT%\src\core" /I"%NAT%\src" /I"%NAT%\bridge" /I"%SC%\include"
pushd "%OUT%"
for %%F in (bridge\sc_api.cpp bridge\sc_keys.cpp bridge\sc_tcas.cpp bridge\files_net.cpp bridge\sc_link.cpp test\desk\rpn.cpp test\bridge_sc\sc_test.cpp test\bridge_sc\sc_test_sdk.cpp) do (
  cl %FL% /FI"%NAT%\test\desk\compat.h" %INC% "%NAT%\%%F" /Fo"%OUT%\%%~nF.obj" || (popd & exit /b 1)
)
link /nologo /OUT:"%OUT%\sc_test.exe" sc_api.obj sc_keys.obj sc_tcas.obj files_net.obj rpn.obj sc_test.obj sc_test_sdk.obj winhttp.lib ws2_32.lib || (popd & exit /b 1)
popd
"%OUT%\sc_test.exe"
exit /b %ERRORLEVEL%
