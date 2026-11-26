call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
cd /d J:\claude\colibrinano\tests
cl /nologo /EHsc /O2 probe3.cpp user32.lib /Fe:..\hdsdr_copy\probe3.exe
