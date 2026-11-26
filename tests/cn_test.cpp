// Test du pilote direct : cn_test.exe <code_debit 1..7> <freq_Hz> [secondes]
#include "../src/colibri.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <vector>
#include <complex>
#include <mutex>
typedef std::complex<double> cd;
static void fft(std::vector<cd>& a) {
    size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { double ang = -2 * 3.14159265358979 / len; cd wl(cos(ang), sin(ang));
        for (size_t i = 0; i < n; i += len) { cd w(1); for (size_t j = 0; j < len / 2; j++) { cd u = a[i+j], v = a[i+j+len/2] * w; a[i+j] = u + v; a[i+j+len/2] = u - v; w *= wl; } } }
}
int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    int code = argc > 1 ? atoi(argv[1]) : 2; double f = argc > 2 ? atof(argv[2]) : 7100000; int secs = argc > 3 ? atoi(argv[3]) : 2;
    ColibriDevice dev; std::string err;
    if (!dev.open(err)) { printf("OUVERTURE: %s\n", err.c_str()); return 1; }
    printf("ouverte. debit %d Hz, frequence %.0f Hz\n", ColibriDevice::rateHz(code), f);
    std::vector<float> all; std::mutex mu; DWORD t0 = GetTickCount(); DWORD tfirst = 0;
    bool ok = dev.start(code, f, [&](const float* iq, int n) { std::lock_guard<std::mutex> l(mu); if (!tfirst) tfirst = GetTickCount() - t0; if (all.size() < 40000000) all.insert(all.end(), iq, iq + 2 * n); }, err);
    if (!ok) { printf("START: %s\n", err.c_str()); return 1; }
    Sleep(secs * 1000);
    dev.stop();
    std::lock_guard<std::mutex> l(mu);
    size_t ns = all.size() / 2;
    printf("pertes/resync=%llu\n", (unsigned long long)dev.overruns()); printf("echantillons: %zu en %d s (%.0f /s), 1er bloc apres %lu ms, octets=%llu\n", ns, secs, ns / (double)secs, (unsigned long)tfirst, (unsigned long long)dev.bytesRead());
    if (ns < 65536) { printf("pas assez de donnees\n"); return 2; }
    FILE* fo = fopen("capture.f32", "wb"); fwrite(all.data(), 4, all.size(), fo); fclose(fo);
    const int N = 16384; std::vector<double> ps(N, 0); int blocks = 0;
    for (size_t s = ns / 2; s + N <= ns && blocks < 40; s += N, blocks++) {
        std::vector<cd> a(N); for (int i = 0; i < N; i++) { double w = 0.5 - 0.5 * cos(2 * 3.14159265358979 * i / N); a[i] = cd(all[2*(s+i)] * w, all[2*(s+i)+1] * w); }
        fft(a); for (int i = 0; i < N; i++) ps[i] += std::norm(a[i]);
    }
    double rate = ColibriDevice::rateHz(code), mean = 0; for (double v : ps) mean += v; mean /= N;
    printf("moyenne puissance spectre = %.1f dB (rel)\n", 10 * log10(mean / blocks + 1e-30));
    // 12 plus forts pics
    std::vector<int> idx(N); for (int i = 0; i < N; i++) idx[i] = i;
    for (int k = 0; k < 12; k++) { int best = -1; double bv = 0; for (int i = 0; i < N; i++) { bool nr = false; for (int j = 0; j < k; j++) if (abs(idx[j] - i) < 20) nr = true; if (!nr && ps[i] > bv) { bv = ps[i]; best = i; } } if (best < 0) break; idx[k] = best;
        double off = ((best < N / 2) ? best : best - N) * rate / N; printf("  pic %2d : %+10.1f Hz  (RF = %.4f MHz)  %.1f dB (vs moyenne %.1f)\n", k, off, (f + off) / 1e6, 10 * log10(bv / blocks + 1e-30), 10 * log10(bv / mean)); }
    return 0;
}
