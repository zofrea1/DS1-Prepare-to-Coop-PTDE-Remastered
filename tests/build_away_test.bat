@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Builds and runs the offline test of a fallen player's wait when nobody is near the fight (src\shared\away.h) against
rem tests\away_test.cpp. Exit code 0 when all pass. Nothing of a game is touched.
setlocal
cd /d "%~dp0.."
set VCVARS="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
if not exist build\away_test mkdir build\away_test
cmd /c "call %VCVARS% x64 >nul && cl /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX tests\away_test.cpp /Fobuild\away_test\ /Febuild\away_test\away_test.exe /link /INCREMENTAL:NO"
if errorlevel 1 exit /b 1
build\away_test\away_test.exe
