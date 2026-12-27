@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Builds and runs the offline test of a boss fight that ends with our death (src\shared\lostfight.h). Exit code 0 when all
rem pass. Nothing of a game is touched.
setlocal
cd /d "%~dp0.."
set VCVARS="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
if not exist build\lostfight_test mkdir build\lostfight_test
cmd /c "call %VCVARS% x64 >nul && cl /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX tests\lostfight_test.cpp /Fobuild\lostfight_test\ /Febuild\lostfight_test\lostfight_test.exe /link /INCREMENTAL:NO"
if errorlevel 1 exit /b 1
build\lostfight_test\lostfight_test.exe
