p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:80]
    s = s.replace(a, b, 1)

# ---- rec.h : pause ----
r = open(r'J:\claude\colibrinano\src\rec.h', encoding='utf-8').read()
if 'paused' not in r:
    r = r.replace('void push(const float* p, int n) { if (run_ && ring_) ring_->push(p, n); }', 'std::atomic<bool> paused{false};\n    void push(const float* p, int n) { if (run_ && !paused.load() && ring_) ring_->push(p, n); }')
    r = r.replace('ch_ = channels; rate_ = rate; float_ = floatFmt; frames_ = 0; path_ = path;', 'ch_ = channels; rate_ = rate; float_ = floatFmt; frames_ = 0; path_ = path; paused = false;')
    open(r'J:\claude\colibrinano\src\rec.h', 'w', encoding='utf-8').write(r)

# ---- identifiants ----
rep('B_AGCCYC, B_RATE = 100', 'B_AGCCYC, B_PAUSE, B_STOPREC, B_PLAY, B_RW, B_FF, B_LOOP, B_RECDIR, B_RATE = 100')
# dossier d'enregistrement
rep('static std::wstring g_ini, g_docDir;', 'static std::wstring g_ini, g_docDir, g_recDir;')
rep('return g_docDir + W(L"\\\\ColibrinanoLink_%04d%02d%02d', 'CreateDirectoryW(g_recDir.c_str(), nullptr); return g_recDir + W(L"\\\\ColibrinanoLink_%04d%02d%02d')
# defaut + persistance
rep('    WritePrivateProfileStringW(L"Bandes", nullptr, nullptr, g_ini.c_str());', '    WritePrivateProfileStringW(L"General", L"recDir", g_recDir.c_str(), g_ini.c_str());\n    WritePrivateProfileStringW(L"Bandes", nullptr, nullptr, g_ini.c_str());')
rep('    g_bands.clear();\n    for (int i = 0; i < 400; i++) {', '    { wchar_t rd_[MAX_PATH] = {}; GetPrivateProfileStringW(L"General", L"recDir", L"", rd_, MAX_PATH, g_ini.c_str()); g_recDir = rd_[0] ? rd_ : g_docDir; }\n    g_bands.clear();\n    for (int i = 0; i < 400; i++) {')

# ---- disposition : rangee de transport comme HDSDR ----
rep('add(cx, y0 + 160, 76, 20, L"REC", B_RECAF, 5);',
    '{ static const int ids[7] = { B_RECAF, B_PLAY, B_PAUSE, B_STOPREC, B_RW, B_FF, B_LOOP }; for (int i = 0; i < 7; i++) add(cx - 2 + i * 35, y0 + 158, 35, 24, L"", ids[i], 10); }\n'
    '    add(cx + 250, y0 + 160, 34, 20, L"Dir", B_RECDIR, 1);')
rep('add(cx + 86, y0 + 160, 34, 20, L"EQ", B_EQ, 3);', 'add(cx + 288, y0 + 160, 32, 20, L"EQ", B_EQ, 3);')

# ---- dessin du transport ----
rep('static void drawBtn(HDC dc, const Btn& b, bool hot) {\n    bool on = btnOn(b.id); std::wstring t = b.t;',
    'static bool g_recBlink = false;\n'
    'static void drawTransport(HDC dc, const Btn& b, bool hot) {\n'
    '    RECT r = b.r; fillR(dc, r, RGB(60, 60, 64)); if (hot) { RECT in = r; InflateRect(&in, -2, -2); fillR(dc, in, RGB(76, 80, 100)); frameR(dc, in, RGB(90, 120, 190)); }\n'
    '    int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2; bool rec = g_recAfOn, ps = rec && g_recAf.paused.load(); HBRUSH ob;\n'
    '    auto poly = [&](COLORREF c, POINT* p, int n) { HBRUSH br = CreateSolidBrush(c); HPEN pn = CreatePen(PS_SOLID, 1, c); HGDIOBJ o1 = SelectObject(dc, br), o2 = SelectObject(dc, pn); Polygon(dc, p, n); SelectObject(dc, o1); SelectObject(dc, o2); DeleteObject(br); DeleteObject(pn); };\n'
    '    (void)ob;\n'
    '    if (b.id == B_RECAF) { COLORREF c = rec ? RGB(255, 30, 30) : RGB(150, 20, 20); HBRUSH br = CreateSolidBrush(c); HPEN pn = CreatePen(PS_SOLID, 1, c); HGDIOBJ o1 = SelectObject(dc, br), o2 = SelectObject(dc, pn); Ellipse(dc, cx - 6, cy - 6, cx + 7, cy + 7); SelectObject(dc, o1); SelectObject(dc, o2); DeleteObject(br); DeleteObject(pn); }\n'
    '    else if (b.id == B_PLAY) { POINT p[3] = { { cx - 4, cy - 6 }, { cx - 4, cy + 6 }, { cx + 6, cy } }; poly(RGB(40, 210, 40), p, 3); }\n'
    '    else if (b.id == B_PAUSE) { COLORREF c = ps ? RGB(255, 40, 40) : RGB(255, 230, 0); RECT a = { cx - 6, cy - 6, cx - 2, cy + 6 }, d = { cx + 2, cy - 6, cx + 6, cy + 6 }; fillR(dc, a, c); fillR(dc, d, c); }\n'
    '    else if (b.id == B_STOPREC) { RECT a = { cx - 5, cy - 5, cx + 6, cy + 6 }; fillR(dc, a, RGB(245, 245, 245)); }\n'
    '    else if (b.id == B_RW) { POINT p1[3] = { { cx, cy - 6 }, { cx, cy + 6 }, { cx - 7, cy } }, p2[3] = { { cx + 7, cy - 6 }, { cx + 7, cy + 6 }, { cx, cy } }; poly(RGB(40, 150, 240), p1, 3); poly(RGB(40, 150, 240), p2, 3); }\n'
    '    else if (b.id == B_FF) { POINT p1[3] = { { cx - 7, cy - 6 }, { cx - 7, cy + 6 }, { cx, cy } }, p2[3] = { { cx, cy - 6 }, { cx, cy + 6 }, { cx + 7, cy } }; poly(RGB(40, 150, 240), p1, 3); poly(RGB(40, 150, 240), p2, 3); }\n'
    '    else if (b.id == B_LOOP) { HPEN pn = CreatePen(PS_SOLID, 2, RGB(255, 230, 0)); HGDIOBJ o1 = SelectObject(dc, pn), o2 = SelectObject(dc, GetStockObject(NULL_BRUSH)); Ellipse(dc, cx - 11, cy - 4, cx - 1, cy + 5); Ellipse(dc, cx + 1, cy - 4, cx + 11, cy + 5); SelectObject(dc, o1); SelectObject(dc, o2); DeleteObject(pn); }\n'
    '}\n'
    'static void drawBtn(HDC dc, const Btn& b, bool hot) {\n    if (b.style == 10) { drawTransport(dc, b, hot); return; }\n    bool on = btnOn(b.id); std::wstring t = b.t;')
# informations d'enregistrement
rep('      txt(dc, 138, R_bot.top + 340, W(L"CPU ColibrinanoLink : %.0f %%", cpuPercent()), RGB(0, 255, 0), fTiny); }',
    '      txt(dc, 138, R_bot.top + 340, W(L"CPU ColibrinanoLink : %.0f %%", cpuPercent()), RGB(0, 255, 0), fTiny);\n'
    '      if (g_recAfOn) {   // comme HDSDR : Time / Size / FreeSpace, puis l\'etat (clignote, olive en pause)\n'
    '          long long fr = g_recAf.frames(); int sec = (int)(fr / 48000); double mb = (double)fr / 48000.0 * 16000.0 / 1048576.0;\n'
    '          ULARGE_INTEGER fa = {}; GetDiskFreeSpaceExW(g_recDir.c_str(), &fa, nullptr, nullptr); double gb = (double)fa.QuadPart / 1073741824.0;\n'
    '          txt(dc, 138, R_bot.top + 197, W(L"Time=%02d:%02d:%02d  Size=%5.2f MB  FreeSpace=%.2f GB", sec / 3600, (sec / 60) % 60, sec % 60, mb, gb), RGB(205, 220, 255), fTiny);\n'
    '          bool ps = g_recAf.paused.load(); bool bl = ((GetTickCount() / 500) & 1) != 0; txt(dc, 138, R_bot.top + 217, ps ? L"Recording: Paused" : L"Recording : AF", (ps || !bl) ? RGB(128, 128, 20) : RGB(255, 235, 0), fTiny);\n'
    '      } }')
# etat des boutons
rep('if (id == B_EQ) return g_eqOn; if (id == B_RECAF) return g_recAfOn;', 'if (id == B_EQ) return g_eqOn; if (id == B_RECAF) return g_recAfOn; if (id == B_PAUSE) return g_recAfOn && g_recAf.paused.load();')
# actions
rep('    else if (id == B_RECAF) toggleRecAf(); else if (id == B_RECIQ) toggleRecIq();',
    '    else if (id == B_RECAF) { if (!g_recAfOn) toggleRecAf(); } else if (id == B_RECIQ) toggleRecIq();\n'
    '    else if (id == B_STOPREC) { if (g_recAfOn) toggleRecAf(); if (g_recIqOn) toggleRecIq(); }\n'
    '    else if (id == B_PAUSE) { if (g_recAfOn) g_recAf.paused = !g_recAf.paused.load(); }\n'
    '    else if (id == B_RECDIR) { CreateDirectoryW(g_recDir.c_str(), nullptr); ShellExecuteW(nullptr, L"open", g_recDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }\n'
    '    else if (id == B_PLAY || id == B_RW || id == B_FF || id == B_LOOP) g_status = L"Lecture de fichiers WAV : pas encore disponible";')
# clic droit sur le bouton dossier : choisir la destination
rep('        for (auto& b : g_btns) if (b.id == B_NOTCH && PtInRect(&b.r, pt)) {',
    '        for (auto& b : g_btns) if (b.id == B_RECDIR && PtInRect(&b.r, pt)) {\n'
    '            BROWSEINFOW bi = {}; bi.hwndOwner = h; bi.lpszTitle = L"Dossier des enregistrements"; bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE; PIDLIST_ABSOLUTE pid = SHBrowseForFolderW(&bi);\n'
    '            if (pid) { wchar_t pth[MAX_PATH] = {}; if (SHGetPathFromIDListW(pid, pth)) { g_recDir = pth; saveSettings(); g_status = L"Dossier des enregistrements : " + g_recDir; } CoTaskMemFree(pid); } return 0; }\n'
    '        for (auto& b : g_btns) if (b.id == B_NOTCH && PtInRect(&b.r, pt)) {')
# bulle/etat : Shift+R enregistre seulement, Shift+B pause
k = open(r'J:\claude\colibrinano\src\keys.inc', encoding='utf-8').read()
k = k.replace("if (wp == 'R') { toggleRecAf(); return true; }", "if (wp == 'R') { doButton(B_RECAF); return true; }\n        if (wp == 'B') { doButton(B_PAUSE); return true; }", 1)
open(r'J:\claude\colibrinano\src\keys.inc', 'w', encoding='utf-8').write(k)

# ---- spectre audio : remplissage degrade seulement dans la bande passante ----
rep('static void spectrumFill(const std::vector<float>& line, const RECT& r, double top, double range, bool withLine) {', 'static void spectrumFill(const std::vector<float>& line, const RECT& r, double top, double range, bool withLine, int fx1 = -1, int fx2 = -1) {')
rep('    G->FillPolygon(&grad, pts.data(), (int)pts.size());', '    if (fx1 >= 0) { int a = std::max<int>(r.left, fx1), b2 = std::min<int>(r.right, fx2); gp::GraphicsPath c2; c2.AddRectangle(gp::RectF((float)a, (float)r.top, (float)std::max(0, b2 - a), (float)H_)); G->SetClip(&c2); }\n    G->FillPolygon(&grad, pts.data(), (int)pts.size());\n    if (fx1 >= 0) G->SetClip(&clip);')
rep('    spectrumFill(g_afLine, sp, g_afHi, range, true);',
    '    { int md0 = g_rx.mode.load(); double lo0 = isSsb(md0) ? g_rx.bwLo.load() : 0, hi0 = g_rx.bwHi.load(); int fx1 = sp.left + (int)(lo0 / afSpan() * W_), fx2 = sp.left + (int)(hi0 / afSpan() * W_); spectrumFill(g_afLine, sp, g_afHi, range, true, fx1, fx2); }')
# ---- clic dans le spectre audio : le bord le plus proche vient sous la souris (comme HDSDR) ----
rep('int e = PtInRect(&R_afSpec, pt) ? afEdgeAt(x) : 0; if (e) { g_drag = e; SetCapture(h); return 0; }',
    'int e = PtInRect(&R_afSpec, pt) ? afEdgeAt(x) : 0; if (e) { g_drag = e; SetCapture(h); return 0; }\n'
    '            if (!g_rx.notchOn.load() && PtInRect(&R_afSpec, pt)) { int md1 = g_rx.mode.load(); int W3 = R_afSpec.right - R_afSpec.left; double hz = clampf((double)(x - R_afSpec.left) / W3 * afSpan(), 0, 12000); double lo1 = isSsb(md1) ? g_rx.bwLo.load() : 0, hi1 = g_rx.bwHi.load();\n'
    '                bool useLo = isSsb(md1) && fabs(hz - lo1) < fabs(hz - hi1); if (useLo) g_lohi[md1][0] = (float)clampf(hz, 0, hi1 - 50); else g_lohi[md1][1] = (float)clampf(hz, lo1 + 50, 12000);\n'
    '                g_rx.bwLo = g_lohi[md1][0]; g_rx.bwHi = g_lohi[md1][1]; g_drag = useLo ? 6 : 7; SetCapture(h); return 0; }')
open(p, 'w', encoding='utf-8').write(s)
print('rec ok')
