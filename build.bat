@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>&1
cd /d J:\claude\colibrinano
rc /nologo /fo obj\colibri.res src\colibri.rc
cl /nologo /MP4 /EHsc /O2 /MT /std:c++17 /utf-8 /DUNICODE /D_UNICODE /Fo:obj\ src\main.cpp src\dsp.cpp src\audio.cpp src\colibri.cpp src\rx888.cpp src\rtl.cpp src\sdrplay.cpp src\kiwi.cpp src\forms.cpp src\aincap.cpp src\dnr.cpp src\rigcore.cpp src\rig_ascii.cpp src\rig_icom.cpp src\rig_yaesu_bin.cpp src\rig_net.cpp src\rig_omni.cpp obj\colibri.res src\rnnoise\rnnoise2.lib /Fe:bin\ColibrinanoLink.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib msimg32.lib ole32.lib avrt.lib uuid.lib winmm.lib comctl32.lib advapi32.lib oleaut32.lib ws2_32.lib shell32.lib propsys.lib gdiplus.lib mfplat.lib mfreadwrite.lib mfuuid.lib
