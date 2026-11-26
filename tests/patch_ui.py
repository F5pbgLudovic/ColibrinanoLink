p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b, cnt=1):
    global s
    assert a in s, a[:80]
    s = s.replace(a, b, cnt)

# ---------- 1. curseur vertical (NR / NB-RF / NB-IF) ----------
rep('struct Sld { RECT r; std::wstring label; int style = 0; double mn, mx; std::function<double()> get; std::function<void(double)> set; std::function<std::wstring(double)> fmt; };',
    'struct Sld { RECT r; std::wstring label; int style = 0; double mn, mx; std::function<double()> get; std::function<void(double)> set; std::function<std::wstring(double)> fmt; std::function<bool()> vis; };\n'
    'static int g_dspSel = 0;   // fonction reglee par le curseur vertical : 1 NR, 2 NB RF, 3 NB IF (0 = aucune)\n'
    'static double nbToS(double k) { return std::max(0.0, std::min(1.0, 1.0 - (k - 2.0) / 18.0)); } static double sToNb(double sv) { return 2.0 + (1.0 - sv) * 18.0; }')
# disposition : EQ deplace, curseur vertical ajoute
rep('add(cx + 252, y0 + 238, 58, 20, L"EQ", B_EQ, 3);',
    'add(cx + 86, y0 + 160, 34, 20, L"EQ", B_EQ, 3);\n'
    '    { Sld d; SetRect(&d.r, cx + 250, y0 + 247, cx + 262, y0 + 341); d.style = 9; d.mn = 0; d.mx = 1;\n'
    '      d.get = [] { return g_dspSel == 1 ? (double)g_rx.nrAmount.load() : g_dspSel == 2 ? nbToS(g_rx.nbLevel.load()) : nbToS(g_rx.nbIfLevel.load()); };\n'
    '      d.set = [](double v) { if (g_dspSel == 1) { g_rx.nrAmount = (float)v; g_nrAmount = v; } else if (g_dspSel == 2) { g_rx.nbLevel = (float)sToNb(v); g_nbLevel = sToNb(v); } else if (g_dspSel == 3) g_rx.nbIfLevel = (float)sToNb(v); };\n'
    '      d.fmt = [](double) { static const wchar_t* n[] = { L"", L"NR", L"NB-RF", L"NB-IF" }; return std::wstring(n[g_dspSel & 3]); };\n'
    '      d.vis = [] { return g_dspSel != 0; }; g_slds.push_back(d); }')
# dessin
rep('    if (s.style == 3) { float ty = (float)(r.top + r.bottom) / 2; track',
    '    if (s.style == 9) { if (s.vis && !s.vis()) return; int mx = (r.left + r.right) / 2; txt(dc, mx, r.top - 14, s.fmt(0), RGB(255, 255, 255), fTiny, TA_CENTER);\n'
    '        lineD(dc, mx, r.top + 3, mx, r.bottom - 3, RGB(200, 200, 205), 2); int ky = r.bottom - 5 - (int)(t * (r.bottom - r.top - 10)); RECT k = { r.left, ky - 4, r.right, ky + 4 }; fillR(dc, k, RGB(120, 124, 136)); frameR(dc, k, RGB(210, 214, 225)); return; }\n'
    '    if (s.style == 3) { float ty = (float)(r.top + r.bottom) / 2; track')
# mise a jour de la valeur depuis la souris
rep('static void sliderSetFromX(int i, int x) { Sld& s = g_slds[i];',
    'static void sliderSetFromX(int i, int x, int y = 0) { Sld& s = g_slds[i];\n'
    '    if (s.style == 9) { double t = clampf(1.0 - (double)(y - (s.r.top + 5)) / (s.r.bottom - s.r.top - 10), 0, 1); s.set(s.mn + t * (s.mx - s.mn)); return; }')
rep('else if (g_drag == 5 && g_dragSld >= 0) sliderSetFromX(g_dragSld, x);', 'else if (g_drag == 5 && g_dragSld >= 0) sliderSetFromX(g_dragSld, x, y);')
rep('for (size_t i = 0; i < g_slds.size(); i++) { RECT r = g_slds[i].r; if (g_slds[i].style == 0) r.left += 88; if (PtInRect(&r, pt)) { g_drag = 5; g_dragSld = (int)i; sliderSetFromX((int)i, x); SetCapture(h); return 0; } }',
    'for (size_t i = 0; i < g_slds.size(); i++) { RECT r = g_slds[i].r; if (g_slds[i].vis && !g_slds[i].vis()) continue; if (g_slds[i].style == 0) r.left += 88; if (g_slds[i].style == 9) { r.left -= 6; r.right += 6; } if (PtInRect(&r, pt)) { g_drag = 5; g_dragSld = (int)i; sliderSetFromX((int)i, x, y); SetCapture(h); return 0; } }')
# molette : ignorer le curseur invisible
rep('for (size_t i = 0; i < g_slds.size(); i++) if (PtInRect(&g_slds[i].r, pt)) {', 'for (size_t i = 0; i < g_slds.size(); i++) if ((!g_slds[i].vis || g_slds[i].vis()) && PtInRect(&g_slds[i].r, pt)) {')
# boutons NR / NB : selection du curseur
rep('else if (id == B_NB) g_rx.nbRfOn = !g_rx.nbRfOn.load(); else if (id == B_NBIF) g_rx.nbIfOn = !g_rx.nbIfOn.load();\n    else if (id == B_NR) g_rx.nrOn = !g_rx.nrOn.load();',
    'else if (id == B_NB) { g_rx.nbRfOn = !g_rx.nbRfOn.load(); dspSelUpdate(2, g_rx.nbRfOn.load()); } else if (id == B_NBIF) { g_rx.nbIfOn = !g_rx.nbIfOn.load(); dspSelUpdate(3, g_rx.nbIfOn.load()); }\n    else if (id == B_NR) { g_rx.nrOn = !g_rx.nrOn.load(); dspSelUpdate(1, g_rx.nrOn.load()); }')
rep('// ================= actions =================\nstatic void doButton(int id) {',
    '// ================= actions =================\n'
    'static void dspSelUpdate(int which, bool on) { if (on) { g_dspSel = which; return; } if (g_dspSel == which) { g_dspSel = g_rx.nrOn.load() ? 1 : g_rx.nbRfOn.load() ? 2 : g_rx.nbIfOn.load() ? 3 : 0; } }\n'
    'static void doButton(int id) {')
# AGC : meme cycle que HDSDR (Slow > Off > Fast > Med > Slow)
rep('g_agcSel = g_agcSel >= 3 || g_agcSel <= 0 ? 1 : g_agcSel + 1; g_rx.agcMode = g_agcSel; return; }   // Fast > Med > Slow > Fast (Off par la liste)',
    'g_agcSel = (g_agcSel + 1) & 3; g_rx.agcMode = g_agcSel; return; }   // comme HDSDR : Slow > Off > Fast > Med > Slow')

# ---------- 2. notchs manuels : clic dans l'audio, clic droit sur Notch = tout effacer ----------
rep('static std::vector<MemItem> g_mems;', 'static std::vector<MemItem> g_mems;\nstatic std::vector<double> g_notches;   // notchs manuels (Hz audio), 10 au maximum\nstatic void pushNotches() { int n = (int)std::min<size_t>(10, g_notches.size()); for (int i = 0; i < n; i++) g_rx.notchF[i] = (float)g_notches[i]; g_rx.notchN = n; }')
rep('if (PtInRect(&R_afSpec, pt)) { int e = afEdgeAt(x); if (e) { g_drag = e; SetCapture(h); } return 0; }',
    'if (PtInRect(&R_afSpec, pt) || PtInRect(&R_afWf, pt)) {\n'
    '            int e = PtInRect(&R_afSpec, pt) ? afEdgeAt(x) : 0; if (e) { g_drag = e; SetCapture(h); return 0; }\n'
    '            if (g_rx.notchOn.load()) {   // Notch actif : un clic ajoute un notch, un clic sur un notch existant le supprime\n'
    '                int W2 = R_afSpec.right - R_afSpec.left; double hz = (double)(x - R_afSpec.left) / W2 * afSpan(); double tol = std::max(8.0, g_rx.notchBw.load()) * 0.7;\n'
    '                int hit = -1; for (size_t k = 0; k < g_notches.size(); k++) if (fabs(g_notches[k] - hz) < tol) hit = (int)k;\n'
    '                if (hit >= 0) g_notches.erase(g_notches.begin() + hit); else if (g_notches.size() < 10) g_notches.push_back(hz); pushNotches();\n'
    '            } return 0; }')
rep('    case WM_RBUTTONDOWN: {\n        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp); POINT pt = { x, y };',
    '    case WM_RBUTTONDOWN: {\n        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp); POINT pt = { x, y };\n'
    '        for (auto& b : g_btns) if (b.id == B_NOTCH && PtInRect(&b.r, pt)) { g_notches.clear(); pushNotches(); g_status = L"Notchs manuels effacés"; return 0; }\n'
    '        if (PtInRect(&R_afSpec, pt) && g_rx.notchOn.load()) { double bw = g_rx.notchBw.load(); if (promptNum(L"Notch", L"Largeur des notchs", bw, L"Hz")) g_rx.notchBw = (float)clampf(bw, 5, 500); return 0; }')
# la molette sur le spectre audio : largeur des notchs (jusqu'a 5 Hz)
rep('        if (PtInRect(&R_meter, pt) || PtInRect(&R_dial, pt)) { g_s9Db -= d; return 0; }',
    '        if (PtInRect(&R_afSpec, pt) && g_rx.notchOn.load()) { double bw = g_rx.notchBw.load(); bw = clampf(d > 0 ? bw * 1.25 : bw / 1.25, 5, 500); g_rx.notchBw = (float)bw; g_status = W(L"Largeur des notchs : %.0f Hz", bw); return 0; }\n'
    '        if (PtInRect(&R_meter, pt) || PtInRect(&R_dial, pt)) { g_s9Db -= d; return 0; }')
# dessin des notchs dans le spectre audio
rep('    float mx = -200; for (float v : g_afLine) mx = std::max(mx, v); txt(dc, sp.right - 6, sp.top + 3, W(L"AF %d dBFS", (int)mx), RGB(0, 255, 0), fTiny, TA_RIGHT);',
    '    if (g_rx.notchOn.load()) for (double nf : g_notches) { int nx = sp.left + (int)(nf / afSpan() * W_); if (nx < sp.left || nx >= sp.right) continue; int bwp = std::max(1, (int)(g_rx.notchBw.load() / afSpan() * W_)); lineD(dc, nx, sp.top, nx, sp.bottom - 2, RGB(255, 30, 30)); if (bwp > 2) { lineD(dc, nx - bwp / 2, sp.bottom - 2, nx + bwp / 2, sp.bottom - 2, RGB(255, 30, 30)); } }\n'
    '    float mx = -200; for (float v : g_afLine) mx = std::max(mx, v); txt(dc, sp.right - 6, sp.top + 3, W(L"AF %d dBFS", (int)mx), RGB(0, 255, 0), fTiny, TA_RIGHT);')
rep('static bool g_autostart = true', 'static bool g_autostart = true') if False else None

# ---------- 3. fleches RBW (RF et AF) ----------
rep('if (id == B_SPL || id == B_SPR) { float d = (id == B_SPR) ? 5.f : -5.f; g_refDb = std::min(0.f, g_refDb + d); return; }\n    if (id == B_AFSPL || id == B_AFSPR) { float d = (id == B_AFSPR) ? 5.f : -5.f; g_afHi += d; g_afLo += d; return; }',
    'if (id == B_SPL || id == B_SPR) { int n = g_fftN; if (id == B_SPR) n = std::min(262144, n * 2); else n = std::max(256, n / 2); if (n != g_fftN) { g_fftN = n; applyFft(); } return; }   // comme HDSDR : > = RBW plus fin, < = plus large\n'
    '    if (id == B_AFSPL || id == B_AFSPR) { int n = g_afN; if (id == B_AFSPR) n = std::min(32768, n * 2); else n = std::max(256, n / 2); if (n != g_afN) { g_afN = n; applyAfFft(); } return; }')
rep('static const int RF[] = { 4096, 8192, 16384, 32768, 65536 }, AF[] = { 1024, 2048, 4096, 8192 }; const int* v = af ? AF : RF; int n = af ? 4 : 5;',
    'static const int RF[] = { 256, 1024, 4096, 16384, 32768, 65536, 131072, 262144 }, AF[] = { 256, 1024, 2048, 4096, 8192, 16384, 32768 }; const int* v = af ? AF : RF; int n = af ? 7 : 8;')
# anciennes bornes du Ctrl+* / Ctrl+/
k = open(r'J:\claude\colibrinano\src\keys.inc', encoding='utf-8').read()
k = k.replace('static const int RF[] = { 4096, 8192, 16384, 32768, 65536 }; int i = 0; for (int k = 0; k < 5; k++) if (RF[k] == g_fftN) i = k; i = std::max(0, std::min(4, i + (wp == VK_MULTIPLY ? 1 : -1))); g_fftN = RF[i]; applyFft(); return true;',
              'int n = g_fftN; if (wp == VK_MULTIPLY) n = std::min(262144, n * 2); else n = std::max(256, n / 2); g_fftN = n; applyFft(); return true;')
k = k.replace('static const int AF[] = { 1024, 2048, 4096, 8192 }; int i = 0; for (int k = 0; k < 4; k++) if (AF[k] == g_afN) i = k; i = std::max(0, std::min(3, i + (wp == VK_MULTIPLY ? 1 : -1))); g_afN = AF[i]; applyAfFft(); return true;',
              'int n = g_afN; if (wp == VK_MULTIPLY) n = std::min(32768, n * 2); else n = std::max(256, n / 2); g_afN = n; applyAfFft(); return true;')
open(r'J:\claude\colibrinano\src\keys.inc', 'w', encoding='utf-8').write(k)

# ---------- 4. zoom jusqu'a 1/512 + interpolation ----------
s = s.replace('g_zoom < 16', 'g_zoom < 512')
k = open(r'J:\claude\colibrinano\src\keys.inc', encoding='utf-8').read().replace('z < 16 &&', 'z < 512 &&'); open(r'J:\claude\colibrinano\src\keys.inc', 'w', encoding='utf-8').write(k)
rep('}, [](double v) { int k = (int)(v + 0.5); int nz = 1 << k; if (nz != g_zoom) { g_zoom = nz; g_viewC = (nz == 1) ? g_lo : g_rxHz; } }, 0, 4);',
    '}, [](double v) { int k = (int)(v + 0.5); int nz = 1 << k; if (nz != g_zoom) { g_zoom = nz; g_viewC = (nz == 1) ? g_lo : g_rxHz; } }, 0, 9);')
rep('            float m = -200.f; for (int b = b1; b < b2; b++) if (b >= 0 && b < g_fftN) m = std::max(m, g_peakHold ? g_peak[b] : g_sm[b]);\n            g_line[x] = m;',
    '            float m = -200.f; for (int b = b1; b < b2; b++) if (b >= 0 && b < g_fftN) m = std::max(m, g_peakHold ? g_peak[b] : g_sm[b]);\n'
    '            if (b2 - b1 <= 1) { double fb = binOf(0.5 * (f1 + f2)) - 0.5; int i0 = (int)floor(fb); double fr = fb - i0; if (i0 >= 0 && i0 + 1 < g_fftN) { const std::vector<float>& src = g_peakHold ? g_peak : g_sm; m = (float)(src[i0] * (1 - fr) + src[i0 + 1] * fr); } }   // zoom profond : interpolation\n'
    '            g_line[x] = m;')

# ---------- 5. squelch directement sur le cadran ----------
rep('if (PtInRect(&R_dial, pt)) { g_rx.peakDb = -140; return 0; }', 'if (PtInRect(&R_dial, pt)) { g_drag = 8; setSquelchFromDial(x, y); SetCapture(h); return 0; }')
rep('static void drawDial(HDC dc) {',
    'static void setSquelchFromDial(int x, int y) {   // l\'aiguille de squelch suit la souris : angle > niveau en dB\n'
    '    RECT r = R_dial; int cx = r.right - 10, cy = r.bottom - 8; double th = atan2((double)(cy - y), (double)(x - cx)); double fr = clampf((PI - th) / (PI / 2), 0, 1);\n'
    '    double val = fr <= 0.6 ? fr / 0.6 * 9.0 : 9.0 + (fr - 0.6) / 0.4 * 10.0; double db = (val - 9.0) * 6.0 + g_s9Db;\n'
    '    g_rx.squelchDb = db <= g_s9Db - 54 ? -200.f : (float)clampf(db, -140, -20);\n}\n'
    'static void drawDial(HDC dc) {')
rep('    POINT n = pt(frac(val), rad - 6);\n',
    '    if (g_rx.squelchDb.load() > -199) { double sv = (g_rx.squelchDb.load() - s9) / 6.0 + 9.0; POINT sq = pt(frac(sv), rad - 4); if (G) { gp::Pen sp(gp::Color(255, 140, 220, 255), 1.6f); G->DrawLine(&sp, (float)cx, (float)cy, (float)sq.x, (float)sq.y); gp::SolidBrush sb(gp::Color(255, 140, 220, 255)); G->FillEllipse(&sb, (float)sq.x - 4.f, (float)sq.y - 4.f, 8.f, 8.f); G->Flush(gp::FlushIntentionSync); } }\n'
    '    POINT n = pt(frac(val), rad - 6);\n')
rep('else if (g_drag == 5 && g_dragSld >= 0) sliderSetFromX(g_dragSld, x, y);', 'else if (g_drag == 5 && g_dragSld >= 0) sliderSetFromX(g_dragSld, x, y);\n        else if (g_drag == 8) setSquelchFromDial(x, y);')
open(p, 'w', encoding='utf-8').write(s)
print('ui ok')
