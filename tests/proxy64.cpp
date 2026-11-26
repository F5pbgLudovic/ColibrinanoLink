// Mandataire ftd2xx.dll 64 bits : journalise les ecritures vers la cle (FT_Write) puis les transmet au vrai pilote (ftd2xx_real.dll).
// Les autres fonctions sont redirigees par le fichier .def. Sert a observer les ordres qu'ExpertSDR3 envoie a la ColibriNANO (ATT / preamp).
#include <windows.h>
#include <stdio.h>
#include "exports64.h"
extern "C" IMAGE_DOS_HEADER __ImageBase;
typedef unsigned long FT_STATUS; typedef void* FT_HANDLE;
typedef FT_STATUS(WINAPI* FtWrite_t)(FT_HANDLE, LPVOID, DWORD, LPDWORD);
static FtWrite_t real_write = nullptr; static FILE* logf = nullptr; static CRITICAL_SECTION cs; static bool inited = false;
static void init() {
    if (inited) return; inited = true; InitializeCriticalSection(&cs);
    char dir[MAX_PATH]; GetModuleFileNameA((HMODULE)&__ImageBase, dir, MAX_PATH); char* sl = strrchr(dir, '\\'); if (sl) *sl = 0;
    char real[MAX_PATH]; sprintf_s(real, "%s\\ftd2xx_real.dll", dir); HMODULE h = LoadLibraryA(real); if (h) real_write = (FtWrite_t)GetProcAddress(h, "FT_Write");
    char lp[MAX_PATH]; sprintf_s(lp, "%s\\ftlog64.txt", dir); logf = fopen(lp, "w");
}
extern "C" __declspec(dllexport) FT_STATUS WINAPI FT_Write(FT_HANDLE h, LPVOID buf, DWORD n, LPDWORD written) {
    init(); if (!real_write) return 4;
    if (logf) { EnterCriticalSection(&cs); fprintf(logf, "[%8lu] WRITE %lu :", GetTickCount(), n); const unsigned char* p = (const unsigned char*)buf; for (DWORD i = 0; i < n && i < 48; i++) fprintf(logf, " %02x", p[i]); fprintf(logf, "\n"); fflush(logf); LeaveCriticalSection(&cs); }
    return real_write(h, buf, n, written);
}


