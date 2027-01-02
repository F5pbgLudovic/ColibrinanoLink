// ---------------- clavier de frequence (kHz) comme celui de SDRLink : 7 8 9 / 4 5 6 / 1 2 3 / . 0 <-, Mem, Store, Auto, Annuler, OK ----------------
// Inclus a la fin de forms.cpp.
#include <time.h>
struct KpState {
    KeypadHost* host = nullptr; std::wstring txt; bool fresh = true, done = false; int result = 0; double outHz = 0; KeypadMem recall;
    HWND wnd = nullptr, shown = nullptr, preview = nullptr, btnAuto = nullptr; HFONT big = nullptr, keyf = nullptr;
};
enum { KP_KEY0 = 100, KP_MEM = 130, KP_STORE, KP_AUTO, KP_OK = 1, KP_CANCEL = 2 };
static const wchar_t* KP_KEYS[12] = { L"7", L"8", L"9", L"4", L"5", L"6", L"1", L"2", L"3", L".", L"0", L"\x232B" };
static double kpParse(const std::wstring& s) { std::wstring t; for (wchar_t c : s) t += (c == L',' ? L'.' : c); double v = wcstod(t.c_str(), nullptr); return v > 0 ? v * 1000.0 : 0; }
static std::wstring kpFmtHz(double hz) { long long h = (long long)llround(hz); wchar_t b[64]; swprintf(b, 64, L"%lld.%03lld.%03lld", h / 1000000, (h / 1000) % 1000, h % 1000); return b; }
static std::wstring kpWhen(long long t) { if (t <= 0) return L""; __time64_t tt = t; tm l; if (_localtime64_s(&l, &tt)) return L""; wchar_t b[48]; swprintf(b, 48, L"%02d:%02d %d/%d/%d", l.tm_hour, l.tm_min, l.tm_mday, l.tm_mon + 1, l.tm_year + 1900); return b; }
static void kpRefresh(KpState* s) {
    SetWindowTextW(s->shown, s->txt.empty() ? L"0" : s->txt.c_str());
    double hz = kpParse(s->txt); bool ok = hz >= 1000 && hz <= 99999999999.0;
    std::wstring p = hz > 0 ? L"= " + kpFmtHz(hz) + (ok ? L"" : L"   \x2717") : L""; SetWindowTextW(s->preview, p.c_str());
}
static void kpKey(KpState* s, wchar_t k) {
    if (k == 8) { if (!s->txt.empty()) s->txt.pop_back(); s->fresh = false; }
    else {
        if (s->fresh) { s->txt.clear(); s->fresh = false; }
        if (k == L'.' && s->txt.find(L'.') != std::wstring::npos) return;
        if (s->txt.size() < 11) s->txt += (k == L'.' && s->txt.empty()) ? std::wstring(L"0.") : std::wstring(1, k);
    }
    kpRefresh(s);
}
static void kpOk(KpState* s) {
    double hz = kpParse(s->txt);
    if (hz < 1000 || hz > 99999999999.0) { SetWindowTextW(s->preview, trw(L"Fréquence invalide : tapez une valeur en kHz, par ex. 7074 ou 14074.5").c_str()); return; }
    s->outHz = hz; s->result = 1; s->done = true;
}
static void kpAutoText(KpState* s) { wchar_t b[32]; swprintf(b, 32, trw(L"Auto %d min").c_str(), s->host->autoMin ? *s->host->autoMin : 0); SetWindowTextW(s->btnAuto, b); }
// ---- liste « Mem » : les 20 dernieres frequences ----
struct MlState { KeypadHost* host; HWND list = nullptr; bool done = false; int result = 0; KeypadMem chosen; };
enum { ML_LIST = 200, ML_RECALL, ML_COPY, ML_DEL, ML_CLOSE };
static std::wstring mlLine(KeypadHost* h, const KeypadMem& e) { std::wstring w = kpWhen(e.t); return h->text(e) + (w.empty() ? L"" : L"   " + w); }
static void mlFill(MlState* s) {
    SendMessageW(s->list, LB_RESETCONTENT, 0, 0);
    for (auto& e : *s->host->mem) { std::wstring l = mlLine(s->host, e); SendMessageW(s->list, LB_ADDSTRING, 0, (LPARAM)l.c_str()); }
}
static LRESULT CALLBACK MlProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    MlState* s = (MlState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (s && m == WM_COMMAND) {
        int id = LOWORD(wp), code = HIWORD(wp); int sel = (int)SendMessageW(s->list, LB_GETCURSEL, 0, 0); auto& M = *s->host->mem;
        if ((id == ML_RECALL) || (id == ML_LIST && code == LBN_DBLCLK)) { if (sel >= 0 && sel < (int)M.size()) { s->chosen = M[sel]; s->result = 1; s->done = true; } return 0; }
        if (id == ML_COPY) { if (sel >= 0 && sel < (int)M.size()) { s->host->toMemories(M[sel]); MessageBoxW(h, L"Copiée dans Options > « Mémoires de fréquences… » (et non dans FreqMgr).", L"Mem", MB_OK | MB_ICONINFORMATION); } return 0; }
        if (id == ML_DEL) { if (sel >= 0 && sel < (int)M.size()) { M.erase(M.begin() + sel); s->host->changed(); mlFill(s); if (!M.empty()) SendMessageW(s->list, LB_SETCURSEL, std::min(sel, (int)M.size() - 1), 0); } return 0; }
        if (id == ML_CLOSE) { s->done = true; return 0; }
    }
    if (s && m == WM_CLOSE) { s->done = true; return 0; }
    return DefWindowProcW(h, m, wp, lp);
}
static bool runMemList(HWND parent, KeypadHost& host, KeypadMem& chosen, int px, int py) {
    static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = MlProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLMemList"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    MlState st; st.host = &host; const int cw = 430, ch = 460;
    RECT wr = { 0, 0, cw, ch }; AdjustWindowRect(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE); int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    RECT MW = monWork(parent); int sx = MW.right, sy = MW.bottom; int wx = std::max((int)MW.left, std::min(sx - ww, px)), wy = std::max((int)MW.top, std::min(sy - wh, py));
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CLMemList", L"Mem — 20 dernières fréquences", WS_POPUP | WS_CAPTION | WS_SYSMENU, wx, wy, ww, wh, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&st);
    st.list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 10, 10, cw - 20, ch - 124, h, (HMENU)ML_LIST, nullptr, nullptr); setFont(st.list);
    static const wchar_t* const VIDE = L"Liste vide : « Mémoriser » ou l'enregistrement automatique l'alimentent.";
    HWND hint = CreateWindowW(L"STATIC", host.mem->empty() ? VIDE : L"Double-clic : rappeler la fréquence et le mode.", WS_CHILD | WS_VISIBLE | SS_LEFT, 12, ch - 108, cw - 24, 42, h, nullptr, nullptr, nullptr); setFont(hint);   // 1.68 : deux lignes (coupe en francais)
    const wchar_t* bt[4] = { L"Rappeler", L"Copier vers Mémoires", L"Supprimer", L"Fermer" }; int bid[4] = { ML_RECALL, ML_COPY, ML_DEL, ML_CLOSE };
    for (int i = 0; i < 4; i++) { HWND b = CreateWindowW(L"BUTTON", bt[i], WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | BS_MULTILINE, 10 + i * 104, ch - 56, 98, 44, h, (HMENU)(INT_PTR)bid[i], nullptr, nullptr); setFont(b); }
    mlFill(&st); if (!host.mem->empty()) SendMessageW(st.list, LB_SETCURSEL, 0, 0);
    if (parent) EnableWindow(parent, FALSE); ShowWindow(h, SW_SHOW); UpdateWindow(h);
    if (!g_formAuditDir.empty()) { auditWindow(h, L"ListeMemoires"); SetWindowTextW(hint, trw(VIDE).c_str()); auditWindow(h, L"ListeVide"); PostMessageW(h, WM_CLOSE, 0, 0); }
    MSG msg; while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if (parent) EnableWindow(parent, TRUE); DestroyWindow(h);
    if (st.result == 1) { chosen = st.chosen; return true; } return false;
}
static LRESULT CALLBACK KpProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    KpState* s = (KpState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (s && m == WM_COMMAND) {
        int id = LOWORD(wp);
        if (id >= KP_KEY0 && id < KP_KEY0 + 12) { int k = id - KP_KEY0; kpKey(s, k == 11 ? (wchar_t)8 : KP_KEYS[k][0]); return 0; }
        if (id == KP_OK) { kpOk(s); return 0; }
        if (id == KP_CANCEL) { s->done = true; return 0; }
        if (id == KP_STORE) { s->host->storeNow(); return 0; }
        if (id == KP_AUTO) {
            HMENU mn = CreatePopupMenu(); static const int V[] = { 0, 1, 2, 3, 5, 10, 15, 20, 30 };
            for (int i = 0; i < 9; i++) { wchar_t b[32]; swprintf(b, 32, trw(L"Auto %d min").c_str(), V[i]); AppendMenuW(mn, MF_STRING | ((s->host->autoMin && *s->host->autoMin == V[i]) ? MF_CHECKED : 0), 1000 + i, b); }
            RECT r; GetWindowRect(s->btnAuto, &r); int c = (int)TrackPopupMenu(mn, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom, 0, h, nullptr); DestroyMenu(mn);
            if (c >= 1000 && s->host->autoMin) { *s->host->autoMin = V[c - 1000]; s->host->changed(); kpAutoText(s); } return 0;
        }
        if (id == KP_MEM) { RECT r; GetWindowRect(h, &r); KeypadMem ch; if (runMemList(h, *s->host, ch, r.right + 6, r.top)) { s->recall = ch; s->result = 2; s->done = true; } return 0; }
    }
    if (m == WM_CLOSE && s) { s->done = true; return 0; }
    return DefWindowProcW(h, m, wp, lp);
}
int runFreqKeypad(HWND parent, double startHz, KeypadHost& host, double& outHz, KeypadMem& recall) {
    static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = KpProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLKeypad"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    KpState st; st.host = &host;
    if (startHz > 0) { wchar_t b[48]; swprintf(b, 48, L"%.3f", startHz / 1000.0); std::wstring t = b; while (!t.empty() && t.back() == L'0') t.pop_back(); if (!t.empty() && t.back() == L'.') t.pop_back(); st.txt = t; }
    const int kw = 106, kh = 56, gap = 8, pad = 14, width = 3 * kw + 2 * gap;
    int cw = width + 2 * pad, ch = pad + 58 + 24 + gap + 4 * (kh + gap) + 42 + gap + 8 + 42 + pad;
    RECT pr = { 0, 0, 800, 600 }; if (parent) GetWindowRect(parent, &pr);
    RECT wr = { 0, 0, cw, ch }; AdjustWindowRect(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE); int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    RECT MW = monWork(parent); int sx = MW.right, sy = MW.bottom;
    int wx = std::max((int)MW.left, std::min(sx - ww, (int)(pr.left + 40))), wy = std::max((int)MW.top, std::min(sy - wh, (int)(pr.top + 80)));
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CLKeypad", L"Fréquence (kHz)", WS_POPUP | WS_CAPTION | WS_SYSMENU, wx, wy, ww, wh, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    st.wnd = h; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&st);
    LOGFONTW lf = {}; lf.lfHeight = -36; lf.lfWeight = FW_BOLD; wcscpy_s(lf.lfFaceName, L"Consolas"); lf.lfQuality = CLEARTYPE_QUALITY; st.big = CreateFontIndirectW(&lf);
    LOGFONTW lk = {}; lk.lfHeight = -26; lk.lfWeight = FW_NORMAL; wcscpy_s(lk.lfFaceName, L"Segoe UI"); lk.lfQuality = CLEARTYPE_QUALITY; st.keyf = CreateFontIndirectW(&lk);
    st.shown = CreateWindowW(L"STATIC", L"0", WS_CHILD | WS_VISIBLE | SS_RIGHT, pad, pad, width, 58, h, nullptr, nullptr, nullptr); SendMessageW(st.shown, WM_SETFONT, (WPARAM)st.big, TRUE);
    st.preview = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_RIGHT, pad, pad + 58, width, 24, h, nullptr, nullptr, nullptr); setFont(st.preview);
    int y = pad + 58 + 24 + gap;
    for (int i = 0; i < 12; i++) { HWND b = CreateWindowW(L"BUTTON", KP_KEYS[i], WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, pad + (i % 3) * (kw + gap), y + (i / 3) * (kh + gap), kw, kh, h, (HMENU)(INT_PTR)(KP_KEY0 + i), nullptr, nullptr); SendMessageW(b, WM_SETFONT, (WPARAM)st.keyf, TRUE); }
    y += 4 * (kh + gap);
    HWND mem = CreateWindowW(L"BUTTON", L"Mem  \x25BE", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, pad, y, kw, 42, h, (HMENU)KP_MEM, nullptr, nullptr); setFont(mem);
    HWND store = CreateWindowW(L"BUTTON", L"Mémoriser", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, pad + kw + gap, y, kw, 42, h, (HMENU)KP_STORE, nullptr, nullptr); setFont(store);
    st.btnAuto = CreateWindowW(L"BUTTON", L"Auto", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, pad + 2 * (kw + gap), y, kw, 42, h, (HMENU)KP_AUTO, nullptr, nullptr); setFont(st.btnAuto); kpAutoText(&st);
    y += 42 + gap + 8;
    HWND cancel = CreateWindowW(L"BUTTON", L"Annuler", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, pad + kw + gap, y, kw, 42, h, (HMENU)KP_CANCEL, nullptr, nullptr); setFont(cancel);
    HWND ok = CreateWindowW(L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, pad + 2 * (kw + gap), y, kw, 42, h, (HMENU)KP_OK, nullptr, nullptr); setFont(ok);
    kpRefresh(&st);
    if (parent) EnableWindow(parent, FALSE); ShowWindow(h, SW_SHOW); UpdateWindow(h); SetFocus(ok);
    if (!g_formAuditDir.empty()) { auditWindow(h, L"Clavier"); PostMessageW(h, WM_CLOSE, 0, 0); }
    MSG msg;
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_CHAR && (msg.hwnd == h || GetParent(msg.hwnd) == h)) {            // clavier du PC : chiffres, point, virgule, retour arriere
            wchar_t c = (wchar_t)msg.wParam;
            if (c >= L'0' && c <= L'9') { kpKey(&st, c); continue; } if (c == L'.' || c == L',') { kpKey(&st, L'.'); continue; } if (c == 8) { kpKey(&st, 8); continue; }
        }
        if (msg.message == WM_KEYDOWN && (msg.hwnd == h || GetParent(msg.hwnd) == h)) {
            if (msg.wParam == VK_DELETE) { st.txt.clear(); st.fresh = false; kpRefresh(&st); continue; }
            if (msg.wParam == VK_RETURN) { kpOk(&st); continue; } if (msg.wParam == VK_ESCAPE) { st.done = true; continue; }
        }
        if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    if (parent) EnableWindow(parent, TRUE); DestroyWindow(h); if (parent) SetForegroundWindow(parent);
    DeleteObject(st.big); DeleteObject(st.keyf);
    outHz = st.outHz; recall = st.recall; return st.result;
}
