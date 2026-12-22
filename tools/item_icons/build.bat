@echo off
rem Builds tools\item_icons\render.exe into build\item_icons (a tool: nothing of it goes into the mod).
setlocal
cd /d "%~dp0..\.."
if not exist build\item_icons mkdir build\item_icons
call "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul 2>nul
cl /nologo /std:c++17 /O2 /fp:fast /arch:AVX2 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /Fobuild\item_icons\ /Febuild\item_icons\render.exe tools\item_icons\render.cpp
exit /b %errorlevel%
