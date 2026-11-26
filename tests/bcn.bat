call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>&1
cd /d J:\claude\colibrinano\tests
cl /nologo /EHsc /O2 /std:c++17 cn_test.cpp ..\src\colibri.cpp /Fe:cn_test.exe user32.lib
