p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# ---- en-tete et inclusion ----
fh = open(r'J:\claude\colibrinano\src\forms.h', encoding='utf-8').read()
if 'KeypadMem' not in fh:
    fh += '''
// Clavier de frequence (kHz) comme celui de SDRLink, avec la liste « Mem » (20 dernieres frequences), Store et Auto.
struct KeypadMem { double hz = 0; int mode = 0; long long t = 0; };    // t = secondes depuis 1970 (UTC)
struct KeypadHost {
    std::vector<KeypadMem>* mem = nullptr; int* autoMin = nullptr;
    std::function<std::wstring(const KeypadMem&)> text;          // « 7074 kHz  USB »
    std::function<void()> storeNow; std::function<void(const KeypadMem&)> toMemories; std::function<void()> changed;
};
// Renvoie 1 = OK (outHz), 2 = rappel d'une ligne de la liste Mem (recall), 0 = annule.
int runFreqKeypad(HWND parent, double startHz, KeypadHost& host, double& outHz, KeypadMem& recall);
'''
    open(r'J:\claude\colibrinano\src\forms.h', 'w', encoding='utf-8').write(fh)
fc = open(r'J:\claude\colibrinano\src\forms.cpp', encoding='utf-8').read()
if 'fkeypad.inc' not in fc:
    fc += '\n#include "fkeypad.inc"\n'
    open(r'J:\claude\colibrinano\src\forms.cpp', 'w', encoding='utf-8').write(fc)

# ---- historique Mem : etat, enregistrement, sauvegarde ----
rep('static bool g_sync = true;', 'static std::vector<KeypadMem> g_memHist; static int g_autoMin = 0; static double g_memLastF = 0; static ULONGLONG g_memSince = 0; static bool g_memAutoDone = false;\nstatic bool g_sync = true;')
rep('// ================= actions =================',
    '''// ================= clavier de frequence + liste Mem (comme SDRLink) =================
static std::wstring memKHz(double hz) { wchar_t b[48]; swprintf(b, 48, L"%.3f", hz / 1000.0); std::wstring t = b; while (!t.empty() && t.back() == L'0') t.pop_back(); if (!t.empty() && t.back() == L'.') t.pop_back(); return t; }
static std::wstring memText(const KeypadMem& e) { return memKHz(e.hz) + L" kHz  " + MODE_W[std::max(0, std::min(M_COUNT - 1, e.mode))]; }
static void memStore() {   // la meme ligne en tete ne fait que prendre l'heure ; un doublon plus bas est retire ; 20 lignes au plus
    KeypadMem e; e.hz = std::floor(g_rxHz + 0.5); e.mode = g_rx.mode.load(); e.t = (long long)time(nullptr);
    if (!g_memHist.empty() && g_memHist[0].hz == e.hz && g_memHist[0].mode == e.mode) g_memHist[0].t = e.t;
    else { for (size_t i = 0; i < g_memHist.size(); i++) if (g_memHist[i].hz == e.hz && g_memHist[i].mode == e.mode) { g_memHist.erase(g_memHist.begin() + i); break; } g_memHist.insert(g_memHist.begin(), e); if (g_memHist.size() > 20) g_memHist.resize(20); }
    saveSettings(); g_status = L"Mem : " + memText(e) + L" mémorisée";
}
static void memAutoTick() {   // enregistrement automatique quand la frequence reste N minutes sans changer
    if (g_autoMin <= 0) return; ULONGLONG now = GetTickCount64();
    if (fabs(g_rxHz - g_memLastF) > 0.5) { g_memLastF = g_rxHz; g_memSince = now; g_memAutoDone = false; }
    else if (!g_memAutoDone && now - g_memSince >= (ULONGLONG)g_autoMin * 60000ULL) { memStore(); g_memAutoDone = true; }
}
static void openKeypad() {
    KeypadHost host; host.mem = &g_memHist; host.autoMin = &g_autoMin; host.text = memText; host.storeNow = [] { memStore(); };
    host.toMemories = [](const KeypadMem& e) { MemItem m; m.f = e.hz; m.mode = e.mode; m.name = memText(e); g_mems.push_back(m); saveSettings(); };
    host.changed = [] { saveSettings(); };
    double out = 0; KeypadMem rc; int r = runFreqKeypad(g_hwnd, g_rxHz, host, out, rc);
    if (r == 1) userTune(out); else if (r == 2) { applyMode(rc.mode); layoutAll(); radioSetMode(rc.mode); userTune(rc.hz); }
}

// ================= actions =================''')
# sauvegarde / chargement
rep('    WritePrivateProfileStringW(L"Bandes", nullptr, nullptr, g_ini.c_str());',
    '    WritePrivateProfileStringW(L"MemHist", nullptr, nullptr, g_ini.c_str());\n'
    '    for (size_t i = 0; i < g_memHist.size(); i++) WritePrivateProfileStringW(L"MemHist", W(L"m%zu", i).c_str(), W(L"%.0f|%d|%lld", g_memHist[i].hz, g_memHist[i].mode, g_memHist[i].t).c_str(), g_ini.c_str());\n'
    '    WritePrivateProfileStringW(L"General", L"memAuto", W(L"%d", g_autoMin).c_str(), g_ini.c_str());\n'
    '    WritePrivateProfileStringW(L"Bandes", nullptr, nullptr, g_ini.c_str());')
rep('    g_bands.clear();\n    for (int i = 0; i < 400; i++) {',
    '    g_autoMin = (int)GetPrivateProfileIntW(L"General", L"memAuto", 0, g_ini.c_str()); g_memHist.clear();\n'
    '    for (int i = 0; i < 20; i++) { wchar_t b[128]; GetPrivateProfileStringW(L"MemHist", W(L"m%d", i).c_str(), L"", b, 128, g_ini.c_str()); if (!b[0]) break; KeypadMem e; wchar_t* e1 = nullptr; e.hz = wcstod(b, &e1); if (e1 && *e1 == L\'|\') { e.mode = (int)wcstol(e1 + 1, &e1, 10); if (e1 && *e1 == L\'|\') e.t = _wcstoi64(e1 + 1, nullptr, 10); } if (e.hz > 0) { if (e.mode < 0 || e.mode >= M_COUNT) e.mode = M_USB; g_memHist.push_back(e); } }\n'
    '    g_bands.clear();\n    for (int i = 0; i < 400; i++) {')

# ---- souris : chiffres (clic gauche haut = +, bas = -), clic droit = clavier ----
rep('        if (PtInRect(&R_freq, pt)) { digitStepRow(R_freq, true, x, y, +1); return 0; }', '        if (PtInRect(&R_freq, pt)) { digitStepRow(R_freq, true, x, y, (y > (R_freq.top + R_freq.bottom) / 2) ? -1 : +1); return 0; }')
rep('''        if (PtInRect(&R_freq, pt)) { digitStepRow(R_freq, true, x, y, -1); return 0; }
        if (PtInRect(&R_loRow, pt)) { digitStepRow(R_loRow, false, x, y, -1); return 0; }
        if (PtInRect(&R_spec, pt) || PtInRect(&R_wf, pt)) { g_drag = 4; g_dragX = x; g_dragMoved = false; g_dragShift0 = g_rx.ifShift.load(); SetCapture(h); }
        return 0; }''',
    '''        if (PtInRect(&R_freq, pt)) { openKeypad(); return 0; }      // clic droit sur la frequence : clavier
        if (PtInRect(&R_spec, pt) || PtInRect(&R_wf, pt) || PtInRect(&R_scale, pt)) { g_drag = 11; g_dragY = y; g_zoom0 = g_zoom; SetCapture(h); }   // clic droit maintenu : zoom (haut = agrandir, bas = reduire)
        return 0; }''')
rep('static bool g_dragMoved = false;', 'static bool g_dragMoved = false; static int g_dragY = 0; static double g_zoom0 = 1;')
rep('        else if (g_drag == 8) setSquelchFromDial(x, y);',
    '        else if (g_drag == 8) setSquelchFromDial(x, y);\n'
    '        else if (g_drag == 11) { double z = clampf(g_zoom0 * pow(2.0, (g_dragY - y) / 90.0), 1.0, 512.0); if (z < 1.001) z = 1.0; if (fabs(z - g_zoom) > 1e-6) { g_zoom = z; g_viewC = (z <= 1.0) ? g_lo : g_rxHz; } }')

# ---- ligne verticale dans la cascade quand la souris est dans le spectre du milieu ----
rep('    if (g_mx >= R_wf.left && g_mx < R_wf.right && g_my >= R_wf.top && g_my < R_wf.bottom) {          // frequence et heure sous le pointeur',
    '    if (g_mx >= R_spec.left && g_mx < R_spec.right && g_my >= R_spec.top && g_my < R_spec.bottom) {   // souris dans le spectre : meme frequence dans la cascade (frequence seule)\n'
    '        lineD(dc, g_mx, R_wf.top, g_mx, R_wf.bottom, RGB(255, 60, 60)); long long hz = (long long)llround(xToFreq(g_mx)); std::wstring t1 = W(L"%lld %03lld Hz", hz / 1000, hz % 1000);\n'
    '        int tx = std::min(g_mx + 8, (int)R_wf.right - 110), ty = R_wf.top + 4; txt(dc, tx + 1, ty + 1, t1, RGB(0, 0, 0), fTiny); txt(dc, tx, ty, t1, RGB(255, 235, 0), fTiny);\n'
    '    }\n'
    '    if (g_mx >= R_wf.left && g_mx < R_wf.right && g_my >= R_wf.top && g_my < R_wf.bottom) {          // frequence et heure sous le pointeur')
open(p, 'w', encoding='utf-8').write(s)
print('keypad ok')
