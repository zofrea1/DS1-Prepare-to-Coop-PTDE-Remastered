@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Builds and runs the offline test of what a start of the game is (src\shared\startmode.h, src\dsr\config.cpp and the FPS Unlock's INI
rem reader) against tests\dsr\startmode_test.cpp. Exit code 0 when all pass. Nothing of a game is touched.
setlocal
cd /d "%~dp0..\.."
set VCVARS="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
set OUT=build\dsr\startmode_test
if not exist %OUT% mkdir %OUT%
powershell -NoProfile -ExecutionPolicy Bypass -File tools\make_ini_dsr.ps1 -Out %OUT%\shipped.ini
if errorlevel 1 exit /b 1
cmd /c "call %VCVARS% x64 >nul && cl /nologo /std:c++17 /O1 /MT /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS /Isrc\dsr /Isrc /Ifps-unlock\src\dsr /Ifps-unlock\src\common tests\dsr\startmode_test.cpp src\dsr\config.cpp fps-unlock\src\dsr\settings.cpp /Fo%OUT%\ /Fe%OUT%\startmode_test.exe /link /INCREMENTAL:NO user32.lib"
if errorlevel 1 exit /b 1
%OUT%\startmode_test.exe %OUT%\files %OUT%\shipped.ini
