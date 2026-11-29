@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>&1
cd /d "%~dp0"
if not exist obj mkdir obj
cl /nologo /EHsc /O2 /MT /std:c++17 /utf-8 /Fo:obj\ rx888test.cpp /Fe:RX888Test.exe /link /SUBSYSTEM:CONSOLE
