p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:70]
    s = s.replace(a, b, 1)

# (a) chiffres : toujours 8 positions comme HDSDR (07.112.480)
rep('int fi = 0; while (fi < 7 && d[fi] == L\'0\') fi++;', 'int fi = 0;')

# (b) disposition : ligne LO, ligne Tune, listes
rep('SetRect(&R_loRow, 0, 0, 0, 0); SetRect(&R_freq, cx + 44, y0 + 48, cx + 280, y0 + 86);',
    'SetRect(&R_loRow, cx + 97, y0 + 34, cx + 287, y0 + 72); SetRect(&R_freq, cx + 97, y0 + 69, cx + 287, y0 + 107);')
rep('g_labels.push_back({ cx, y0 + 58, L"Tune" });',
    'g_labels.push_back({ cx - 2, y0 + 44, L"LO" }); g_labels.push_back({ cx + 28, y0 + 47, L"A" }); g_labels.push_back({ cx - 2, y0 + 79, L"Tune" });')
rep('drop(cx + 290, y0 + 70, 70, 20, [] { return stepName(); }', 'drop(cx + 290, y0 + 78, 70, 20, [] { return stepName(); }')
rep('drop(cx + 290, y0 + 122, 70, 18, [] { static const wchar_t* n[] = { L"Off", L"Fast", L"Med", L"Slow" }; return std::wstring(n[g_agcSel & 3]); }, [](int px, int py) { menuAgc(px, py); });',
    'drop(cx + 290, y0 + 114, 70, 18, [] { return g_qsel < 0 ? std::wstring() : W(L"%d", g_qsel); }, [](int px, int py) { menuQuick(px, py); });')

# quicksave : etat + menu (avant menuAgc)
rep('static void menuAgc(int px, int py) {',
    'static int g_qsel = -1; static double g_quickF[10] = {};\n'
    'static void menuQuick(int px, int py) { HMENU mn = CreatePopupMenu(); for (int i = 0; i < 10; i++) AppendMenuW(mn, MF_STRING | (i == g_qsel ? MF_CHECKED : 0), 1000 + i, W(L"%d%s", i, g_quickF[i] > 0 ? W(L"   %.3f kHz", g_quickF[i] / 1e3).c_str() : L"").c_str());\n'
    '    int c = popupAt(mn, px, py); if (c >= 1000) { int k = c - 1000; g_qsel = k; if (g_quickF[k] > 0) { if (!g_ifMode) setLo(g_quickF[k]); userTune(g_quickF[k]); } } }\n'
    'static void menuAgc(int px, int py) {')

# (c) dessin LO
rep('    drawFreqRow(dc, R_freq, g_rxHz, RGB(185, 198, 235));\n}',
    '    drawFreqRow(dc, R_freq, g_rxHz, RGB(185, 198, 235));\n    fillR(dc, R_loRow, 0); drawFreqRow(dc, R_loRow, g_lo, RGB(185, 198, 235));\n}')

# quicksave de keys.inc : utilise la meme table
k = open(r'J:\claude\colibrinano\src\keys.inc', encoding='utf-8').read()
k = k.replace('static double g_quick[10] = {}; ', '')
k = k.replace('g_quick[k]', 'g_quickF[k]')
open(r'J:\claude\colibrinano\src\keys.inc', 'w', encoding='utf-8').write(k)

# (d) F6 / Bandwidth = Sampling Rate [Hz]
rep('static void openFilters() {', '''static void openFilters();
static void openRates() {
    std::vector<std::wstring> rates; for (int i = 0; i < 7; i++) rates.push_back(RATE_NAMES[i]);
    int sel = g_rateCode - 1, out = 0; std::vector<std::wstring> outs = { L"48000" };
    std::vector<FormField> F = { FormField::Section(L"Sampling Rate [Hz]"), FormField::Combo(L"Input (cadence de la clé)", &sel, rates), FormField::Combo(L"Output (audio)", &out, outs) };
    if (!runForm(g_hwnd, L"Sampling Rate [Hz]", F)) return;
    if (sel + 1 != g_rateCode) { g_rateCode = sel + 1; if (g_running) startAll(); std::fill(g_wf.begin(), g_wf.end(), 0); }
}
static void openFilters() {''')
rep('else if (id == B_FILT) openFilters();', 'else if (id == B_FILT) openRates();')

# (e) menu Options comme HDSDR
a = s.index('static void menuOptions(int px, int py) {'); b = s.index('// ================= actions =================')
new = r'''static int g_wheelInv = 0, g_wheelMode = 0; static bool g_autostart = true, g_utc = true, g_hiPrio = true;
static void menuOptions(int px, int py) {
    auto sub = [](std::initializer_list<std::pair<int, const wchar_t*>> it, int checked = -1, bool grey = false) { HMENU m = CreatePopupMenu(); for (auto& i : it) AppendMenuW(m, MF_STRING | (grey ? MF_GRAYED : 0) | (i.first == checked ? MF_CHECKED : 0), i.first, i.second); return m; };
    HMENU mn = CreatePopupMenu();
    AppendMenuW(mn, MF_POPUP, (UINT_PTR)sub({ { 900, L"WAV File" }, { 901, L"Sound Card" }, { 902, L"Receiver ColibriNANO | ColibriNANO" } }, 902), L"Select Input");
    HMENU vis = CreatePopupMenu(); AppendMenuW(vis, MF_POPUP | MF_GRAYED, (UINT_PTR)CreatePopupMenu(), L"RF Display"); AppendMenuW(vis, MF_POPUP | MF_GRAYED, (UINT_PTR)CreatePopupMenu(), L"AF Display");
    AppendMenuW(vis, MF_POPUP | MF_GRAYED, (UINT_PTR)CreatePopupMenu(), L"FFT Windowing"); AppendMenuW(vis, MF_POPUP | MF_GRAYED, (UINT_PTR)CreatePopupMenu(), L"Color Palette");
    AppendMenuW(vis, MF_STRING | MF_CHECKED | MF_GRAYED, 910, L"Paint Filled Spectrum"); AppendMenuW(vis, MF_STRING | MF_CHECKED | MF_GRAYED, 911, L"Informations on Mouse Position");
    AppendMenuW(vis, MF_STRING | MF_CHECKED | MF_GRAYED, 912, L"Show upper Display"); AppendMenuW(vis, MF_STRING | MF_CHECKED | MF_GRAYED, 913, L"Show lower Display");
    AppendMenuW(vis, MF_STRING | MF_GRAYED, 914, L"Show upper Display only (Collapse)\tShift+C"); AppendMenuW(vis, MF_STRING | MF_GRAYED, 915, L"Swap Spectrum/Waterfall position\tS");
    AppendMenuW(vis, MF_STRING | MF_GRAYED, 916, L"Swap Upper/Lower Display position\tCtrl+S"); AppendMenuW(vis, MF_STRING | MF_GRAYED, 917, L"Optimized Waterfall for Remote Desktop (RDP)");
    AppendMenuW(mn, MF_POPUP, (UINT_PTR)vis, L"Visualization");
    AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(mn, MF_POPUP, (UINT_PTR)sub({ { 920, L"Standard I/Q" }, { 921, L"Swap I/Q" }, { 922, L"Mono (I only)" } }, 920, true), L"Input Channel Mode for RX");
    AppendMenuW(mn, MF_POPUP, (UINT_PTR)sub({ { 930, L"AF to Both channels (default)" }, { 931, L"AF to Left Channel only" }, { 932, L"AF to Right Channel only" }, { 933, L"IF as I (Left) / Q (Right)" }, { 934, L"IF as Q (Left) / I (Right)" } }, 930, true), L"Output Channel Mode for RX");
    AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(mn, MF_STRING, 1, L"RF Front-End Configuration"); AppendMenuW(mn, MF_STRING, 2, L"Calibration Settings");
    AppendMenuW(mn, MF_STRING | MF_GRAYED, 940, L"Recording Settings+Scheduler"); AppendMenuW(mn, MF_STRING | MF_GRAYED, 941, L"DigiMode Settings");
    AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
    HMENU misc = CreatePopupMenu();
    AppendMenuW(misc, MF_STRING | (g_autostart ? MF_CHECKED : 0), 950, L"Autostart"); AppendMenuW(misc, MF_STRING | MF_CHECKED | MF_GRAYED, 951, L"Autochange LO if necessary (Auto-LO)");
    AppendMenuW(misc, MF_STRING | MF_GRAYED, 952, L"Keep Tune when LO is changed"); AppendMenuW(misc, MF_STRING | MF_GRAYED, 953, L"Tune fixed to 'LO<->Tune Offset'");
    AppendMenuW(misc, MF_STRING, 954, L"set LO <-> Tune Offset"); AppendMenuW(misc, MF_STRING | MF_GRAYED, 955, L"Lock Gain (AGC=off only)\tShift+V");
    AppendMenuW(misc, MF_STRING | MF_GRAYED, 956, L"Mute audio on inactive"); AppendMenuW(misc, MF_STRING | (g_utc ? MF_CHECKED : 0), 957, L"Show Time in UTC"); AppendMenuW(misc, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(misc, MF_STRING | (!g_hiPrio ? MF_CHECKED : 0), 958, L"Normal Process Priority (default)"); AppendMenuW(misc, MF_STRING | (g_hiPrio ? MF_CHECKED : 0), 959, L"High Process Priority"); AppendMenuW(misc, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(misc, MF_STRING, 960, L"Show Status"); AppendMenuW(misc, MF_STRING, 961, L"Export HDSDR settings"); AppendMenuW(misc, MF_STRING | MF_GRAYED, 962, L"Reset to factory settings");
    AppendMenuW(mn, MF_POPUP, (UINT_PTR)misc, L"Misc Options");
    AppendMenuW(mn, MF_POPUP, (UINT_PTR)sub({ { 970, L"Direction: Default" }, { 971, L"Direction: Inverted" }, { 972, L"Mode: Tune" }, { 973, L"Mode: LO" }, { 974, L"Zoom in RF display [Shift=inverted]" } }, -1), L"Mouse Wheel");
    AppendMenuW(mn, MF_STRING | MF_GRAYED, 980, L"DDE to HDSDR");
    HMENU cat = CreatePopupMenu(); AppendMenuW(cat, MF_STRING | (g_hrlOn ? MF_CHECKED : 0), 5, L"HamRadioLink : suivre le poste"); AppendMenuW(cat, MF_STRING | (g_hrlCtl ? MF_CHECKED : 0), 6, L"HamRadioLink : piloter le poste");
    AppendMenuW(mn, MF_POPUP, (UINT_PTR)cat, L"CAT to Radio (OmniRig)");
    AppendMenuW(mn, MF_POPUP | MF_GRAYED, (UINT_PTR)CreatePopupMenu(), L"CAT to HDSDR"); AppendMenuW(mn, MF_POPUP | MF_GRAYED, (UINT_PTR)CreatePopupMenu(), L"TX");
    AppendMenuW(mn, MF_STRING, 11, L"About HDSDR / Help / Update");
    AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(mn, MF_STRING, 8, L"Equalizer (ColibrinanoLink)…"); AppendMenuW(mn, MF_STRING, 12, L"Filtres, AGC, squelch (ColibrinanoLink)…");
    AppendMenuW(mn, MF_STRING | (g_mirror ? MF_CHECKED : 0), 3, L"Mirror RF Spectrum"); AppendMenuW(mn, MF_STRING | (g_ifMode ? MF_CHECKED : 0), 4, L"SDR on IF output of the radio");
    AppendMenuW(mn, MF_STRING | (g_peakHold ? MF_CHECKED : 0), 7, L"Peak hold"); AppendMenuW(mn, MF_STRING, 9, L"Auto level (spectre)"); AppendMenuW(mn, MF_STRING | (g_recIqOn ? MF_CHECKED : 0), 10, L"Recording IQ (RF)");
    int c = popupAt(mn, px, py);
    if (c == 1 || c == 2) openSettings();
    else if (c == 3) { g_mirror = !g_mirror; updateMirror(); }
    else if (c == 4) { g_ifMode = !g_ifMode; if (g_ifMode) { g_dial = g_rxHz; g_tuneOff = 0; ifRecenter(); } if (g_running) startAll(); }
    else if (c == 5) { g_hrlOn = !g_hrlOn; if (!g_hrlOn) g_hrlConn = false; }
    else if (c == 6) g_hrlCtl = !g_hrlCtl;
    else if (c == 7) g_peakHold = !g_peakHold;
    else if (c == 8) openEq();
    else if (c == 9) doButton(B_AUTO);
    else if (c == 10) toggleRecIq();
    else if (c == 11) showHelp();
    else if (c == 12) openFilters();
    else if (c == 950) g_autostart = !g_autostart;
    else if (c == 954) setLo(g_rxHz);
    else if (c == 957) g_utc = !g_utc;
    else if (c == 958 || c == 959) { g_hiPrio = (c == 959); SetPriorityClass(GetCurrentProcess(), g_hiPrio ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS); }
    else if (c == 960) g_status = g_status.empty() ? L"" : g_status;
    else if (c == 961) { saveSettings(); std::wstring d = g_docDir + L"\\ColibrinanoLink-reglages.ini"; CopyFileW(g_ini.c_str(), d.c_str(), FALSE); g_status = L"Réglages exportés : " + d; }
    else if (c == 970) g_wheelInv = 0; else if (c == 971) g_wheelInv = 1; else if (c == 972) g_wheelMode = 0; else if (c == 973) g_wheelMode = 1; else if (c == 974) g_wheelMode = 2;
}

'''
s = s[:a] + new + s[b:]
# doButton est declare apres : prototype
rep('static void menuOptions(int px, int py) {', 'static void doButton(int id);\nstatic void menuOptions(int px, int py) {') if False else None
s = s.replace('static int g_wheelInv = 0, g_wheelMode = 0;', 'static void doButton(int id);\nstatic void openFilters();\nstatic int g_wheelInv = 1, g_wheelMode = 0;', 1)

# (f) molette : direction et mode
rep('        userTune(g_rxHz + d * (double)g_step);\n        return 0; }',
    '        if (g_wheelInv) d = -d;\n        if (g_wheelMode == 1 && !g_ifMode) setLo(g_lo + d * (double)g_step); else if (g_wheelMode == 2) { if (d > 0 && g_zoom < 16) { g_zoom *= 2; g_viewC = g_rxHz; } else if (d < 0 && g_zoom > 1) { g_zoom /= 2; g_viewC = (g_zoom == 1) ? g_lo : g_rxHz; } } else userTune(g_rxHz + d * (double)g_step);\n        return 0; }')
open(p, 'w', encoding='utf-8').write(s)
print('ok')
