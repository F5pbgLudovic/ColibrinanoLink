// Essai hors ligne du convertisseur numerique de la source RX888 (aucune carte) : signaux synthetiques a 61,44 MHz et 122,88 MHz.
// Compiler : cl /nologo /EHsc /O2 /MT /std:c++17 /I..\src rx888ddc_test.cpp ..\src\rx888.cpp /link setupapi.lib winhttp.lib advapi32.lib
#include "rx888.h"
#include <math.h>
#include <stdio.h>
#include <complex>
#include <vector>
#include <chrono>
typedef std::complex<double> C;
static void fft(std::vector<C>& a) { size_t n = a.size(); for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { double ang = -2 * 3.14159265358979323846 / (double)len; C w(cos(ang), sin(ang)); for (size_t i = 0; i < n; i += len) { C u = 1; for (size_t k = 0; k < len / 2; k++) { C x = a[i + k], y = a[i + k + len / 2] * u; a[i + k] = x + y; a[i + k + len / 2] = x - y; u *= w; } } } }
struct Tone { double f, amp; };
static bool run(double clk, int rate, double fc, std::vector<Tone> tones, std::vector<double> expectHz, double expectAmp, const char* name) {
    Rx888Ddc d; if (!d.init(clk, rate)) { printf("%s : init impossible\n", name); return false; } d.setFrequency(fc);
    const int N = 1 << 21; std::vector<int16_t> x(N); // ~34 ms
    std::vector<float> out; std::vector<float> tmp(N / 8 + 512); double ph[8] = {}; double dph[8]; for (size_t k = 0; k < tones.size(); k++) dph[k] = 2 * 3.14159265358979323846 * tones[k].f / clk;
    long done = 0; const int BLK = 65536; long total = (long)(clk * 0.12);   // 120 ms
    while (done < total) { for (int i = 0; i < BLK; i++) { double v = 300; for (size_t k = 0; k < tones.size(); k++) { v += tones[k].amp * cos(ph[k]); ph[k] += dph[k]; } x[i] = (int16_t)floor(v + 0.5); }
        float pk; int n = d.process(x.data(), BLK, tmp.data(), &pk); out.insert(out.end(), tmp.begin(), tmp.begin() + 2 * n); done += BLK; }
    size_t Nf = 1; while (Nf * 2 <= out.size() / 2 / 2) Nf *= 2; size_t off = out.size() / 2 - Nf;   // fin du signal (apres le regime transitoire)
    std::vector<C> a(Nf); for (size_t i = 0; i < Nf; i++) { double w = 0.5 - 0.5 * cos(2 * 3.14159265358979323846 * i / (Nf - 1)); a[i] = C(out[2 * (off + i)], out[2 * (off + i) + 1]) * w; } fft(a);
    std::vector<double> m(Nf); size_t pk = 0; for (size_t k = 0; k < Nf; k++) { m[k] = abs(a[k]) * 2.0 / Nf; if (m[k] > m[pk]) pk = k; }   // amplitude (fenetre de Hann : 0,5)
    double f = pk * (double)rate / Nf; if (f > rate / 2.0) f -= rate;
    bool ok = false; for (double e : expectHz) if (fabs(f - e) < 2.0 * rate / Nf) ok = true;
    double ampOk = fabs(m[pk] - expectAmp) / expectAmp < 0.15;
    // plus forte raie hors de la raie attendue (a plus de 20 bins)
    double sp = 0; for (size_t k = 0; k < Nf; k++) { long dk = (long)k - (long)pk; if (dk < 0) dk = -dk; if (std::min<long>(dk, (long)Nf - dk) > 20 && m[k] > sp) sp = m[k]; }
    printf("%-34s pic %+9.1f Hz (attendu %s), amplitude %.4f (attendu %.4f), plus forte autre raie %.1f dB  -> %s\n", name, f, ok ? "OK" : "FAUX", m[pk], expectAmp, 20 * log10(sp / m[pk] + 1e-12), ok && ampOk ? "OK" : "ECHEC");
    return ok && ampOk;
}
int main() {
    bool ok = true; double A = 8000, e = A / 32768.0;
    ok &= run(61.44e6, 192000, 7.1e6, { {7.105e6, A} }, { 5000 }, e, "61,44 MHz -> 192k, +5 kHz");
    ok &= run(61.44e6, 192000, 7.1e6, { {7.095e6, A} }, { -5000 }, e, "61,44 MHz -> 192k, -5 kHz");
    ok &= run(61.44e6, 192000, 7.1e6, { {7.105e6, A}, {7.1e6 + 120e3, A} }, { 5000 }, e, "192k, + raie a 120 kHz (rejetee)");
    ok &= run(61.44e6, 96000, 14.2e6, { {14.2e6 - 20e3, A} }, { -20000 }, e, "61,44 MHz -> 96k, -20 kHz");
    ok &= run(61.44e6, 1536000, 3.7e6, { {3.7e6 + 300e3, A} }, { 300000 }, e, "61,44 MHz -> 1536k, +300 kHz");
    ok &= run(61.44e6, 2560000, 28.5e6, { {28.5e6 + 900e3, A} }, { 900000 }, e * 1.0, "61,44 MHz -> 2560k, +900 kHz");
    ok &= run(122.88e6, 384000, 50.1e6, { {50.1e6 + 40e3, A} }, { 40000 }, e, "122,88 MHz -> 384k, +40 kHz");
    // vitesse : 61,44 Mech/s de bruit en un temps mesure
    { Rx888Ddc d; d.init(61.44e6, 1536000); d.setFrequency(7.1e6); std::vector<int16_t> x(1 << 20); for (auto& v : x) v = (int16_t)((rand() % 2001) - 1000); std::vector<float> o((1 << 20) / 8 + 512); float pk;
      auto t0 = std::chrono::high_resolution_clock::now(); long n = 0; for (int i = 0; i < 64; i++) n += (1 << 20), d.process(x.data(), 1 << 20, o.data(), &pk); double s = std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - t0).count();
      printf("vitesse : %.1f Mech/s traites (temps reel = 61,44) -> charge d'un coeur : %.0f %%\n", n / s / 1e6, 61.44e6 / (n / s) * 100.0); }
    printf(ok ? "TOUT OK\n" : "ECHEC\n"); return ok ? 0 : 1;
}
