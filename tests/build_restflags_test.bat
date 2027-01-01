@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Builds and runs the offline test of the flags of the moment at a rest (src\shared\restflags.h). Exit code 0 when all
rem pass. Nothing of a game is touched.
setlocal
cd /d "%~dp0.."
set VCVARS="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
if not exist build\restflags_test mkdir build\restflags_test
cmd /c "call %VCVARS% x64 >nul && cl /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX tests\restflags_test.cpp /Fobuild\restflags_test\ /Febuild\restflags_test\restflags_test.exe /link /INCREMENTAL:NO"
if errorlevel 1 exit /b 1
build\restflags_test\restflags_test.exe
