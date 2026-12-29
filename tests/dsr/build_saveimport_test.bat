@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Builds and runs the offline test of the first start (src\shared\saveimport.h, importbox.h) against tests\dsr\saveimport_test.cpp.
rem Exit code 0 when all pass. Nothing of a game and no save of a player is touched, and no window is seen: the box is shown on a
rem desktop of its own. The boxes' pictures are in build\dsr\saveimport_test\pictures.
setlocal
cd /d "%~dp0..\.."
set VCVARS="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
set OUT=build\dsr\saveimport_test
if not exist %OUT%\pictures mkdir %OUT%\pictures
cmd /c "call %VCVARS% x64 >nul && cl /nologo /std:c++17 /utf-8 /O2 /MT /EHsc /W4 /WX /DIMPORTBOX_TEST /D_CRT_SECURE_NO_WARNINGS /Isrc\dsr /Isrc /Ifps-unlock\src\dsr /Ifps-unlock\src\common tests\dsr\saveimport_test.cpp src\shared\importbox.cpp src\shared\savewhole.cpp src\coop_lang_data.cpp fps-unlock\src\common\lang.cpp fps-unlock\src\common\lang_data.cpp /Fo%OUT%\ /Fe%OUT%\saveimport_test.exe /link /INCREMENTAL:NO advapi32.lib user32.lib gdi32.lib"
if errorlevel 1 exit /b 1
if "%1"=="fast" (%OUT%\saveimport_test.exe %OUT%\files) else (%OUT%\saveimport_test.exe %OUT%\files %OUT%\pictures)
