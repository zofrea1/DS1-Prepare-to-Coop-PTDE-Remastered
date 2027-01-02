@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Builds and runs the offline test of src\shared\lanternorder.h (tests\lantern_order_test.cpp). Exit code 0 when all pass.
setlocal
cd /d "%~dp0.."
set VCVARS="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
if not exist build\lantern_order_test mkdir build\lantern_order_test
cmd /c "call %VCVARS% x64 >nul && cl /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX tests\lantern_order_test.cpp /Fobuild\lantern_order_test\ /Febuild\lantern_order_test\lantern_order_test.exe /link /INCREMENTAL:NO"
if errorlevel 1 exit /b 1
build\lantern_order_test\lantern_order_test.exe
