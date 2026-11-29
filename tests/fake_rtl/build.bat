@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>&1
cd /d %~dp0
if not exist obj mkdir obj
cl /nologo /LD /O2 /MT fake_rtlsdr.cpp /Fo:obj\ /Fe:rtlsdr.dll
cl /nologo /EHsc /O2 /MT /std:c++17 /I..\..\src /Fo:obj\ rtl_test.cpp ..\..\src\rtl.cpp /Fe:rtl_test.exe
