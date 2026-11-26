import re
# ======================= forms : champ « bouton » =======================
fh = open(r'J:\claude\colibrinano\src\forms.h', encoding='utf-8').read()
if 'BUTTON' not in fh:
    fh = fh.replace('enum Type { SECTION, LABEL, NUM, CHECK, COMBO, TEXT } type = LABEL;', 'enum Type { SECTION, LABEL, NUM, CHECK, COMBO, TEXT, BUTTON } type = LABEL;')
    fh = fh.replace('    std::wstring hint;                    // info a droite',
                    '    std::wstring hint;                    // info a droite\n    std::function<bool()> action;         // BUTTON : appele au clic (les valeurs saisies sont deja lues) ; renvoie true = fermer la fenetre comme OK')
    fh = fh.replace('    static FormField Text(',
                    '    static FormField Button(const std::wstring& t, std::function<bool()> a) { FormField f; f.type = BUTTON; f.label = t; f.action = a; return f; }\n    static FormField Text(')
    open(r'J:\claude\colibrinano\src\forms.h', 'w', encoding='utf-8').write(fh)

fc = open(r'J:\claude\colibrinano\src\forms.cpp', encoding='utf-8').read()
def repc(a, b):
    global fc
    assert a in fc, a[:90]
    fc = fc.replace(a, b, 1)
if 'formReadAll' not in fc:
    repc('static LRESULT CALLBACK FormProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {',
         '''static void formReadAll(FormState* st) {   // controles -> variables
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
        case FormField::COMBO: if (F[k].i) SendMessageW(c, CB_SETCURSEL, *F[k].i, 0); break;
        case FormField::TEXT: if (F[k].sa) { int n = MultiByteToWideChar(CP_UTF8, 0, F[k].sa->c_str(), -1, nullptr, 0); std::wstring v(n ? n - 1 : 0, 0); if (n) MultiByteToWideChar(CP_UTF8, 0, F[k].sa->c_str(), -1, &v[0], n); SetWindowTextW(c, v.c_str()); } break;
        default: break; }
    }
}
static LRESULT CALLBACK FormProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {''')
    repc('        if (LOWORD(wp) == ID_OK) {',
         '''        if (LOWORD(wp) >= ID_BASE && LOWORD(wp) < ID_BASE + (int)st->f->size() && (*st->f)[LOWORD(wp) - ID_BASE].type == FormField::BUTTON) {
            auto& bf = (*st->f)[LOWORD(wp) - ID_BASE]; formReadAll(st); bool closeIt = bf.action ? bf.action() : false; formWriteAll(st);
            if (closeIt) { st->ok = true; st->done = true; } return 0;
        }
        if (LOWORD(wp) == ID_OK) {''')
    repc('        case FormField::CHECK: c = CreateWindowW(L"BUTTON", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,',
         '        case FormField::BUTTON: c = CreateWindowW(L"BUTTON", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, x, y, colW - 16, 25, h, (HMENU)(INT_PTR)(ID_BASE + (int)k), nullptr, nullptr); break;\n        case FormField::CHECK: c = CreateWindowW(L"BUTTON", F[k].label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,')
    open(r'J:\claude\colibrinano\src\forms.cpp', 'w', encoding='utf-8').write(fc)

# ======================= main.cpp =======================
p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()
def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# index du decalage de mode utilise
rep('static double g_dial = 14090700, g_tuneOff = 0;', '''static int effOffIdx() {
    switch (g_rx.mode.load()) {
    case M_LSB: return OFF_LSB; case M_USB: return OFF_USB; case M_CW: return g_radioLower ? OFF_CWL : OFF_CWU; case M_DIG: return g_radioLower ? OFF_DIGL : OFF_DIGU; case M_FM: return OFF_FM; default: return OFF_AM; }
}
static double g_dial = 14090700, g_tuneOff = 0;''')

# ---- valeurs d'origine (integrees a l'exe) + realignement automatique ----
rep('static void openSettings() {', r'''// ===== valeurs d'origine de la cle (integrees a l'exe : bouton « Reinit » de la fenetre de reglages) =====
static const struct FactoryCfg { bool ifMode; double ifHz, ifGlobal, off[OFF_COUNT]; bool offInvert, mirror, mirrorHigh; double mirrorKHz, clock; int rateCode; bool hrlOn, hrlCtl, muteOnTx; const char* host; double port; bool audioExcl; double nb, nr, s9; }
    FACTORY = { true, 69450000.0, 0.0, { 45, 45, 1520, -1415, 40, 50, 50, 50 }, false, true, false, 0.0, 122880000.0, 4, true, true, true, "127.0.0.1", 7809.0, true, 6.0, 0.5, -60.0 };

// ===== realignement automatique : mesure sur les porteuses de radiodiffusion (grille de 5 kHz) =====
// Les raies etroites du spectre RF sont ramenees a leur ecart a la grille de 5 kHz ; les porteuses de radiodiffusion s'y regroupent a l'ecart de l'axe.
struct AlignSt { bool on = false; int stage = 0, meas = 0, snaps = 0, target = 0; DWORD t0 = 0, tSnap = 0; std::vector<double> res; double err1 = 0, err2 = 0, delta = 0; bool flipped = false; int carriers = 0; std::wstring outFile; std::wstring log; } g_al;
static void alignCollect(std::vector<double>& res) {
    double fs = ColibriDevice::rateHz(g_rateCode); int N = g_fftN;
    for (int k = 50; k < N - 50; k++) {
        float v = g_sm[k]; if (!(v >= g_sm[k - 1] && v > g_sm[k + 1] && v >= g_sm[k - 2] && v > g_sm[k + 2])) continue;
        double fr = g_lo + ((double)k / N - 0.5) * fs; if (fabs(fr - g_lo) > 0.42 * fs) continue;
        std::vector<float> nb; for (int d = 6; d <= 30; d++) { nb.push_back(g_sm[k - d]); nb.push_back(g_sm[k + d]); } std::sort(nb.begin(), nb.end()); float med = nb[nb.size() / 2];
        if (v - med < 18.f) continue;
        double a = g_sm[k - 1], b = v, c = g_sm[k + 1], den = a - 2 * b + c, dl = fabs(den) > 1e-9 ? 0.5 * (a - c) / den : 0.0; fr = g_lo + (((double)k + dl) / N - 0.5) * fs;
        double r = fmod(fr, 5000.0); if (r < 0) r += 5000.0; if (r >= 2500.0) r -= 5000.0; res.push_back(r);
    }
}
static bool alignEstimate(const std::vector<double>& res, int nSnap, double& off, int& carriers) {
    if (res.size() < 8) return false; const int NB = 1000; std::vector<int> h(NB, 0);       // classes de 5 Hz sur ±2500 Hz
    for (double r : res) { int b = (int)floor((r + 2500.0) / 5.0); if (b < 0) b = 0; if (b >= NB) b = NB - 1; h[b]++; }
    int best = -1, bestC = 0; for (int b = 0; b < NB; b++) { int c = 0; for (int d = -5; d <= 5; d++) c += h[(b + d + NB) % NB]; if (c > bestC) { bestC = c; best = b; } }
    double centre = -2500.0 + best * 5.0 + 2.5; std::vector<double> in; for (double r : res) { double d = r - centre; if (d > 2500) d -= 5000; if (d < -2500) d += 5000; if (fabs(d) <= 27.5) in.push_back(d); }
    double expected = (double)res.size() * 55.0 / 5000.0; if (in.size() < (size_t)std::max(3 * nSnap, 12) || in.size() < 4.0 * expected) return false;
    std::sort(in.begin(), in.end()); off = centre + in[in.size() / 2]; if (off > 2500) off -= 5000; if (off < -2500) off += 5000; carriers = (int)llround((double)in.size() / std::max(1, nSnap)); return true;
}
static double alignApply(double err) {   // corrige l'axe de |err| : petit ecart = decalage global (horloge de la cle) ; grand ecart = decalage du mode en cours
    double d; if (fabs(err) < 150.0) { d = g_rx.invert ? -err : err; g_ifGlobal += d; g_al.target = 0; }
    else { d = g_offInvert ? -err : err; g_off[effOffIdx()] += d; g_al.target = 1; }
    ifRecenter(); updateMirror(); if (g_running) g_dev.setFrequency(hwLo()); saveSettings(); return d;
}
static void alignFinish(const std::wstring& msg) {
    g_al.on = false; g_status = msg; g_al.log += msg + L"\n";
    if (!g_al.outFile.empty()) { FILE* f = _wfopen(g_al.outFile.c_str(), L"w, ccs=UTF-8"); if (f) { fputws(g_al.log.c_str(), f); fclose(f); } PostMessageW(g_hwnd, WM_CLOSE, 0, 0); }
    else MessageBoxW(g_hwnd, msg.c_str(), L"Réalignement automatique", MB_OK | MB_ICONINFORMATION);
}
static void alignStart() { g_al = AlignSt(); g_al.on = true; g_al.stage = 0; g_al.meas = 1; g_status = L"Réalignement : stabilisation…"; }
static void alignTick() {
    if (!g_al.on) return; DWORD now = GetTickCount();
    if (!g_running) { alignFinish(L"Réalignement impossible : la réception n'est pas démarrée."); return; }
    if (g_al.stage == 0) { g_al.t0 = now; g_al.stage = 1; return; }
    if (g_al.stage == 1) { if (now - g_al.t0 > 4500) { g_al.res.clear(); g_al.snaps = 0; g_al.tSnap = now; g_al.stage = 2; } return; }
    if (now - g_al.tSnap < 2000) return;
    alignCollect(g_al.res); g_al.snaps++; g_al.tSnap = now; g_status = W(L"Réalignement : mesure %d (%d/6)", g_al.meas, g_al.snaps);
    if (g_al.snaps < 6) return;
    double off = 0; int car = 0; bool ok = alignEstimate(g_al.res, 6, off, car);
    wchar_t b[200]; swprintf(b, 200, L"mesure %d : %s", g_al.meas, ok ? L"" : L"pas assez de porteuses de radiodiffusion"); g_al.log += b; if (ok) { swprintf(b, 200, L"écart %+.1f Hz sur %d porteuses\n", off, car); g_al.log += b; } else g_al.log += L"\n";
    if (!ok) { alignFinish(g_al.meas == 1 ? L"Réalignement impossible : pas assez de porteuses de radiodiffusion dans la bande visible (grille de 5 kHz). Accordez le poste vers une bande de radiodiffusion (par exemple 7,3 MHz) et recommencez." : L"Réalignement : la mesure de contrôle n'a pas pu être faite."); return; }
    if (g_al.meas == 1) {
        g_al.err1 = off; g_al.carriers = car;
        if (fabs(off) < 2.5) { alignFinish(W(L"Déjà aligné : écart %+.1f Hz sur %d porteuses.", off, car)); return; }
        g_al.delta = alignApply(off); g_al.meas = 2; g_al.stage = 1; g_al.t0 = now; return;
    }
    if (g_al.meas == 2) {
        g_al.err2 = off;
        if (fabs(off) <= std::max(3.0, 0.3 * fabs(g_al.err1))) { alignFinish(W(L"Réaligné : écart %+.1f Hz → %+.1f Hz (%d porteuses). %s = %.1f.", g_al.err1, off, car, g_al.target ? L"Décalage du mode" : L"Décalage global", g_al.target ? g_off[effOffIdx()] : g_ifGlobal)); return; }
        if (!g_al.flipped) { g_al.flipped = true; if (g_al.target == 0) g_ifGlobal -= 2 * g_al.delta; else g_off[effOffIdx()] -= 2 * g_al.delta; ifRecenter(); updateMirror(); if (g_running) g_dev.setFrequency(hwLo()); saveSettings(); g_al.meas = 3; g_al.stage = 1; g_al.t0 = now; return; }
    }
    alignFinish(W(L"Réalignement terminé : écart %+.1f Hz → %+.1f Hz (%d porteuses).", g_al.err1, off, car));
}

static bool g_alignWant = false;
static void openSettings() {''')

# boutons dans la fenetre de reglages
rep('        FormField::Num(L"Niveau correspondant à S9", &s9, -130, 0, L"dBFS") };',
    '''        FormField::Num(L"Niveau correspondant à S9", &s9, -130, 0, L"dBFS"),
        FormField::Section(L"Cette ColibriNANO : valeurs d'origine et alignement"),
        FormField::Button(L"Réinit : retrouver les valeurs d'origine de cette clé (intégrées à l'exe)", [&] {
            ifm = FACTORY.ifMode; ifHz = FACTORY.ifHz; ifG = FACTORY.ifGlobal; for (int k = 0; k < OFF_COUNT; k++) off[k] = FACTORY.off[k]; offInv = FACTORY.offInvert; mir = FACTORY.mirror; mirh = FACTORY.mirrorHigh; mirk = FACTORY.mirrorKHz; clk = FACTORY.clock;
            rateSel = FACTORY.rateCode - 1; hon = FACTORY.hrlOn; hctl = FACTORY.hrlCtl; mtx = FACTORY.muteOnTx; host = FACTORY.host; port = FACTORY.port; aex = FACTORY.audioExcl; nbl = FACTORY.nb; nra = FACTORY.nr; s9 = FACTORY.s9; return false; }),
        FormField::Button(L"Réalignement automatique (mesure sur les porteuses de radiodiffusion, grille de 5 kHz)", [&] { g_alignWant = true; return true; }) };''')
rep('    ifRecenter(); updateMirror(); if (g_running) { if (restart) startAll(); else g_dev.setFrequency(hwLo()); }\n    saveSettings();\n}',
    '    ifRecenter(); updateMirror(); if (g_running) { if (restart) startAll(); else g_dev.setFrequency(hwLo()); }\n    saveSettings();\n    if (g_alignWant) { g_alignWant = false; alignStart(); }\n}')
# horloge : realignement pilote par la minuterie ; demarrage automatique pour la mesure sans interface (COLIBRI_ALIGN=fichier)
rep('        applyRadioState(); memAutoTick(); updateSpectrum(); InvalidateRect(h, nullptr, FALSE);',
    '        applyRadioState(); memAutoTick(); updateSpectrum(); InvalidateRect(h, nullptr, FALSE); alignTick();\n'
    '        { static bool alInit = false; static wchar_t alf[MAX_PATH] = {}; static DWORD alT0 = 0; if (!alInit) { alInit = true; GetEnvironmentVariableW(L"COLIBRI_ALIGN", alf, MAX_PATH); alT0 = GetTickCount(); }\n'
    '          if (alf[0] && g_running && !g_al.on && GetTickCount() - alT0 > 10000) { std::wstring fn = alf; alf[0] = 0; alignStart(); g_al.outFile = fn; } }')
open(p, 'w', encoding='utf-8').write(s)
print('align ok')
