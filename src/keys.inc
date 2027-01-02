// ================= raccourcis clavier d'HDSDR (hdsdr_keyboard_shortcuts.htm) =================
// Inclus dans main.cpp juste avant WndProc.
static double g_loAlt = 0; static bool g_noSave = false;
static bool promptNum(const wchar_t* title, const wchar_t* label, double& v, const wchar_t* unit) {
    double t = v; std::vector<FormField> F = { FormField::Num(label, &t, -1e12, 1e12, unit) };
    if (!runForm(g_hwnd, title, F)) return false; v = t; return true;
}
// Largeur de rejection des notchs manuels : reglette 10 a 1000 Hz, appliquee en direct (le spectre et le son changent pendant le reglage)
#include <commctrl.h>
static HWND g_nwSld = nullptr, g_nwTxt = nullptr; static bool g_nwOpen = false;
static void nwUpdate() { int v = (int)SendMessageW(g_nwSld, TBM_GETPOS, 0, 0); g_rx.notchBw = (float)v; SetWindowTextW(g_nwTxt, W(L"Largeur de rejection : %d Hz", v).c_str()); }
static LRESULT CALLBACK NwProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_HSCROLL && (HWND)lp == g_nwSld) { nwUpdate(); return 0; }
    if (m == WM_COMMAND && LOWORD(wp) == IDOK) { DestroyWindow(h); return 0; }
    if (m == WM_CLOSE) { DestroyWindow(h); return 0; }
    if (m == WM_DESTROY) { g_nwOpen = false; return 0; }
    return DefWindowProcW(h, m, wp, lp);
}
static void notchWidthDlg() {
    static bool reg = false; if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = NwProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLNotchW"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_BAR_CLASSES }; InitCommonControlsEx(&ic); reg = true; }
    RECT wr; GetWindowRect(g_hwnd, &wr); int w = 420, hh = 150;
    HWND d = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"CLNotchW", trw(L"Largeur de rejection du notch").c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, wr.left + 40, wr.bottom - hh - 60, w, hh, g_hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!d) return;
    HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    g_nwTxt = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 14, 10, w - 40, 20, d, nullptr, nullptr, nullptr);
    g_nwSld = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, 10, 34, w - 36, 36, d, nullptr, nullptr, nullptr);
    HWND ok = CreateWindowW(L"BUTTON", trw(L"OK").c_str(), WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, w / 2 - 45, 76, 90, 28, d, (HMENU)IDOK, nullptr, nullptr);
    SendMessageW(g_nwTxt, WM_SETFONT, (WPARAM)f, TRUE); SendMessageW(ok, WM_SETFONT, (WPARAM)f, TRUE);
    SendMessageW(g_nwSld, TBM_SETRANGE, TRUE, MAKELONG(10, 1000)); SendMessageW(g_nwSld, TBM_SETTICFREQ, 100, 0); SendMessageW(g_nwSld, TBM_SETPAGESIZE, 0, 50); SendMessageW(g_nwSld, TBM_SETLINESIZE, 0, 10);
    SendMessageW(g_nwSld, TBM_SETPOS, TRUE, (LPARAM)clampf(g_rx.notchBw.load(), 10, 1000)); nwUpdate(); SetFocus(g_nwSld);
    if (!g_formAuditDir.empty()) { auditWindow(d, L"LargeurNotch"); DestroyWindow(d); return; }   // controle des textes
    g_nwOpen = true; MSG ms;
    while (g_nwOpen && GetMessageW(&ms, nullptr, 0, 0) > 0) { if (!IsDialogMessageW(d, &ms)) { TranslateMessage(&ms); DispatchMessageW(&ms); } }
    saveSettings();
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
