// Sonde 3 : charge ExtIO_ColibriNANO.dll (avec le ftd2xx intermediaire qui journalise), ouvre la cle, affiche la fenetre ExtIO (Preamp)
// et reste ouverte jusqu'a la creation du fichier stop3.txt. Les trames envoyees a la cle sont dans ftlog.txt.
#include <windows.h>
#include <stdio.h>
typedef bool (__stdcall *InitHW_t)(char*, char*, int&);
typedef bool (__stdcall *OpenHW_t)();
typedef int  (__stdcall *StartHW_t)(long);
typedef void (__stdcall *StopHW_t)();
typedef void (__stdcall *CloseHW_t)();
typedef int  (__stdcall *SetHWLO_t)(long);
typedef long (__stdcall *GetHWSR_t)();
typedef long (__stdcall *GetHWLO_t)();
typedef void (__stdcall *ShowGUI_t)();
typedef void (*CB_t)(int, int, float, void*);
typedef void (__stdcall *SetCB_t)(CB_t);
static void cb(int, int, float, void*) {}
int main() {
    setvbuf(stdout, NULL, _IONBF, 0);
    HMODULE h = LoadLibraryA("ExtIO_ColibriNANO.dll"); if (!h) { printf("LoadLibrary echec %lu\n", GetLastError()); return 1; }
    auto InitHW = (InitHW_t)GetProcAddress(h, "InitHW"); auto OpenHW = (OpenHW_t)GetProcAddress(h, "OpenHW");
    auto StartHW = (StartHW_t)GetProcAddress(h, "StartHW"); auto StopHW = (StopHW_t)GetProcAddress(h, "StopHW");
    auto CloseHW = (CloseHW_t)GetProcAddress(h, "CloseHW"); auto SetHWLO = (SetHWLO_t)GetProcAddress(h, "SetHWLO");
    auto GetHWSR = (GetHWSR_t)GetProcAddress(h, "GetHWSR"); auto GetHWLO = (GetHWLO_t)GetProcAddress(h, "GetHWLO");
    auto SetCB = (SetCB_t)GetProcAddress(h, "SetCallback"); auto ShowGUI = (ShowGUI_t)GetProcAddress(h, "ShowGUI");
    char name[256] = {0}, model[256] = {0}; int type = 0;
    bool ok = InitHW(name, model, type); printf("InitHW=%d name='%s' model='%s' type=%d\n", ok, name, model, type);
    ok = OpenHW(); printf("OpenHW=%d\n", ok); SetCB(cb);
    printf("SR=%ld LO=%ld\n", GetHWSR(), GetHWLO()); puts("avant SetHWLO"); SetHWLO(7100000); puts("apres SetHWLO");
    int n = StartHW(7100000); printf("StartHW=%d\n", n);
    if (ShowGUI) { ShowGUI(); puts("ShowGUI appele"); } else puts("pas de ShowGUI");
    DWORD t = GetTickCount();
    while (GetTickCount() - t < 300000) {
        MSG m; while (PeekMessage(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
        if (GetFileAttributesA("stop3.txt") != INVALID_FILE_ATTRIBUTES) break;
        Sleep(5);
    }
    StopHW(); CloseHW(); puts("fin"); return 0;
}
