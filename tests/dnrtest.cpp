// Essai hors ligne de dnr.cpp : coherence (1 echantillon / blocs), retard, reduction de bruit / de raie, absence de NaN.
#include "../src/dnr.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <vector>
#include <chrono>
static double gauss() { double s = 0; for (int i = 0; i < 12; i++) s += rand() / (double)RAND_MAX; return s - 6; }
static double goertzel(const std::vector<float>& x, size_t a, size_t b, double f, double fs) {
    double w = 2 * 3.14159265358979 * f / fs, c = 2 * cos(w), s0 = 0, s1 = 0, s2 = 0;
    for (size_t i = a; i < b; i++) { s0 = x[i] + c * s1 - s2; s2 = s1; s1 = s0; }
    double p = s1 * s1 + s2 * s2 - c * s1 * s2; return 10 * log10(p / ((b - a) * (b - a) / 4.0) + 1e-20);
}
static double rms(const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; i++) s += (double)x[i] * x[i]; return sqrt(s / (b - a)); }
static std::vector<float> run(FxCore* c, const std::vector<float>& x, int blk, double* secs) {
    std::vector<float> y(x.size()); auto t0 = std::chrono::steady_clock::now();
    for (size_t p = 0; p < x.size(); p += blk) { int n = (int)std::min((size_t)blk, x.size() - p); c->process(&x[p], n, &y[p]); }
    *secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); return y;
}
static int lagOf(const std::vector<float>& x, const std::vector<float>& y, int maxLag) {
    int best = 0; double bv = -1e30; size_t a = x.size() / 2, n = 24000;
    for (int L = 0; L <= maxLag; L++) { double s = 0; for (size_t i = a; i < a + n; i++) s += (double)x[i] * y[i + L]; if (s > bv) { bv = s; best = L; } }
    return best;
}
int main() {
    const int fs = 48000, T = 10 * fs; std::vector<float> noise(T), speech(T), mix(T), tone(T);
    srand(1);
    for (int i = 0; i < T; i++) {
        double t = (double)i / fs, env = 0.5 + 0.5 * sin(2 * 3.14159265 * 3.0 * t), v = 0;
        for (int h = 1; h <= 12; h++) v += sin(2 * 3.14159265 * 140.0 * h * t) / h;
        speech[i] = (float)(0.12 * env * v); noise[i] = (float)(0.03 * gauss()); mix[i] = speech[i] + noise[i]; tone[i] = mix[i] + (float)(0.15 * sin(2 * 3.14159265 * 1000.0 * t));
    }
    const char* dn[4] = { "", "IA RNNoise", "Wiener", "MMSE-LSA" };
    for (int t = 1; t <= 3; t++) for (int lvl : { 3, 10 }) {
        double s1, s2, s3; FxCore* a = makeDnr(t, fs); a->setLevel(lvl); FxCore* b = makeDnr(t, fs); b->setLevel(lvl); FxCore* c = makeDnr(t, fs); c->setLevel(lvl);
        auto y1 = run(a, mix, 1, &s1), y2 = run(b, mix, 480, &s2), yn = run(c, noise, 64, &s3);
        double maxd = 0; for (size_t i = 0; i < y1.size(); i++) maxd = std::max(maxd, (double)fabsf(y1[i] - y2[i]));
        bool nan = false; for (float v : y1) if (v != v) nan = true;
        printf("DNR %-10s niv %2d : retard annonce %.1f ms, mesure %.1f ms ; bruit seul %.1f dB ; ecart 1/480 %.2g ; NaN %d ; cpu %.1f %% temps reel\n", dn[t], lvl, a->delaySamples() * 1000 / fs, lagOf(mix, y1, 3000) * 1000.0 / fs,
            20 * log10(rms(yn, T / 2, T) / rms(noise, T / 2, T)), maxd, nan ? 1 : 0, 100 * s1 / 10.0);
        delete a; delete b; delete c;
    }
    const char* fn[4] = { "", "d'origine", "adaptatif", "spectral" };
    for (int t = 1; t <= 3; t++) for (int lvl : { 3, 10 }) {
        double s1; FxCore* a = makeDnf(t, fs); a->setLevel(lvl); auto y1 = run(a, tone, 1, &s1);
        FxCore* b = makeDnf(t, fs); b->setLevel(lvl); double s2; auto y2 = run(b, tone, 480, &s2); double maxd = 0; for (size_t i = 0; i < y1.size(); i++) maxd = std::max(maxd, (double)fabsf(y1[i] - y2[i]));
        bool nan = false; for (float v : y1) if (v != v) nan = true;
        printf("DNF %-10s niv %2d : retard annonce %.1f ms ; raie 1 kHz %.1f dB -> %.1f dB (apres 6 s) ; parole 280 Hz %.1f -> %.1f dB ; ecart 1/480 %.2g ; NaN %d ; cpu %.1f %%\n", fn[t], lvl, a->delaySamples() * 1000 / fs,
            goertzel(tone, 6 * fs, 10 * fs, 1000, fs), goertzel(y1, 6 * fs, 10 * fs, 1000, fs), goertzel(tone, 6 * fs, 10 * fs, 280, fs), goertzel(y1, 6 * fs, 10 * fs, 280, fs), maxd, nan ? 1 : 0, 100 * s1 / 10.0);
        delete a; delete b;
    }
    return 0;
}
