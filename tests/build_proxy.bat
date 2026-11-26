call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>&1
cd /d J:\claude\colibrinano\tests
cl /nologo /EHsc /O2 /LD ftd2xx_proxy.cpp /Fe:ftd2xx.dll user32.lib /link /IMPLIB:proxy.lib
