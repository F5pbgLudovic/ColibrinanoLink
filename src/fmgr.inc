// ---------------- FreqMgr : tableau des bandes (comme le Frequency Manager d'HDSDR) ----------------
// Inclus a la fin de forms.cpp.
#include <commctrl.h>
struct FmState {
    std::vector<MgrBand>* b = nullptr; std::vector<std::wstring> modes; std::function<void(const MgrBand&)> recall; std::function<MgrBand()> current;
    HWND list = nullptr, ed[5] = {}, cmbMode = nullptr; bool done = false;
};
enum { FM_LIST = 400, FM_ADD, FM_INS, FM_REP, FM_UP, FM_DOWN, FM_DEL, FM_DELALL, FM_CLOSE, FM_ED0 = 420 };
static std::wstring fmtSp(double v) {   // 7 000 000
    long long h = (long long)llround(v); std::wstring s = std::to_wstring(h < 0 ? -h : h), o;
    for (size_t i = 0; i < s.size(); i++) { if (i && (s.size() - i) % 3 == 0) o += L' '; o += s[i]; } return (h < 0 ? L"-" : L"") + o;
}
static double parseSp(const wchar_t* t) { std::wstring s; for (const wchar_t* p = t; *p; p++) if (*p != L' ' && *p != 0xA0) s += (*p == L',' ? L'.' : *p); return wcstod(s.c_str(), nullptr); }
static void fmFill(FmState* s, int sel = -1) {
    ListView_DeleteAllItems(s->list);
    for (size_t i = 0; i < s->b->size(); i++) {
        const MgrBand& m = (*s->b)[i]; LVITEMW it = {}; it.mask = LVIF_TEXT; it.iItem = (int)i; it.pszText = (LPWSTR)m.name.c_str(); int r = (int)SendMessageW(s->list, LVM_INSERTITEMW, 0, (LPARAM)&it);
        std::wstring c[5] = { fmtSp(m.start), fmtSp(m.stop), fmtSp(m.tune), (m.mode >= 0 && m.mode < (int)s->modes.size()) ? s->modes[m.mode] : L"", fmtSp(m.step) };
        for (int k = 0; k < 5; k++) ListView_SetItemText(s->list, r, k + 1, (LPWSTR)c[k].c_str());
    }
    if (sel >= 0 && sel < (int)s->b->size()) { ListView_SetItemState(s->list, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); ListView_EnsureVisible(s->list, sel, FALSE); }
}
static void fmToFields(FmState* s, const MgrBand& m) {
    SetWindowTextW(s->ed[0], m.name.c_str()); SetWindowTextW(s->ed[1], fmtSp(m.start).c_str()); SetWindowTextW(s->ed[2], fmtSp(m.stop).c_str()); SetWindowTextW(s->ed[3], fmtSp(m.tune).c_str());
    SendMessageW(s->cmbMode, CB_SETCURSEL, m.mode, 0); SetWindowTextW(s->ed[4], fmtSp(m.step).c_str());
}
static MgrBand fmFromFields(FmState* s) {
    MgrBand m; wchar_t b[128]; GetWindowTextW(s->ed[0], b, 128); m.name = b;
    GetWindowTextW(s->ed[1], b, 128); m.start = parseSp(b); GetWindowTextW(s->ed[2], b, 128); m.stop = parseSp(b); GetWindowTextW(s->ed[3], b, 128); m.tune = parseSp(b);
    m.mode = (int)SendMessageW(s->cmbMode, CB_GETCURSEL, 0, 0); if (m.mode < 0) m.mode = 0; GetWindowTextW(s->ed[4], b, 128); m.step = (int)parseSp(b); if (m.step < 1) m.step = 1; return m;
}
static LRESULT CALLBACK FmProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    FmState* s = (FmState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (s && m == WM_NOTIFY) {
        NMHDR* n = (NMHDR*)lp;
        if (n->idFrom == FM_LIST && n->code == LVN_ITEMCHANGED) { NMLISTVIEW* nl = (NMLISTVIEW*)lp; if ((nl->uChanged & LVIF_STATE) && (nl->uNewState & LVIS_SELECTED) && nl->iItem >= 0 && nl->iItem < (int)s->b->size()) fmToFields(s, (*s->b)[nl->iItem]); }
        if (n->idFrom == FM_LIST && n->code == NM_DBLCLK) { int sel = ListView_GetNextItem(s->list, -1, LVNI_SELECTED); if (sel >= 0 && sel < (int)s->b->size()) s->recall((*s->b)[sel]); }
        return 0;
    }
    if (s && m == WM_COMMAND) {
        int id = LOWORD(wp); int sel = ListView_GetNextItem(s->list, -1, LVNI_SELECTED); auto& B = *s->b;
        if (id == FM_ADD) { B.push_back(fmFromFields(s)); fmFill(s, (int)B.size() - 1); return 0; }
        if (id == FM_INS) { int at = sel >= 0 ? sel : 0; B.insert(B.begin() + at, fmFromFields(s)); fmFill(s, at); return 0; }
        if (id == FM_REP) { if (sel >= 0) { B[sel] = fmFromFields(s); fmFill(s, sel); } return 0; }
        if (id == FM_UP) { if (sel > 0) { std::swap(B[sel], B[sel - 1]); fmFill(s, sel - 1); } return 0; }
        if (id == FM_DOWN) { if (sel >= 0 && sel + 1 < (int)B.size()) { std::swap(B[sel], B[sel + 1]); fmFill(s, sel + 1); } return 0; }
        if (id == FM_DEL) { if (sel >= 0) { B.erase(B.begin() + sel); fmFill(s, std::min(sel, (int)B.size() - 1)); } return 0; }
        if (id == FM_DELALL) { if (MessageBoxW(h, L"Supprimer toutes les entrées ?", L"Gestionnaire de fréquences", MB_YESNO | MB_ICONQUESTION) == IDYES) { B.clear(); fmFill(s); } return 0; }
        if (id == FM_CLOSE) { s->done = true; return 0; }
    }
    if (m == WM_CLOSE && s) { s->done = true; return 0; }
    return DefWindowProcW(h, m, wp, lp);
}
void runFreqMgr(HWND parent, std::vector<MgrBand>& bands, const std::vector<std::wstring>& modeNames, const std::function<void(const MgrBand&)>& recall, const std::function<MgrBand()>& current) {
    static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = FmProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLFreqMgr"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_LISTVIEW_CLASSES }; InitCommonControlsEx(&ic);
    FmState st; st.b = &bands; st.modes = modeNames; st.recall = recall; st.current = current;
    const int cw = 740, ch = 520;
    RECT pr = { 0, 0, 800, 600 }; if (parent) GetWindowRect(parent, &pr);
    RECT wr = { 0, 0, cw, ch }; AdjustWindowRect(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top; RECT MW = monWork(parent); int sx = MW.right, sy = MW.bottom;
    int wx = std::max((int)MW.left, std::min(sx - ww, (int)(pr.left + 20))), wy = std::max((int)MW.top, std::min(sy - wh, (int)(pr.top + 30)));
    HWND h = CreateWindowExW(0, L"CLFreqMgr", L"Gestionnaire de fréquences + bandes", WS_POPUP | WS_CAPTION | WS_SYSMENU, wx, wy, ww, wh, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&st);
    st.list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 8, 8, cw - 16, ch - 120, h, (HMENU)FM_LIST, nullptr, nullptr);
    ListView_SetExtendedListViewStyle(st.list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    const wchar_t* cn[6] = { L"Nom", L"Début", L"Fin", L"Accord", L"Mode", L"Pas" }; int cwid[6] = { 90, 110, 110, 110, 110, 80 };
    for (int i = 0; i < 6; i++) { LVCOLUMNW c = {}; c.mask = LVCF_TEXT | LVCF_WIDTH; std::wstring cnt = trw(cn[i]); c.pszText = (LPWSTR)cnt.c_str(); c.cx = cwid[i]; SendMessageW(st.list, LVM_INSERTCOLUMNW, i, (LPARAM)&c); }
    SendMessageW(st.list, WM_SETFONT, (WPARAM)uiFont(), TRUE);
    int y = ch - 104; int xs[6] = { 8, 100, 214, 328, 442, 520 }, ws[6] = { 88, 110, 110, 110, 74, 100 };
    for (int i = 0; i < 6; i++) {
        if (i == 4) { st.cmbMode = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, xs[i], y, ws[i], 200, h, nullptr, nullptr, nullptr); setFont(st.cmbMode); for (auto& mn : modeNames) SendMessageW(st.cmbMode, CB_ADDSTRING, 0, (LPARAM)mn.c_str()); SendMessageW(st.cmbMode, CB_SETCURSEL, 0, 0); continue; }
        int k = i < 4 ? i : 4; HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, xs[i], y, ws[i], 24, h, (HMENU)(INT_PTR)(FM_ED0 + k), nullptr, nullptr); setFont(e); st.ed[k] = e;
    }
    const wchar_t* bt[7] = { L"Ajouter", L"Insérer", L"Remplacer", L"Monter", L"Descendre", L"Supprimer", L"Tout supprimer" }; int bid[7] = { FM_ADD, FM_INS, FM_REP, FM_UP, FM_DOWN, FM_DEL, FM_DELALL };
    for (int i = 0; i < 7; i++) { HWND b = CreateWindowW(L"BUTTON", bt[i], WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | BS_MULTILINE, 8 + i * 90, y + 38, 86, 46, h, (HMENU)(INT_PTR)bid[i], nullptr, nullptr); setFont(b); }
    HWND bc = CreateWindowW(L"BUTTON", L"Fermer", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, cw - 90, y + 40, 82, 28, h, (HMENU)FM_CLOSE, nullptr, nullptr); setFont(bc);
    for (int i = 0; i < 5; i++) if (st.ed[i]) setFont(st.ed[i]);
    fmFill(&st); if (!bands.empty()) { ListView_SetItemState(st.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); } else if (current) fmToFields(&st, current());
    ShowWindow(h, SW_SHOW); UpdateWindow(h);
    if (!g_formAuditDir.empty()) { auditWindow(h, L"Bandes"); PostMessageW(h, WM_CLOSE, 0, 0); }
    MSG msg; while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    DestroyWindow(h); if (parent) SetForegroundWindow(parent);
}

