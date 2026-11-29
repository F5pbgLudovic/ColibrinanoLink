// Essai hors ligne du mode FM large (WFM) du Receiver : signal FM synthetique (porteuse a 0 Hz, deviation 50 kHz, tons 1 kHz / 10 kHz / 18 kHz),
// on mesure l'amplitude de l'audio demodule par tone et on verifie que le FM etroit (WFM coupe) n'a pas change.
// Compilation : cl /EHsc /O2 /std:c++17 /utf-8 tests\wfm_test.cpp src\dsp.cpp src\dnr.cpp /Fe:tests\wfm_test.exe
#define NOMINMAX
#include "../src/dsp.h"
#include <cstdio>
#include <cmath>
#include <vector>
static double tone(const std::vector<float>& a, double f, double fs) { double c = 0, s = 0; for (size_t i = 0; i < a.size(); i++) { double w = 2 * 3.14159265358979 * f * i / fs; c += a[i] * cos(w); s += a[i] * sin(w); } return 2 * sqrt(c * c + s * s) / a.size(); }
// le rythme audio est asservi au remplissage (personne ne vide l'anneau ici) : la frequence mesuree derive de 1 % au plus, on cherche donc le pic
static double tonePk(const std::vector<float>& a, double f, double fs) { double m = 0; for (double g = f * 0.985; g <= f * 1.015; g += f * 0.0005) m = std::max(m, tone(a, g, fs)); return m; }
static void run(int fs, bool wfm, double tf, double dev, double* amp, double* amp18) {
    Receiver rx; rx.setInputRate(fs); rx.mode = M_FM; rx.wfm = wfm; rx.bwLo = 0; rx.bwHi = wfm ? 90000.f : 7500.f; rx.agcMode = 0; rx.volume = 0.7f;
    const int N = fs * 2; std::vector<float> iq(2 * 4096); double ph = 0; long done = 0; std::vector<float> all;
    while (done < N) {
        for (int i = 0; i < 4096; i++) { double t = (double)(done + i) / fs; ph += 2 * 3.14159265358979 * dev * sin(2 * 3.14159265358979 * tf * t) / tf / fs * 0 ; double inst = dev * cos(2 * 3.14159265358979 * tf * t); ph += 2 * 3.14159265358979 * inst / fs; iq[2 * i] = (float)(0.3 * cos(ph)); iq[2 * i + 1] = (float)(0.3 * sin(ph)); }
        rx.process(iq.data(), 4096); done += 4096;
    }
    std::vector<float> a(48000); rx.afSnapshot(a.data(), 48000);   // derniere seconde d'audio a 48 kHz
    { double mx = 0; for (float v : a) mx = std::max(mx, (double)fabs(v)); printf("  [max audio %.4f, sMeter %.1f]\n", mx, rx.sMeterDb.load()); }
    *amp = tonePk(a, tf, 48000.0); *amp18 = tonePk(a, 18000.0, 48000.0);
}
int main() {
    int fails = 0;
    const int rates[] = { 192000, 384000, 1536000 };
    for (int fs : rates) {
        double a1, a10, a15, x;
        run(fs, true, 1000, 50000, &a1, &x); run(fs, true, 10000, 50000, &a10, &x); run(fs, true, 18000, 50000, &a15, &x);
        printf("WFM fs=%d : 1 kHz = %.3f, 10 kHz = %.3f (%.1f dB), 18 kHz = %.3f (%.1f dB)\n", fs, a1, a10, 20 * log10(a10 / a1), a15, 20 * log10(a15 / a1));
        if (a1 < 0.05) { printf("  ECHEC : audio trop faible\n"); fails++; }
        if (20 * log10(a15 / a1) > -20) { printf("  ECHEC : 18 kHz non attenue\n"); fails++; }
        double n1, n2; run(fs, false, 1000, 3000, &n1, &n2);
        printf("FM etroite fs=%d : 1 kHz (dev 3 kHz) = %.3f\n", fs, n1);
        if (n1 < 0.1) { printf("  ECHEC : FM etroite\n"); fails++; }
    }
    printf(fails ? "ECHEC (%d)\n" : "OK\n", fails); return fails ? 1 : 0;
}
