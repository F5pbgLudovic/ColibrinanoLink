p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()
k = open(r'J:\claude\colibrinano\src\keys.inc', encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# ================= 1. CW / DIG / FM / AM : un second clic bascule la variante (CW <-> CW-R, PKT-U <-> PKT-L...) =================
rep('static bool g_vfoB = false;   // VFO B du poste', 'static bool g_vfoB = false; static bool g_modeAlt[2] = { false, false };   // VFO B du poste ; variante du mode (CW-R, PKT-L, FM-N...) par VFO')
# nom de mode : variante
a = s.index('static std::string radioModeName(int m) {'); b = s.index('\n}', a) + 2
s = s[:a] + '''static std::string radioModeName(int m, bool alt = false) {   // nom de mode accepte par le poste (FT-2000 : CW, CW-R, PKT-U, PKT-L ; FTdx10 : CW-U, CW-L, DATA-U, DATA-L)
    static const char* cand[M_COUNT][8] = { { "LSB", "" }, { "USB", "" }, { "CW", "CW-U", "CW-USB", "" }, { "PKT-U", "DATA-U", "DATA-USB", "USB-D", "RTTY-USB", "USB", "" }, { "AM", "" }, { "AM", "" }, { "FM", "" } };
    static const char* altc[M_COUNT][8] = { { "LSB", "" }, { "USB", "" }, { "CW-R", "CW-L", "CW-LSB", "CWR", "" }, { "PKT-L", "DATA-L", "DATA-LSB", "LSB-D", "RTTY-LSB", "LSB", "" }, { "AM-N", "AM", "" }, { "AM-N", "AM", "" }, { "FM-N", "FM", "" } };
    const char* const* c = alt ? altc[m] : cand[m];
    std::vector<std::string> lst; { std::lock_guard<std::mutex> l(g_hrlMu); lst = g_modeList; }
    for (int i = 0; i < 8 && c[i][0]; i++) for (auto& n : lst) { std::string a2 = n, b2 = c[i]; for (auto& ch : a2) ch = (char)toupper((unsigned char)ch); if (a2 == b2) return n; }
    return c[0];
}
''' + s[b:]
rep('static void radioSetMode(int m) {', 'static void radioSetMode(int m, bool alt) {')
rep('static void radioSetMode(int m);\n', 'static void radioSetMode(int m, bool alt = false);\n')
rep('    std::string nm = radioModeName(m);\n    std::lock_guard<std::mutex> l(g_hrlMu); if (g_vfoB)', '    std::string nm = radioModeName(m, alt);\n    std::lock_guard<std::mutex> l(g_hrlMu); if (g_vfoB)')
# clic sur un bouton de mode
rep('applyMode(id - B_MODE); layoutAll(); radioSetMode(id - B_MODE); }',
    '{ int nm = id - B_MODE, v = g_vfoB ? 1 : 0; bool same = g_rx.mode.load() == nm; bool canAlt = nm == M_CW || nm == M_DIG || nm == M_FM || nm == M_AM || nm == M_SAM;\n'
    '          if (same && canAlt) g_modeAlt[v] = !g_modeAlt[v]; else g_modeAlt[v] = false;      // second clic sur le meme mode : variante (CW <-> CW-R...)\n'
    '          applyMode(nm); layoutAll(); radioSetMode(nm, g_modeAlt[v]); } }')
# suivi du mode du poste : memorise la variante, CW-R = cote bas
rep('if (k >= 0) { g_radioLower = lower; if (k != g_rx.mode.load())',
    'if (k >= 0) { g_radioLower = lower; { std::string u = md; for (auto& ch : u) ch = (char)toupper((unsigned char)ch); g_modeAlt[g_vfoB ? 1 : 0] = u.find("-R") != std::string::npos || u.find("-L") != std::string::npos || u.find("FM-N") != std::string::npos || u.find("AM-N") != std::string::npos || (k == M_DIG && u.find("LSB") != std::string::npos); } if (k != g_rx.mode.load())')
rep('if (s.find("CW") != std::string::npos) { lower = low; return M_CW; }', 'if (s.find("CW") != std::string::npos) { lower = low || s.find("-R") != std::string::npos; return M_CW; }')

# ================= 2. frequence VFO : centree entre les modes et le volume, chiffres plus grands, plus pres de « VFO » =================
rep('SetRect(&R_freq, cx + 97, y0 + 69, cx + 287, y0 + 107);', 'SetRect(&R_freq, cx + 62, y0 + 48, cx + 287, y0 + 86);')
rep('add(cx - 2, y0 + 74, 94, 30, L"VFO A", B_VFO, 12);', 'add(cx - 2, y0 + 52, 62, 30, L"VFO A", B_VFO, 12);')
rep('drop(cx + 290, y0 + 42, 70, 20,', 'drop(cx + 290, y0 + 44, 70, 20,')
rep('drop(cx + 290, y0 + 78, 70, 20, [] { return stepName(); }', 'drop(cx + 290, y0 + 68, 70, 20, [] { return stepName(); }')
rep('static const int DIGW = 20, DOTW = 8;', 'static const int DIGW = 24, DOTW = 10;')
rep('static HFONT fSmall, fBig, fMed, fTiny, fStamp, fDial;', 'static HFONT fSmall, fBig, fMed, fTiny, fStamp, fDial, fFreq;')
rep('fBig = mk(31, FW_SEMIBOLD,', 'fFreq = mk(36, FW_SEMIBOLD, L"Segoe UI"); fBig = mk(31, FW_SEMIBOLD,')
rep('txt(dc, xs[i] + 1, row.top + 2, c, RGB(40, 50, 80), fBig); txt(dc, xs[i], row.top + 1, c, hov ? RGB(255, 255, 255) : col, fBig);',
    'txt(dc, xs[i] + 1, row.top - 3, c, RGB(40, 50, 80), fFreq); txt(dc, xs[i], row.top - 4, c, hov ? RGB(255, 255, 255) : col, fFreq);')
rep('txt(dc, xs[i] + DIGW - 2, row.top + 2, L".", RGB(40, 50, 80), fBig); txt(dc, xs[i] + DIGW - 3, row.top + 1, L".", col, fBig)',
    'txt(dc, xs[i] + DIGW - 2, row.top - 3, L".", RGB(40, 50, 80), fFreq); txt(dc, xs[i] + DIGW - 3, row.top - 4, L".", col, fFreq)')
rep('static void drawBtn(HDC dc, const Btn& b, bool hot) {\n    if (b.style == 12) { txt(dc, b.r.left, b.r.top + 5,', 'static void drawBtn(HDC dc, const Btn& b, bool hot) {\n    if (b.style == 12) { txt(dc, b.r.left, b.r.top + 6,')

# ================= 3. chiffres de poids faible a zero ; accord par la souris sur le pas =================
rep('static void userTune(double f) {',
    'static double stepFreq(double f, int dir) { double st = (double)g_step; return dir > 0 ? (floor(f / st + 1e-9) + 1.0) * st : (ceil(f / st - 1e-9) - 1.0) * st; }   // pas suivant sur la grille du pas\n'
    'static double snapStep(double f) { double st = (double)g_step; return floor(f / st + 0.5) * st; }\n'
    'static void userTune(double f) {')
rep('    if (tune) userTune(g_rxHz + dir * st); else if (!g_ifMode) setLo(g_lo + dir * st);',
    '    if (tune) userTune((floor(g_rxHz / st + 1e-9) + dir) * st);      // le chiffre change, ceux de poids plus faible passent a zero\n    else if (!g_ifMode) setLo(g_lo + dir * st);')
s = s.replace('if (g_drag == 1) userTune(xToFreq(x));', 'if (g_drag == 1) userTune(snapStep(xToFreq(x)));')
rep('else userTune(g_rxHz + d * (double)g_step);', 'else userTune(stepFreq(g_rxHz, d));')
k = k.replace('userTune(g_rxHz + g_step)', 'userTune(stepFreq(g_rxHz, 1))').replace('userTune(g_rxHz - g_step)', 'userTune(stepFreq(g_rxHz, -1))')
open(p, 'w', encoding='utf-8').write(s)
open(r'J:\claude\colibrinano\src\keys.inc', 'w', encoding='utf-8').write(k)
print('vfo2 ok')
