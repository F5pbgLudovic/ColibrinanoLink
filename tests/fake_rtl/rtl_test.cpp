// Essai hors ligne de la source RTL-SDR avec la fausse rtlsdr.dll : cadences, frequence/signe des raies, ATT, arret.
#include "rtl.h"
#include <stdio.h>
#include <math.h>
#include <complex>
#include <vector>
#include <mutex>
typedef std::complex<double> C;
static void fft(std::vector<C>& a) { size_t n = a.size(); for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { double ang = -2 * 3.14159265358979323846 / (double)len; C w(cos(ang), sin(ang)); for (size_t i = 0; i < n; i += len) { C u = 1; for (size_t k = 0; k < len / 2; k++) { C x = a[i + k], y = a[i + k + len / 2] * u; a[i + k] = x + y; a[i + k + len / 2] = x - y; u *= w; } } } }
int main() {
    int rates[7] = { 96000, 192000, 384000, 768000, 1536000, 1920000, 2560000 }; bool ok = true;
    RtlDevice d; std::string err; if (!d.open(err)) { printf("open : %s\n", err.c_str()); return 1; } printf("info : %s | modele %s\n", d.info.c_str(), d.model().c_str());
    for (int code = 1; code <= 7; code++) {
        std::vector<float> got; std::mutex mu; if (!d.start(code, 144.8e6, [&](const float* iq, int n) { std::lock_guard<std::mutex> l(mu); got.insert(got.end(), iq, iq + 2 * n); }, err)) { printf("start : %s\n", err.c_str()); return 1; }
        Sleep(900); d.setAttenuation(-10.0); Sleep(100); d.stop(); int rate = rates[code - 1];
        size_t pairs = got.size() / 2; size_t N = 1; while (N * 2 <= pairs / 2) N *= 2; size_t off = pairs - N;
        std::vector<C> a(N); for (size_t i = 0; i < N; i++) { double w = 0.5 - 0.5 * cos(2 * 3.14159265358979323846 * i / (N - 1)); a[i] = C(got[2 * (off + i)], got[2 * (off + i) + 1]) * w; } fft(a);
        size_t pk = 0; std::vector<double> m(N); for (size_t k = 0; k < N; k++) { m[k] = abs(a[k]); if (m[k] > m[pk]) pk = k; }
        double f = pk * (double)rate / N; if (f > rate / 2.0) f -= rate; double amp = m[pk] * 2.0 / N / (0.5) ;
        // la raie de +100 kHz n'existe que si elle est dans la bande (|f| < 0,4 x cadence) ; sinon elle est rejetee et on cherche l'autre / le bruit
        bool in100 = 100e3 < 0.4 * rate, in250 = 250e3 < 0.4 * rate; double expect = in100 ? 100e3 : (in250 ? -250e3 : 0);
        bool good = !in100 && !in250 ? true : fabs(f - expect) < 3.0 * rate / N;
        printf("code %d (%7d Hz) : %zu paires, pic %+9.1f Hz (attendu %+.0f) amplitude %.3f  perdus %llu  -> %s\n", code, rate, pairs, f, expect, amp, (unsigned long long)d.overruns(), good ? "OK" : "ECHEC"); ok &= good;
    }
    printf("pic ADC : %.2f\n", d.takeAdcPeak()); d.close(); printf(ok ? "TOUT OK\n" : "ECHEC\n"); return ok ? 0 : 1;
}
