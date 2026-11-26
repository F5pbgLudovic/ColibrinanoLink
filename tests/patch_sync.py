p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b, n=1):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, n)

# ================= 1. zoom lineaire (curseur continu) =================
rep('static int g_step = 1000, g_zoom = 1;', 'static int g_step = 1000; static double g_zoom = 1;')
rep('[] { int k = 0, z = g_zoom; while (z > 1) { z >>= 1; k++; } return (double)k; }, [](double v) { int k = (int)(v + 0.5); int nz = 1 << k; if (nz != g_zoom) { g_zoom = nz; g_viewC = (nz == 1) ? g_lo : g_rxHz; } }, 0, 9);',
    '[] { return (g_zoom - 1.0) / 511.0; }, [](double v) { double nz = v < 0.002 ? 1.0 : 1.0 + v * 511.0; if (fabs(nz - g_zoom) > 1e-9) { g_zoom = nz; g_viewC = (nz <= 1.0) ? g_lo : g_rxHz; } }, 0, 1);')
rep('[] { int k = 0, z = (int)g_afZoom; while (z > 1) { z >>= 1; k++; } return (double)k; }, [](double v) { g_afZoom = (double)(1 << (int)(v + 0.5)); }, 0, 3);',
    '[] { return (g_afZoom - 1.0) / 7.0; }, [](double v) { g_afZoom = v < 0.002 ? 1.0 : 1.0 + v * 7.0; }, 0, 1);')
s = s.replace('g_zoom /= 2;', 'g_zoom = std::max(1.0, g_zoom / 2);')
rep('wi(L"zoom", g_zoom);', 'wd(L"zoom", g_zoom);')
rep('g_zoom = (int)ri(L"zoom", 1);', 'g_zoom = rd(L"zoom", 1); if (g_zoom < 1 || g_zoom > 512) g_zoom = 1;')
k = open(r'J:\claude\colibrinano\src\keys.inc', encoding='utf-8').read()
k = k.replace('int z = 1; while (z < 512 && (double)ColibriDevice::rateHz(g_rateCode) / z > v * 1000.0 * 1.4) z *= 2; g_zoom = z; g_viewC = z == 1 ? g_lo : g_rxHz;',
              'double z = std::max(1.0, std::min(512.0, (double)ColibriDevice::rateHz(g_rateCode) / (v * 1000.0))); g_zoom = z; g_viewC = z <= 1.0 ? g_lo : g_rxHz;')
k = k.replace('g_zoom /= 2;', 'g_zoom = std::max(1.0, g_zoom / 2);')

# ================= 2. Sync =================
rep('static double g_rfSplit = 0.79,', 'static bool g_sync = true;   // Sync : reception = emetteur (frequence, mode) ; coupe = libre, rien n\'est envoye au poste\nstatic double g_rfSplit = 0.79,')
rep('B_AGCCYC, B_PAUSE,', 'B_AGCCYC, B_SYNC, B_MUTEPTT, B_PAUSE,')
# ecritures vers le poste seulement si Sync actif
rep('''    if (g_ifMode && g_hrlOn && g_hrlConn) {          // la reception reste calee sur celle du poste
        if (!g_hrlCtl) {''', '''    if (!g_sync) {      // Sync coupe : accord libre dans la bande visible, aucune commande envoyee au poste
        double fs0 = ColibriDevice::rateHz(g_rateCode); if (g_ifMode) f = clampf(f, g_lo - 0.36 * fs0, g_lo + 0.36 * fs0);
        setRx(f); return;
    }
    if (g_ifMode && g_hrlOn && g_hrlConn) {          // la reception reste calee sur celle du poste
        if (!g_hrlCtl) {''')
rep('    if (g_hrlCtl && g_hrlConn) g_setFreqReq = (long long)llround(f);\n}', '    if (g_sync && g_hrlCtl && g_hrlConn) g_setFreqReq = (long long)llround(f);\n}')
rep('    if (g_hrlCtl && g_hrlConn) { g_setFreqReq = (long long)f; std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(bd.mode); }', '    if (g_sync && g_hrlCtl && g_hrlConn) { g_setFreqReq = (long long)f; std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(bd.mode); }')
rep('userTune(m.f); if (g_hrlCtl && g_hrlConn) {', 'userTune(m.f); if (g_sync && g_hrlCtl && g_hrlConn) {')
rep('layoutAll(); if (g_hrlCtl && g_hrlConn) { std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(id - B_MODE); }', 'layoutAll(); if (g_sync && g_hrlCtl && g_hrlConn) { std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(id - B_MODE); }')
# suivi du poste : l'axe suit toujours le poste ; l'accord et le mode ne suivent qu'avec Sync
rep('''        g_lastRadio = f;
        if (g_ifMode) { g_dial = (double)f; g_tuneOff = 0; ifRecenter(); updateMirror(); }''',
    '''        g_lastRadio = f;
        if (!g_sync) {   // Sync coupe : l'axe suit le poste (pour rester juste) mais l'accord reste ou il est
            if (g_ifMode) { double keep = g_rxHz, fs0 = ColibriDevice::rateHz(g_rateCode); g_dial = (double)f; g_tuneOff = keep - g_dial; if (fabs(g_dial + g_tuneOff - (g_dial - ifAxisOff())) > 0.40 * fs0) g_tuneOff = 0; ifRecenter(); updateMirror(); }
        }
        else if (g_ifMode) { g_dial = (double)f; g_tuneOff = 0; ifRecenter(); updateMirror(); }''')
rep('    if (md != g_lastRadioMode) { g_lastRadioMode = md;', '    if (md != g_lastRadioMode) { g_lastRadioMode = md; if (!g_sync) return;')
# boutons Sync et Mute PTT (ligne a mi-distance entre la rangee d'enregistrement et NR)
rep('    add(cx + 250, y0 + 160, 34, 20, L"Dir", B_RECDIR, 1);', '    add(cx + 250, y0 + 160, 34, 20, L"Dir", B_RECDIR, 1);\n    add(cx, y0 + 199, 56, 20, L"Sync", B_SYNC, 3); add(cx + 62, y0 + 199, 74, 20, L"Mute PTT", B_MUTEPTT, 3);')
rep('if (id == B_EQ) return g_eqOn;', 'if (id == B_SYNC) return g_sync; if (id == B_MUTEPTT) return g_muteOnTx; if (id == B_EQ) return g_eqOn;')
rep('    else if (id == B_STOPREC) {', '''    else if (id == B_SYNC) { g_sync = !g_sync; if (g_sync) { g_lastRadio = 0; g_lastRadioMode.clear(); g_tuneOff = 0; applyRadioState(); } g_status = g_sync ? L"Sync : la réception reprend la fréquence et le mode de l'émetteur" : L"Sync coupé : accord libre, rien n'est envoyé à l'émetteur"; }
    else if (id == B_MUTEPTT) { g_muteOnTx = !g_muteOnTx; }
    else if (id == B_STOPREC) {''')
# persistance
rep('wd(L"zoom", g_zoom);', 'wd(L"zoom", g_zoom); wi(L"sync", g_sync ? 1 : 0);')
rep('g_zoom = rd(L"zoom", 1);', 'g_sync = ri(L"sync", 1) != 0; g_zoom = rd(L"zoom", 1);')
# infos d'enregistrement a droite des boutons Sync / Mute PTT
rep('txt(dc, 138, R_bot.top + 197, W(L"Time=', 'txt(dc, 284, R_bot.top + 197, W(L"Time=')
rep('txt(dc, 138, R_bot.top + 217, ps ? L"Recording: Paused"', 'txt(dc, 284, R_bot.top + 217, ps ? L"Recording: Paused"')
open(p, 'w', encoding='utf-8').write(s)
open(r'J:\claude\colibrinano\src\keys.inc', 'w', encoding='utf-8').write(k)
print('sync ok')
