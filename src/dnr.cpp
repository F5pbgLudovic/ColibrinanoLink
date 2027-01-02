// ColibrinanoLink - DNR et DNF portes de SDRLink (src\Dnr.cs et src\Notch.cs, C#). Voir dnr.h.
#define NOMINMAX
#include "dnr.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <algorithm>
#include <mutex>
#include "rnn_weights.inc"

typedef std::vector<double> dvec;
static const double PI_ = 3.14159265358979323846;
static inline double clampd(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }
static inline int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static inline bool bad(double v) { return v != v || v > 1e30 || v < -1e30; }

// ---- Transformee de Fourier en base 2 ----
struct Fft2 {
    int N; dvec cs, sn; std::vector<int> rev;
    explicit Fft2(int n) : N(n), cs(n / 2), sn(n / 2), rev(n) {
        for (int i = 0; i < n / 2; i++) { cs[i] = cos(2 * PI_ * i / n); sn[i] = -sin(2 * PI_ * i / n); }
        int bits = (int)floor(log((double)n) / log(2.0) + 0.5);
        for (int i = 0; i < n; i++) { int r = 0; for (int b = 0; b < bits; b++) r |= ((i >> b) & 1) << (bits - 1 - b); rev[i] = r; }
    }
    void run(double* re, double* im, bool inv) const {
        for (int j = 0; j < N; j++) { int k = rev[j]; if (k > j) { std::swap(re[j], re[k]); std::swap(im[j], im[k]); } }
        for (int len = 2; len <= N; len <<= 1) {
            int half = len >> 1, step = N / len;
            for (int j = 0; j < N; j += len)
                for (int k = 0; k < half; k++) {
                    double wr = cs[k * step], wi = inv ? -sn[k * step] : sn[k * step];
                    int p = j + k, q = p + half;
                    double tr = re[q] * wr - im[q] * wi, ti = re[q] * wi + im[q] * wr;
                    re[q] = re[p] - tr; im[q] = im[p] - ti; re[p] += tr; im[p] += ti;
                }
        }
    }
};

// ======================= DNR : tranches recouvertes de moitie, fenetre racine de Hann, retard N =======================
class Stft : public FxCore {
protected:
    int N, H, K; dvec re, im;
    dvec win, inb, ola, outq; Fft2 fft; int fill = 0, opos = 0;
    explicit Stft(int sr) : N(sr <= 16000 ? 256 : sr <= 32000 ? 512 : 1024), H(N / 2), K(N / 2 + 1), re(N), im(N), win(N), inb(N), ola(N), outq(N / 2), fft(N) {
        for (int i = 0; i < N; i++) win[i] = sqrt(0.5 - 0.5 * cos(2 * PI_ * i / N));
    }
    virtual void clear() = 0;
    virtual void gains() = 0;     // agit sur re / im (frequences 0..H et leurs symetriques)
    void apply(int k, double g) { re[k] *= g; im[k] *= g; if (k > 0 && k < H) { re[N - k] *= g; im[N - k] *= g; } }
    void frame() {
        for (int j = 0; j < N; j++) { re[j] = inb[j] * win[j]; im[j] = 0; }
        fft.run(re.data(), im.data(), false);
        gains();
        fft.run(re.data(), im.data(), true);
        for (int j = 0; j < N; j++) ola[j] += re[j] * win[j] / N;
        for (int j = 0; j < H; j++) outq[j] = ola[j];
        if (bad(outq[0])) { reset(); return; }
        memmove(&ola[0], &ola[H], sizeof(double) * (N - H)); std::fill(ola.begin() + (N - H), ola.end(), 0.0);
        memmove(&inb[0], &inb[H], sizeof(double) * (N - H));
    }
public:
    void reset() override { std::fill(inb.begin(), inb.end(), 0.0); std::fill(ola.begin(), ola.end(), 0.0); std::fill(outq.begin(), outq.end(), 0.0); fill = N - H; opos = 0; clear(); }
    void process(const float* x, int n, float* y) override {
        for (int s = 0; s < n; s++) { inb[fill++] = x[s]; y[s] = (float)outq[opos++]; if (fill == N) { frame(); fill = N - H; opos = 0; } }
    }
    double delaySamples() const override { return N; }
};

// Classique : filtre de Wiener, bruit = minimum du niveau lisse sur environ 1,6 s, SNR « decision dirigee ».
class Wiener : public Stft {
    static const int U = 8; const double BIAS = 2.0; int V;
    dvec psm, cmin, mins, pmin, spow; int frames = 0, sub = 0, slot = 0; double floorG = 0.5, beta = 1;
public:
    explicit Wiener(int sr) : Stft(sr) {
        V = std::max(4, (int)floor(1.6 * sr / H / U + 0.5));
        psm.assign(K, 0); cmin.assign(K, 0); mins.assign((size_t)K * U, 0); pmin.assign(K, 0); spow.assign(K, 0);
        reset();
    }
    void setLevel(int l) override { l = clampi(l, 1, 10) - 1; floorG = pow(10.0, -(6 + 3 * l) / 20.0); beta = 1 + 0.22 * l; }
protected:
    void clear() override { std::fill(spow.begin(), spow.end(), 0.0); frames = 0; sub = 0; slot = 0; }
    void gains() override {
        bool turn = ++sub >= V;
        for (int k = 0; k < K; k++) {
            double P = re[k] * re[k] + im[k] * im[k];
            if (frames == 0) { psm[k] = P; cmin[k] = P; pmin[k] = P; for (int j = 0; j < U; j++) mins[(size_t)k * U + j] = P; }
            else {
                psm[k] = 0.8 * psm[k] + 0.2 * P;
                if (psm[k] < cmin[k]) cmin[k] = psm[k];
                if (psm[k] < pmin[k]) pmin[k] = psm[k];
                if (turn) {
                    mins[(size_t)k * U + slot] = cmin[k]; double m = cmin[k];
                    for (int j = 0; j < U; j++) if (mins[(size_t)k * U + j] < m) m = mins[(size_t)k * U + j];
                    pmin[k] = m; cmin[k] = psm[k];
                }
            }
            double nz = pmin[k] * BIAS * beta + 1e-20, post = P / nz;
            double xi = 0.98 * spow[k] / nz + 0.02 * (post > 1 ? post - 1 : 0), g = xi / (1 + xi);
            if (!(g >= floorG)) g = floorG;
            spow[k] = g * g * P; apply(k, g);
        }
        if (turn) { sub = 0; slot = (slot + 1) % U; }
        frames++;
    }
};

// Ameliore : probabilite de presence de la parole (Gerkmann et Hendriks), gain MMSE-LSA melange au plancher (OM-LSA).
class Lsa : public Stft {
    const double XI1 = 31.62, XIMIN = 0.003; double G1, LX, aN, rel; dvec lam, pbar, gprev, gam, gs; double gmin = 0.3; int frames = 0;
    static double E1(double v) {
        if (v < 1e-8) v = 1e-8;
        if (v < 1) return -0.57721566 - log(v) + v - v * v / 4 + v * v * v / 18 - v * v * v * v / 96;
        return exp(-v) / v * (v * v + 2.334733 * v + 0.250621) / (v * v + 3.330657 * v + 1.681534);
    }
public:
    explicit Lsa(int sr) : Stft(sr) {
        G1 = XI1 / (1 + XI1); LX = log(1 + XI1); double hop = (double)H / sr; aN = exp(-hop / 0.072); rel = pow(0.5, hop / 0.01);
        lam.assign(K, 0); pbar.assign(K, 0); gprev.assign(K, 1); gam.assign(K, 1); gs.assign(K, 0); reset();
    }
    void setLevel(int l) override { l = clampi(l, 1, 10) - 1; gmin = pow(10.0, -(8 + 2.45 * l) / 20); }
protected:
    void clear() override { std::fill(lam.begin(), lam.end(), 0.0); std::fill(pbar.begin(), pbar.end(), 0.0); std::fill(gs.begin(), gs.end(), 0.0); for (int k = 0; k < K; k++) { gprev[k] = 1; gam[k] = 1; } frames = 0; }
    void gains() override {
        double lg = log(gmin);
        for (int k = 0; k < K; k++) {
            double P = re[k] * re[k] + im[k] * im[k];
            if (frames < 8) lam[k] = (lam[k] * frames + P) / (frames + 1);
            else {
                double ph = 1 / (1 + exp(LX - P / (lam[k] + 1e-20) * G1));
                pbar[k] = 0.9 * pbar[k] + 0.1 * ph;
                if (pbar[k] > 0.99 && ph > 0.99) ph = 0.99;
                lam[k] = aN * lam[k] + (1 - aN) * ((1 - ph) * P + ph * lam[k]);
            }
            double g = P / (lam[k] + 1e-20); if (g > 1e4) g = 1e4;
            double xi = 0.98 * gprev[k] * gprev[k] * gam[k] + 0.02 * (g > 1 ? g - 1 : 0); if (xi < XIMIN) xi = XIMIN;
            double v = xi * g / (1 + xi), G = xi / (1 + xi) * exp(0.5 * E1(v)); if (!(G <= 1)) G = 1;
            double p = 1 / (1 + (1 + xi) * exp(-v)), Gf = exp(p * log(G + 1e-20) + (1 - p) * lg); if (Gf < gmin) Gf = gmin;
            gprev[k] = G; gam[k] = g;
            if (Gf < rel * gs[k]) Gf = rel * gs[k];
            gs[k] = Gf; apply(k, Gf);
        }
        frames++;
    }
};

// ======================= IA : RNNoise 0.1.1 a 48 kHz, tranches de 10 ms =======================
class Rnn : public FxCore {
    friend class Rnn2;     // meme reechantillonneur (Rs)
    enum { FS = 480, WS = 960, FQ = 481, NB = 22, PBS = 1728, CM = 8 };
    static const int* eb() { static const int v[22] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 34, 40, 48, 60, 78, 100 }; return v; }
    static const int* SC() { static const int v[16] = { 0, 0, 3, 2, 3, 2, 5, 2, 3, 2, 3, 2, 5, 2, 3, 2 }; return v; }
    static const int* fac() { static const int v[5] = { 4, 4, 4, 3, 5 }; return v; }
    struct Shared {
        std::vector<float> idW, idB, vgW, vgR, vgB, ngW, ngR, ngB, dgW, dgR, dgB, doW, doB, voW, voB;
        std::vector<int> perm; std::vector<dvec> stc, sts; std::vector<int> sLp; double hw[FS], dctT[NB * NB];
        static int src(int pos, int n, int s) { if (s == 0) return 0; int p = fac()[s - 1], m = n / p; return pos / m + p * src(pos % m, m, s - 1); }
        Shared() {
            int off = 0;
            auto take = [&](int M, int Nn) { std::vector<float> a((size_t)M * Nn); for (int c = 0; c < M; c++) for (int k = 0; k < Nn; k++) a[(size_t)k * M + c] = (float)RNN_WEIGHTS[off + c * Nn + k]; off += M * Nn; return a; };
            auto a1 = take(42, 24), a2 = take(1, 24), a3 = take(24, 72), a4 = take(24, 72), a5 = take(1, 72), a6 = take(90, 144), a7 = take(48, 144), a8 = take(1, 144);
            auto a9 = take(114, 288), a10 = take(96, 288), a11 = take(1, 288), a12 = take(96, 22), a13 = take(1, 22), a14 = take(24, 1), a15 = take(1, 1);
            idB = a2; vgW = a3; vgR = a4; vgB = a5; ngW = a6; ngR = a7; ngB = a8; dgW = a9; dgR = a10; dgB = a11; doW = a12; doB = a13; voW = a14; voB = a15; idW = a1;
            perm.resize(WS); for (int i = 0; i < WS; i++) perm[i] = src(i, WS, 5);
            stc.resize(5); sts.resize(5); sLp.resize(5); int Lp = 1;
            for (int s = 0; s < 5; s++) {
                int P = fac()[s], L = Lp * P; dvec tc((size_t)Lp * P), ts((size_t)Lp * P);
                for (int k = 0; k < Lp; k++) for (int q = 0; q < P; q++) { tc[(size_t)k * P + q] = cos(2 * PI_ * q * k / L); ts[(size_t)k * P + q] = -sin(2 * PI_ * q * k / L); }
                stc[s] = tc; sts[s] = ts; sLp[s] = Lp; Lp = L;
            }
            for (int i = 0; i < FS; i++) { double sv = sin(0.5 * PI_ * (i + 0.5) / FS); hw[i] = sin(0.5 * PI_ * sv * sv); }
            for (int i = 0; i < NB; i++) for (int j = 0; j < NB; j++) dctT[i * NB + j] = cos((i + 0.5) * j * PI_ / NB) * (j == 0 ? sqrt(0.5) : 1);
        }
    };
    static const Shared& sh() { static const Shared s; return s; }
    const Shared& S;

    dvec fr, fi, tr, ti, ar, ai;
    void fft() {
        const double C3 = 0.8660254037844386, c1 = 0.30901699437494745, c2 = -0.8090169943352474, s1 = 0.9510565162951535, s2 = 0.5877852522924731;
        for (int p = 0; p < WS; p++) { tr[p] = fr[S.perm[p]]; ti[p] = fi[S.perm[p]]; }
        for (int s = 0; s < 5; s++) {
            int P = fac()[s], Lp = S.sLp[s], L = Lp * P; const double* tc = S.stc[s].data(); const double* ts = S.sts[s].data();
            for (int b = 0; b < WS; b += L)
                for (int k = 0; k < Lp; k++) {
                    int o = b + k, w = k * P;
                    for (int q = 0; q < P; q++) { int x = o + q * Lp; double cq = tc[w + q], sq = ts[w + q]; ar[q] = tr[x] * cq - ti[x] * sq; ai[q] = tr[x] * sq + ti[x] * cq; }
                    if (P == 4) {
                        double t0r = ar[0] + ar[2], t0i = ai[0] + ai[2], t1r = ar[0] - ar[2], t1i = ai[0] - ai[2], t2r = ar[1] + ar[3], t2i = ai[1] + ai[3], t3r = ar[1] - ar[3], t3i = ai[1] - ai[3];
                        tr[o] = t0r + t2r; ti[o] = t0i + t2i; tr[o + Lp] = t1r + t3i; ti[o + Lp] = t1i - t3r; tr[o + 2 * Lp] = t0r - t2r; ti[o + 2 * Lp] = t0i - t2i; tr[o + 3 * Lp] = t1r - t3i; ti[o + 3 * Lp] = t1i + t3r;
                    } else if (P == 3) {
                        double sr3 = ar[1] + ar[2], si3 = ai[1] + ai[2], dr3 = ar[1] - ar[2], di3 = ai[1] - ai[2], mr = ar[0] - 0.5 * sr3, mi = ai[0] - 0.5 * si3;
                        tr[o] = ar[0] + sr3; ti[o] = ai[0] + si3; tr[o + Lp] = mr + C3 * di3; ti[o + Lp] = mi - C3 * dr3; tr[o + 2 * Lp] = mr - C3 * di3; ti[o + 2 * Lp] = mi + C3 * dr3;
                    } else {
                        double b1r = ar[1] + ar[4], b1i = ai[1] + ai[4], b2r = ar[2] + ar[3], b2i = ai[2] + ai[3], d1r = ar[1] - ar[4], d1i = ai[1] - ai[4], d2r = ar[2] - ar[3], d2i = ai[2] - ai[3];
                        double m1r = ar[0] + c1 * b1r + c2 * b2r, m1i = ai[0] + c1 * b1i + c2 * b2i, m2r = ar[0] + c2 * b1r + c1 * b2r, m2i = ai[0] + c2 * b1i + c1 * b2i;
                        double n1r = s1 * d1r + s2 * d2r, n1i = s1 * d1i + s2 * d2i, n2r = s2 * d1r - s1 * d2r, n2i = s2 * d1i - s1 * d2i;
                        tr[o] = ar[0] + b1r + b2r; ti[o] = ai[0] + b1i + b2i; tr[o + Lp] = m1r + n1i; ti[o + Lp] = m1i - n1r; tr[o + 4 * Lp] = m1r - n1i; ti[o + 4 * Lp] = m1i + n1r;
                        tr[o + 2 * Lp] = m2r + n2i; ti[o + 2 * Lp] = m2i - n2r; tr[o + 3 * Lp] = m2r - n2i; ti[o + 3 * Lp] = m2i + n2r;
                    }
                }
        }
        memcpy(fr.data(), tr.data(), sizeof(double) * WS); memcpy(fi.data(), ti.data(), sizeof(double) * WS);
    }
    void dct(double* o, const double* inp) { double sc = sqrt(2.0 / 22); for (int a = 0; a < NB; a++) { double s = 0; for (int c = 0; c < NB; c++) s += inp[c] * S.dctT[c * NB + a]; o[a] = s * sc; } }
    void win(double* x) { for (int a = 0; a < FS; a++) { x[a] *= S.hw[a]; x[WS - 1 - a] *= S.hw[a]; } }

    dvec Xr, Xi, Pr, Pi, xw, pw;
    void fwd2(const double* xa, const double* xb) {
        for (int a = 0; a < WS; a++) { fr[a] = xa[a]; fi[a] = xb[a]; }
        fft();
        for (int a = 0; a < FQ; a++) {
            int b2 = a == 0 ? 0 : WS - a; double zr = fr[a], zi = fi[a], wr = fr[b2], wi = fi[b2];
            Xr[a] = (zr + wr) / (2 * WS); Xi[a] = (zi - wi) / (2 * WS); Pr[a] = (zi + wi) / (2 * WS); Pi[a] = (wr - zr) / (2 * WS);
        }
    }
    void inv(double* o) {
        int a; for (a = 0; a < FQ; a++) { fr[a] = Xr[a]; fi[a] = -Xi[a]; }
        for (; a < WS; a++) { fr[a] = Xr[WS - a]; fi[a] = Xi[WS - a]; }
        fft(); memcpy(o, fr.data(), sizeof(double) * WS);
    }
    static void bandE(double* o, const double* Ar, const double* Ai, const double* Br, const double* Bi) {
        for (int a = 0; a < NB; a++) o[a] = 0;
        for (int a = 0; a < NB - 1; a++) {
            int bs = (eb()[a + 1] - eb()[a]) << 2, b0 = eb()[a] << 2;
            for (int c = 0; c < bs; c++) { double f = (double)c / bs, t = Ar[b0 + c] * Br[b0 + c] + Ai[b0 + c] * Bi[b0 + c]; o[a] += (1 - f) * t; o[a + 1] += f * t; }
        }
        o[0] *= 2; o[NB - 1] *= 2;
    }
    static void interp(double* g, const double* bE) {
        for (int a = 0; a < FQ; a++) g[a] = 0;
        for (int a = 0; a < NB - 1; a++) { int bs = (eb()[a + 1] - eb()[a]) << 2, b0 = eb()[a] << 2; for (int c = 0; c < bs; c++) { double f = (double)c / bs; g[b0 + c] = (1 - f) * bE[a] + f * bE[a + 1]; } }
    }

    // hauteur de la voix
    dvec xlp, ac, lpc, yyl, xc4, xc, x4, y4; int best[2] = { 0, 1 };
    void down(const double* x) {
        int h = PBS / 2, a, k;
        for (a = 1; a < h; a++) xlp[a] = 0.5 * (0.5 * (x[2 * a - 1] + x[2 * a + 1]) + x[2 * a]);
        xlp[0] = 0.5 * (0.5 * x[1] + x[0]);
        for (k = 0; k <= 4; k++) { double s = 0; for (a = k; a < h; a++) s += xlp[a] * xlp[a - k]; ac[k] = s; }
        ac[0] *= 1.0001; for (a = 1; a <= 4; a++) ac[a] -= ac[a] * (0.008 * a) * (0.008 * a);
        double err = ac[0]; for (a = 0; a < 4; a++) lpc[a] = 0;
        if (ac[0] != 0) for (a = 0; a < 4; a++) {
            double rr = 0; for (k = 0; k < a; k++) rr += lpc[k] * ac[a - k]; rr += ac[a + 1];
            double r = -rr / err; lpc[a] = r;
            for (k = 0; k < ((a + 1) >> 1); k++) { double t1 = lpc[k], t2 = lpc[a - 1 - k]; lpc[k] = t1 + r * t2; lpc[a - 1 - k] = t2 + r * t1; }
            err = err - r * r * err; if (err < 0.001 * ac[0]) break;
        }
        double tmp = 1; for (a = 0; a < 4; a++) { tmp *= 0.9; lpc[a] *= tmp; }
        double n0 = lpc[0] + 0.8, n1 = lpc[1] + 0.8 * lpc[0], n2 = lpc[2] + 0.8 * lpc[1], n3 = lpc[3] + 0.8 * lpc[2], n4 = 0.8 * lpc[3], m0 = 0, m1 = 0, m2 = 0, m3 = 0, m4 = 0;
        for (a = 0; a < h; a++) { double xi0 = xlp[a], s2 = xi0 + n0 * m0 + n1 * m1 + n2 * m2 + n3 * m3 + n4 * m4; m4 = m3; m3 = m2; m2 = m1; m1 = m0; m0 = xi0; xlp[a] = s2; }
    }
    void findBest(const double* xcr, const double* y, int len, int maxp) {
        double Syy = 1, bn0 = -1, bn1 = -1, bd0 = 0, bd1 = 0; best[0] = 0; best[1] = 1;
        for (int a = 0; a < len; a++) Syy += y[a] * y[a];
        for (int a = 0; a < maxp; a++) {
            if (xcr[a] > 0) {
                double x16 = xcr[a] * 1e-12, num = x16 * x16;
                if (num * bd1 > bn1 * Syy) {
                    if (num * bd0 > bn0 * Syy) { bn1 = bn0; bd1 = bd0; best[1] = best[0]; bn0 = num; bd0 = Syy; best[0] = a; }
                    else { bn1 = num; bd1 = Syy; best[1] = a; }
                }
            }
            Syy += y[a + len] * y[a + len] - y[a] * y[a]; if (Syy < 1) Syy = 1;
        }
    }
    int search() {
        const int X0 = 384;
        for (int a = 0; a < 240; a++) x4[a] = xlp[X0 + 2 * a];
        for (int a = 0; a < 387; a++) y4[a] = xlp[2 * a];
        for (int k = 0; k < 147; k++) { double s = 0; for (int a = 0; a < 240; a++) s += x4[a] * y4[k + a]; xc4[k] = s; }
        findBest(xc4.data(), y4.data(), 240, 147);
        int b0 = best[0], b1 = best[1];
        for (int k = 0; k < 294; k++) {
            xc[k] = 0; if (abs(k - 2 * b0) > 2 && abs(k - 2 * b1) > 2) continue;
            double s3 = 0; for (int a = 0; a < 480; a++) s3 += xlp[X0 + a] * xlp[k + a]; xc[k] = std::max(-1.0, s3);
        }
        findBest(xc.data(), xlp.data(), 480, 294);
        int o = 0;
        if (best[0] > 0 && best[0] < 293) { double pa = xc[best[0] - 1], pb = xc[best[0]], pc = xc[best[0] + 1]; if (pc - pa > 0.7 * (pb - pa)) o = 1; else if (pa - pc > 0.7 * (pb - pc)) o = -1; }
        return 2 * best[0] - o;
    }
    double dot(int o1, int o2, int n) { double s = 0; for (int a = 0; a < n; a++) s += xlp[o1 + a] * xlp[o2 + a]; return s; }
    int doubling(int T0in, int prevP, double prevG, double& pgOut) {
        const int maxp = 384, minp = 30, Nn = 480, xo = 384;
        int T0 = T0in / 2, pp = prevP / 2; if (T0 >= maxp) T0 = maxp - 1; int T = T0;
        double xx = dot(xo, xo, Nn), xy = dot(xo, xo - T0, Nn), yy = xx; yyl[0] = xx;
        for (int a = 1; a <= maxp; a++) { yy = yy + xlp[xo - a] * xlp[xo - a] - xlp[xo + Nn - a] * xlp[xo + Nn - a]; yyl[a] = std::max(0.0, yy); }
        yy = yyl[T0];
        double bxy = xy, byy = yy, g0 = xy / sqrt(1 + xx * yy), g = g0;
        for (int k = 2; k <= 15; k++) {
            int T1 = (2 * T0 + k) / (2 * k), T1b; if (T1 < minp) break;
            if (k == 2) T1b = T1 + T0 > maxp ? T0 : T0 + T1; else T1b = (2 * SC()[k] * T0 + k) / (2 * k);
            double xy1 = 0.5 * (dot(xo, xo - T1, Nn) + dot(xo, xo - T1b, Nn)), yy1 = 0.5 * (yyl[T1] + yyl[T1b]), g1 = xy1 / sqrt(1 + xx * yy1), cont = 0;
            if (abs(T1 - pp) <= 1) cont = prevG; else if (abs(T1 - pp) <= 2 && 5 * k * k < T0) cont = 0.5 * prevG;
            double th = std::max(0.3, 0.7 * g0 - cont);
            if (T1 < 3 * minp) th = std::max(0.4, 0.85 * g0 - cont); else if (T1 < 2 * minp) th = std::max(0.5, 0.9 * g0 - cont);
            if (g1 > th) { bxy = xy1; byy = yy1; T = T1; g = g1; }
        }
        bxy = std::max(0.0, bxy);
        double pg = byy <= bxy ? 1 : bxy / (byy + 1), cc0 = dot(xo, xo - (T - 1), Nn), cc1 = dot(xo, xo - T, Nn), cc2 = dot(xo, xo - (T + 1), Nn);
        int off = 0; if (cc2 - cc0 > 0.7 * (cc1 - cc0)) off = 1; else if (cc0 - cc2 > 0.7 * (cc1 - cc2)) off = -1;
        if (pg > g) pg = g; int T0o = 2 * T + off; if (T0o < 60) T0o = 60; pgOut = pg; return T0o;
    }

    // reseau : couches denses et GRU
    static double sig(double v) { return 1 / (1 + exp(-v)); }
    static double vdot(const std::vector<float>& W, int o, const double* v, int n) { double s = 0; for (int c = 0; c < n; c++) s += W[o + c] * v[c]; return s; }
    static void dense(const std::vector<float>& W, const std::vector<float>& B, int M, int Nn, const double* inp, double* o, bool th) {
        for (int a = 0; a < Nn; a++) { double s = (B[a] + vdot(W, a * M, inp, M)) / 256; o[a] = th ? tanh(s) : sig(s); }
    }
    double gz[96], gr[96], gh[96], gsv[96];
    void gru(const std::vector<float>& Wi, const std::vector<float>& Wr, const std::vector<float>& B, int M, int Nn, double* st, const double* inp) {
        for (int a = 0; a < Nn; a++) gz[a] = sig((B[a] + vdot(Wi, a * M, inp, M) + vdot(Wr, a * Nn, st, Nn)) / 256);
        for (int a = 0; a < Nn; a++) { gr[a] = sig((B[Nn + a] + vdot(Wi, (Nn + a) * M, inp, M) + vdot(Wr, (Nn + a) * Nn, st, Nn)) / 256); gsv[a] = st[a] * gr[a]; }
        for (int a = 0; a < Nn; a++) { double s = (B[2 * Nn + a] + vdot(Wi, (2 * Nn + a) * M, inp, M) + vdot(Wr, (2 * Nn + a) * Nn, gsv, Nn)) / 256; if (s < 0) s = 0; gh[a] = gz[a] * st[a] + (1 - gz[a]) * s; }
        for (int a = 0; a < Nn; a++) st[a] = gh[a];
    }

    // etat
    dvec amem, smem, pbuf, cmem, lastg, vst, nst, dst; int memid = 0, lastP = 0; double lastG = 0, hp0 = 0, hp1 = 0, floorG = 0.1;
    double Ex[NB], Ep[NB], Exp_[NB], Ly[NB], tmpB[NB], feat[42], g[NB], gf[FQ], rf[FQ], dOut[24], vad[1], nIn[90], dIn[114], rr2[NB], xin[FS], y480[FS];

    bool features() {
        double E = 0;
        for (int a = 0; a < FS; a++) { xw[a] = amem[a]; xw[FS + a] = xin[a]; amem[a] = xin[a]; }
        win(xw.data());
        memmove(&pbuf[0], &pbuf[FS], sizeof(double) * (PBS - FS)); memcpy(&pbuf[PBS - FS], xin, sizeof(double) * FS);
        down(pbuf.data());
        double pg; int pi = doubling(768 - search(), lastP, lastG, pg); lastP = pi; lastG = pg;
        for (int a = 0; a < WS; a++) pw[a] = pbuf[PBS - WS - pi + a];
        win(pw.data()); fwd2(xw.data(), pw.data());
        bandE(Ex, Xr.data(), Xi.data(), Xr.data(), Xi.data()); bandE(Ep, Pr.data(), Pi.data(), Pr.data(), Pi.data()); bandE(Exp_, Xr.data(), Xi.data(), Pr.data(), Pi.data());
        for (int a = 0; a < NB; a++) Exp_[a] = Exp_[a] / sqrt(0.001 + Ex[a] * Ep[a]);
        dct(tmpB, Exp_);
        for (int a = 0; a < 6; a++) feat[34 + a] = tmpB[a];
        feat[34] -= 1.3; feat[35] -= 0.9; feat[40] = 0.01 * (pi - 300);
        double logMax = -2, follow = -2;
        for (int a = 0; a < NB; a++) {
            Ly[a] = log10(1e-2 + Ex[a]); Ly[a] = std::max(logMax - 7, std::max(follow - 1.5, Ly[a]));
            logMax = std::max(logMax, Ly[a]); follow = std::max(follow - 1.5, Ly[a]); E += Ex[a];
        }
        if (E < 0.04) { for (int a = 0; a < 42; a++) feat[a] = 0; return true; }
        dct(tmpB, Ly); for (int a = 0; a < NB; a++) feat[a] = tmpB[a];
        feat[0] -= 12; feat[1] -= 4;
        int c0 = memid * NB, c1 = ((memid + CM - 1) % CM) * NB, c2 = ((memid + CM - 2) % CM) * NB;
        for (int a = 0; a < NB; a++) cmem[c0 + a] = feat[a];
        memid++;
        for (int a = 0; a < 6; a++) { feat[a] = cmem[c0 + a] + cmem[c1 + a] + cmem[c2 + a]; feat[NB + a] = cmem[c0 + a] - cmem[c2 + a]; feat[NB + 6 + a] = cmem[c0 + a] - 2 * cmem[c1 + a] + cmem[c2 + a]; }
        if (memid == CM) memid = 0;
        double sv2 = 0;
        for (int a = 0; a < CM; a++) {
            double md = 1e15;
            for (int b2 = 0; b2 < CM; b2++) { if (b2 == a) continue; double d = 0; for (int k = 0; k < NB; k++) { double t = cmem[a * NB + k] - cmem[b2 * NB + k]; d += t * t; } if (d < md) md = d; }
            sv2 += md;
        }
        feat[41] = sv2 / CM - 2.1;
        return false;
    }
    void pfilter() {
        for (int a = 0; a < NB; a++) {
            double r; if (Exp_[a] > g[a]) r = 1; else r = Exp_[a] * Exp_[a] * (1 - g[a] * g[a]) / (0.001 + g[a] * g[a] * (1 - Exp_[a] * Exp_[a]));
            r = sqrt(std::min(1.0, std::max(0.0, r))); rr2[a] = r * sqrt(Ex[a] / (1e-8 + Ep[a]));
        }
        interp(rf, rr2);
        for (int a = 0; a < FQ; a++) { Xr[a] += rf[a] * Pr[a]; Xi[a] += rf[a] * Pi[a]; }
        bandE(tmpB, Xr.data(), Xi.data(), Xr.data(), Xi.data());
        for (int a = 0; a < NB; a++) rr2[a] = sqrt(Ex[a] / (1e-8 + tmpB[a]));
        interp(rf, rr2);
        for (int a = 0; a < FQ; a++) { Xr[a] *= rf[a]; Xi[a] *= rf[a]; }
    }
    void frame() {
        for (int a = 0; a < FS; a++) { double xi0 = xin[a], yi = xi0 + hp0; hp0 = hp1 + (-2 * xi0 + 1.99599 * yi); hp1 = xi0 - 0.996 * yi; xin[a] = yi; }
        if (!features()) {
            dense(S.idW, S.idB, 42, 24, feat, dOut, true);
            gru(S.vgW, S.vgR, S.vgB, 24, 24, vst.data(), dOut);
            dense(S.voW, S.voB, 24, 1, vst.data(), vad, false);
            for (int a = 0; a < 24; a++) { nIn[a] = dOut[a]; nIn[24 + a] = vst[a]; }
            memcpy(nIn + 48, feat, sizeof(double) * 42);
            gru(S.ngW, S.ngR, S.ngB, 90, 48, nst.data(), nIn);
            memcpy(dIn, vst.data(), sizeof(double) * 24); memcpy(dIn + 24, nst.data(), sizeof(double) * 48); memcpy(dIn + 72, feat, sizeof(double) * 42);
            gru(S.dgW, S.dgR, S.dgB, 114, 96, dst.data(), dIn);
            dense(S.doW, S.doB, 96, 22, dst.data(), g, false);
            pfilter();
            for (int a = 0; a < NB; a++) { g[a] = std::max(g[a], 0.6 * lastg[a]); lastg[a] = g[a]; if (g[a] < floorG) g[a] = floorG; }
            interp(gf, g);
            for (int a = 0; a < FQ; a++) { Xr[a] *= gf[a]; Xi[a] *= gf[a]; }
        }
        inv(xw.data()); win(xw.data());
        for (int a = 0; a < FS; a++) { y480[a] = xw[a] + smem[a]; smem[a] = xw[FS + a]; }
    }

    // reechantillonneur polyphase (sinus cardinal fenetre), seulement si le debit n'est pas 48 kHz
    struct Rs {
        bool same = false, exact = false; int half = 0, T = 0, P = 0, stepN = 0; double stepF = 0; std::vector<float> co, buf; int len = 0, ip = 0; double fr0 = 0; int Lat = 0;
        static int gcd(int u, int v) { while (v != 0) { int t = u % v; u = v; v = t; } return u; }
        Rs(int fi0, int fo) : buf(1 << 15) {
            if (fi0 == fo) { same = true; return; }
            double fc = 0.9 * std::min(1.0, (double)fo / fi0); half = (int)ceil(12 / fc); T = 2 * half; Lat = half;
            int gg = gcd(fi0, fo); P = fo / gg; exact = P <= 1024; if (!exact) P = 1024; stepN = exact ? fi0 / gg : 0; stepF = (double)fi0 / fo;
            co.assign((size_t)P * T, 0.f);
            for (int ph = 0; ph < P; ph++) {
                double sum = 0;
                for (int j = 0; j < T; j++) {
                    double u = fabs((double)ph / P + half - 1 - j), h = 0;
                    if (u < half) h = fc * (u == 0 ? 1 : sin(PI_ * fc * u) / (PI_ * fc * u)) * (0.42 + 0.5 * cos(PI_ * u / half) + 0.08 * cos(2 * PI_ * u / half));
                    co[(size_t)ph * T + j] = (float)h; sum += h;
                }
                for (int j = 0; j < T; j++) co[(size_t)ph * T + j] = (float)(co[(size_t)ph * T + j] / sum);
            }
            reset();
        }
        void reset() { if (same) return; std::fill(buf.begin(), buf.end(), 0.f); len = half; ip = half; fr0 = 0; }
        int push(const float* x, int n, float* o) {
            if (same) { memcpy(o, x, sizeof(float) * n); return n; }
            int c = 0; if ((size_t)(len + n) > buf.size()) buf.resize((size_t)(len + n) * 2);
            memcpy(&buf[len], x, sizeof(float) * n); len += n;
            while (ip + half < len) {
                int phs = exact ? (int)fr0 : (int)floor(fr0 * P + 0.5), i0 = ip - half + 1;
                if (phs >= P) { phs -= P; i0++; }
                int b = phs * T; double s = 0; for (int a = 0; a < T; a++) s += buf[i0 + a] * co[b + a];
                o[c++] = (float)s;
                if (exact) { fr0 += stepN; while (fr0 >= P) { fr0 -= P; ip++; } } else { fr0 += stepF; int w = (int)floor(fr0); ip += w; fr0 -= w; }
            }
            int d = ip - half - 1; if (d > 0) { memmove(&buf[0], &buf[d], sizeof(float) * (len - d)); len -= d; ip -= d; }
            return c;
        }
    };
    Rs up, dn; std::vector<float> u48, dnb, f48, oq; int D = 0; long long oqr = 0, oqw = 0; int fpos = 0; int sr_;
public:
    explicit Rnn(int sr) : S(sh()), fr(WS), fi(WS), tr(WS), ti(WS), ar(5), ai(5), Xr(FQ), Xi(FQ), Pr(FQ), Pi(FQ), xw(WS), pw(WS), xlp(PBS / 2), ac(5), lpc(4), yyl(385), xc4(147), xc(294), x4(240), y4(387),
        up(sr, 48000), dn(48000, sr), u48(1 << 15), dnb(4096), f48(FS), oq(1 << 15), sr_(sr) {
        D = (int)ceil(FS * sr / 48000.0) + up.Lat + (int)ceil(dn.Lat * sr / 48000.0) + 4;
        setLevel(5); reset();
    }
    void setLevel(int l) override { l = clampi(l, 1, 10); floorG = l >= 10 ? 0 : pow(10.0, -(6 + 3.5 * (l - 1)) / 20); }
    void reset() override {
        amem.assign(FS, 0); smem.assign(FS, 0); pbuf.assign(PBS, 0); cmem.assign(CM * NB, 0); memid = 0; lastG = 0; lastP = 0; hp0 = 0; hp1 = 0; lastg.assign(NB, 0); vst.assign(24, 0); nst.assign(48, 0); dst.assign(96, 0);
        up.reset(); dn.reset(); std::fill(oq.begin(), oq.end(), 0.f); oqr = 0; oqw = D; fpos = 0;
    }
    double delaySamples() const override { return D + FS * (sr_ / 48000.0); }      // mesure : 20,1 ms a 48 kHz (une tranche de 10 ms + le recouvrement de 10 ms)
    void process(const float* x, int n, float* y) override {
        int M = (int)oq.size() - 1, p = 0;
        while (p < n) {
            int m = std::min(n - p, 1024), c = up.push(x + p, m, u48.data());
            for (int a = 0; a < c; a++) {
                f48[fpos++] = u48[a];
                if (fpos == FS) {
                    for (int b2 = 0; b2 < FS; b2++) xin[b2] = f48[b2] * 32768.0;
                    frame();
                    bool bd = false; for (int b2 = 0; b2 < FS; b2++) { double v = y480[b2] / 32768.0; if (bad(v)) bd = true; f48[b2] = (float)v; }
                    if (bd) { reset(); return; }
                    int k = dn.push(f48.data(), FS, dnb.data());
                    for (int b2 = 0; b2 < k; b2++) { oq[(int)(oqw & M)] = dnb[b2]; oqw++; }
                    fpos = 0;
                }
            }
            for (int a = 0; a < m; a++) { y[p + a] = oqr < oqw ? oq[(int)(oqr & M)] : 0.f; if (oqr < oqw) oqr++; }
            p += m;
        }
    }
};

// ======================= IA 2 (1.69) : RNNoise actuel et son grand modele, 48 kHz, tranches de 10 ms =======================
// Code C officiel (Xiph.Org, licence BSD) compile a part : src\rnnoise\rnnoise2.lib, fabrique par src\rnnoise\build-rnnoise.ps1.
struct DenoiseState;
extern "C" { DenoiseState* rnnoise_create(void* model); void rnnoise_destroy(DenoiseState* st); int rnnoise_init(DenoiseState* st, void* model); float rnnoise_process_frame(DenoiseState* st, float* out, const float* in); }
// Meme enchainement que Rnn2 de SDRLink (src\Dnr2.cs) : le niveau 1 a 10 remet une part du son d'origine, retarde d'autant que RNNoise (LAT), de -6 a -34 dB ; 10 = RNNoise seul.
// En plus de SDRLink, un filet de securite : ce modele prend parfois une voix radio (bande etroite) pour du bruit et l'efface pendant des secondes (vrais enregistrements 40 m : 6 a 39 % des
// passages nets ; filtre de 2,1 kHz : toute la voix). IA 1 tourne donc a cote, sur les memes tranches, et prend le relais quand elle garde nettement une voix que IA 2 coupe (2 a 8 % perdus, comme IA 1).
// Seulement si le son depasse nettement le bruit de fond : avec un filtre large, IA 1 laisse passer un souffle continu qu'IA 2 enleve. Mesures : _ Hors github\outils\essai-nr.
class Rnn2 : public FxCore {
    enum { FS = 480, LAT = 960 };
    DenoiseState* st; Rnn r1; Rnn::Rs up, dn; std::vector<float> u48, dnb, f48, in16, out16, oq, dry, w1; int D = 0, fpos = 0, dpos = 0, sr_; long long oqr = 0, oqw = 0; float floorG = 0.1f; double e1 = 0, e2 = 0, ed = 0, mix = 0, lows[16], low = 1e30; unsigned nf = 0;
    static double ramp(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
    bool frame() {                                             // f48 : 10 ms de son -> 10 ms debruitees, 20 ms plus tard
        for (int b = 0; b < FS; b++) { in16[b] = f48[b] * 32768.f; r1.xin[b] = in16[b]; }
        rnnoise_process_frame(st, out16.data(), in16.data());
        float* d = &dry[dpos]; dpos = (dpos + FS) % LAT;       // son d'origine d'il y a 20 ms ; w1 = tranche precedente de IA 1 (10 ms de retard seulement) : tout est aligne
        double E1 = 1, E2 = 1, Ed = 1; for (int b = 0; b < FS; b++) { E1 += (double)w1[b] * w1[b]; E2 += (double)out16[b] * out16[b]; Ed += (double)d[b] * d[b]; }
        e1 = 0.5 * (e1 + E1); e2 = 0.5 * (e2 + E2); ed = 0.5 * (ed + Ed);
        if (++nf > 5) { low = std::min(low, ed); if (nf % 10 == 0) { lows[nf / 10 % 16] = low; low = ed; } }      // bruit de fond : plus faible energie des 1,6 dernieres secondes
        double bg = std::min(low, *std::min_element(lows, lows + 16));
        // part de IA 1, de 0 a 1 : IA 1 depasse IA 2 de 4 a 10 dB, elle baisse le son de moins de 12 a 6 dB (elle entend une voix), le son depasse le bruit de fond de 5 a 8 dB ; retour en 0,2 s
        double m = std::max(ramp((10 * log10(e1 / e2) - 4) / 6) * ramp((10 * log10(e1 / ed) + 12) / 6) * ramp((10 * log10(ed / bg) - 5) / 3), mix - 0.05); bool ok = true;
        for (int b = 0; b < FS; b++) {
            float w = out16[b] + (float)(mix + (m - mix) * (b + 1) / FS) * (w1[b] - out16[b]); if (bad(w)) ok = false;
            f48[b] = (w + floorG * (d[b] - w)) / 32768.f; d[b] = in16[b];
        }
        mix = m; r1.frame(); for (int b = 0; b < FS; b++) w1[b] = (float)r1.y480[b];
        return ok;
    }
public:
    explicit Rnn2(int sr) : st(rnnoise_create(nullptr)), r1(48000), up(sr, 48000), dn(48000, sr), u48(1 << 15), dnb(4096), f48(FS), in16(FS), out16(FS), oq(1 << 15), dry(LAT), w1(FS), sr_(sr) {
        D = (int)ceil(FS * sr / 48000.0) + up.Lat + (int)ceil(dn.Lat * sr / 48000.0) + 4;
        r1.setLevel(10); setLevel(5); if (st) reset();
    }
    Rnn2(const Rnn2&) = delete; Rnn2& operator=(const Rnn2&) = delete;
    ~Rnn2() override { if (st) rnnoise_destroy(st); }
    bool ok() const { return st != nullptr; }
    void setLevel(int l) override { l = clampi(l, 1, 10); floorG = l >= 10 ? 0.f : (float)pow(10.0, -(6 + 3.5 * (l - 1)) / 20); }
    void reset() override {
        rnnoise_init(st, nullptr); r1.reset(); up.reset(); dn.reset(); std::fill(oq.begin(), oq.end(), 0.f); std::fill(dry.begin(), dry.end(), 0.f); std::fill(w1.begin(), w1.end(), 0.f); e1 = e2 = ed = mix = 0; std::fill(lows, lows + 16, 1e30); low = 1e30; nf = 0; oqr = 0; oqw = D; fpos = 0; dpos = 0;
    }
    double delaySamples() const override { return D + LAT * (sr_ / 48000.0); }      // mesure : 30,1 ms a 48 kHz (une tranche de 10 ms + 20 ms dans RNNoise)
    void process(const float* x, int n, float* y) override {
        int M = (int)oq.size() - 1, p = 0;
        while (p < n) {
            int m = std::min(n - p, 1024), c = up.push(x + p, m, u48.data());
            for (int a = 0; a < c; a++) {
                f48[fpos++] = u48[a];
                if (fpos == FS) {
                    if (!frame()) { reset(); return; }
                    int k = dn.push(f48.data(), FS, dnb.data());
                    for (int b = 0; b < k; b++) { oq[(int)(oqw & M)] = dnb[b]; oqw++; }
                    fpos = 0;
                }
            }
            for (int a = 0; a < m; a++) { y[p + a] = oqr < oqw ? oq[(int)(oqr & M)] : 0.f; if (oqr < oqw) oqr++; }
            p += m;
        }
    }
};

// ======================= DNF =======================
// D'origine : coupe-bande etroits qui suivent les raies stables (analyse toutes les 100 ms) ; aucun retard sur le son.
class NotchOriginal : public FxCore {
    enum { NOTCHES = 8, RELEASE = 10, BLOCK = 32 };
    int sr, N, every; double hz, rest; dvec hist, win, re, im, cur, avg, cnt; Fft2 fft;
    int hpos = 0, since = 0, nAct = 4, hold = 6; double above = 18, width = 40; bool first = true;
    double f[NOTCHES], target[NOTCHES], tc[NOTCHES], q[NOTCHES], b0[NOTCHES], b1[NOTCHES], a1[NOTCHES], a2[NOTCHES], x1[NOTCHES], x2[NOTCHES], y1[NOTCHES], y2[NOTCHES];
    int bin[NOTCHES], miss[NOTCHES]; bool placed[NOTCHES]; int blockPos = 0;
    static int pickN(int sr) { int n = 256; while (n < 4096 && sr / (double)n > 11.8) n <<= 1; return n; }
    void coefs(int i) { double w0 = 2 * PI_ * std::min(f[i], sr * 0.4999) / sr, alpha = sin(w0) / (2 * q[i]), a0 = 1 + alpha, c = cos(w0); b0[i] = 1 / a0; b1[i] = -2 * c / a0; a1[i] = -2 * c / a0; a2[i] = (1 - alpha) / a0; }
    void release(int i) { bin[i] = -1; placed[i] = false; target[i] = rest; tc[i] = 0.01; }
    void place(int s, int k) { double a = avg[k - 1], b = avg[k], c = avg[k + 1], d = a - 2 * b + c; double fr = (k + (d != 0 ? 0.5 * (a - c) / d : 0)) * hz; bin[s] = k; miss[s] = 0; target[s] = fr; tc[s] = placed[s] ? 0.05 : 0.005; q[s] = std::max(5.0, fr / width); placed[s] = true; }
    void analyse() {
        int H = N / 2;
        for (int j = 0; j < N; j++) { re[j] = hist[(hpos + j) % N] * win[j]; im[j] = 0; }
        fft.run(re.data(), im.data(), false);
        int lo = std::max(2, (int)ceil(150 / hz)), hi = std::min(H - 3, (int)floor(4000 / hz));
        for (int k = lo - 1; k <= hi + 1; k++) { double m = sqrt(re[k] * re[k] + im[k] * im[k]) / N, v = m > 0 ? 20 * log10(m) : -160; if (v < -160) v = -160; avg[k] = first ? v : 0.6 * avg[k] + 0.4 * v; }
        first = false;
        dvec sorted(avg.begin() + lo, avg.begin() + hi + 1); std::sort(sorted.begin(), sorted.end());
        double floor_ = sorted[sorted.size() >> 1]; if (floor_ < -140) return;
        dvec nc(H, 0.0); std::vector<int> peaks;
        for (int k = lo; k <= hi; k++) if (avg[k] > floor_ + above && avg[k] >= avg[k - 1] && avg[k] >= avg[k + 1]) { nc[k] = std::max(cnt[k - 1], std::max(cnt[k], cnt[k + 1])) + 1; if (nc[k] >= hold) peaks.push_back(k); }
        cnt = nc;
        std::sort(peaks.begin(), peaks.end(), [&](int x, int y) { return avg[x] > avg[y]; });
        std::vector<int> used;
        auto isUsed = [&](int p) { return std::find(used.begin(), used.end(), p) != used.end(); };
        for (int s = 0; s < nAct; s++) {
            if (bin[s] < 0) continue; int bst = -1;
            for (int p : peaks) if (abs(p - bin[s]) <= 3 && !isUsed(p)) { bst = p; break; }
            if (bst < 0) { if (++miss[s] > RELEASE) release(s); continue; }
            miss[s] = 0; used.push_back(bst); place(s, bst);
        }
        for (int p : peaks) { if (isUsed(p)) continue; for (int t = 0; t < nAct; t++) { if (bin[t] >= 0) continue; used.push_back(p); place(t, p); break; } }
    }
public:
    explicit NotchOriginal(int sampleRate) : sr(sampleRate), N(pickN(sampleRate)), every(std::max(1, (int)floor(sampleRate * 0.1 + 0.5))), hz(sampleRate / (double)pickN(sampleRate)), rest(sampleRate * 0.49),
        hist(N), win(N), re(N), im(N), cur(N / 2), avg(N / 2), cnt(N / 2), fft(N) {
        for (int i = 0; i < N; i++) win[i] = 0.42 - 0.5 * cos(2 * PI_ * i / N) + 0.08 * cos(4 * PI_ * i / N);
        reset();
    }
    void setLevel(int l) override {
        static const int NL_COUNT[10] = { 4, 4, 5, 5, 6, 6, 7, 7, 8, 8 }, NL_HOLD[10] = { 6, 6, 5, 5, 4, 4, 3, 3, 3, 2 };
        static const double NL_ABOVE[10] = { 18, 16, 14, 12, 10, 9, 8, 7, 6, 5 }, NL_WIDTH[10] = { 40, 48, 56, 64, 72, 80, 90, 100, 110, 120 };
        l = clampi(l, 1, 10) - 1; int old = nAct; nAct = NL_COUNT[l]; above = NL_ABOVE[l]; hold = NL_HOLD[l]; width = NL_WIDTH[l];
        for (int j = nAct; j < old; j++) release(j);
    }
    void reset() override {
        std::fill(hist.begin(), hist.end(), 0.0); hpos = 0; since = 0; first = true; std::fill(cnt.begin(), cnt.end(), 0.0);
        for (int i = 0; i < NOTCHES; i++) { f[i] = target[i] = rest; tc[i] = 0.01; q[i] = 30; bin[i] = -1; miss[i] = 0; placed[i] = false; x1[i] = x2[i] = y1[i] = y2[i] = 0; coefs(i); }
        blockPos = 0;
    }
    double delaySamples() const override { return 0; }
    void process(const float* x, int n, float* y) override {
        for (int s = 0; s < n; s++) {
            double v = x[s]; hist[hpos] = v; hpos = (hpos + 1) % N;
            if (++since >= every) { since = 0; analyse(); }
            if (blockPos == 0) for (int i = 0; i < NOTCHES; i++) { if (f[i] == target[i]) continue; f[i] += (target[i] - f[i]) * (1 - exp(-(double)BLOCK / (sr * tc[i]))); if (fabs(f[i] - target[i]) < 0.01) f[i] = target[i]; coefs(i); }
            blockPos = (blockPos + 1) % BLOCK;
            for (int i = 0; i < NOTCHES; i++) { double o = b0[i] * v + b1[i] * x1[i] + b0[i] * x2[i] - a1[i] * y1[i] - a2[i] * y2[i]; x2[i] = x1[i]; x1[i] = v; y2[i] = y1[i]; y1[i] = o; v = o; }
            if (bad(v)) { reset(); v = 0; }
            y[s] = (float)v;
        }
    }
};

// Adaptatif : annulateur de raies NLMS (le son est predit a partir de celui d'il y a ~8 ms) ; aucun retard sur le son.
class NotchAdaptive : public FxCore {
    int L, D, mask; dvec buf, w; int pos = 0; double mu = 0.01;
public:
    explicit NotchAdaptive(int sr) {
        L = std::max(32, std::min(256, (int)floor(sr * 0.008 + 0.5))); D = std::max(16, (int)floor(sr * 0.008 + 0.5));
        int M = 1; while (M < D + L + 2) M <<= 1; mask = M - 1; buf.assign(M, 0.0); w.assign(L, 0.0); setLevel(5);
    }
    void setLevel(int l) override { l = clampi(l, 1, 10); mu = 0.0015 * pow(1.5, l - 1); }
    void reset() override { std::fill(buf.begin(), buf.end(), 0.0); std::fill(w.begin(), w.end(), 0.0); pos = 0; }
    double delaySamples() const override { return 0; }
    void process(const float* x, int n, float* y) override {
        bool bd = false;
        for (int i = 0; i < n; i++) {
            double s = x[i], yy = 0, en = 1e-6, v; int p = (pos - D) & mask;
            for (int j = 0; j < L; j++) { v = buf[(p - j) & mask]; yy += w[j] * v; en += v * v; }
            double e = s - yy; if (bad(e) || e > 4 || e < -4) { bd = true; e = 0; }
            double g = mu * e / en; for (int j = 0; j < L; j++) w[j] = w[j] * 0.99995 + g * buf[(p - j) & mask];
            buf[pos] = s; pos = (pos + 1) & mask; y[i] = (float)e;
        }
        if (bd) reset();
    }
};

// Spectral : tranches de ~43 ms ; une frequence qui depasse la mediane de ses voisines pendant plusieurs tranches est ramenee a leur niveau. Retard : une tranche.
class NotchSpectral : public FxCore {
    int N, H, K; double frames; dvec win, inb, ola, outq, re, im, sdb, ex, gn, tg; double tmp[12]; std::vector<unsigned char> cnt; Fft2 fft;
    int fill = 0, opos = 0, hold = 8, wid = 1; bool first = true; double thr = 11, floorG = 0.03;
    static int pickN(int sr) { return sr <= 12500 ? 512 : sr <= 24000 ? 1024 : 2048; }
    void frame() {
        for (int j = 0; j < N; j++) { re[j] = inb[j] * win[j]; im[j] = 0; }
        fft.run(re.data(), im.data(), false);
        for (int k = 0; k < K; k++) { double v = 10 * log10(re[k] * re[k] + im[k] * im[k] + 1e-10); sdb[k] = first ? v : sdb[k] + (v - sdb[k]) * 0.35; }
        first = false;
        for (int k = 0; k < K; k++) tg[k] = 1;
        for (int k = 2; k < K - 1; k++) {
            int m = 0, t;
            for (int d = 3; d <= 8; d++) {
                double v;
                if (k - d >= 1) { v = sdb[k - d]; for (t = m; t > 0 && tmp[t - 1] > v; t--) tmp[t] = tmp[t - 1]; tmp[t] = v; m++; }
                if (k + d < K) { v = sdb[k + d]; for (t = m; t > 0 && tmp[t - 1] > v; t--) tmp[t] = tmp[t - 1]; tmp[t] = v; m++; }
            }
            if (m < 4) continue;
            double b = (m & 1) ? tmp[m >> 1] : 0.5 * (tmp[(m >> 1) - 1] + tmp[m >> 1]);
            ex[k] = sdb[k] - b;
            if (ex[k] > thr) { if (cnt[k] < 250) cnt[k]++; } else cnt[k] = (unsigned char)(cnt[k] > 2 ? cnt[k] - 2 : 0);
        }
        for (int k = 2; k < K - 1; k++) {
            if (cnt[k] < hold) continue;
            double a = std::max(floorG, std::min(1.0, pow(10.0, -ex[k] / 20))); if (a < tg[k]) tg[k] = a;
            for (int d = 1; d <= wid; d++) { double c = pow(a, d == 1 ? 0.7 : 0.4); if (k - d >= 1 && c < tg[k - d]) tg[k - d] = c; if (k + d < K && c < tg[k + d]) tg[k + d] = c; }
        }
        for (int k = 0; k < K; k++) { gn[k] += (tg[k] - gn[k]) * (tg[k] < gn[k] ? 0.7 : 0.1); re[k] *= gn[k]; im[k] *= gn[k]; if (k > 0 && k < H) { re[N - k] *= gn[k]; im[N - k] *= gn[k]; } }
        fft.run(re.data(), im.data(), true);
        for (int j = 0; j < H; j++) outq[j] = ola[j] + re[j] / N * win[j];
        for (int j = 0; j < H; j++) ola[j] = re[H + j] / N * win[H + j];
    }
public:
    explicit NotchSpectral(int sr) : N(pickN(sr)), H(pickN(sr) >> 1), K((pickN(sr) >> 1) + 1), frames(sr / (double)(pickN(sr) >> 1)), win(N), inb(N), ola(H), outq(H), re(N), im(N), sdb(K), ex(K), gn(K), tg(K), cnt(K), fft(N) {
        for (int i = 0; i < N; i++) win[i] = sqrt(0.5 - 0.5 * cos(2 * PI_ * i / N));
        for (int i = 0; i < 12; i++) tmp[i] = 0;
        setLevel(5); reset();
    }
    void setLevel(int l) override { l = clampi(l, 1, 10) - 1; thr = 15 - 0.9 * l; hold = std::max(3, (int)floor((0.35 - 0.03 * l) * frames + 0.5)); floorG = pow(10.0, -(20 + 2.2 * l) / 20); wid = l < 4 ? 1 : 2; }
    void reset() override {
        std::fill(inb.begin(), inb.end(), 0.0); std::fill(ola.begin(), ola.end(), 0.0); std::fill(outq.begin(), outq.end(), 0.0); std::fill(cnt.begin(), cnt.end(), (unsigned char)0); std::fill(ex.begin(), ex.end(), 0.0);
        for (int k = 0; k < K; k++) gn[k] = 1; fill = H; opos = 0; first = true;
    }
    double delaySamples() const override { return N; }
    void process(const float* x, int n, float* y) override {
        for (int i = 0; i < n; i++) {
            y[i] = (float)outq[opos]; inb[fill++] = x[i]; opos++;
            if (fill == N) { frame(); memmove(&inb[0], &inb[H], sizeof(double) * H); fill = H; opos = 0; }
        }
        if (bad(outq[0])) reset();
    }
};

FxCore* makeDnr(int type, int sr) {
    if (sr < 4000) sr = 48000;
    if (type == 4) { Rnn2* r = new Rnn2(sr); if (r->ok()) return r; delete r; type = 1; }      // memoire insuffisante : l'ancienne IA
    return type == 1 ? (FxCore*)new Rnn(sr) : type == 2 ? (FxCore*)new Wiener(sr) : type == 3 ? (FxCore*)new Lsa(sr) : nullptr;
}
FxCore* makeDnf(int type, int sr) { if (sr < 4000) sr = 48000; return type == 1 ? (FxCore*)new NotchOriginal(sr) : type == 2 ? (FxCore*)new NotchAdaptive(sr) : type == 3 ? (FxCore*)new NotchSpectral(sr) : nullptr; }
