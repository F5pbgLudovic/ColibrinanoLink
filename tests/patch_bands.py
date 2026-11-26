p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:80]
    s = s.replace(a, b, 1)

# --- en-tete forms ---
fh = open(r'J:\claude\colibrinano\src\forms.h', encoding='utf-8').read()
if 'MgrBand' not in fh:
    fh += '''
// Frequency Manager (tableau des bandes comme HDSDR) : Name / Start / Stop / Tune / Mode / Step
struct MgrBand { std::wstring name; double start = 0, stop = 0, tune = 0; int mode = 0; int step = 1000; };
void runFreqMgr(HWND parent, std::vector<MgrBand>& bands, const std::vector<std::wstring>& modeNames, const std::function<void(const MgrBand&)>& recall, const std::function<MgrBand()>& current);
'''
    open(r'J:\claude\colibrinano\src\forms.h', 'w', encoding='utf-8').write(fh)
fc = open(r'J:\claude\colibrinano\src\forms.cpp', encoding='utf-8').read()
if 'fmgr.inc' not in fc:
    fc += '\n#include "fmgr.inc"\n'
    open(r'J:\claude\colibrinano\src\forms.cpp', 'w', encoding='utf-8').write(fc)

# --- liste par defaut = celle d'HDSDR (region ITU 1), relevee dans HDSDR.exe ---
rows = """2200m;136750;CW;135700;137800;100
LW;216000;AM;153000;279000;9000
630m;475000;CW;472000;479000;100
MW;945000;AM;522000;1611000;9000
160m;1905000;LSB;1810000;2000000;500
120m;2400000;AM;2300000;2498000;5000
90m;3300000;AM;3200000;3400000;5000
80m;3650000;LSB;3500000;3800000;500
75m;3980000;AM;3950000;4000000;5000
60m;4905000;AM;4750000;5060000;5000
60m;5354000;USB;5351500;5366500;500
49m;6070000;AM;5900000;6200000;5000
41m;7275000;AM;7200000;7450000;5000
40m;7070000;LSB;7000000;7200000;500
31m;9650000;AM;9400000;9900000;5000
30m;10125000;CW;10100000;10150000;100
25m;11650000;AM;11600000;12100000;5000
22m;13710000;AM;13570000;13870000;5000
20m;14200000;USB;14000000;14350000;500
19m;15400000;AM;15100000;15800000;5000
17m;18118000;USB;18068000;18168000;500
16m;17540000;AM;17480000;17900000;5000
15m;18960000;AM;18900000;19020000;5000
15m;21225000;USB;21000000;21450000;500
13m;21465000;AM;21450000;21850000;5000
12m;24940000;USB;24890000;24990000;500
11m;25850000;AM;25670000;26100000;5000
CB;26965000;FM;26565000;27405000;10000
10m;28500000;USB;28000000;29700000;500
6m;50500000;USB;50000000;52000000;500
4m;70300000;FM;70000000;70500000;500
FM;101200000;FM;87500000;108000000;100000
Air;133500000;AM;117975000;137000000;8333
2m;145600000;FM;144000000;146000000;12500
70cm;439000000;FM;430000000;440000000;12500
23cm;1250000000;FM;1240000000;1300000000;12500
13cm;2400000000;FM;2300000000;2450000000;25000
9cm;3400000000;FM;3300000000;3475000000;25000
5cm;5750000000;FM;5650000000;5850000000;25000
3cm;10489800000;USB;10000000000;10500000000;500
12mm;24125000000;FM;24000000000;24250000000;25000
6mm;47100000000;FM;47000000000;47200000000;25000
4mm;76000000000;FM;75500000000;81500000000;25000"""
rows_cpp = '\n'.join('"' + r + '\\n"' for r in rows.split('\n'))

a = s.index('static const struct { const wchar_t* n; double f; int mode; } BANDS[] = {')
b = s.index('static const int NBANDS = sizeof(BANDS) / sizeof(BANDS[0]);') + len('static const int NBANDS = sizeof(BANDS) / sizeof(BANDS[0]);')
s = s[:a] + '''// Frequency Manager : bandes (Name;Tune;Mode;Start;Stop;Step), valeurs par defaut = celles d'HDSDR (region ITU 1, relevees dans HDSDR.exe)
static std::vector<MgrBand> g_bands;
static int modeFromName(const std::string& n) { if (n == "AM") return M_AM; if (n == "FM") return M_FM; if (n == "LSB") return M_LSB; if (n == "USB") return M_USB; if (n == "CW") return M_CW; if (n == "ECSS") return M_SAM; return M_DIG; }
static void defaultBands() {
    static const char* csv =
''' + rows_cpp + ''';
    g_bands.clear(); std::string t = csv; size_t p0 = 0;
    while (p0 < t.size()) { size_t e = t.find('\\n', p0); if (e == std::string::npos) e = t.size(); std::string ln = t.substr(p0, e - p0); p0 = e + 1; if (ln.empty()) continue;
        std::vector<std::string> f; size_t q = 0; while (true) { size_t c = ln.find(';', q); f.push_back(ln.substr(q, c == std::string::npos ? std::string::npos : c - q)); if (c == std::string::npos) break; q = c + 1; }
        if (f.size() < 6) continue; MgrBand m; m.name = std::wstring(f[0].begin(), f[0].end()); m.tune = atof(f[1].c_str()); m.mode = modeFromName(f[2]); m.start = atof(f[3].c_str()); m.stop = atof(f[4].c_str()); m.step = atoi(f[5].c_str()); g_bands.push_back(m); }
}''' + s[b:]

# --- bandName / setBandIdx / menuBands ---
a = s.index('static std::wstring bandName(double f) {'); b = s.index('static std::wstring stepName()')
s = s[:a] + '''static std::wstring bandName(double f) {   // bande la plus etroite qui contient f
    int best = -1; double bw = 1e18; for (size_t i = 0; i < g_bands.size(); i++) if (f >= g_bands[i].start && f <= g_bands[i].stop && g_bands[i].stop - g_bands[i].start < bw) { bw = g_bands[i].stop - g_bands[i].start; best = (int)i; }
    return best >= 0 ? g_bands[best].name : L"";
}
''' + s[b:]
rep('''static void setBandIdx(int i) {
    applyMode(BANDS[i].mode); layoutAll(); double f = BANDS[i].f;
    if (g_hrlCtl && g_hrlConn) { g_setFreqReq = (long long)f; std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(BANDS[i].mode); }''',
    '''static void setBand(const MgrBand& bd) {
    applyMode(bd.mode); layoutAll(); double f = bd.tune; if (bd.step >= 1) g_step = bd.step;
    if (g_hrlCtl && g_hrlConn) { g_setFreqReq = (long long)f; std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(bd.mode); }''')
rep('static int popupAt(HMENU mn, int px, int py)', 'static void setBandIdx(int i) { if (i >= 0 && i < (int)g_bands.size()) setBand(g_bands[i]); }\nstatic int popupAt(HMENU mn, int px, int py)')
rep('for (int i = 0; i < NBANDS; i++) AppendMenuW(mn, MF_STRING, 1000 + i, (std::wstring(BANDS[i].n) + L"m").c_str());', 'for (int i = 0; i < (int)g_bands.size(); i++) AppendMenuW(mn, MF_STRING | ((i % 28 == 27) ? MF_MENUBARBREAK : 0), 1000 + i, g_bands[i].name.c_str());')
a = s.index('    else if (id >= B_BAND && id < B_BAND + NBANDS) {'); b = s.index('static void sliderSetFromX') if False else s.index('}\nstatic void sliderSetFromX')
s = s[:a] + '    else if (id >= B_BAND && id < B_BAND + (int)g_bands.size()) setBandIdx(id - B_BAND);\n' + s[b:]

# --- FreqMgr = tableau ; anciennes memoires dans Options ---
rep('static void openMems() {', '''static void openFreqMgr() {
    std::vector<std::wstring> mn(MODE_W, MODE_W + M_COUNT); mn[M_SAM] = L"ECSS";
    runFreqMgr(g_hwnd, g_bands, mn, [](const MgrBand& bd) { setBand(bd); }, [] { MgrBand m; m.name = bandName(g_rxHz); m.tune = g_rxHz; m.start = g_rxHz; m.stop = g_rxHz; m.mode = g_rx.mode.load(); m.step = g_step; return m; });
    saveSettings();
}
static void openMems() {''')
rep('else if (id == B_MEM) openMems();', 'else if (id == B_MEM) openFreqMgr();')
rep('AppendMenuW(mn, MF_STRING, 8, L"Equalizer (ColibrinanoLink)…");', 'AppendMenuW(mn, MF_STRING, 13, L"Mémoires de fréquences (ColibrinanoLink)…"); AppendMenuW(mn, MF_STRING, 8, L"Equalizer (ColibrinanoLink)…");')
rep('    else if (c == 12) openFilters();', '    else if (c == 12) openFilters(); else if (c == 13) openMems();')

# --- sauvegarde / chargement ---
rep('    WritePrivateProfileStringW(L"Memoires", nullptr, nullptr, g_ini.c_str());',
    '    WritePrivateProfileStringW(L"Bandes", nullptr, nullptr, g_ini.c_str());\n'
    '    for (size_t i = 0; i < g_bands.size(); i++) WritePrivateProfileStringW(L"Bandes", W(L"b%zu", i).c_str(), W(L"%s|%.0f|%.0f|%.0f|%d|%d", g_bands[i].name.c_str(), g_bands[i].tune, g_bands[i].start, g_bands[i].stop, g_bands[i].mode, g_bands[i].step).c_str(), g_ini.c_str());\n'
    '    WritePrivateProfileStringW(L"Memoires", nullptr, nullptr, g_ini.c_str());')
rep('    g_mems.clear();\n    for (int i = 0; i < 500; i++) {',
    '    g_bands.clear();\n'
    '    for (int i = 0; i < 400; i++) { wchar_t b[256]; GetPrivateProfileStringW(L"Bandes", W(L"b%d", i).c_str(), L"", b, 256, g_ini.c_str()); if (!b[0]) break;\n'
    '        std::wstring t = b; std::vector<std::wstring> f; size_t q = 0; while (true) { size_t c = t.find(L\'|\', q); f.push_back(t.substr(q, c == std::wstring::npos ? std::wstring::npos : c - q)); if (c == std::wstring::npos) break; q = c + 1; }\n'
    '        if (f.size() >= 6) { MgrBand m; m.name = f[0]; m.tune = wcstod(f[1].c_str(), nullptr); m.start = wcstod(f[2].c_str(), nullptr); m.stop = wcstod(f[3].c_str(), nullptr); m.mode = (int)wcstol(f[4].c_str(), nullptr, 10); m.step = (int)wcstol(f[5].c_str(), nullptr, 10); if (m.mode < 0 || m.mode >= M_COUNT) m.mode = M_USB; g_bands.push_back(m); } }\n'
    '    if (g_bands.empty()) defaultBands();\n'
    '    g_mems.clear();\n    for (int i = 0; i < 500; i++) {')
open(p, 'w', encoding='utf-8').write(s)
print('bands ok')
