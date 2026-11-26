#include "../src/dsp.h"
#include <stdio.h>
// Test du notch automatique : voix simulee (harmoniques, hauteur et enveloppe variables) + porteuses fixes
static double voiceSample(long i, double fs) {
    double t = i / fs; double f0 = 120 + 40 * sin(2 * PI * 0.7 * t); static double ph = 0; ph += 2 * PI * f0 / fs;
    double s = 0; for (int h = 1; h <= 25; h++) s += sin(h * ph) / h; double env = 0.5 + 0.5 * sin(2 * PI * 3.5 * t); return 0.15 * s * env;
}
int main() {
    const double fs = 48000;
    // 1) voix seule : distorsion
    { AutoNotch a; a.setRate(fs); double e = 0, d = 0; int maxAct = 0; static double ph0 = 0; (void)ph0;
      for (long i = 0; i < (long)(fs * 15); i++) { double v = voiceSample(i, fs), y = a.run(v); if (i > fs * 2) { e += v * v; d += (y - v) * (y - v); } maxAct = std::max(maxAct, a.activeCount()); }
      printf("1) voix seule : distorsion = %.3f %% (raies actives max %d)\n", 100 * d / e, maxAct); }
    // 2) voix + 1 puis 3 porteuses : residu et delai
    const double tones[3] = { 700.0, 1250.0, 2100.0 };
    for (int nt = 1; nt <= 3; nt++) {
        AutoNotch a; a.setRate(fs); long start = (long)(fs * 3); double eT = 0, eR = 0, eV = 0, eE = 0; double tDetect = -1; double blk = 0, blkT = 0; int blkN = 0; long t0 = start;
        for (long i = 0; i < (long)(fs * 10); i++) {
            double v = voiceSample(i, fs), tone = 0; if (i >= start) for (int k = 0; k < nt; k++) tone += 0.08 * sin(2 * PI * tones[k] * i / fs);
            double y = a.run(v + tone);
            if (i >= start) { double r = y - v; blk += r * r; blkT += tone * tone; if (++blkN >= 480) { if (tDetect < 0 && blk < 0.01 * blkT) tDetect = (double)(i - t0) / fs; blk = blkT = 0; blkN = 0; } }
            if (i > start + fs * 3) { eT += tone * tone; eR += (y - v) * (y - v); }
        }
        printf("2) voix + %d porteuse(s) : residu = %.2f %% de l'energie des porteuses, notch efficace (-20 dB) apres %.2f s, raies actives %d\n", nt, 100 * eR / eT, tDetect, a.activeCount());
    }
    // 3) porteuse qui derive (3 Hz/s) + 2 autres, voix : residu
    { AutoNotch a; a.setRate(fs); double eT = 0, eR = 0; double ph1 = 0, ph2 = 0, ph3 = 0;
      for (long i = 0; i < (long)(fs * 12); i++) { double t = i / fs; double v = voiceSample(i, fs); ph1 += 2 * PI * (900 + 3 * t) / fs; ph2 += 2 * PI * 1500.0 / fs; ph3 += 2 * PI * 2400.0 / fs;
        double tone = 0.07 * (sin(ph1) + sin(ph2) + sin(ph3)); double y = a.run(v + tone); if (t > 5) { eT += tone * tone; eR += (y - v) * (y - v); } }
      printf("3) 3 porteuses dont une qui derive : residu = %.2f %%\n", 100 * eR / eT); }
    return 0;
}
