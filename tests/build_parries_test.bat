@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Builds and runs the offline test of the parries (src\shared\parries.h) against tests\parries_test.cpp, as a
rem 32-bit program (the PTDE build's width) and as a 64-bit one (Remastered's). Exit code 0 when all pass.
setlocal
cd /d "%~dp0.."
set VCVARS="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
for %%a in (x86 x64) do (
    if not exist build\parries_test\%%a mkdir build\parries_test\%%a
    cmd /c "call %VCVARS% %%a >nul && cl /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX tests\parries_test.cpp /Fobuild\parries_test\%%a\ /Febuild\parries_test\%%a\parries_test.exe /link /INCREMENTAL:NO"
    if errorlevel 1 exit /b 1
    build\parries_test\%%a\parries_test.exe
    if errorlevel 1 exit /b 1
)
