#include <map>
#define NOMINMAX
#include "forms.h"
#include <commctrl.h>
#include <stdlib.h>
#include <stdio.h>
#include <algorithm>
#include <math.h>
#include <unordered_map>
#include <mutex>

// ---- traduction (langue de l'interface)
static std::unordered_map<std::wstring, std::wstring> g_trmap;
static std::vector<std::pair<std::wstring, std::wstring>> g_trholes;   // 1.68 : cles a trous « %s » (messages composes), la plus precise d abord
static SRWLOCK g_trLock = SRWLOCK_INIT;   // 1.68 : les fils du poste et du mode distant traduisent aussi, pendant un changement de langue par exemple
// 1.68 : controle des traductions (essai COLIBRI_TRAUDIT=fichier) : chaque texte affiche est note une seule fois, « = » traduit, « ? » sans traduction (en francais : tous)
static void trAudit(const std::wstring& s, bool found) {
    static std::mutex mx; static std::unordered_map<std::wstring, bool> seen; std::lock_guard<std::mutex> lk(mx); if (!seen.emplace(s, found).second) return;
    wchar_t p[MAX_PATH] = {}; GetEnvironmentVariableW(L"COLIBRI_TRAUDIT", p, MAX_PATH); std::wstring l = found ? L"=\t" : L"?\t"; for (wchar_t c : s) { if (c == L'\n') l += L"\\n"; else if (c == L'\r') l += L"\\r"; else if (c == L'\t') l += L"\\t"; else l += c; } l += L"\r\n";
    int n = WideCharToMultiByte(CP_UTF8, 0, l.c_str(), (int)l.size(), nullptr, 0, nullptr, nullptr); std::string u(n > 0 ? n : 0, 0); if (n > 0) WideCharToMultiByte(CP_UTF8, 0, l.c_str(), (int)l.size(), &u[0], n, nullptr, nullptr);
    FILE* f = _wfopen(p, L"ab"); if (f) { fwrite(u.data(), 1, u.size(), f); fclose(f); }
}
std::wstring trw(const std::wstring& s) {
    static const bool aud = GetEnvironmentVariableW(L"COLIBRI_TRAUDIT", nullptr, 0) > 0; if (s.empty()) return s;
    std::wstring v; AcquireSRWLockShared(&g_trLock); auto it = g_trmap.find(s); const bool ok = it != g_trmap.end(); if (ok) v = it->second; ReleaseSRWLockShared(&g_trLock);
    if (aud) trAudit(s, ok); return ok ? v : s;
}
static bool trHoles(const std::wstring& k, const std::wstring& s, std::vector<std::wstring>& h) {   // s correspond-il a la cle k ? h = texte trouve dans chaque trou
    h.clear(); size_t p = 0, q = 0;
    for (bool first = true;; first = false) {
        const size_t e = k.find(L"%s", p); const std::wstring lit = k.substr(p, e == std::wstring::npos ? e : e - p); size_t at = std::wstring::npos;
        if (first) { if (s.compare(0, lit.size(), lit) == 0) at = 0; }
        else if (e == std::wstring::npos) { if (s.size() >= q + lit.size() && s.compare(s.size() - lit.size(), lit.size(), lit) == 0) at = s.size() - lit.size(); }
        else if (!lit.empty()) at = s.find(lit, q);
        if (at == std::wstring::npos) return false; if (!first) h.push_back(s.substr(q, at - q));
        q = at + lit.size(); if (e == std::wstring::npos) return q == s.size(); p = e + 2;
    }
}
std::wstring trMsg(const std::wstring& s, int depth) {   // 1.68 : message compose (erreur du recepteur, du poste, du mode distant) : cle exacte, sinon cle a trous ; le contenu de chaque trou est traduit a son tour
    std::wstring v; std::vector<std::wstring> h; bool hit = false;
    AcquireSRWLockShared(&g_trLock); if (depth < 4 && g_trmap.find(s) == g_trmap.end()) for (auto& k : g_trholes) if (trHoles(k.first, s, h)) { v = k.second; hit = true; break; } ReleaseSRWLockShared(&g_trLock);
    if (!hit) return trw(s);
    std::wstring o; size_t p = 0, n = 0; for (;;) { const size_t e = v.find(L"%s", p); if (e == std::wstring::npos || n >= h.size()) { o += v.substr(p); break; } o += v.substr(p, e - p) + trMsg(h[n++], depth + 1); p = e + 2; } return o;
}
static std::wstring trUnesc(const std::wstring& t) {
    std::wstring o; for (size_t i = 0; i < t.size(); i++) { if (t[i] == L'\\' && i + 1 < t.size()) { wchar_t n = t[i + 1]; if (n == L'n') { o += L'\n'; i++; continue; } if (n == L'r') { o += L'\r'; i++; continue; } if (n == L't') { o += L'\t'; i++; continue; } if (n == L'\\') { o += L'\\'; i++; continue; } } o += t[i]; } return o;
}
bool langLoad(const std::wstring& dir, const std::wstring& code) {   // 1.68 : « fr » aussi : lang\fr.txt met en francais les mots repris de HDSDR (Waterfall, SDR-Device...) ; sans ce fichier, textes du code
    std::unordered_map<std::wstring, std::wstring> map; std::vector<std::pair<std::wstring, std::wstring>> holes;
    { AcquireSRWLockExclusive(&g_trLock); g_trmap.clear(); g_trholes.clear(); ReleaseSRWLockExclusive(&g_trLock); } if (code.empty()) return true;
    FILE* f = _wfopen((dir + L"\\" + code + L".txt").c_str(), L"rb"); if (!f) return false;
    std::string b; char buf[8192]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.append(buf, n); fclose(f);
    size_t st = (b.size() >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) ? 3 : 0;
    int k = MultiByteToWideChar(CP_UTF8, 0, b.data() + st, (int)(b.size() - st), nullptr, 0); std::wstring w(k > 0 ? k : 0, 0); if (k > 0) MultiByteToWideChar(CP_UTF8, 0, b.data() + st, (int)(b.size() - st), &w[0], k);
    size_t p = 0; while (p < w.size()) {
        size_t e = w.find(L'\n', p); if (e == std::wstring::npos) e = w.size(); std::wstring ln = w.substr(p, e - p); p = e + 1; if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
        size_t t = ln.find(L'\t'); if (t == std::wstring::npos || t == 0) continue; std::wstring key = trUnesc(ln.substr(0, t)), val = trUnesc(ln.substr(t + 1)); if (!val.empty()) map[key] = val; }
    for (auto& kv : map) { size_t n = 0, pc = 0; for (size_t i = 0; i < kv.first.size(); i++) if (kv.first[i] == L'%') { pc++; if (i + 1 < kv.first.size() && kv.first[i + 1] == L's') n++; } if (n && n == pc && kv.first.size() - 2 * n >= 8) holes.push_back(kv); }
    std::sort(holes.begin(), holes.end(), [](const std::pair<std::wstring, std::wstring>& a, const std::pair<std::wstring, std::wstring>& b) { auto j = [](const std::wstring& k) { return k.size() > 4 && k.compare(0, 2, L"%s") == 0 && k.compare(k.size() - 2, 2, L"%s") == 0; }; const bool ja = j(a.first), jb = j(b.first); if (ja != jb) return ja;   /* « %s ; 2e essai : %s » d abord : deux messages a la suite */ return a.first.size() != b.first.size() ? a.first.size() > b.first.size() : a.first < b.first; });
    const bool ok = !map.empty(); AcquireSRWLockExclusive(&g_trLock); g_trmap.swap(map); g_trholes.swap(holes); ReleaseSRWLockExclusive(&g_trLock); return ok;
}

static HFONT uiFontH(int px) { static HFONT f[16] = {}; if (!f[px]) { LOGFONTW l = {}; l.lfHeight = -px; l.lfWeight = FW_NORMAL; wcscpy_s(l.lfFaceName, L"Segoe UI"); l.lfQuality = CLEARTYPE_QUALITY; f[px] = CreateFontIndirectW(&l); } return f[px]; }
static HFONT uiFont() { return uiFontH(15); }
struct TextFit { int need = 0, have = 0, larg = 0, w = 0; bool coupe = false; };
static TextFit textFit(HWND y, HFONT f, bool dessines = false) {   // 1.68 : le texte d'un bouton ou d'un libelle tient-il dans son cadre avec cette police ? (dessines : boutons dessines par le programme aussi)
    TextFit r; wchar_t cls[16] = {}, tx[2048] = {}; GetClassNameW(y, cls, 16); GetWindowTextW(y, tx, 2048); if (!tx[0]) return r;
    const bool btn = !_wcsicmp(cls, L"Button"), sta = !_wcsicmp(cls, L"Static"); const LONG ty = GetWindowLongW(y, GWL_STYLE); const bool od = btn && (ty & BS_TYPEMASK) == BS_OWNERDRAW; if ((!btn && !sta) || (od && !dessines)) return r;
    RECT cr; GetClientRect(y, &cr); r.w = cr.right - (btn ? ((ty & BS_TYPEMASK) == BS_AUTOCHECKBOX ? 22 : 12) : 0); r.have = cr.bottom - (btn ? 4 : 0); const bool une = btn && !od && !(ty & BS_MULTILINE);
    HDC dc = GetDC(nullptr); HGDIOBJ o = SelectObject(dc, f); RECT t = { 0, 0, r.w, 0 }; DrawTextW(dc, tx, -1, &t, (une ? DT_SINGLELINE : DT_WORDBREAK) | DT_CALCRECT | DT_LEFT); SelectObject(dc, o); ReleaseDC(nullptr, dc);
    r.need = t.bottom; r.larg = t.right; r.coupe = r.need > r.have || r.larg > r.w + (btn ? (une ? 2 : 6) : 0); return r;
}
static int textNeedH(const std::wstring& txt, int w) {   // hauteur d'un texte a la largeur w (retour a la ligne), meme police que les champs
    HDC dc = GetDC(nullptr); HGDIOBJ o = SelectObject(dc, uiFont()); RECT r = { 0, 0, w, 0 }; DrawTextW(dc, txt.c_str(), -1, &r, DT_WORDBREAK | DT_CALCRECT | DT_LEFT); SelectObject(dc, o); ReleaseDC(nullptr, dc); return r.bottom;
}
static int rowsFor(const std::wstring& txt, int w, int rowH) { int hh = textNeedH(trw(txt), w); return std::max(1, (hh + 8 + rowH - 1) / rowH); }
static bool comboStacked(const FormField& f) {   // un des textes de la liste est plus large que la liste a cote du libelle (270 px) : elle passe sur sa propre ligne
    HDC dc = GetDC(nullptr); HGDIOBJ o = SelectObject(dc, uiFont()); bool big = false;
    for (auto& it : f.items) { std::wstring t = trw(it); RECT r = { 0, 0, 0, 0 }; DrawTextW(dc, t.c_str(), -1, &r, DT_SINGLELINE | DT_CALCRECT | DT_NOPREFIX); if (r.right > 236) { big = true; break; } }
    SelectObject(dc, o); ReleaseDC(nullptr, dc); return big;
}
static int fieldRows(const FormField& f, int colW, int labW, int rowH) {   // lignes occupees par un champ : explications, cases, boutons et libelles longs passent a la ligne au lieu d'etre coupes
    switch (f.type) {
    case FormField::LABEL: return rowsFor(f.live ? f.live() : f.label, colW - 24, rowH);
    case FormField::CHECK: return rowsFor(f.label, colW - 16 - 26, rowH);
    case FormField::BUTTON: return (f.red || f.green || f.fit) ? 1 : rowsFor(f.label, colW - 16 - 20, rowH);
    case FormField::COMBO: return comboStacked(f) ? rowsFor(f.label, colW - 22, rowH) + 1 : rowsFor(f.label, labW - 6, rowH);   // liste sous le libelle : le libelle prend toute la largeur et autant de lignes qu il faut   // liste au texte long : le libelle au-dessus, la liste sur toute la largeur
    case FormField::NUM: case FormField::TEXT: return rowsFor(f.label, labW - 6, rowH);
    default: return 1; }
}
static void setFont(HWND h) { int px = 15; while (px > 11 && textFit(h, uiFontH(px)).coupe) px--; SendMessageW(h, WM_SETFONT, (WPARAM)uiFontH(px), TRUE); }   // 1.68 : un texte qui ne tient pas (mot long d'une langue) prend une taille plus petite au lieu d'etre coupe

struct FormState { std::vector<FormField>* f; std::vector<HWND> ctl, lab; std::vector<std::vector<HWND>> parts; bool ok = false, done = false; std::function<void(HWND)> help; std::vector<FormExtra> extra; std::vector<int> excol; std::function<bool()> tick; HWND wnd = nullptr; std::vector<std::vector<HWND>> pages; HWND tabc = nullptr; };
static std::vector<HWND> g_formStack;
HWND formTop(HWND def) { return g_formStack.empty() ? def : g_formStack.back(); }
bool formAnyOpen() { return !g_formStack.empty(); }
void formCancelAll() { for (HWND w : g_formStack) if (IsWindow(w)) PostMessageW(w, WM_CLOSE, 0, 0); }
// 1.54 : fenetres non bloquantes. Ouverte depuis la fenetre principale : elle reste utilisable. Ouverte depuis une autre fenetre de reglages (ou pendant qu une est ouverte) : celle-ci est bloquee jusqu a la fermeture (boucles imbriquees)
static std::map<HWND, std::wstring> g_formTitle;   // titre de chaque fenetre ouverte : la meme fenetre ne s ouvre pas deux fois
static bool formOwnerFor(HWND& parent) { for (HWND w : g_formStack) if (w == parent) return true; if (!g_formStack.empty()) { parent = g_formStack.back(); return true; } return false; }
enum { ID_OK = 1, ID_CANCEL = 2, ID_HELP = 3, ID_EXTRA = 10, ID_BASE = 100, ID_SIDE = 3000, ID_TABC = 5000 };
// 1.67 : texte long (aide) dans une fenetre a ascenseur, redimensionnable et non bloquante. L ancien message Windows depassait l ecran : fin du texte et bouton OK invisibles
static std::map<std::wstring, HWND> g_helpWnds; static WNDPROC g_helpEditOld = nullptr; enum { ID_HTEXT = 10 };
static LRESULT CALLBACK HelpEditProc(HWND h, UINT m, WPARAM w, LPARAM l) {   // Echap ou Entree : fermer
    if (m == WM_KEYDOWN && (w == VK_ESCAPE || w == VK_RETURN)) { PostMessageW(GetParent(h), WM_CLOSE, 0, 0); return 0; }
    return CallWindowProcW(g_helpEditOld, h, m, w, l);
}
static LRESULT CALLBACK HelpProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: { RECT r; GetClientRect(h, &r); MoveWindow(GetDlgItem(h, ID_HTEXT), 10, 10, r.right - 20, r.bottom - 60, TRUE); MoveWindow(GetDlgItem(h, ID_OK), r.right - 110, r.bottom - 40, 100, 30, TRUE); return 0; }
    case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = { 420, 300 }; return 0;
    case WM_CTLCOLORSTATIC: SetBkColor((HDC)w, GetSysColor(COLOR_WINDOW)); SetTextColor((HDC)w, GetSysColor(COLOR_WINDOWTEXT)); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);   // texte en lecture seule : fond blanc
    case WM_SETFOCUS: SetFocus(GetDlgItem(h, ID_HTEXT)); return 0;   // molette et fleches sans cliquer
    case WM_COMMAND: if (LOWORD(w) == ID_OK) { DestroyWindow(h); return 0; } break;
    case WM_DESTROY: for (auto it = g_helpWnds.begin(); it != g_helpWnds.end(); ++it) if (it->second == h) { g_helpWnds.erase(it); break; } return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void helpWindow(HWND parent, const wchar_t* text, const wchar_t* title) {
    auto old = g_helpWnds.find(title); if (old != g_helpWnds.end()) { SetForegroundWindow(old->second); return; }   // deja ouverte : elle revient devant
    HINSTANCE hi = GetModuleHandleW(nullptr); static bool reg = false;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = HelpProc; wc.hInstance = hi; wc.lpszClassName = L"CLHelp"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); RegisterClassW(&wc); reg = true; }
    std::wstring t; for (const wchar_t* c = text; *c; c++) { if (*c != L'\n') { t += *c; continue; } t += L"\r\n"; if (c[1] == 0x2022 && c > text && c[-1] != L'\n') t += L"\r\n"; }   // une ligne vide entre les sujets
    MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(MonitorFromWindow(parent, MONITOR_DEFAULTTONEAREST), &mi); const RECT& wa = mi.rcWork;
    const int W = std::min<int>(980, wa.right - wa.left - 40), H = std::min<int>(780, wa.bottom - wa.top - 40);
    HWND h = CreateWindowExW(0, L"CLHelp", title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, (wa.left + wa.right - W) / 2, (wa.top + wa.bottom - H) / 2, W, H, parent, nullptr, hi, nullptr); if (!h) return;
    HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", nullptr, WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY, 0, 0, 10, 10, h, (HMENU)(INT_PTR)ID_HTEXT, hi, nullptr);
    HWND b = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)ID_OK, hi, nullptr);
    SendMessageW(e, WM_SETFONT, (WPARAM)uiFont(), TRUE); SendMessageW(b, WM_SETFONT, (WPARAM)uiFont(), TRUE); SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(10, 10));
    g_helpEditOld = (WNDPROC)SetWindowLongPtrW(e, GWLP_WNDPROC, (LONG_PTR)HelpEditProc); SetWindowTextW(e, t.c_str());
    g_helpWnds[title] = h; RECT r; GetClientRect(h, &r); SendMessageW(h, WM_SIZE, 0, MAKELPARAM(r.right, r.bottom)); ShowWindow(h, SW_SHOW); SetForegroundWindow(h); SetFocus(e);
}
static void auditText(FILE* lf, const std::wstring& where, HWND y) {   // 1.68 : tous les textes montres (listes et colonnes comprises) : en les comparant d une langue a l autre, on voit ceux qui ne changent pas
    if (!lf || !y) return; auto put = [&](const wchar_t* t) { std::wstring o; for (; *t; t++) { if (*t == L'\n') o += L"\\n"; else if (*t != L'\r') o += *t; } if (!o.empty()) fwprintf(lf, L"TEXTE: [%s] %s\r\n", where.c_str(), o.c_str()); };
    wchar_t cls[24] = {}; GetClassNameW(y, cls, 24); static wchar_t b[2048];
    if (!_wcsicmp(cls, L"ComboBox")) { int n = (int)SendMessageW(y, CB_GETCOUNT, 0, 0); for (int i = 0; i < n && i < 60; i++) if (SendMessageW(y, CB_GETLBTEXTLEN, i, 0) < 2047) { b[0] = 0; SendMessageW(y, CB_GETLBTEXT, i, (LPARAM)b); put(b); } return; }
    if (!_wcsicmp(cls, WC_LISTVIEWW)) { for (int i = 0; i < 12; i++) { LVCOLUMNW c = {}; c.mask = LVCF_TEXT; c.pszText = b; c.cchTextMax = 2047; b[0] = 0; if (!SendMessageW(y, LVM_GETCOLUMNW, i, (LPARAM)&c)) break; put(b); } return; }
    if (!_wcsicmp(cls, WC_TABCONTROLW)) { int n = TabCtrl_GetItemCount(y); for (int i = 0; i < n; i++) { TCITEMW t = {}; t.mask = TCIF_TEXT; t.pszText = b; t.cchTextMax = 2047; b[0] = 0; SendMessageW(y, TCM_GETITEMW, i, (LPARAM)&t); put(b); } return; }
    b[0] = 0; GetWindowTextW(y, b, 2048); put(b);
}
static BOOL CALLBACK auditTextProc(HWND y, LPARAM lp) { auto* a = (std::pair<FILE*, std::wstring>*)lp; auditText(a->first, a->second, y); return TRUE; }
static void auditTexts(FILE* lf, const std::wstring& where, HWND h) { if (!lf) return; auditText(lf, where, h); std::pair<FILE*, std::wstring> a(lf, where); EnumChildWindows(h, auditTextProc, (LPARAM)&a); }
std::wstring g_formAuditDir;   // essai : si defini (COLIBRI_FORMAUDIT), chaque fenetre de reglages est photographiee (une image par onglet), controlee (texte coupe ?) puis fermee
static void auditShot(HWND h, const std::wstring& file) {
    RECT r; GetWindowRect(h, &r); int w = r.right - r.left, hh = r.bottom - r.top; HDC sd = GetDC(nullptr); HDC md = CreateCompatibleDC(sd);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -hh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; void* bits = nullptr;
    HBITMAP bm = CreateDIBSection(sd, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ old = SelectObject(md, bm); RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN); PrintWindow(h, md, 2);
    BITMAPFILEHEADER bf = {}; bf.bfType = 0x4D42; bf.bfOffBits = sizeof bf + sizeof bi.bmiHeader; bf.bfSize = bf.bfOffBits + w * hh * 4; bi.bmiHeader.biHeight = -hh;
    FILE* f = _wfopen(file.c_str(), L"wb"); if (f) { fwrite(&bf, sizeof bf, 1, f); fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, f); fwrite(bits, 4, (size_t)w * hh, f); fclose(f); }
    SelectObject(md, old); DeleteObject(bm); DeleteDC(md); ReleaseDC(nullptr, sd);
}
static void auditForm(FormState& st, const std::wstring& title, bool tabs, int npg) {
    static int n = 0; n++; std::wstring log = g_formAuditDir + L"\\audit.txt"; FILE* lf = _wfopen(log.c_str(), L"ab, ccs=UTF-8");
    for (int p = 0; p < (tabs ? npg : 1); p++) {
        if (tabs) { TabCtrl_SetCurSel(st.tabc, p); for (size_t q = 0; q < st.pages.size(); q++) for (HWND x : st.pages[q]) ShowWindow(x, (int)q == p ? SW_SHOW : SW_HIDE); }
        for (size_t k = 0; k < st.parts.size(); k++) { if (tabs && (int)p != -1) { bool inPage = false; for (HWND z : st.pages[p]) for (HWND y : st.parts[k]) if (y && y == z) inPage = true; if (!inPage) continue; }
            for (HWND y : st.parts[k]) { if (!y) continue; const TextFit t = textFit(y, (HFONT)SendMessageW(y, WM_GETFONT, 0, 0), true); if (!t.coupe || !lf) continue; wchar_t tx[1024] = {}; GetWindowTextW(y, tx, 1024);
                fwprintf(lf, L"COUPE: [%s] onglet %d : hauteur %d px pour %d px, largeur %d px pour %d px : %.70s\r\n", title.c_str(), p, t.need, t.have, t.larg, t.w, tx); } }
        wchar_t nm[MAX_PATH]; swprintf(nm, MAX_PATH, L"%s\\form%02d_tab%d.bmp", g_formAuditDir.c_str(), n, p); auditShot(st.wnd, nm);
        if (lf) fwprintf(lf, L"IMAGE: %s = %s (onglet %d)\r\n", nm, title.c_str(), p);
    }
    auditTexts(lf, title, st.wnd);
    if (lf) fclose(lf);
}
static BOOL CALLBACK auditChildProc(HWND y, LPARAM lp) {   // controle d'un enfant : texte plus haut que son cadre = coupe
    FILE* lf = (FILE*)lp; const TextFit t = textFit(y, (HFONT)SendMessageW(y, WM_GETFONT, 0, 0)); if (!t.coupe || !lf) return TRUE;
    wchar_t tx[1024] = {}, pt[128] = {}; GetWindowTextW(y, tx, 1024); GetWindowTextW(GetParent(y), pt, 128); fwprintf(lf, L"COUPE: [%s] hauteur %d px pour %d px, largeur %d px pour %d px : %.70s\r\n", pt, t.need, t.have, t.larg, t.w, tx);
    return TRUE;
}
void auditWindow(HWND h, const std::wstring& title) {   // fenetres annexes (egaliseur, memoires, bandes, clavier, couleurs) : controle + photo
    static int n = 50; n++; std::wstring log = g_formAuditDir + L"\\audit.txt"; FILE* lf = _wfopen(log.c_str(), L"ab, ccs=UTF-8");
    EnumChildWindows(h, auditChildProc, (LPARAM)lf); auditTexts(lf, title, h);
    wchar_t nm[MAX_PATH]; swprintf(nm, MAX_PATH, L"%s\\form%02d_%s.bmp", g_formAuditDir.c_str(), n, title.c_str()); auditShot(h, nm);
    if (lf) { fwprintf(lf, L"IMAGE: %s = %s\r\n", nm, title.c_str()); fclose(lf); }
}

static std::wstring fmtNum(double v) { wchar_t b[64]; if (v == floor(v) && fabs(v) < 1e15) swprintf(b, 64, L"%.0f", v); else swprintf(b, 64, L"%.10g", v); std::wstring s = b; for (auto& c : s) if (c == L'.') c = L','; return s; }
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
            if (bf.fit) { bf.flashUntil = GetTickCount() + 1200; if (!bf.flashUntil) bf.flashUntil = 1; InvalidateRect((HWND)lp, nullptr, TRUE); }   // vert : commande prise en compte
            if (closeIt) { st->ok = true; st->done = true; } return 0;
        }
        if (LOWORD(wp) >= ID_SIDE && LOWORD(wp) < ID_SIDE + (int)st->f->size()) {   // petit bouton carre (loupe) a droite d'une case
            auto& sf = (*st->f)[LOWORD(wp) - ID_SIDE]; formReadAll(st); if (sf.side && sf.side()) formWriteAll(st); formApplyEnabled(st); return 0; }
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
        if (LOWORD(wp) >= ID_EXTRA && LOWORD(wp) < ID_EXTRA + (int)st->extra.size()) { formReadAll(st); st->extra[LOWORD(wp) - ID_EXTRA].action(); formWriteAll(st); formApplyEnabled(st); return 0; }
        if (LOWORD(wp) == ID_HELP) { if (st->help) st->help(h); return 0; }
        if (LOWORD(wp) == ID_CANCEL) { st->done = true; return 0; }
        break;
    case WM_TIMER:
        if (st && wp == 77) {
            auto& F = *st->f;
            for (size_t k = 0; k < F.size(); k++) { HWND c = st->ctl[k]; if (F[k].type == FormField::CHECK && c && F[k].b) *F[k].b = SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED; }
            formApplyEnabled(st);
            if (st->tick) { formReadAll(st); if (st->tick()) formWriteAll(st); }   // rappel periodique : renvoie vrai quand il a change des variables a reafficher
            { st->excol.resize(st->extra.size(), -1); for (size_t i = 0; i < st->extra.size(); i++) { int c = st->extra[i].color ? st->extra[i].color() : 0; if (c != st->excol[i]) { st->excol[i] = c; InvalidateRect(GetDlgItem(h, ID_EXTRA + (int)i), nullptr, TRUE); } } }
            for (size_t k = 0; k < F.size(); k++) if (F[k].fit && F[k].flashUntil && (long)(GetTickCount() - F[k].flashUntil) >= 0) { F[k].flashUntil = 0; InvalidateRect(st->ctl[k] ? st->ctl[k] : GetDlgItem(h, ID_BASE + (int)k), nullptr, TRUE); }   // fin du vert
            for (size_t k = 0; k < F.size(); k++) {
                if (F[k].type == FormField::LABEL && F[k].live && st->lab[k]) { std::wstring t = trw(F[k].live()); wchar_t o[512] = {}; GetWindowTextW(st->lab[k], o, 512); if (t != o) SetWindowTextW(st->lab[k], t.c_str()); }
                if (F[k].type == FormField::COMBO && F[k].liveSel && st->ctl[k] && !SendMessageW(st->ctl[k], CB_GETDROPPEDSTATE, 0, 0)) { int s = F[k].liveSel(); if (s >= 0 && s != (int)SendMessageW(st->ctl[k], CB_GETCURSEL, 0, 0)) SendMessageW(st->ctl[k], CB_SETCURSEL, s, 0); }
            }
            return 0;
        }
        break;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lp; int idc = (int)di->CtlID - ID_BASE;
        if (st && di->CtlType == ODT_BUTTON && (int)di->CtlID >= ID_SIDE && (int)di->CtlID < ID_SIDE + (int)st->f->size()) {   // loupe dessinee
            RECT rc = di->rcItem; bool dn = (di->itemState & ODS_SELECTED) != 0, dis = (di->itemState & ODS_DISABLED) != 0; DrawFrameControl(di->hDC, &rc, DFC_BUTTON, DFCS_BUTTONPUSH | (dn ? DFCS_PUSHED : 0));
            int o = dn ? 1 : 0, w = rc.right - rc.left, cx = rc.left + w * 5 / 12 + o, cy = rc.top + w * 5 / 12 + o, r = w / 4;
            HPEN pn = CreatePen(PS_SOLID, 2, dis ? GetSysColor(COLOR_GRAYTEXT) : RGB(30, 60, 140)); HGDIOBJ op = SelectObject(di->hDC, pn), ob = SelectObject(di->hDC, GetStockObject(NULL_BRUSH));
            Ellipse(di->hDC, cx - r, cy - r, cx + r + 1, cy + r + 1); MoveToEx(di->hDC, cx + r * 7 / 10, cy + r * 7 / 10, nullptr); LineTo(di->hDC, rc.right - 5 + o, rc.bottom - 5 + o);
            SelectObject(di->hDC, op); SelectObject(di->hDC, ob); DeleteObject(pn);
            if (di->itemState & ODS_FOCUS) { RECT f = rc; InflateRect(&f, -3, -3); DrawFocusRect(di->hDC, &f); } return TRUE; }
        if (st && di->CtlType == ODT_BUTTON && (int)di->CtlID >= ID_EXTRA && (int)di->CtlID < ID_EXTRA + (int)st->extra.size()) {   // boutons de la ligne du bas : meme relief que Aide / Sortir, teinte verte ou rouge selon l etat
            auto& ex = st->extra[di->CtlID - ID_EXTRA]; int c = ex.color ? ex.color() : 0; bool dn = (di->itemState & ODS_SELECTED) != 0 && c != 1;   // vert (Mesure en cours) : le clic n a aucun effet visuel
            RECT rc = di->rcItem; DrawFrameControl(di->hDC, &rc, DFC_BUTTON, DFCS_BUTTONPUSH | (dn ? DFCS_PUSHED : 0));
            if (c) { RECT in = rc; InflateRect(&in, -2, -2); HBRUSH br = CreateSolidBrush(c == 1 ? RGB(40, 175, 40) : dn ? RGB(150, 20, 20) : RGB(205, 35, 35)); FillRect(di->hDC, &in, br); DeleteObject(br); }
            RECT tr = rc; if (dn) OffsetRect(&tr, 1, 1); std::wstring t = trw(ex.text ? ex.text() : ex.label); SetBkMode(di->hDC, TRANSPARENT); SetTextColor(di->hDC, c ? RGB(255, 255, 255) : GetSysColor(COLOR_BTNTEXT)); HGDIOBJ of = SelectObject(di->hDC, uiFont());
            DrawTextW(di->hDC, t.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE); SelectObject(di->hDC, of); return TRUE; }
        if (st && di->CtlType == ODT_BUTTON && idc >= 0 && idc < (int)st->f->size() && (*st->f)[idc].fit) {   // bouton a la taille du texte : relief normal, vert apres le clic
            auto& ff = (*st->f)[idc]; bool dn = (di->itemState & ODS_SELECTED) != 0, on = ff.flashUntil != 0 || dn; RECT rc = di->rcItem;
            if (on) { HBRUSH br = CreateSolidBrush(dn ? RGB(25, 125, 25) : RGB(40, 175, 40)); FillRect(di->hDC, &rc, br); DeleteObject(br); HBRUSH fb = CreateSolidBrush(RGB(10, 90, 10)); FrameRect(di->hDC, &rc, fb); DeleteObject(fb); }
            else DrawFrameControl(di->hDC, &rc, DFC_BUTTON, DFCS_BUTTONPUSH);
            RECT tr = rc; if (dn) OffsetRect(&tr, 1, 1); std::wstring tx = trw(ff.label); SetBkMode(di->hDC, TRANSPARENT); SetTextColor(di->hDC, on ? RGB(255, 255, 255) : GetSysColor(COLOR_BTNTEXT)); HGDIOBJ of = SelectObject(di->hDC, uiFont());
            DrawTextW(di->hDC, tx.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE); SelectObject(di->hDC, of);
            if (di->itemState & ODS_FOCUS) { RECT fr = rc; InflateRect(&fr, -3, -3); DrawFocusRect(di->hDC, &fr); } return TRUE; }
        if (st && di->CtlType == ODT_BUTTON && idc >= 0 && idc < (int)st->f->size() && ((*st->f)[idc].red || (*st->f)[idc].green)) {   // bouton rouge ou vert
            bool gr = (*st->f)[idc].green;
            bool dis = (di->itemState & ODS_DISABLED) != 0, dn = (di->itemState & ODS_SELECTED) != 0;
            HBRUSH br = CreateSolidBrush(gr ? (dis ? RGB(150, 190, 150) : dn ? RGB(25, 125, 25) : RGB(40, 175, 40)) : dis ? RGB(190, 150, 150) : dn ? RGB(150, 20, 20) : RGB(205, 35, 35)); FillRect(di->hDC, &di->rcItem, br); DeleteObject(br);
            HBRUSH fb = CreateSolidBrush(gr ? RGB(10, 90, 10) : RGB(110, 10, 10)); FrameRect(di->hDC, &di->rcItem, fb); DeleteObject(fb);
            std::wstring t = trw((*st->f)[idc].label); SetBkMode(di->hDC, TRANSPARENT); SetTextColor(di->hDC, RGB(255, 255, 255)); HGDIOBJ of = SelectObject(di->hDC, uiFont());
            DrawTextW(di->hDC, t.c_str(), -1, &di->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE); SelectObject(di->hDC, of); return TRUE; }
        break; }
    case WM_CLOSE: if (st) { st->done = true; return 0; } break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

bool g_formSingleClose = false, g_formModeless = false; std::function<void(HWND)> g_formHelp; std::vector<FormExtra> g_formExtra; std::function<bool()> g_formTick; bool g_formAtOn = false; int g_formAtX = 0, g_formAtY = 0;
bool runForm(HWND parent, const std::wstring& title, std::vector<FormField>& F) {
    for (auto& kv : g_formTitle) if (kv.second == title && IsWindow(kv.first)) { if (IsIconic(kv.first)) ShowWindow(kv.first, SW_RESTORE); SetForegroundWindow(kv.first); return false; }   // deja ouverte : on la remontre
    const bool blockParent = formOwnerFor(parent);
    if (!g_formAuditDir.empty()) { FILE* d = _wfopen((g_formAuditDir + L"\\dbg.txt").c_str(), L"ab"); if (d) { fwprintf(d, L"runForm %s\n", title.c_str()); fclose(d); } }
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
        if (F[k].sameRow && k > 0) { colOf[k] = colOf[k - 1]; rowOf[k] = rowOf[k - 1]; pageOf[k] = pg; span[k] = 1; continue; }   // 1.53 : plusieurs cases sur une ligne
        span[k] = F[k].px >= 0 ? 1 : fieldRows(F[k], colW, labW, rowH);   // nombre de lignes reellement necessaires : le texte n'est plus coupe
        if ((F[k].colBreak && row > 0) || row + span[k] > rowsPerCol || (F[k].type == FormField::SECTION && row > rowsPerCol - 4 && row > 0)) { col++; row = 0; } colOf[k] = col; rowOf[k] = row; pageOf[k] = pg; row += span[k]; }
    maxCol = std::max(maxCol, col); ncol = maxCol + 1; int usedRows = 0; for (size_t k = 0; k < F.size(); k++) if (F[k].type != FormField::TAB) usedRows = std::max(usedRows, rowOf[k] + span[k]);
    int cw = ncol * colW + 16, ch = top + usedRows * rowH + 70;
    RECT pr = { 0, 0, 800, 600 }; if (parent) GetWindowRect(parent, &pr);
    MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(MonitorFromWindow(parent ? parent : GetDesktopWindow(), MONITOR_DEFAULTTONEAREST), &mi); const int mx0 = mi.rcWork.left, my0 = mi.rcWork.top; int sx = mi.rcWork.right, sy = mi.rcWork.bottom;   // ecran de la fenetre principale
    RECT wr = { 0, 0, cw, ch }; AdjustWindowRect(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top; int wx = std::max(mx0, std::min(sx - ww, (int)(pr.left + (pr.right - pr.left - ww) / 2))), wy = std::max(my0, std::min(sy - wh, (int)(pr.top + 40)));
    if (g_formAtOn) { g_formAtOn = false; wx = std::max(mx0, std::min(sx - ww, g_formAtX)); wy = std::max(my0, std::min(sy - wh - 4, g_formAtY)); }
    FormState st; st.f = &F; st.ctl.assign(F.size(), nullptr); st.lab.assign(F.size(), nullptr); st.parts.assign(F.size(), {});
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CLForm", title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, wx, wy, ww, wh, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    st.wnd = h; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&st); g_formStack.push_back(h); g_formTitle[h] = title;
    if (tabs) {
        st.pages.assign(npg, {});
        st.tabc = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TCS_FIXEDWIDTH, 8, 6, cw - 16, 30, h, (HMENU)(INT_PTR)ID_TABC, nullptr, nullptr);
        SendMessageW(st.tabc, WM_SETFONT, (WPARAM)uiFont(), TRUE); SendMessageW(st.tabc, TCM_SETITEMSIZE, 0, MAKELPARAM(std::max(60, (cw - 24) / std::max(1, npg)), 28));
        for (int i = 0; i < npg; i++) { TCITEMW ti = {}; ti.mask = TCIF_TEXT; std::wstring pn = trw(pageNames[i]); ti.pszText = (LPWSTR)pn.c_str(); SendMessageW(st.tabc, TCM_INSERTITEMW, i, (LPARAM)&ti); }
    }
    for (size_t k = 0; k < F.size(); k++) {
        if (F[k].type == FormField::TAB) continue; int x = 8 + colOf[k] * colW, y = top + rowOf[k] * rowH; HWND c = nullptr, l = nullptr, ex = nullptr, sb = nullptr;
        switch (F[k].type) {
        case FormField::SECTION: l = CreateWindowW(L"STATIC", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, x, y + 4, colW - 16, 22, h, nullptr, nullptr, nullptr); { LOGFONTW lf = {}; lf.lfHeight = -16; lf.lfWeight = FW_BOLD; wcscpy_s(lf.lfFaceName, L"Segoe UI"); SendMessageW(l, WM_SETFONT, (WPARAM)CreateFontIndirectW(&lf), TRUE); } ex = l; l = nullptr; break;
        case FormField::LABEL: l = CreateWindowW(L"STATIC", F[k].live ? F[k].live().c_str() : F[k].label.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, F[k].px >= 0 ? x + F[k].px : x, y + 4, F[k].px >= 0 ? F[k].lw : colW - 16, rowH * span[k] - 6, h, nullptr, nullptr, nullptr); st.lab[k] = l; break;
        case FormField::NUM: case FormField::TEXT: {
            if (F[k].side) { sb = CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, x + labW + ctlW + 4, y + 1, 24, 24, h, (HMENU)(INT_PTR)(ID_SIDE + (int)k), nullptr, nullptr);
                if (!F[k].sideTip.empty()) { HWND tt = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP, 0, 0, 0, 0, h, nullptr, nullptr, nullptr); static std::wstring tip; tip = trw(F[k].sideTip);
                    TOOLINFOW ti = {}; ti.cbSize = TTTOOLINFOW_V1_SIZE; ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS; ti.hwnd = h; ti.uId = (UINT_PTR)sb; ti.lpszText = (LPWSTR)tip.c_str(); SendMessageW(tt, TTM_ADDTOOLW, 0, (LPARAM)&ti); } }
            const bool cus = F[k].px >= 0; const int lx = cus ? x + F[k].px : x, lwd = cus ? F[k].lw : labW, cx = lx + lwd, cwd = cus ? F[k].cw : ctlW;
            l = CreateWindowW(L"STATIC", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, lx, y + 4, lwd, rowH * span[k] - 6, h, nullptr, nullptr, nullptr);
            std::wstring v = F[k].type == FormField::NUM ? (F[k].d ? fmtNum(*F[k].d) : L"") : L"";
            if (F[k].type == FormField::TEXT && F[k].sa) { int n = MultiByteToWideChar(CP_UTF8, 0, F[k].sa->c_str(), -1, nullptr, 0); v.assign(n ? n - 1 : 0, 0); MultiByteToWideChar(CP_UTF8, 0, F[k].sa->c_str(), -1, &v[0], n); }
            c = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", v.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | (F[k].password ? ES_PASSWORD : 0), cx, y + 1, cwd, 24, h, nullptr, nullptr, nullptr);
            if (!F[k].hint.empty()) { HWND hh = CreateWindowW(L"STATIC", F[k].hint.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, cx + cwd + 6, y + 4, cus ? 28 : 90, 22, h, nullptr, nullptr, nullptr); setFont(hh); ex = hh; }
            break; }
        case FormField::BUTTON: if (F[k].fit) {   // largeur du texte (+ marges)
            HDC dc = GetDC(h); HGDIOBJ of = SelectObject(dc, uiFont()); std::wstring tx = trw(F[k].label); SIZE sz = {}; GetTextExtentPoint32W(dc, tx.c_str(), (int)tx.size(), &sz); SelectObject(dc, of); ReleaseDC(h, dc);
            c = CreateWindowW(L"BUTTON", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, x, y, std::min(colW - 16, (int)sz.cx + 28), rowH - 3, h, (HMENU)(INT_PTR)(ID_BASE + (int)k), nullptr, nullptr); break; }
            c = CreateWindowW(L"BUTTON", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_MULTILINE | ((F[k].red || F[k].green) ? BS_OWNERDRAW : BS_PUSHBUTTON), x, y, colW - 16, rowH * span[k] - 3, h, (HMENU)(INT_PTR)(ID_BASE + (int)k), nullptr, nullptr); break;
        case FormField::CHECK: c = CreateWindowW(L"BUTTON", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_MULTILINE, F[k].px >= 0 ? x + F[k].px : x, y + 2, F[k].px >= 0 ? F[k].cw : colW - 16, rowH * span[k] - 4, h, (HMENU)(INT_PTR)(ID_BASE + (int)k), nullptr, nullptr); SendMessageW(c, BM_SETCHECK, (F[k].b && *F[k].b) ? BST_CHECKED : BST_UNCHECKED, 0); break;
        case FormField::COMBO: {
            { bool stk = comboStacked(F[k]); l = CreateWindowW(L"STATIC", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, x, y + 4, stk ? colW - 16 : labW, rowH * (stk ? span[k] - 1 : span[k]) - (stk ? 2 : 6), h, nullptr, nullptr, nullptr); }
            c = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, comboStacked(F[k]) ? x : x + labW, comboStacked(F[k]) ? y + rowH * (span[k] - 1) - 2 : y, comboStacked(F[k]) ? colW - 16 : ctlW + 80, 300, h, (HMENU)(INT_PTR)(ID_BASE + (int)k), nullptr, nullptr);
            for (auto& it : F[k].items) { std::wstring ti = trw(it); SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)ti.c_str()); }
            SendMessageW(c, CB_SETCURSEL, F[k].i ? *F[k].i : 0, 0); break; }
        }
        if (l) setFont(l); if (c) setFont(c); st.ctl[k] = c; st.parts[k] = { l, c, ex, sb };
        if (tabs) { int pgk = pageOf[k]; for (HWND z : { l, c, ex, sb }) if (z) { st.pages[pgk].push_back(z); if (pgk != 0) ShowWindow(z, SW_HIDE); } }
    }
    if (tabs && g_formStartTab > 0 && g_formStartTab < npg) { TabCtrl_SetCurSel(st.tabc, g_formStartTab); for (size_t pg = 0; pg < st.pages.size(); pg++) for (HWND x : st.pages[pg]) ShowWindow(x, (int)pg == g_formStartTab ? SW_SHOW : SW_HIDE); }   // essais : onglet de depart
    g_formStartTab = 0;
    int by = top + usedRows * rowH + 12;
    bool single = g_formSingleClose; g_formSingleClose = false; st.help = g_formHelp; g_formHelp = nullptr; st.tick = g_formTick; g_formTick = nullptr;
    st.extra = g_formExtra; g_formExtra.clear();   // boutons supplementaires sur la ligne du bas, entre Aide et Sortir
    { int nx = (int)st.extra.size(); if (nx > 0) { int x0 = 110, wtot = cw - 220, gap = 10, bw = (wtot - (nx - 1) * gap) / nx; for (int i = 0; i < nx; i++) { HWND be = CreateWindowW(L"BUTTON", st.extra[i].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, x0 + i * (bw + gap), by, bw, 30, h, (HMENU)(INT_PTR)(ID_EXTRA + i), nullptr, nullptr); setFont(be); } } }
    if (st.help) { HWND bh = CreateWindowW(L"BUTTON", L"Aide", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 10, by, 90, 30, h, (HMENU)ID_HELP, nullptr, nullptr); setFont(bh); }
    HWND bo = CreateWindowW(L"BUTTON", L"OK", (single ? 0 : WS_VISIBLE) | WS_CHILD | WS_TABSTOP | BS_DEFPUSHBUTTON, cw - 200, by, 90, 30, h, (HMENU)ID_OK, nullptr, nullptr); setFont(bo);
    HWND bc = CreateWindowW(L"BUTTON", single ? L"Sortir" : L"Annuler", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, cw - 100, by, 90, 30, h, (HMENU)ID_CANCEL, nullptr, nullptr); setFont(bc);
    bool modeless = g_formModeless || !blockParent; g_formModeless = false; if (parent && !modeless) EnableWindow(parent, FALSE);   // fenetre non bloquante : la fenetre principale reste utilisable (la boucle de messages sert toutes les fenetres)
    formApplyEnabled(&st); ShowWindow(h, SW_SHOW); UpdateWindow(h); SetTimer(h, 77, 300, nullptr);
    if (!g_formAuditDir.empty()) { auditForm(st, title, tabs, npg); st.done = true; }
    MSG msg;
    bool quit = false; while (!st.done) { BOOL gr = GetMessageW(&msg, nullptr, 0, 0); if (gr <= 0) { quit = (gr == 0); break; } if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if (parent && !modeless && IsWindow(parent)) EnableWindow(parent, TRUE);
    g_formStack.pop_back(); g_formTitle.erase(h); if (IsWindow(h)) { KillTimer(h, 77); DestroyWindow(h); } if (quit) PostQuitMessage(0); else if (parent && IsWindow(parent)) SetForegroundWindow(parent);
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
    HWND l = CreateWindowW(L"STATIC", L"Nom de la nouvelle mémoire :", WS_CHILD | WS_VISIBLE, 8, 349, 200, 40, h, nullptr, nullptr, nullptr); setFont(l);
    st.name = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 212, 355, 300, 24, h, (HMENU)M_NAME, nullptr, nullptr); setFont(st.name);
    auto btn = [&](const wchar_t* t, int id, int x) { HWND b = CreateWindowW(L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_MULTILINE, x, 393, 118, 48, h, (HMENU)(INT_PTR)id, nullptr, nullptr); setFont(b); };
    btn(L"Rappeler", M_RECALL, 8); btn(L"Ajouter l'actuelle", M_ADD, 132); btn(L"Supprimer", M_DEL, 256); btn(L"Fermer", M_CLOSE, 394);
    fillList(&st);
    const bool blockParent = formOwnerFor(parent); g_formStack.push_back(h); if (parent && blockParent) EnableWindow(parent, FALSE);   // 1.54 : non bloquante depuis la fenetre principale
    ShowWindow(h, SW_SHOW);
    if (!g_formAuditDir.empty()) { auditWindow(h, L"Memoires"); PostMessageW(h, WM_CLOSE, 0, 0); }
    MSG msg; while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if (parent && blockParent && IsWindow(parent)) EnableWindow(parent, TRUE); if (!g_formStack.empty() && g_formStack.back() == h) g_formStack.pop_back();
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
    HWND z = CreateWindowW(L"BUTTON", L"Tout à 0 dB", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, cw - 160, 10, 144, 26, h, (HMENU)EQ_ZERO, nullptr, nullptr); setFont(z);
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
    const bool blockParent = formOwnerFor(parent); g_formStack.push_back(h); if (parent && blockParent) EnableWindow(parent, FALSE);   // 1.54 : non bloquante depuis la fenetre principale
    ShowWindow(h, SW_SHOW); UpdateWindow(h);
    if (!g_formAuditDir.empty()) { auditWindow(h, L"Egaliseur"); PostMessageW(h, WM_CLOSE, 0, 0); }
    MSG msg;
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) { if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if (parent && blockParent && IsWindow(parent)) EnableWindow(parent, TRUE); if (!g_formStack.empty() && g_formStack.back() == h) g_formStack.pop_back();
    DestroyWindow(h); if (parent) SetForegroundWindow(parent);
    if (st.ok) { on = st.on; for (int k = 0; k < 10; k++) gains[k] = st.g[k]; }
    return st.ok;
}

#include "fmgr.inc"

#include "fkeypad.inc"

void auditKeypadList() {   // essai (COLIBRI_FORMAUDIT) : liste des frequences recentes avec quelques lignes
    std::vector<KeypadMem> hist(3); for (int i = 0; i < 3; i++) { hist[i].hz = 7074000.0 + i * 1000; hist[i].mode = 1; hist[i].t = 1780000000LL + i * 60; }
    static int am = 0; KeypadHost kh; kh.mem = &hist; kh.autoMin = &am; kh.text = [](const KeypadMem& e) { wchar_t b[64]; swprintf(b, 64, L"%.0f kHz  USB", e.hz / 1000); return std::wstring(b); }; kh.storeNow = [] {}; KeypadMem rc; runMemList(nullptr, kh, rc, 100, 100);
}
