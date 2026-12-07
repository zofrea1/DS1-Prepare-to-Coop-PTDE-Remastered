@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Builds and runs the offline test of the free play vault (src\shared\vault.h) against tests\vault_test.cpp, as a
rem 32-bit program (the PTDE build's width) and as a 64-bit one (Remastered's). Exit code 0 when all pass.
setlocal
cd /d "%~dp0.."
set VCVARS="C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
for %%a in (x86 x64) do (
    if not exist build\vault_test\%%a mkdir build\vault_test\%%a
    cmd /c "call %VCVARS% %%a >nul && cl /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX tests\vault_test.cpp /Fobuild\vault_test\%%a\ /Febuild\vault_test\%%a\vault_test.exe /link /INCREMENTAL:NO"
    if errorlevel 1 exit /b 1
    build\vault_test\%%a\vault_test.exe
    if errorlevel 1 exit /b 1
)
