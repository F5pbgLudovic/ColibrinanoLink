// ColibrinanoLink - fenetres de reglages generiques (tout se regle a l'ecran, aucun fichier a editer)
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <functional>

struct FormField {
    enum Type { SECTION, LABEL, NUM, CHECK, COMBO, TEXT, BUTTON } type = LABEL;
    std::wstring label;
    double* d = nullptr; bool* b = nullptr; int* i = nullptr; std::wstring* s = nullptr; std::string* sa = nullptr;
    std::vector<std::wstring> items;      // COMBO
    double mn = -1e18, mx = 1e18;         // NUM
    std::wstring hint;                    // info a droite
    std::function<std::wstring()> live;   // LABEL : texte rafraichi toutes les 300 ms
    std::function<int()> liveSel;         // COMBO : selection suivie en direct (renvoie -1 = ne pas toucher)
    std::function<bool()> action;         // BUTTON : appele au clic (les valeurs saisies sont deja lues) ; renvoie true = fermer la fenetre comme OK
    static FormField Section(const std::wstring& t) { FormField f; f.type = SECTION; f.label = t; return f; }
    static FormField Label(const std::wstring& t) { FormField f; f.type = LABEL; f.label = t; return f; }
    static FormField Num(const std::wstring& t, double* p, double mn = -1e18, double mx = 1e18, const std::wstring& hint = L"") { FormField f; f.type = NUM; f.label = t; f.d = p; f.mn = mn; f.mx = mx; f.hint = hint; return f; }
    static FormField Live(const std::function<std::wstring()>& g) { FormField f; f.type = LABEL; f.live = g; return f; }
    static FormField Check(const std::wstring& t, bool* p) { FormField f; f.type = CHECK; f.label = t; f.b = p; return f; }
    static FormField Combo(const std::wstring& t, int* p, const std::vector<std::wstring>& it) { FormField f; f.type = COMBO; f.label = t; f.i = p; f.items = it; return f; }
    static FormField Button(const std::wstring& t, std::function<bool()> a) { FormField f; f.type = BUTTON; f.label = t; f.action = a; return f; }
    static FormField Text(const std::wstring& t, std::string* p) { FormField f; f.type = TEXT; f.label = t; f.sa = p; return f; }
};

// Affiche la fenetre (modale). Renvoie true si OK (les variables pointees sont alors mises a jour).
bool runForm(HWND parent, const std::wstring& title, std::vector<FormField>& fields);

// Liste de memoires : rappel, ajout de l'etat courant, suppression.
struct MemItem { double f = 0; int mode = 1; std::wstring name; };
void runMemDialog(HWND parent, std::vector<MemItem>& mems, const std::function<MemItem()>& current, const std::function<void(const MemItem&)>& recall, const std::function<std::wstring(const MemItem&)>& describe);

// Egaliseur a curseurs verticaux (10 bandes, -20..+20 dB). live() est appele a chaque deplacement (ecoute en direct).
// Renvoie true si OK ; sinon l'appelant retablit ses valeurs d'origine.
bool runEqDialog(HWND parent, bool& on, double gains[10], const wchar_t* const names[10], const std::function<void(bool, const double*)>& live);

// Frequency Manager (tableau des bandes comme HDSDR) : Name / Start / Stop / Tune / Mode / Step
struct MgrBand { std::wstring name; double start = 0, stop = 0, tune = 0; int mode = 0; int step = 1000; };
void runFreqMgr(HWND parent, std::vector<MgrBand>& bands, const std::vector<std::wstring>& modeNames, const std::function<void(const MgrBand&)>& recall, const std::function<MgrBand()>& current);

// Clavier de frequence (kHz) comme celui de SDRLink, avec la liste « Mem » (20 dernieres frequences), Store et Auto.
struct KeypadMem { double hz = 0; int mode = 0; long long t = 0; };    // t = secondes depuis 1970 (UTC)
struct KeypadHost {
    std::vector<KeypadMem>* mem = nullptr; int* autoMin = nullptr;
    std::function<std::wstring(const KeypadMem&)> text;          // « 7074 kHz  USB »
    std::function<void()> storeNow; std::function<void(const KeypadMem&)> toMemories; std::function<void()> changed;
};
// Renvoie 1 = OK (outHz), 2 = rappel d'une ligne de la liste Mem (recall), 0 = annule.
int runFreqKeypad(HWND parent, double startHz, KeypadHost& host, double& outHz, KeypadMem& recall);
