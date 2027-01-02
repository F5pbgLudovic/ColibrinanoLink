// ColibrinanoLink - fenetres de reglages generiques (tout se regle a l'ecran, aucun fichier a editer)
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <functional>

// ---- langues : traduction par recherche du texte francais (voir lang\xx.txt). Sans traduction ou en francais, le texte est rendu tel quel.
std::wstring trw(const std::wstring& s);
std::wstring trMsg(const std::wstring& s, int depth = 0);   // 1.68 : message avec une partie variable (erreurs) : cles a trous « %s »
bool langLoad(const std::wstring& dir, const std::wstring& code);   // fichier absent : aucune traduction ; "fr" : lang\fr.txt (1.68)
static inline HWND CreateWindowExTr(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD st, int x, int y, int w, int h, HWND p, HMENU m, HINSTANCE i, LPVOID lp) {
    if (name && name[0] && cls && !IS_INTRESOURCE(cls) && _wcsicmp(cls, L"EDIT") && _wcsicmp(cls, L"LISTBOX") && _wcsicmp(cls, L"COMBOBOX") && _wcsicmp(cls, L"SysListView32") && _wcsicmp(cls, L"SysTabControl32")) {
        std::wstring t = trw(name); return CreateWindowExW(ex, cls, t.c_str(), st, x, y, w, h, p, m, i, lp); }
    return CreateWindowExW(ex, cls, name, st, x, y, w, h, p, m, i, lp);
}
static inline BOOL AppendMenuTr(HMENU m, UINT fl, UINT_PTR id, LPCWSTR t) {
    if (t && !(fl & (MF_BITMAP | MF_OWNERDRAW | MF_SEPARATOR))) { std::wstring s = trw(t); return AppendMenuW(m, fl, id, s.c_str()); }
    return AppendMenuW(m, fl, id, t);
}
HWND formTop(HWND def);   // derniere fenetre de reglages ouverte, sinon def
// 1.67 : tous les messages s ouvrent devant. Message de la fenetre principale alors qu une fenetre de reglages est ouverte : c est celle-ci qui le porte (elle pouvait le recouvrir) ; la fenetre principale reste bloquee pendant la question, comme avant
static inline int MessageBoxTr(HWND h, LPCWSTR t, LPCWSTR c, UINT fl) {
    std::wstring a = trw(t ? t : L""), b = trw(c ? c : L""); HWND ow = h;
    if (h && !GetWindow(h, GW_OWNER) && GetWindowThreadProcessId(h, nullptr) == GetCurrentThreadId()) ow = formTop(h);
    const bool block = ow != h && IsWindowEnabled(h); if (block) EnableWindow(h, FALSE);
    int r = MessageBoxW(ow, a.c_str(), b.c_str(), fl | MB_SETFOREGROUND); if (block) EnableWindow(h, TRUE); return r;
}
#define CreateWindowExW CreateWindowExTr
#define AppendMenuW AppendMenuTr
#define MessageBoxW MessageBoxTr

struct FormField {
    enum Type { SECTION, LABEL, NUM, CHECK, COMBO, TEXT, BUTTON, TAB } type = LABEL;   // TAB : debut d'un onglet (le premier champ doit etre un TAB pour avoir des onglets)
    std::wstring label;
    double* d = nullptr; bool* b = nullptr; int* i = nullptr; std::wstring* s = nullptr; std::string* sa = nullptr;
    std::vector<std::wstring> items;      // COMBO
    double mn = -1e18, mx = 1e18;         // NUM
    std::wstring hint;                    // info a droite
    bool colBreak = false;                // 1.53 : ce champ commence une nouvelle colonne
    bool sameRow = false; int px = -1, lw = 0, cw = 0;   // 1.53 : NUM sur la meme ligne que le champ precedent ; px >= 0 : position (px), largeur du libelle (lw) et de la case (cw)
    std::function<std::wstring()> live;   // LABEL : texte rafraichi toutes les 300 ms
    std::function<std::vector<std::wstring>()> itemsFn;   // COMBO : liste dynamique, relue apres chaque changement (ex. modeles d une marque)
    std::function<int()> liveSel;         // COMBO : selection suivie en direct (renvoie -1 = ne pas toucher)
    std::function<void()> change;         // COMBO / CHECK : appele quand l'utilisateur change la valeur (les variables sont deja lues ; les controles sont relus ensuite)
    std::function<bool()> enabled;       // grise le champ quand elle renvoie false (evaluee toutes les 300 ms et apres chaque changement)
    bool green = false;                   // BUTTON : bouton vert (choix actif, ex. mode courant)
    bool password = false;                // TEXT : saisie masquee (mot de passe)
    bool red = false;                     // BUTTON : bouton rouge (action destructive, ex. reinitialisation)
    bool fit = false; unsigned long flashUntil = 0;   // BUTTON : fit = largeur du texte seulement, et vert ~1,2 s apres le clic (commande prise en compte) (1.61)
    std::function<bool()> action;         // BUTTON : appele au clic (les valeurs saisies sont deja lues) ; renvoie true = fermer la fenetre comme OK
    std::function<bool()> side;           // TEXT / NUM : petit bouton carre (loupe) a droite de la case ; appele au clic (valeurs deja lues), vrai = champs reecrits
    std::wstring sideTip;                 // bulle d'aide du petit bouton carre
    static FormField Section(const std::wstring& t) { FormField f; f.type = SECTION; f.label = t; return f; }
    static FormField Tab(const std::wstring& t) { FormField f; f.type = TAB; f.label = t; return f; }
    static FormField Label(const std::wstring& t) { FormField f; f.type = LABEL; f.label = t; return f; }
    static FormField Num(const std::wstring& t, double* p, double mn = -1e18, double mx = 1e18, const std::wstring& hint = L"") { FormField f; f.type = NUM; f.label = t; f.d = p; f.mn = mn; f.mx = mx; f.hint = hint; return f; }
    static FormField Live(const std::function<std::wstring()>& g) { FormField f; f.type = LABEL; f.live = g; return f; }
    static FormField ComboFn(const std::wstring& t, int* p, const std::function<std::vector<std::wstring>()>& fn) { FormField f; f.type = COMBO; f.label = t; f.i = p; f.itemsFn = fn; f.items = fn(); return f; }
    static FormField Check(const std::wstring& t, bool* p) { FormField f; f.type = CHECK; f.label = t; f.b = p; return f; }
    static FormField Combo(const std::wstring& t, int* p, const std::vector<std::wstring>& it) { FormField f; f.type = COMBO; f.label = t; f.i = p; f.items = it; return f; }
    static FormField Button(const std::wstring& t, std::function<bool()> a) { FormField f; f.type = BUTTON; f.label = t; f.action = a; return f; }
    static FormField Text(const std::wstring& t, std::string* p) { FormField f; f.type = TEXT; f.label = t; f.sa = p; return f; }
    static FormField Password(const std::wstring& t, std::string* p) { FormField f = Text(t, p); f.password = true; return f; }
};

// Affiche la fenetre (modale). Renvoie true si OK (les variables pointees sont alors mises a jour).
// Position imposee de la prochaine fenetre (ecran) ; remise a zero apres usage
static inline RECT monWork(HWND p) { MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(MonitorFromWindow(p ? p : GetDesktopWindow(), MONITOR_DEFAULTTONEAREST), &mi); return mi.rcWork; }   // zone de travail de l ecran de la fenetre p
void auditKeypadList(); void auditWindow(HWND h, const std::wstring& title); extern std::wstring g_formAuditDir; extern int g_formStartTab; extern bool g_formAtOn; extern int g_formAtX, g_formAtY;
bool formAnyOpen();   // 1.54 : une fenetre de reglages est ouverte
void formCancelAll();   // 1.54 : ferme (Annuler) toutes les fenetres de reglages ouvertes
void helpWindow(HWND parent, const wchar_t* text, const wchar_t* title);   // 1.67 : texte long, fenetre a ascenseur non bloquante
HWND formTop(HWND def);   // fenetre de reglages ouverte en dernier (parent a donner a une fenetre ouverte depuis un bouton d'une fenetre)
extern std::function<void(HWND)> g_formHelp;   // bouton « Aide » en bas a gauche de la prochaine fenetre (appele avec la fenetre)
extern bool g_formModeless;   // vrai pour la prochaine fenetre : ne bloque pas la fenetre principale
struct FormExtra { std::wstring label; std::function<void()> action; std::function<int()> color; std::function<std::wstring()> text; };   // bouton de la ligne du bas ; color() : 0 = neutre, 1 = vert, 2 = rouge (reevalue toutes les 300 ms)
extern std::vector<FormExtra> g_formExtra;
extern std::function<bool()> g_formTick;   // rappel toutes les 300 ms de la prochaine fenetre ; vrai = des variables ont change, les champs sont reecrits   // boutons de la ligne du bas de la prochaine fenetre, entre Aide et Sortir
extern bool g_formSingleClose;   // vrai pour la prochaine fenetre : un seul bouton « Sortir » au lieu de OK / Annuler
bool runForm(HWND parent, const std::wstring& title, std::vector<FormField>& fields);

// Liste de memoires : rappel, ajout de l'etat courant, suppression.
struct MemItem { double f = 0; int mode = 1; std::wstring name; bool wfm = false; };
void runMemDialog(HWND parent, std::vector<MemItem>& mems, const std::function<MemItem()>& current, const std::function<void(const MemItem&)>& recall, const std::function<std::wstring(const MemItem&)>& describe);

// Egaliseur a curseurs verticaux (10 bandes, -20..+20 dB). live() est appele a chaque deplacement (ecoute en direct).
// Renvoie true si OK ; sinon l'appelant retablit ses valeurs d'origine.
bool runEqDialog(HWND parent, bool& on, double gains[10], const wchar_t* const names[10], const std::function<void(bool, const double*)>& live);

// Frequency Manager (tableau des bandes comme HDSDR) : Name / Start / Stop / Tune / Mode / Step
struct MgrBand { std::wstring name; double start = 0, stop = 0, tune = 0; int mode = 0; int step = 1000; double last = 0; int lastMode = -1; };   // last : derniere frequence utilisee sur la bande (1.60)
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
