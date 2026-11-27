#define NOMINMAX
#include "forms.h"
#include <commctrl.h>
#include <stdlib.h>
#include <stdio.h>
#include <algorithm>
#include <math.h>
#include <unordered_map>

// ---- traduction (langue de l'interface)
static std::unordered_map<std::wstring, std::wstring> g_trmap;
std::wstring trw(const std::wstring& s) { if (g_trmap.empty() || s.empty()) return s; auto it = g_trmap.find(s); return it == g_trmap.end() ? s : it->second; }
static std::wstring trUnesc(const std::wstring& t) {
    std::wstring o; for (size_t i = 0; i < t.size(); i++) { if (t[i] == L'\\' && i + 1 < t.size()) { wchar_t n = t[i + 1]; if (n == L'n') { o += L'\n'; i++; continue; } if (n == L'r') { o += L'\r'; i++; continue; } if (n == L't') { o += L'\t'; i++; continue; } if (n == L'\\') { o += L'\\'; i++; continue; } } o += t[i]; } return o;
}
bool langLoad(const std::wstring& dir, const std::wstring& code) {
    g_trmap.clear(); if (code.empty() || code == L"fr") return true;
    FILE* f = _wfopen((dir + L"\\" + code + L".txt").c_str(), L"rb"); if (!f) return false;
    std::string b; char buf[8192]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.append(buf, n); fclose(f);
    size_t st = (b.size() >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) ? 3 : 0;
    int k = MultiByteToWideChar(CP_UTF8, 0, b.data() + st, (int)(b.size() - st), nullptr, 0); std::wstring w(k > 0 ? k : 0, 0); if (k > 0) MultiByteToWideChar(CP_UTF8, 0, b.data() + st, (int)(b.size() - st), &w[0], k);
    size_t p = 0; while (p < w.size()) {
        size_t e = w.find(L'\n', p); if (e == std::wstring::npos) e = w.size(); std::wstring ln = w.substr(p, e - p); p = e + 1; if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
        size_t t = ln.find(L'\t'); if (t == std::wstring::npos || t == 0) continue; std::wstring key = trUnesc(ln.substr(0, t)), val = trUnesc(ln.substr(t + 1)); if (!val.empty()) g_trmap[key] = val; }
    return !g_trmap.empty();
}

static HFONT uiFont() { static HFONT f = nullptr; if (!f) { LOGFONTW l = {}; l.lfHeight = -15; l.lfWeight = FW_NORMAL; wcscpy_s(l.lfFaceName, L"Segoe UI"); l.lfQuality = CLEARTYPE_QUALITY; f = CreateFontIndirectW(&l); } return f; }
static void setFont(HWND h) { SendMessageW(h, WM_SETFONT, (WPARAM)uiFont(), TRUE); }

struct FormState { std::vector<FormField>* f; std::vector<HWND> ctl, lab; std::vector<std::vector<HWND>> parts; bool ok = false, done = false; HWND wnd = nullptr; std::vector<std::vector<HWND>> pages; HWND tabc = nullptr; };
static std::vector<HWND> g_formStack;
HWND formTop(HWND def) { return g_formStack.empty() ? def : g_formStack.back(); }
enum { ID_OK = 1, ID_CANCEL = 2, ID_BASE = 100, ID_TABC = 5000 };

static std::wstring fmtNum(double v) { wchar_t b[64]; if (v == floor(v) && fabs(v) < 1e15) swprintf(b, 64, L"%.0f", v); else swprintf(b, 64, L"%.6g", v); std::wstring s = b; for (auto& c : s) if (c == L'.') c = L','; return s; }
static double parseNum(const wchar_t* t) { std::wstring s = t; for (auto& c : s) if (c == L',') c = L'.'; return wcstod(s.c_str(), nullptr); }

static void formApplyEnabled(FormState* st) {   // grise les champs dont enabled() renvoie false
    auto& F = *st->f; if (st->parts.size() != F.size()) return;
    for (size_t k = 0; k < F.size(); k++) if (F[k].enabled) { BOOL e = F[k].enabled() ? TRUE : FALSE; for (HWND z : st->parts[k]) if (z && (IsWindowEnabled(z) ? TRUE : FALSE) != e) EnableWindow(z, e); }
}
static void formReadAll(FormState* st) {   // controles -> variables
    auto& F = *st->f;
    for (size_t k = 0; k < F.size(); k++) {
        HWND c = st->ctl[k]; if (!c) continue; wchar_t buf[512] = {};
        switch (F[k].type) {
        case FormField::NUM: GetWindowTextW(c, buf, 512); if (F[k].d) { double v = parseNum(buf); if (v < F[k].mn) v = F[k].mn; if (v > F[k].mx) v = F[k].mx; *F[k].d = v; } break;
        case FormField::CHECK: if (F[k].b) *F[k].b = SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED; break;
        case FormField::COMBO: { int s = (int)SendMessageW(c, CB_GETCURSEL, 0, 0); if (s >= 0 && F[k].i) *F[k].i = s; break; }
        case FormField::TEXT: GetWindowTextW(c, buf, 512); if (F[k].sa) { int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr); std::string o(n ? n - 1 : 0, 0); WideCharToMultiByte(CP_UTF8, 0, buf, -1, &o[0], n, nullptr, nullptr); *F[k].sa = o; } break;
        default: break; }
    }
}
static void formWriteAll(FormState* st) {   // variables -> controles
    auto& F = *st->f;
    for (size_t k = 0; k < F.size(); k++) {
        HWND c = st->ctl[k]; if (!c) continue;
        switch (F[k].type) {
        case FormField::NUM: if (F[k].d) SetWindowTextW(c, fmtNum(*F[k].d).c_str()); break;
        case FormField::CHECK: if (F[k].b) SendMessageW(c, BM_SETCHECK, *F[k].b ? BST_CHECKED : BST_UNCHECKED, 0); break;
        case FormField::COMBO:
            if (F[k].itemsFn) { std::vector<std::wstring> nv = F[k].itemsFn(); if (nv != F[k].items) { F[k].items = nv; SendMessageW(c, CB_RESETCONTENT, 0, 0); for (auto& it : nv) { std::wstring ti = trw(it); SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)ti.c_str()); } } }
            if (F[k].i) SendMessageW(c, CB_SETCURSEL, *F[k].i, 0); break;
        case FormField::TEXT: if (F[k].sa) { int n = MultiByteToWideChar(CP_UTF8, 0, F[k].sa->c_str(), -1, nullptr, 0); std::wstring v(n ? n - 1 : 0, 0); if (n) MultiByteToWideChar(CP_UTF8, 0, F[k].sa->c_str(), -1, &v[0], n); SetWindowTextW(c, v.c_str()); } break;
        default: break; }
    }
}
int g_formStartTab = 0;   // essais : onglet affiche a l ouverture (variable COLIBRI_OPENTAB)
static LRESULT CALLBACK FormProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    FormState* st = (FormState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
    case WM_NOTIFY:
        if (st && st->tabc && ((NMHDR*)lp)->idFrom == ID_TABC && ((NMHDR*)lp)->code == TCN_SELCHANGE) {
            int sel = TabCtrl_GetCurSel(st->tabc);
            for (size_t pg = 0; pg < st->pages.size(); pg++) for (HWND x : st->pages[pg]) ShowWindow(x, (int)pg == sel ? SW_SHOW : SW_HIDE);
            return 0;
        }
        break;
    case WM_COMMAND:
        if (!st) break;
        { int idc = (int)LOWORD(wp) - ID_BASE; if (idc >= 0 && idc < (int)st->f->size()) { auto& f = (*st->f)[idc];
            if (f.change && ((f.type == FormField::COMBO && HIWORD(wp) == CBN_SELCHANGE) || (f.type == FormField::CHECK && HIWORD(wp) == BN_CLICKED))) { formReadAll(st); f.change(); formWriteAll(st); formApplyEnabled(st); return 0; } } }
        if (LOWORD(wp) >= ID_BASE && LOWORD(wp) < ID_BASE + (int)st->f->size() && (*st->f)[LOWORD(wp) - ID_BASE].type == FormField::BUTTON) {
            auto& bf = (*st->f)[LOWORD(wp) - ID_BASE]; formReadAll(st); bool closeIt = bf.action ? bf.action() : false; formWriteAll(st); formApplyEnabled(st);
            if (closeIt) { st->ok = true; st->done = true; } return 0;
        }
        if (LOWORD(wp) == ID_OK) {
            auto& F = *st->f;
            for (size_t k = 0; k < F.size(); k++) {
                HWND c = st->ctl[k]; if (!c) continue; wchar_t buf[512] = {};
                switch (F[k].type) {
                case FormField::NUM: GetWindowTextW(c, buf, 512); if (F[k].d) { double v = parseNum(buf); if (v < F[k].mn) v = F[k].mn; if (v > F[k].mx) v = F[k].mx; *F[k].d = v; } break;
                case FormField::CHECK: if (F[k].b) *F[k].b = SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED; break;
                case FormField::COMBO: { int s = (int)SendMessageW(c, CB_GETCURSEL, 0, 0); if (s >= 0 && F[k].i) *F[k].i = s; break; }
                case FormField::TEXT: GetWindowTextW(c, buf, 512); if (F[k].sa) { int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr); std::string o(n ? n - 1 : 0, 0); WideCharToMultiByte(CP_UTF8, 0, buf, -1, &o[0], n, nullptr, nullptr); *F[k].sa = o; } break;
                default: break; }
            }
            st->ok = true; st->done = true; return 0;
        }
        if (LOWORD(wp) == ID_CANCEL) { st->done = true; return 0; }
        break;
    case WM_TIMER:
        if (st && wp == 77) {
            auto& F = *st->f;
            for (size_t k = 0; k < F.size(); k++) { HWND c = st->ctl[k]; if (F[k].type == FormField::CHECK && c && F[k].b) *F[k].b = SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED; }
            formApplyEnabled(st);
            for (size_t k = 0; k < F.size(); k++) {
                if (F[k].type == FormField::LABEL && F[k].live && st->lab[k]) { std::wstring t = trw(F[k].live()); wchar_t o[512] = {}; GetWindowTextW(st->lab[k], o, 512); if (t != o) SetWindowTextW(st->lab[k], t.c_str()); }
                if (F[k].type == FormField::COMBO && F[k].liveSel && st->ctl[k] && !SendMessageW(st->ctl[k], CB_GETDROPPEDSTATE, 0, 0)) { int s = F[k].liveSel(); if (s >= 0 && s != (int)SendMessageW(st->ctl[k], CB_GETCURSEL, 0, 0)) SendMessageW(st->ctl[k], CB_SETCURSEL, s, 0); }
            }
            return 0;
        }
        break;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lp; int idc = (int)di->CtlID - ID_BASE;
        if (st && di->CtlType == ODT_BUTTON && idc >= 0 && idc < (int)st->f->size() && (*st->f)[idc].red) {   // bouton rouge
            bool dis = (di->itemState & ODS_DISABLED) != 0, dn = (di->itemState & ODS_SELECTED) != 0;
            HBRUSH br = CreateSolidBrush(dis ? RGB(190, 150, 150) : dn ? RGB(150, 20, 20) : RGB(205, 35, 35)); FillRect(di->hDC, &di->rcItem, br); DeleteObject(br);
            HBRUSH fb = CreateSolidBrush(RGB(110, 10, 10)); FrameRect(di->hDC, &di->rcItem, fb); DeleteObject(fb);
            std::wstring t = trw((*st->f)[idc].label); SetBkMode(di->hDC, TRANSPARENT); SetTextColor(di->hDC, RGB(255, 255, 255)); HGDIOBJ of = SelectObject(di->hDC, uiFont());
            DrawTextW(di->hDC, t.c_str(), -1, &di->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE); SelectObject(di->hDC, of); return TRUE; }
        break; }
    case WM_CLOSE: if (st) { st->done = true; return 0; } break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

bool g_formAtOn = false; int g_formAtX = 0, g_formAtY = 0;
bool runForm(HWND parent, const std::wstring& title, std::vector<FormField>& F) {
    static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = FormProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLForm"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_STANDARD_CLASSES | ICC_TAB_CLASSES }; InitCommonControlsEx(&ic);
    // disposition en colonnes
    const int rowH = 28, colW = 640, labW = 350, ctlW = 190, top0 = 12, maxH = 640;
    int rowsPerCol = std::max(6, maxH / rowH); int ncol = 1;
    bool tabs = false; for (auto& f : F) if (f.type == FormField::TAB) tabs = true;
    const int top = top0 + (tabs ? 38 : 0);
    // repartition : on remplit colonne par colonne, sans couper une section ; chaque onglet repart de zero
    std::vector<int> colOf(F.size(), 0), rowOf(F.size(), 0), pageOf(F.size(), 0), span(F.size(), 1); int col = 0, row = 0, pg = 0, npg = 0, maxCol = 0; std::vector<std::wstring> pageNames;
    for (size_t k = 0; k < F.size(); k++) {
        if (F[k].type == FormField::TAB) { maxCol = std::max(maxCol, col); col = 0; row = 0; if (npg > 0 || k > 0) pg++; npg = pg + 1; pageNames.resize(npg); pageNames[pg] = F[k].label; pageOf[k] = pg; continue; }
        if (row >= rowsPerCol || (F[k].type == FormField::SECTION && row > rowsPerCol - 4 && row > 0)) { col++; row = 0; } colOf[k] = col; rowOf[k] = row; pageOf[k] = pg; span[k] = (F[k].type == FormField::LABEL && !F[k].live && trw(F[k].label).size() > 66) ? 2 : 1; row += span[k]; }
    maxCol = std::max(maxCol, col); ncol = maxCol + 1; int usedRows = 0; for (size_t k = 0; k < F.size(); k++) if (F[k].type != FormField::TAB) usedRows = std::max(usedRows, rowOf[k] + span[k]);
    int cw = ncol * colW + 16, ch = top + usedRows * rowH + 70;
    RECT pr = { 0, 0, 800, 600 }; if (parent) GetWindowRect(parent, &pr);
    MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(MonitorFromWindow(parent ? parent : GetDesktopWindow(), MONITOR_DEFAULTTONEAREST), &mi); const int mx0 = mi.rcWork.left, my0 = mi.rcWork.top; int sx = mi.rcWork.right, sy = mi.rcWork.bottom;   // ecran de la fenetre principale
    RECT wr = { 0, 0, cw, ch }; AdjustWindowRect(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top; int wx = std::max(mx0, std::min(sx - ww, (int)(pr.left + (pr.right - pr.left - ww) / 2))), wy = std::max(my0, std::min(sy - wh, (int)(pr.top + 40)));
    if (g_formAtOn) { g_formAtOn = false; wx = std::max(mx0, std::min(sx - ww, g_formAtX)); wy = std::max(my0, std::min(sy - wh - 4, g_formAtY)); }
    FormState st; st.f = &F; st.ctl.assign(F.size(), nullptr); st.lab.assign(F.size(), nullptr); st.parts.assign(F.size(), {});
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CLForm", title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, wx, wy, ww, wh, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    st.wnd = h; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&st); g_formStack.push_back(h);
    if (tabs) {
        st.pages.assign(npg, {});
        st.tabc = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TCS_FIXEDWIDTH, 8, 6, cw - 16, 30, h, (HMENU)(INT_PTR)ID_TABC, nullptr, nullptr);
        SendMessageW(st.tabc, WM_SETFONT, (WPARAM)uiFont(), TRUE); SendMessageW(st.tabc, TCM_SETITEMSIZE, 0, MAKELPARAM(std::max(60, (cw - 24) / std::max(1, npg)), 28));
        for (int i = 0; i < npg; i++) { TCITEMW ti = {}; ti.mask = TCIF_TEXT; std::wstring pn = trw(pageNames[i]); ti.pszText = (LPWSTR)pn.c_str(); SendMessageW(st.tabc, TCM_INSERTITEMW, i, (LPARAM)&ti); }
    }
    for (size_t k = 0; k < F.size(); k++) {
        if (F[k].type == FormField::TAB) continue; int x = 8 + colOf[k] * colW, y = top + rowOf[k] * rowH; HWND c = nullptr, l = nullptr, ex = nullptr;
        switch (F[k].type) {
        case FormField::SECTION: l = CreateWindowW(L"STATIC", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, x, y + 4, colW - 16, 22, h, nullptr, nullptr, nullptr); { LOGFONTW lf = {}; lf.lfHeight = -16; lf.lfWeight = FW_BOLD; wcscpy_s(lf.lfFaceName, L"Segoe UI"); SendMessageW(l, WM_SETFONT, (WPARAM)CreateFontIndirectW(&lf), TRUE); } ex = l; l = nullptr; break;
        case FormField::LABEL: l = CreateWindowW(L"STATIC", F[k].live ? F[k].live().c_str() : F[k].label.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, x, y + 4, colW - 16, 22 * span[k] - 2, h, nullptr, nullptr, nullptr); st.lab[k] = l; break;
        case FormField::NUM: case FormField::TEXT: {
            l = CreateWindowW(L"STATIC", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, x, y + 4, labW, 22, h, nullptr, nullptr, nullptr);
            std::wstring v = F[k].type == FormField::NUM ? (F[k].d ? fmtNum(*F[k].d) : L"") : L"";
            if (F[k].type == FormField::TEXT && F[k].sa) { int n = MultiByteToWideChar(CP_UTF8, 0, F[k].sa->c_str(), -1, nullptr, 0); v.assign(n ? n - 1 : 0, 0); MultiByteToWideChar(CP_UTF8, 0, F[k].sa->c_str(), -1, &v[0], n); }
            c = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", v.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x + labW, y + 1, ctlW, 24, h, nullptr, nullptr, nullptr);
            if (!F[k].hint.empty()) { HWND hh = CreateWindowW(L"STATIC", F[k].hint.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, x + labW + ctlW + 6, y + 4, 90, 22, h, nullptr, nullptr, nullptr); setFont(hh); ex = hh; }
            break; }
        case FormField::BUTTON: c = CreateWindowW(L"BUTTON", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | (F[k].red ? BS_OWNERDRAW : BS_PUSHBUTTON), x, y, colW - 16, 25, h, (HMENU)(INT_PTR)(ID_BASE + (int)k), nullptr, nullptr); break;
        case FormField::CHECK: c = CreateWindowW(L"BUTTON", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, x, y + 2, colW - 16, 24, h, (HMENU)(INT_PTR)(ID_BASE + (int)k), nullptr, nullptr); SendMessageW(c, BM_SETCHECK, (F[k].b && *F[k].b) ? BST_CHECKED : BST_UNCHECKED, 0); break;
        case FormField::COMBO: {
            l = CreateWindowW(L"STATIC", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, x, y + 4, labW, 22, h, nullptr, nullptr, nullptr);
            c = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, x + labW, y, ctlW + 80, 300, h, (HMENU)(INT_PTR)(ID_BASE + (int)k), nullptr, nullptr);
            for (auto& it : F[k].items) { std::wstring ti = trw(it); SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)ti.c_str()); }
            SendMessageW(c, CB_SETCURSEL, F[k].i ? *F[k].i : 0, 0); break; }
        }
        if (l) setFont(l); if (c) setFont(c); st.ctl[k] = c; st.parts[k] = { l, c, ex };
        if (tabs) { int pgk = pageOf[k]; for (HWND z : { l, c, ex }) if (z) { st.pages[pgk].push_back(z); if (pgk != 0) ShowWindow(z, SW_HIDE); } }
    }
    if (tabs && g_formStartTab > 0 && g_formStartTab < npg) { TabCtrl_SetCurSel(st.tabc, g_formStartTab); for (size_t pg = 0; pg < st.pages.size(); pg++) for (HWND x : st.pages[pg]) ShowWindow(x, (int)pg == g_formStartTab ? SW_SHOW : SW_HIDE); }   // essais : onglet de depart
    g_formStartTab = 0;
    int by = top + usedRows * rowH + 12;
    HWND bo = CreateWindowW(L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, cw - 200, by, 90, 30, h, (HMENU)ID_OK, nullptr, nullptr); setFont(bo);
    HWND bc = CreateWindowW(L"BUTTON", L"Annuler", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, cw - 100, by, 90, 30, h, (HMENU)ID_CANCEL, nullptr, nullptr); setFont(bc);
    if (parent) EnableWindow(parent, FALSE);
    formApplyEnabled(&st); ShowWindow(h, SW_SHOW); UpdateWindow(h); SetTimer(h, 77, 300, nullptr);
    MSG msg;
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if (parent) EnableWindow(parent, TRUE);
    g_formStack.pop_back(); KillTimer(h, 77); DestroyWindow(h); if (parent) SetForegroundWindow(parent);
    return st.ok;
}

// ---------------- memoires ----------------
struct MemState { std::vector<MemItem>* m; std::function<MemItem()> cur; std::function<void(const MemItem&)> recall; std::function<std::wstring(const MemItem&)> desc; HWND list = nullptr, name = nullptr; bool done = false; };
enum { M_LIST = 200, M_RECALL, M_ADD, M_DEL, M_CLOSE, M_NAME };
static void fillList(MemState* s) {
    SendMessageW(s->list, LB_RESETCONTENT, 0, 0);
    for (auto& it : *s->m) { std::wstring d = s->desc(it); SendMessageW(s->list, LB_ADDSTRING, 0, (LPARAM)d.c_str()); }
}
static LRESULT CALLBACK MemProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    MemState* s = (MemState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_COMMAND && s) {
        int id = LOWORD(wp), code = HIWORD(wp);
        int sel = (int)SendMessageW(s->list, LB_GETCURSEL, 0, 0);
        if ((id == M_RECALL) || (id == M_LIST && code == LBN_DBLCLK)) { if (sel >= 0 && sel < (int)s->m->size()) s->recall((*s->m)[sel]); return 0; }
        if (id == M_ADD) { MemItem it = s->cur(); wchar_t b[128] = {}; GetWindowTextW(s->name, b, 128); it.name = b; s->m->push_back(it); fillList(s); return 0; }
        if (id == M_DEL) { if (sel >= 0 && sel < (int)s->m->size()) { s->m->erase(s->m->begin() + sel); fillList(s); } return 0; }
        if (id == M_CLOSE) { s->done = true; return 0; }
    }
    if (m == WM_CLOSE && s) { s->done = true; return 0; }
    return DefWindowProcW(h, m, wp, lp);
}
void runMemDialog(HWND parent, std::vector<MemItem>& mems, const std::function<MemItem()>& current, const std::function<void(const MemItem&)>& recall, const std::function<std::wstring(const MemItem&)>& describe) {
    static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = MemProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLMem"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    MemState st; st.m = &mems; st.cur = current; st.recall = recall; st.desc = describe;
    RECT pr = { 0, 0, 800, 600 }; if (parent) GetWindowRect(parent, &pr);
    RECT wr = { 0, 0, 520, 470 }; AdjustWindowRect(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CLMem", L"Mémoires de fréquences", WS_POPUP | WS_CAPTION | WS_SYSMENU, pr.left + 60, pr.top + 60, wr.right - wr.left, wr.bottom - wr.top, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&st);
    st.list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | WS_TABSTOP, 8, 8, 504, 340, h, (HMENU)M_LIST, nullptr, nullptr); setFont(st.list);
    HWND l = CreateWindowW(L"STATIC", L"Nom de la nouvelle mémoire :", WS_CHILD | WS_VISIBLE, 8, 358, 200, 22, h, nullptr, nullptr, nullptr); setFont(l);
    st.name = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 212, 355, 300, 24, h, (HMENU)M_NAME, nullptr, nullptr); setFont(st.name);
    auto btn = [&](const wchar_t* t, int id, int x) { HWND b = CreateWindowW(L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP, x, 395, 118, 32, h, (HMENU)(INT_PTR)id, nullptr, nullptr); setFont(b); };
    btn(L"Rappeler", M_RECALL, 8); btn(L"Ajouter l'actuelle", M_ADD, 132); btn(L"Supprimer", M_DEL, 256); btn(L"Fermer", M_CLOSE, 394);
    fillList(&st);
    if (parent) EnableWindow(parent, FALSE);
    ShowWindow(h, SW_SHOW);
    MSG msg; while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if (parent) EnableWindow(parent, TRUE);
    DestroyWindow(h); if (parent) SetForegroundWindow(parent);
}

// ---------------- egaliseur a curseurs ----------------
struct EqState { bool on = true; double g[10] = {}; HWND sl[10] = {}, val[10] = {}, chk = nullptr; std::function<void(bool, const double*)> live; bool ok = false, done = false; };
enum { EQ_OK = 1, EQ_CANCEL = 2, EQ_ZERO = 300, EQ_ON = 301 };
static void eqShow(EqState* s, int k) { wchar_t b[32]; swprintf(b, 32, L"%+.0f dB", s->g[k]); SetWindowTextW(s->val[k], b); }
static LRESULT CALLBACK EqProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    EqState* s = (EqState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (s && m == WM_VSCROLL) {
        for (int k = 0; k < 10; k++) if ((HWND)lp == s->sl[k]) { s->g[k] = -(double)SendMessageW(s->sl[k], TBM_GETPOS, 0, 0); eqShow(s, k); if (s->live) s->live(s->on, s->g); }
        return 0;
    }
    if (s && m == WM_COMMAND) {
        int id = LOWORD(wp);
        if (id == EQ_ON) { s->on = SendMessageW(s->chk, BM_GETCHECK, 0, 0) == BST_CHECKED; if (s->live) s->live(s->on, s->g); return 0; }
        if (id == EQ_ZERO) { for (int k = 0; k < 10; k++) { s->g[k] = 0; SendMessageW(s->sl[k], TBM_SETPOS, TRUE, 0); eqShow(s, k); } if (s->live) s->live(s->on, s->g); return 0; }
        if (id == EQ_OK) { s->ok = true; s->done = true; return 0; }
        if (id == EQ_CANCEL) { s->done = true; return 0; }
    }
    if (m == WM_CLOSE && s) { s->done = true; return 0; }
    return DefWindowProcW(h, m, wp, lp);
}
bool runEqDialog(HWND parent, bool& on, double gains[10], const wchar_t* const names[10], const std::function<void(bool, const double*)>& live) {
    static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = EqProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLEq"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_BAR_CLASSES }; InitCommonControlsEx(&ic);
    EqState st; st.on = on; for (int k = 0; k < 10; k++) st.g[k] = gains[k]; st.live = live;
    const int colW = 62, sliderH = 220, cw = 10 * colW + 40, ch = 20 + 24 + sliderH + 24 + 20 + 50;
    RECT pr = { 0, 0, 800, 600 }; if (parent) GetWindowRect(parent, &pr);
    RECT wr = { 0, 0, cw, ch }; AdjustWindowRect(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top; RECT MW = monWork(parent); int sx = MW.right, sy = MW.bottom;
    int wx = std::max((int)MW.left, std::min(sx - ww, (int)(pr.left + (pr.right - pr.left - ww) / 2))), wy = std::max((int)MW.top, std::min(sy - wh, (int)(pr.top + (pr.bottom - pr.top - wh) / 2)));
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CLEq", L"Égaliseur audio de réception", WS_POPUP | WS_CAPTION | WS_SYSMENU, wx, wy, ww, wh, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&st);
    st.chk = CreateWindowW(L"BUTTON", L"Égaliseur actif", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 16, 12, 200, 24, h, (HMENU)EQ_ON, nullptr, nullptr); setFont(st.chk);
    SendMessageW(st.chk, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    HWND z = CreateWindowW(L"BUTTON", L"Tout à 0 dB", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, cw - 140, 10, 124, 26, h, (HMENU)EQ_ZERO, nullptr, nullptr); setFont(z);
    for (int k = 0; k < 10; k++) {
        int x = 20 + k * colW;
        st.val[k] = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_CENTER, x, 44, colW, 20, h, nullptr, nullptr, nullptr); setFont(st.val[k]);
        st.sl[k] = CreateWindowW(TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TBS_VERT | TBS_AUTOTICKS | TBS_BOTH, x + 8, 66, colW - 16, sliderH, h, nullptr, nullptr, nullptr);
        SendMessageW(st.sl[k], TBM_SETRANGE, TRUE, MAKELONG(-20, 20)); SendMessageW(st.sl[k], TBM_SETTICFREQ, 10, 0); SendMessageW(st.sl[k], TBM_SETPAGESIZE, 0, 1);
        SendMessageW(st.sl[k], TBM_SETPOS, TRUE, (LPARAM)-(int)llround(st.g[k]));
        HWND nl = CreateWindowW(L"STATIC", names[k], WS_CHILD | WS_VISIBLE | SS_CENTER, x, 66 + sliderH + 2, colW, 20, h, nullptr, nullptr, nullptr); setFont(nl);
        eqShow(&st, k);
    }
    int by = ch - 40;
    HWND bo = CreateWindowW(L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, cw - 200, by, 90, 30, h, (HMENU)EQ_OK, nullptr, nullptr); setFont(bo);
    HWND bc = CreateWindowW(L"BUTTON", L"Annuler", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, cw - 100, by, 90, 30, h, (HMENU)EQ_CANCEL, nullptr, nullptr); setFont(bc);
    if (parent) EnableWindow(parent, FALSE);
    ShowWindow(h, SW_SHOW); UpdateWindow(h);
    MSG msg;
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if (parent) EnableWindow(parent, TRUE);
    DestroyWindow(h); if (parent) SetForegroundWindow(parent);
    if (st.ok) { on = st.on; for (int k = 0; k < 10; k++) gains[k] = st.g[k]; }
    return st.ok;
}

#include "fmgr.inc"

#include "fkeypad.inc"
