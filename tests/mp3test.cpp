#include "../src/mp3.h"
#include <math.h>
int main() {
    const wchar_t* w = L"J:/claude/colibrinano/tests/t.wav"; FILE* f = _wfopen(w, L"wb"); unsigned char h[44] = {0}; fwrite(h, 1, 44, f);
    for (int i = 0; i < 48000 * 3; i++) { short v = (short)(8000 * sin(i * 2 * 3.14159 * 1000 / 48000)); fwrite(&v, 2, 1, f); } fclose(f);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool ok = wavToMp3(w, L"J:/claude/colibrinano/tests/t.mp3", 48000, 1); printf("ok=%d\n", ok); return ok ? 0 : 1;
}


