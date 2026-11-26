call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul
cd /d J:\claude\colibrinano\tests
cl /nologo /LD /O2 /MT proxy64.cpp /link /OUT:ftd2xx_proxy64.dll
