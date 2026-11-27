// Essai hors ligne de la chaine Receiver (dsp.cpp) avec les DNR / DNF : signal USB synthetique (parole simulee + bruit + raie), retard ajoute, gain sur le bruit, absence de NaN.
#include "../src/dsp.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <vector>
#include <chrono>
static double gauss() { double s = 0; for (int i = 0; i < 12; i++) s += rand() / (double)RAND_MAX; return s - 6; }
struct Res { std::vector<float> a; double secs; };
static Res run(Receiver& rx, const std::vector<float>& iq, int n) {
    Res r; auto t0 = std::chrono::steady_clock::now(); const int blk = 4096; rx.audio.clear();
    for (int p = 0; p < n; p += blk) { int m = std::min(blk, n - p); rx.process(&iq[2 * (size_t)p], m); float v; while (rx.audio.pop(v)) r.a.push_back(v); }
    r.secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); return r;
}
static double rms(const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += (double)x[i] * x[i]; return sqrt(s / std::max<size_t>(1, b - a)); }
int main() {
    const int fs = 768000, secs = 8, n = fs * secs; std::vector<float> iqSig(2 * (size_t)n), iqNoise(2 * (size_t)n); srand(3);
    for (int i = 0; i < n; i++) {
        double t = (double)i / fs, env = 0.5 + 0.5 * sin(2 * 3.14159265 * 3.0 * t), v = 0;
        for (int h = 1; h <= 10; h++) v += sin(2 * 3.14159265 * 150.0 * h * t) / h;     // audio : harmoniques de 150 Hz (USB : porteuse a 0 Hz, audio positif)
        double a = 0.01 * env * v;   // composante analytique approchee : on met l'audio en bande laterale haute (cos + j sin)
        double ph = 0; for (int h = 1; h <= 10; h++) ph = 0;
        double re = 0, im = 0; for (int h = 1; h <= 10; h++) { double w = 2 * 3.14159265 * 150.0 * h * t; re += cos(w) / h; im += sin(w) / h; }
        double nz1 = 0.0015 * gauss(), nz2 = 0.0015 * gauss();
        iqSig[2 * (size_t)i] = (float)(0.01 * env * re + nz1 + 0.004 * cos(2 * 3.14159265 * 1000.0 * t)); iqSig[2 * (size_t)i + 1] = (float)(0.01 * env * im + nz2 + 0.004 * sin(2 * 3.14159265 * 1000.0 * t)); (void)a; (void)ph;
        iqNoise[2 * (size_t)i] = (float)nz1; iqNoise[2 * (size_t)i + 1] = (float)nz2;
    }
    struct Cfg { const char* name; bool nr; int nrT; bool dn; int dnT; } cfgs[] = {
        { "Aucun traitement", false, 0, false, 0 }, { "NR actuel (ALE)", true, 0, false, 0 }, { "NR IA (RNNoise)", true, 1, false, 0 }, { "NR Wiener", true, 2, false, 0 }, { "NR MMSE-LSA", true, 3, false, 0 },
        { "ANotch actuel", false, 0, true, 0 }, { "DNF d'origine", false, 0, true, 1 }, { "DNF adaptatif", false, 0, true, 2 }, { "DNF spectral", false, 0, true, 3 } };
    double base = 0;
    for (auto& c : cfgs) {
        Receiver rx; rx.audioRate = 48000; rx.setInputRate(fs); rx.mode = M_USB; rx.bwLo = 300; rx.bwHi = 2700; rx.agcMode = 0; rx.agcThreshDb = -60; rx.volume = 1.0f; rx.offsetHz = 0;
        rx.nrOn = c.nr; rx.nrType = c.nrT; rx.nrLevel = 8; rx.nrAmount = 1.0f; rx.anotchOn = c.dn; rx.dnfType = c.dnT; rx.dnfLevel = 8;
        Res r = run(rx, iqSig, n); Receiver rn; rn.audioRate = 48000; rn.setInputRate(fs); rn.mode = M_USB; rn.bwLo = 300; rn.bwHi = 2700; rn.agcMode = 0; rn.agcThreshDb = -60; rn.volume = 1.0f; rn.offsetHz = 0;
        rn.nrOn = c.nr; rn.nrType = c.nrT; rn.nrLevel = 8; rn.nrAmount = 1.0f; rn.anotchOn = c.dn; rn.dnfType = c.dnT; rn.dnfLevel = 8; Res q = run(rn, iqNoise, n);
        bool nan = false; for (float v : r.a) if (v != v) nan = true;
        size_t a = r.a.size() / 2, b = r.a.size(); double s = rms(r.a, a, b), nz = rms(q.a, a, b); if (&c == &cfgs[0]) base = nz;
        printf("%-18s : audio %.4f ; bruit seul %.4f (%.1f dB vs sans) ; retard annonce %.1f ms ; NaN %d ; cpu total %.1f %% temps reel\n", c.name, s, nz, 20 * log10(nz / base), rx.fxDelayMs(), nan ? 1 : 0, 100 * r.secs / secs);
    }
    return 0;
}
