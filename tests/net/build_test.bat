@echo off
if not defined NOLA_OUT set NOLA_OUT=..\..\cppbuild\Output
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if not exist out mkdir out
cl /nologo /std:c++20 /EHsc /O2 /W3 /MD /Foout\ /Feout\net_tool.exe net_tool.cpp ..\..\src\s2r_net.cpp ws2_32.lib || exit /b 1
set PH=/I%NOLA_OUT%\_deps\polyhook2-src /I%NOLA_OUT%\_deps\polyhook2-src\asmjit\src /I%NOLA_OUT%\_deps\polyhook2-src\asmtk\src /I%NOLA_OUT%\_deps\zydis-src\include /I%NOLA_OUT%\_deps\zydis-src\dependencies\zycore\include /DZYDIS_STATIC_BUILD /DZYCORE_STATIC_BUILD /DASMJIT_STATIC
cl /nologo /std:c++20 /EHsc /O2 /W3 /MD /I..\..\src %PH% /Foout\ /Feout\glue_test.exe glue_test.cpp ..\..\src\s2r_x0.cpp ..\..\src\s2r_net.cpp ws2_32.lib %NOLA_OUT%\Game__Shipping__Win64\lib\PolyHook_2.lib %NOLA_OUT%\Game__Shipping__Win64\lib\asmtk.lib %NOLA_OUT%\Game__Shipping__Win64\lib\asmjit.lib %NOLA_OUT%\Game__Shipping__Win64\lib\Zydis.lib %NOLA_OUT%\Game__Shipping__Win64\lib\Zycore.lib || exit /b 1
