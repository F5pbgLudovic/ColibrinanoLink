p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# ---- etat VFO ----
rep('static long long g_lastRadio = 0;', 'static std::atomic<long long> g_radioHzB{0}, g_setFreqBReq{0}; static long long g_lastRadioB = 0; static bool g_vfoB = false;   // VFO B du poste\nstatic long long g_lastRadio = 0;')
rep('B_AGCCYC, B_SYNC,', 'B_AGCCYC, B_VFO, B_SYNC,')

# ---- thread HamRadioLink : lecture des deux VFO, ecriture du VFO B ----
rep('            long long sf = g_setFreqReq.exchange(0);',
    '            long long sb = g_setFreqBReq.exchange(0);\n'
    '            if (sb > 0) { char b[96]; sprintf_s(b, "set frequencies-hz %lld %lld", (long long)g_radioHz.load(), sb); if (!hrlAsk(s, b, rep)) break; g_holdUntil = GetTickCount() + 700; }\n'
    '            long long sf = g_setFreqReq.exchange(0);')
rep('            if (!hrlAsk(s, "get frequency", rep)) break;\n            { long long f = _atoi64(rep.c_str()); if (f >= 10000 && (long)(GetTickCount() - g_holdUntil) > 0) g_radioHz = f; }',
    '            if (!hrlAsk(s, "get frequencies", rep)) break;\n'
    '            if (rep == "ERROR") { if (!hrlAsk(s, "get frequency", rep)) break; }\n'
    '            { size_t d = rep.find(\'-\', 1); long long fa = _atoi64(rep.c_str()), fb = (d == std::string::npos) ? fa : _atoi64(rep.c_str() + d + 1);\n'
    '              if (fa >= 10000 && (long)(GetTickCount() - g_holdUntil) > 0) { g_radioHz = fa; if (fb >= 10000) g_radioHzB = fb; } }')

# ---- suivi du poste (applyRadioState) ----
a = s.index('static void applyRadioState() {'); b = s.index('static const char* radioModeName')
s = s[:a] + '''static void applyRadioState() {
    g_rx.txMute = g_muteOnTx && g_hrlConn && g_txOn;
    if (!g_hrlConn || g_drag == 1) return;
    long long fa = g_radioHz, fb = g_radioHzB; if (fb < 10000) fb = fa;
    if (fa > 0 && (fa != g_lastRadio || fb != g_lastRadioB)) {
        g_lastRadio = fa; g_lastRadioB = fb;
        double want = g_vfoB ? (double)fb : (double)fa, fs0 = ColibriDevice::rateHz(g_rateCode);   // frequence d'accord suivie : VFO A ou VFO B du poste
        if (!g_sync) {   // Sync coupe : l'axe suit le poste (pour rester juste) mais l'accord reste ou il est
            if (g_ifMode) { double keep = g_rxHz; g_dial = (double)fa; g_tuneOff = keep - g_dial; if (fabs(g_dial + g_tuneOff - (g_dial - ifAxisOff())) > 0.40 * fs0) g_tuneOff = 0; ifRecenter(); updateMirror(); }
        }
        else if (g_ifMode) { g_dial = (double)fa; g_tuneOff = clampf(want - fa, -0.36 * fs0, 0.36 * fs0); ifRecenter(); updateMirror(); }   // l'axe est ancre sur le VFO A (sortie FI du poste)
        else { setLo(want); setRx(want); }
    }
    std::string md; { std::lock_guard<std::mutex> l(g_hrlMu); md = g_radioMode; }
    if (md != g_lastRadioMode) { g_lastRadioMode = md; if (!g_sync) return; bool lower; int k = mapMode(md, lower); if (k >= 0) { g_radioLower = lower; if (k != g_rx.mode.load()) { applyMode(k); layoutAll(); } else ifRecenter(); } }
}
''' + s[b:]

# ---- accord utilisateur : VFO B ----
rep('    if (g_ifMode && g_hrlOn && g_hrlConn) {          // la reception reste calee sur celle du poste',
    '    if (g_vfoB && g_hrlOn && g_hrlConn) {      // VFO B : l\'accord est celui du VFO B du poste (axe ancre sur le VFO A)\n'
    '        if (!g_hrlCtl) { g_status = L"Accord verrouillé sur le poste : activer « Piloter » pour accorder le poste depuis ici"; return; }\n'
    '        if (g_ifMode) { double fs0 = ColibriDevice::rateHz(g_rateCode); f = clampf(f, g_dial - 0.36 * fs0, g_dial + 0.36 * fs0); g_tuneOff = f - g_dial; ifRecenter(); updateMirror(); } else setRx(f);\n'
    '        g_setFreqBReq = (long long)llround(f); return;\n'
    '    }\n'
    '    if (g_ifMode && g_hrlOn && g_hrlConn) {          // la reception reste calee sur celle du poste')

# ---- bandes : tout passe par userTune (VFO A/B, Sync) ----
a = s.index('static void setBand(const MgrBand& bd) {'); b = s.index('static void setBandIdx')
s = s[:a] + '''static void setBand(const MgrBand& bd) {
    applyMode(bd.mode); layoutAll(); if (bd.step >= 1) g_step = bd.step;
    if (g_sync && g_hrlCtl && g_hrlConn) { std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(bd.mode); }
    userTune(bd.tune);
}
''' + s[b:]

# ---- disposition : plus de LO, « VFO A » cliquable ----
rep('SetRect(&R_loRow, cx + 97, y0 + 34, cx + 287, y0 + 72);', 'SetRect(&R_loRow, 0, 0, 0, 0);')
rep('g_labels.push_back({ cx - 2, y0 + 44, L"LO" }); g_labels.push_back({ cx + 28, y0 + 47, L"A" }); g_labels.push_back({ cx - 2, y0 + 79, L"Tune" });',
    'add(cx - 2, y0 + 74, 94, 30, L"VFO A", B_VFO, 12);')
rep('    fillR(dc, R_loRow, 0); drawFreqRow(dc, R_loRow, g_lo, RGB(185, 198, 235));\n', '')
# dessin du libelle VFO
rep('static void drawBtn(HDC dc, const Btn& b, bool hot) {\n    if (b.style == 10)',
    'static void drawBtn(HDC dc, const Btn& b, bool hot) {\n'
    '    if (b.style == 12) { txt(dc, b.r.left, b.r.top + 5, g_vfoB ? L"VFO B" : L"VFO A", hot ? RGB(255, 235, 60) : RGB(255, 255, 255), fMed); if (hot) lineD(dc, b.r.left, b.r.bottom - 4, b.r.left + 58, b.r.bottom - 4, RGB(255, 235, 60), 1); return; }\n'
    '    if (b.style == 10)')
# clic : bascule VFO A <-> VFO B
rep('    else if (id == B_SYNC) {',
    '    else if (id == B_VFO) {   // VFO A <-> VFO B : la frequence affichee est celle du VFO choisi\n'
    '        g_vfoB = !g_vfoB; long long fa = g_radioHz, fb = g_radioHzB; if (fb < 10000) fb = fa; double want = g_vfoB ? (double)fb : (double)fa;\n'
    '        if (fa > 0) { if (g_ifMode) { double fs0 = ColibriDevice::rateHz(g_rateCode); g_tuneOff = clampf(want - g_dial, -0.36 * fs0, 0.36 * fs0); ifRecenter(); updateMirror(); } else { setLo(want); setRx(want); } }\n'
    '        g_status = g_vfoB ? L"VFO B : accord = VFO B du poste" : L"VFO A : accord = VFO A du poste"; }\n'
    '    else if (id == B_SYNC) {')
open(p, 'w', encoding='utf-8').write(s)
print('vfo ok')
