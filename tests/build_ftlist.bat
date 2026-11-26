call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>&1
cd /d J:\claude\colibrinano\tests
cl /nologo /EHsc /O2 ftlist.cpp /Fe:ftlist.exe
