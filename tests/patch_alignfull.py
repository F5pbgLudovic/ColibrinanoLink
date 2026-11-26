p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

a = s.index('// ===== realignement automatique : mesure sur les porteuses de radiodiffusion')
b = s.index('static bool g_alignWant = false;')
new = r'''// ===== realignement automatique : mesure sur les porteuses de radiodiffusion (grille de 5 kHz) =====
// Les raies etroites du spectre RF sont ramenees a leur ecart a la grille de 5 kHz ; les porteuses de radiodiffusion s'y regroupent a l'ecart de l'axe.
// Procedure complete : le poste est accorde sur une bande de radiodiffusion puis passe dans chaque mode (LSB, USB, CW, CW-R, PKT-U, PKT-L, AM, FM) ;
// le decalage de chaque mode est mesure et corrige ; frequence et mode d'origine du poste sont remis a la fin.
struct AlignMode { const wchar_t* name; int mode; bool alt; };
static const AlignMode AL_MODES[8] = { { L"LSB", M_LSB, false }, { L"USB", M_USB, false }, { L"CW", M_CW, false }, { L"CW-R", M_CW, true }, { L"DIG haut (PKT-U)", M_DIG, false }, { L"DIG bas (PKT-L)", M_DIG, true }, { L"AM", M_AM, false }, { L"FM", M_FM, false } };
static const double AL_FREQ = 7300000.0;   // milieu de la bande de radiodiffusion 41 m (7,2 a 7,45 MHz)
struct AlignSt { bool on = false, full = false; int stage = 0, meas = 0, snaps = 0, target = 0, mi = 0, tries = 0; DWORD t0 = 0, tSnap = 0; std::vector<double> res; double err1 = 0, err2 = 0, delta = 0; bool flipped = false; int carriers = 0;
    std::wstring outFile, log; double origF = 0; int origMode = 0; bool origAlt = false; } g_al;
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
static double alignApply(double err, bool forceMode) {   // corrige l'axe de |err| : petit ecart = decalage global (horloge de la cle) ; grand ecart (ou mode force) = decalage du mode en cours
    double d; if (!forceMode && fabs(err) < 150.0) { d = g_rx.invert ? -err : err; g_ifGlobal += d; g_al.target = 0; }
    else { d = g_offInvert ? -err : err; g_off[effOffIdx()] += d; g_al.target = 1; }
    ifRecenter(); updateMirror(); if (g_running) g_dev.setFrequency(hwLo()); saveSettings(); return d;
}
static void alignFinish(const std::wstring& msg) {
    g_al.on = false; g_status = msg; if (!g_al.log.empty() && g_al.log.back() != L'\n') g_al.log += L"\n"; g_al.log += msg + L"\n";
    if (!g_al.outFile.empty()) { FILE* f = _wfopen(g_al.outFile.c_str(), L"w, ccs=UTF-8"); if (f) { fputws(g_al.log.c_str(), f); fclose(f); } PostMessageW(g_hwnd, WM_CLOSE, 0, 0); }
    else MessageBoxW(g_hwnd, g_al.full ? g_al.log.c_str() : msg.c_str(), L"Réalignement automatique", MB_OK | MB_ICONINFORMATION);
}
static void alignStart(bool full, const std::wstring& out = L"") {
    g_al = AlignSt(); g_al.full = full; g_al.outFile = out;
    if (full) {
        if (!(g_hrlConn && g_hrlCtl && g_sync && !g_vfoB && !g_txOn.load() && g_running)) { g_al.on = true; alignFinish(L"Réalignement complet impossible : il commande le poste. Il faut HamRadioLink connecté, « Piloter » actif, Sync actif, le VFO A choisi, le poste en réception et la réception démarrée."); return; }
        g_al.origF = (double)g_radioHz.load(); g_al.origMode = g_rx.mode.load(); g_al.origAlt = g_modeAlt[0]; g_al.on = true; g_al.stage = 10; g_al.t0 = GetTickCount(); g_status = L"Réalignement complet : accord sur 7,300 MHz…"; userTune(AL_FREQ); return;
    }
    g_al.on = true; g_al.stage = 0; g_al.meas = 1; g_status = L"Réalignement : stabilisation…";
}
static std::string upperStr(std::string s) { for (auto& ch : s) ch = (char)toupper((unsigned char)ch); return s; }
static void alignModeDone(const std::wstring& line) {   // fin du travail sur un mode : suivant, ou remise en etat
    if (!g_al.full) { alignFinish(line); return; }
    g_al.log += std::wstring(AL_MODES[g_al.mi].name) + L" : " + line + L"\n"; g_al.mi++; g_al.flipped = false; g_al.meas = 1;
    if (g_al.mi < 8) g_al.stage = 12; else g_al.stage = 20;
}
static void alignTick() {
    if (!g_al.on) return; DWORD now = GetTickCount();
    if (!g_running) { alignFinish(L"Réalignement interrompu : la réception n'est pas démarrée."); return; }
    if (g_al.full && g_al.stage < 20 && (g_txOn.load() || !g_hrlConn)) { g_al.log += L"Interrompu : émission en cours ou liaison HamRadioLink perdue.\n"; g_al.stage = 20; }
    // ---- procedure complete : accord, modes, remise en etat ----
    if (g_al.stage == 10) { if (fabs((double)g_radioHz.load() - AL_FREQ) < 1.0 || now - g_al.t0 > 7000) { g_al.mi = 0; g_al.meas = 1; g_al.stage = 12; } return; }
    if (g_al.stage == 12) {
        const AlignMode& am = AL_MODES[g_al.mi]; g_al.tries = 0; g_al.t0 = now; g_modeAlt[0] = am.alt; applyMode(am.mode); layoutAll(); radioSetMode(am.mode, am.alt);
        g_status = W(L"Réalignement complet : mode %s (%d/8)", am.name, g_al.mi + 1); g_al.stage = 13; return;
    }
    if (g_al.stage == 13) {
        const AlignMode& am = AL_MODES[g_al.mi]; std::string cur; { std::lock_guard<std::mutex> l(g_hrlMu); cur = g_radioMode; }
        if (upperStr(cur) == upperStr(radioModeName(am.mode, am.alt))) { g_al.stage = 1; g_al.t0 = now; return; }
        if (now - g_al.t0 > 3500) { if (g_al.tries < 2) { g_al.tries++; g_al.t0 = now; radioSetMode(am.mode, am.alt); } else { alignModeDone(L"mode non obtenu sur le poste (ignoré)"); } }
        return;
    }
    if (g_al.stage == 20) {   // remise en etat : mode puis frequence d'origine
        radioSetMode(g_al.origMode, g_al.origAlt); g_modeAlt[0] = g_al.origAlt; applyMode(g_al.origMode); layoutAll(); userTune(g_al.origF); g_al.t0 = now; g_al.stage = 21; g_status = L"Réalignement complet : retour au mode et à la fréquence d'origine…"; return;
    }
    if (g_al.stage == 21) {
        if (now - g_al.t0 < 3500) return;
        wchar_t b[400]; swprintf(b, 400, L"Réalignement complet terminé. Décalage global %.1f Hz ; LSB %.0f, USB %.0f, CW %.0f, CW-R %.0f, DIG haut %.0f, DIG bas %.0f, AM %.0f, FM %.0f Hz. Poste remis sur %.3f kHz.", g_ifGlobal, g_off[OFF_LSB], g_off[OFF_USB], g_off[OFF_CWU], g_off[OFF_CWL], g_off[OFF_DIGU], g_off[OFF_DIGL], g_off[OFF_AM], g_off[OFF_FM], g_al.origF / 1000.0);
        alignFinish(b); return;
    }
    // ---- mesure (commune) ----
    if (g_al.stage == 0) { g_al.t0 = now; g_al.stage = 1; return; }
    if (g_al.stage == 1) { if (now - g_al.t0 > 4500) { g_al.res.clear(); g_al.snaps = 0; g_al.tSnap = now; g_al.stage = 2; } return; }
    if (g_al.stage != 2 || now - g_al.tSnap < 2000) return;
    alignCollect(g_al.res); g_al.snaps++; g_al.tSnap = now; g_status = W(L"Réalignement : mesure %d (%d/6)", g_al.meas, g_al.snaps);
    if (g_al.snaps < 6) return;
    double off = 0; int car = 0; bool ok = alignEstimate(g_al.res, 6, off, car); g_al.stage = 1; g_al.t0 = now;
    if (!ok) { alignModeDone(g_al.meas == 1 ? L"pas assez de porteuses de radiodiffusion dans la bande visible (grille de 5 kHz). Accordez le poste vers une bande de radiodiffusion (par exemple 7,3 MHz) et recommencez." : L"la mesure de contrôle n'a pas pu être faite."); return; }
    bool forceMode = g_al.full && g_al.mi > 0;
    if (g_al.meas == 1) {
        g_al.err1 = off; g_al.carriers = car;
        if (fabs(off) < 2.5) { alignModeDone(W(L"déjà aligné (écart %+.1f Hz sur %d porteuses).", off, car)); return; }
        g_al.delta = alignApply(off, forceMode); g_al.meas = 2; return;
    }
    if (g_al.meas == 2) {
        g_al.err2 = off;
        if (fabs(off) <= std::max(3.0, 0.3 * fabs(g_al.err1))) { alignModeDone(W(L"écart %+.1f Hz → %+.1f Hz (%d porteuses) ; %s = %.1f.", g_al.err1, off, car, g_al.target ? L"décalage du mode" : L"décalage global", g_al.target ? g_off[effOffIdx()] : g_ifGlobal)); return; }
        if (!g_al.flipped) { g_al.flipped = true; if (g_al.target == 0) g_ifGlobal -= 2 * g_al.delta; else g_off[effOffIdx()] -= 2 * g_al.delta; ifRecenter(); updateMirror(); if (g_running) g_dev.setFrequency(hwLo()); saveSettings(); g_al.meas = 3; return; }
    }
    alignModeDone(W(L"écart %+.1f Hz → %+.1f Hz (%d porteuses).", g_al.err1, off, car));
}

'''
s = s[:a] + new + s[b:]

# les boutons de la fenetre de reglages
s = s.replace('FormField::Button(L"Réalignement automatique", [&] { g_alignWant = true; return true; }) };',
              'FormField::Button(L"Réalignement automatique (tous les modes, commande le poste)", [&] { g_alignWant = 2; return true; }),\n        FormField::Button(L"Réalignement rapide (mode en cours seulement)", [&] { g_alignWant = 1; return true; }) };')
s = s.replace('static bool g_alignWant = false;', 'static int g_alignWant = 0;')
s = s.replace('    if (g_alignWant) { g_alignWant = false; alignStart(); }\n}', '    if (g_alignWant) { int w = g_alignWant; g_alignWant = 0; alignStart(w == 2); }\n}')
# declenchement d'essai : COLIBRI_ALIGN = complet ; COLIBRI_ALIGNQ = rapide
old = s[s.index('        { static bool alInit = false;'):s.index('          if (alf[0] && g_running && !g_al.on && GetTickCount() - alT0 > 10000) { std::wstring fn = alf; alf[0] = 0; alignStart(); g_al.outFile = fn; } }') + len('          if (alf[0] && g_running && !g_al.on && GetTickCount() - alT0 > 10000) { std::wstring fn = alf; alf[0] = 0; alignStart(); g_al.outFile = fn; } }')]
new2 = '''        { static bool alInit = false; static wchar_t alf[MAX_PATH] = {}, alq[MAX_PATH] = {}; static DWORD alT0 = 0; if (!alInit) { alInit = true; GetEnvironmentVariableW(L"COLIBRI_ALIGN", alf, MAX_PATH); GetEnvironmentVariableW(L"COLIBRI_ALIGNQ", alq, MAX_PATH); alT0 = GetTickCount(); }
          if ((alf[0] || alq[0]) && g_running && !g_al.on && GetTickCount() - alT0 > 10000) { bool full = alf[0] != 0; std::wstring fn = full ? alf : alq; alf[0] = alq[0] = 0; alignStart(full, fn); } }'''
s = s.replace(old, new2, 1)
open(p, 'w', encoding='utf-8').write(s)
print('alignfull ok')
