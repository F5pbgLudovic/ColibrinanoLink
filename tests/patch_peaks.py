p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# outil de mesure cache : COLIBRI_PEAKS=fichier -> apres ~12 s d'ecoute, ecrit les raies du spectre RF (frequence absolue d'apres l'axe affiche) puis ferme
rep('static void updateSpectrum() {',
    '''static void dumpPeaks(const wchar_t* path) {
    FILE* f = _wfopen(path, L"w"); if (!f) return;
    double fs = ColibriDevice::rateHz(g_rateCode); int N = g_fftN;
    fprintf(f, "g_lo=%.1f g_dial=%.1f g_rxHz=%.1f radioA=%lld radioB=%lld mode=%d fs=%.0f N=%d ifShift=%.1f mirror=%d ifAxisOff=%.1f\\n", g_lo, g_dial, g_rxHz, (long long)g_radioHz.load(), (long long)g_radioHzB.load(), g_rx.mode.load(), fs, N, g_rx.ifShift.load(), g_rx.invert ? 1 : 0, ifAxisOff());
    for (int k = 50; k < N / 2 * 2 - 50; k++) {
        float v = g_sm[k]; if (!(v >= g_sm[k - 1] && v > g_sm[k + 1] && v >= g_sm[k - 2] && v > g_sm[k + 2])) continue;
        double fr = g_lo + ((double)k / N - 0.5) * fs; if (fabs(fr - g_lo) > 0.42 * fs) continue;
        std::vector<float> nb; for (int d = 6; d <= 30; d++) { nb.push_back(g_sm[k - d]); nb.push_back(g_sm[k + d]); } std::sort(nb.begin(), nb.end()); float med = nb[nb.size() / 2];
        if (v - med < 18.f) continue;
        double a = g_sm[k - 1], b = v, c = g_sm[k + 1], den = a - 2 * b + c, dl = fabs(den) > 1e-9 ? 0.5 * (a - c) / den : 0.0; fr = g_lo + (((double)k + dl) / N - 0.5) * fs;
        fprintf(f, "%.1f %.1f %.1f\\n", fr, v, v - med);
    }
    fclose(f);
}
static void updateSpectrum() {''')
rep('        applyRadioState(); memAutoTick(); updateSpectrum(); InvalidateRect(h, nullptr, FALSE);',
    '        applyRadioState(); memAutoTick(); updateSpectrum(); InvalidateRect(h, nullptr, FALSE);\n'
    '        { static wchar_t pk[MAX_PATH] = {}; static bool pkInit = false; static DWORD pkT0 = 0; if (!pkInit) { pkInit = true; GetEnvironmentVariableW(L"COLIBRI_PEAKS", pk, MAX_PATH); pkT0 = GetTickCount(); }\n'
    '          if (pk[0] && g_running && GetTickCount() - pkT0 > 14000) { dumpPeaks(pk); pk[0] = 0; PostMessageW(h, WM_CLOSE, 0, 0); } }')
open(p, 'w', encoding='utf-8').write(s)
print('peaks ok')
