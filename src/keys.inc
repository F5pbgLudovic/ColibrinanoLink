// ================= raccourcis clavier d'HDSDR (hdsdr_keyboard_shortcuts.htm) =================
// Inclus dans main.cpp juste avant WndProc.
static double g_loAlt = 0; static bool g_noSave = false;
static bool promptNum(const wchar_t* title, const wchar_t* label, double& v, const wchar_t* unit) {
    double t = v; std::vector<FormField> F = { FormField::Num(label, &t, -1e12, 1e12, unit) };
    if (!runForm(g_hwnd, title, F)) return false; v = t; return true;
}
static double freqFromEntry(double e) { return e < 1000.0 ? e * 1e6 : e * 1e3; }   // < 1000 : MHz, sinon kHz
static void keyQuickTune(double init) {
    double v = init > 0 ? init : g_rxHz / 1e3; if (!promptNum(L"Quick Tune (auto LO)", L"Fréquence (kHz, ou MHz si < 1000)", v, L"")) return;
    double f = freqFromEntry(v); if (!g_ifMode) setLo(f); userTune(f);
}
static double curSq() { return g_rx.squelchDb.load() <= -199 ? -140.0 : (double)g_rx.squelchDb.load(); }
static bool onKey(WPARAM wp) {   // seuls raccourcis conserves : ceux visibles a l'ecran (F2, F5, F7), F1 aide, fleches, M
    bool ctl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, sh = (GetKeyState(VK_SHIFT) & 0x8000) != 0, alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    if (ctl || sh || alt) return false;
    POINT mp = { 140, R_bot.top + 150 }; ClientToScreen(g_hwnd, &mp);
    if (wp == VK_F1) { doButton(B_HELP); return true; } if (wp == VK_F2) { doButton(B_START); return true; }
    if (wp == VK_F5) { doButton(B_SOUND); return true; } if (wp == VK_F7) { menuOptions(mp.x, mp.y); return true; }
    if (wp == 'M') { doButton(B_MUTE); return true; }
    if (wp == VK_LEFT) { if (!g_tuneLock) userTune(stepFreq(g_rxHz, -1)); return true; } if (wp == VK_RIGHT) { if (!g_tuneLock) userTune(stepFreq(g_rxHz, 1)); return true; }
    if (wp == VK_UP) { doButton(B_STEPP); return true; } if (wp == VK_DOWN) { doButton(B_STEPM); return true; }
    return false;
}
