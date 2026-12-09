@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if not exist out mkdir out
cl /nologo /std:c++20 /EHsc /O2 /W3 /MD /Foout\ /Feout\test_slog.exe test_slog.cpp ..\..\src\s2x_slog.cpp || exit /b 1
out\test_slog.exe
