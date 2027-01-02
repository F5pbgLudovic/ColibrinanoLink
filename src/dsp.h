// ColibrinanoLink - chaine de reception a faible latence
#pragma once
#include <vector>
#include <complex>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <mutex>
#include <stdint.h>
#include <memory>
#include "dnr.h"

// 1.61 : volume auto. Gain d'ecoute total (volume compris) regle pour garder le niveau cible a la sortie (mesure par fenetres de 50 ms).
// Seuls les passages au-dessus du fond de bruit (+6 dB) font bouger le niveau : pauses, bruit seul et silence (< -70 dBFS) ne font pas
// remonter le gain. Aucun saut : le niveau suivi monte et descend a la meme vitesse, reglee par la reactivite (1 % : ~60 s ... 100 % : ~1 s),
// et le gain applique est encore lisse (0,3 s). Au demarrage, le niveau suivi part du gain en cours. Mesure faite aussi en manuel.
struct AutoLevel {
    double g = 1.0, gTgt = 1.0, acc = 0, L = -200, NF = -200; int n = 0, N = 2400, rate = 0; float gainDb = 0, inDb = -200;
    double react = -1, kL = 0.01, kG = 0.0001, lastTgt = -14;
    void start(double g0) { g = gTgt = std::max(g0, 1e-3); }   // reprend sans saut : la cible est le niveau d ecoute du moment (ou, sans mesure, le premier niveau suivi part du gain actuel)
    float run(float s, int fs, bool on, bool freeze, double tgtDb, double maxDb, double pct, int gate = -1) {   // gate : -1 ancien tri (niveau apres AGC), 0 bruit seul, 1 signal present (1.63 : mesure avant l AGC)   // pct : reactivite 1 a 100 %0 %
        if (fs != rate || pct != react) { rate = fs; react = pct; N = std::max(1, fs / 20); acc = 0; n = 0;
            double tau = 60.0 * pow(1.0 / 60.0, (std::max(1.0, std::min(100.0, pct)) - 1.0) / 99.0);   // 1 % : 60 s ; 30 % : ~18 s ; 50 % : ~8 s ; 100 % : 1 s
            kL = 1.0 - exp(-0.05 / tau); kG = 1.0 - exp(-1.0 / (fs * 0.3)); }
        lastTgt = tgtDb;
        acc += (double)s * s;
        if (++n >= N) {
            double r = 10.0 * log10(acc / n + 1e-20); acc = 0; n = 0;
            if (!freeze && r > -70.0) {
                if (NF < -150.0) NF = r; else if (r < NF) NF += 0.3 * (r - NF); else NF += 0.001 * (r - NF);   // fond de bruit : descend vite, remonte tres lentement
                if (gate < 0 ? r > NF + 6.0 : gate > 0) { if (L < -150.0) L = on ? tgtDb - 20.0 * log10(g) : r; else L += kL * (r - L); }   // premier niveau : celui qui donne le gain en cours (pas de saut)
            }
            inDb = (float)L;
            if (on && L > -150.0) gTgt = pow(10.0, std::max(-40.0, std::min(maxDb, tgtDb - L)) / 20.0);
        }
        if (!on) return s;
        g += kG * (gTgt - g); gainDb = (float)(20.0 * log10(g + 1e-9));
        return (float)(s * g);
    }
};

static const double PI = 3.14159265358979323846;

// ---------- FFT radix-2 (float) ----------
class Fft {
public:
    explicit Fft(int n = 8192) { init(n); }
    void init(int n) {
        N = n; tw.resize(n / 2); rev.resize(n);
        for (int i = 0; i < n / 2; i++) tw[i] = std::complex<float>((float)cos(-2 * PI * i / n), (float)sin(-2 * PI * i / n));
        int lg = 0; while ((1 << lg) < n) lg++;
        for (int i = 0; i < n; i++) { int r = 0; for (int b = 0; b < lg; b++) if (i & (1 << b)) r |= 1 << (lg - 1 - b); rev[i] = r; }
    }
    void run(std::complex<float>* a) const {
        for (int i = 0; i < N; i++) if (i < rev[i]) std::swap(a[i], a[rev[i]]);
        for (int len = 2; len <= N; len <<= 1) {
            int half = len / 2, step = N / len;
            for (int i = 0; i < N; i += len)
                for (int j = 0; j < half; j++) { std::complex<float> u = a[i + j], v = a[i + j + half] * tw[j * step]; a[i + j] = u + v; a[i + j + half] = u - v; }
        }
    }
    int N = 0;
private:
    std::vector<std::complex<float>> tw; std::vector<int> rev;
};

// ---------- file audio mono sans verrou (1 producteur / 1 consommateur) ----------
class AudioRing {
public:
    AudioRing() : buf(16384), mask(16383) {}
    void push(float v) { uint32_t w = wr.load(std::memory_order_relaxed); buf[w & mask] = v; wr.store(w + 1, std::memory_order_release); }
    bool pop(float& v) { uint32_t r = rd.load(std::memory_order_relaxed); if (r == wr.load(std::memory_order_acquire)) return false; v = buf[r & mask]; rd.store(r + 1, std::memory_order_release); return true; }
    int fill() const { return (int)(wr.load(std::memory_order_acquire) - rd.load(std::memory_order_acquire)); }
    void clear() { rd.store(wr.load()); extra.store(0); }
    std::atomic<int> devPad{0};
    std::atomic<int> extra{0};      // marge ajoutee a la cible de remplissage apres des trous audio (gigue du systeme) : s adapte toute seule, redescend quand tout va bien
    uint32_t pushed() const { return wr.load(); } uint32_t popped() const { return rd.load(); }
private:
    std::vector<float> buf; uint32_t mask; std::atomic<uint32_t> wr{0}, rd{0};
};

// ---------- file IQ sans verrou (lecture USB -> traitement) ----------
class IqRing {
public:
    explicit IqRing(int lg = 21) : buf((size_t)1 << lg), mask(((uint32_t)1 << lg) - 1) {}
    void push(const float* p, int n) { uint32_t w = wr.load(std::memory_order_relaxed); for (int i = 0; i < n; i++) buf[(w + i) & mask] = p[i]; wr.store(w + n, std::memory_order_release); }
    int avail() const { return (int)(wr.load(std::memory_order_acquire) - rd.load(std::memory_order_relaxed)); }
    void pop(float* p, int n) { uint32_t r = rd.load(std::memory_order_relaxed); for (int i = 0; i < n; i++) p[i] = buf[(r + i) & mask]; rd.store(r + n, std::memory_order_release); }
    void clear() { rd.store(wr.load()); }
private:
    std::vector<float> buf; uint32_t mask; std::atomic<uint32_t> wr{0}, rd{0};
};

// ---------- biquad (double) ----------
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    void lowpass(double fs, double fc, double q) {
        double w = 2 * PI * fc / fs, c = cos(w), s = sin(w), al = s / (2 * q), a0 = 1 + al;
        b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    void notch(double fs, double f0, double q) {
        double w = 2 * PI * f0 / fs, c = cos(w), s = sin(w), al = s / (2 * q), a0 = 1 + al;
        b0 = 1 / a0; b1 = -2 * c / a0; b2 = 1 / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    void peaking(double fs, double f0, double q, double gainDb) {
        double A = pow(10.0, gainDb / 40), w = 2 * PI * f0 / fs, c = cos(w), s = sin(w), al = s / (2 * q), a0 = 1 + al / A;
        b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = -2 * c / a0; a2 = (1 - al / A) / a0;
    }
};
struct BiquadState { double z1 = 0, z2 = 0; };
static inline double bq(const Biquad& c, BiquadState& s, double x) { double y = c.b0 * x + s.z1; s.z1 = c.b1 * x - c.a1 * y + s.z2; s.z2 = c.b2 * x - c.a2 * y; return y; }

// ---------- notch manuel : coupe-bande Tchebychev II (inverse) a bords raides, 70 dB de rejection sur [f-bw/2 ; f+bw/2], passe-tout ailleurs ----------
// Prototype analogique passe-bas (bord de rejection 1) transpose en coupe-bande puis transformation bilineaire. Pas de FFT : aucun retard de bloc,
// seul le retard de groupe du filtre (quelques ms au bord de la bande coupee, nul loin du notch). Renvoie le nombre de cellules biquad (n/2 * 2).
static inline int notchDesign(double fs, double f, double bw, Biquad* out) {
    typedef std::complex<double> C;
    int n = bw < 30 ? 4 : bw < 250 ? 6 : 8;
    double f1 = std::max(4.0, f - bw / 2), f2 = std::min(0.47 * fs, f + bw / 2); if (f2 < f1 + 1) f2 = f1 + 1;
    const double K = 2 * fs, w1 = K * tan(PI * f1 / fs), w2 = K * tan(PI * f2 / fs), B = w2 - w1, w02 = w1 * w2;
    const double v = asinh(sqrt(1e7 - 1.0)) / n; int cnt = 0;
    for (int k = 1; k <= n / 2; k++) {
        double th = (2 * k - 1) * PI / (2 * n), zk = 1.0 / cos(th);
        C p = 1.0 / C(-sinh(v) * sin(th), cosh(v) * cos(th));
        C r = std::sqrt(B * B - 4.0 * p * p * w02); C S[2] = { (B + r) / (2.0 * p), (B - r) / (2.0 * p) };
        if (fabs(S[1].imag()) > fabs(S[0].imag())) std::swap(S[0], S[1]);
        double R = sqrt(B * B + 4 * zk * zk * w02), wz[2] = { (B + R) / (2 * zk), fabs(B - R) / (2 * zk) };   // zeros a +-j wz
        for (int j = 0; j < 2; j++) {
            C zp = (K + S[j]) / (K - S[j]); double cphi = (K * K - wz[j] * wz[j]) / (K * K + wz[j] * wz[j]);
            Biquad& q = out[cnt++]; double g = (1 + (-2 * zp.real()) + std::norm(zp)) / (2 - 2 * cphi);
            q.a1 = -2 * zp.real(); q.a2 = std::norm(zp); q.b0 = g; q.b1 = -2 * cphi * g; q.b2 = g;
        }
    }
    return cnt;
}
static inline double notchMag(const Biquad* q, int n, double fs, double f) {
    double w = 2 * PI * f / fs; std::complex<double> e1(cos(-w), sin(-w)), e2 = e1 * e1; double m = 1;
    for (int i = 0; i < n; i++) { std::complex<double> nu = q[i].b0 + q[i].b1 * e1 + q[i].b2 * e2, de = 1.0 + q[i].a1 * e1 + q[i].a2 * e2; m *= std::abs(nu) / std::max(1e-30, std::abs(de)); }
    return m;
}


// ---------- notch automatique (annulation de battements) ----------
// Analyse FFT 8192 points (6 Hz) toutes les 21 ms. Une raie est retenue si elle est (1) etroite, (2) nettement au-dessus du fond voisin et
// (3) presente aux memes bins sur plusieurs analyses de suite : une porteuse repond en ~0,1 s, la parole (harmoniques qui bougent) ne passe pas.
// Chaque raie recoit un notch tres etroit (10 Hz) qui suit sa derive ; jusqu'a 8 raies en meme temps.
class AutoNotch {
public:
    static const int N = 4096, HOP = 512, MAXT = 8;
    AutoNotch() : fft(N), win(N), buf(N, 0.0f), ps(N / 2, 0.0f), cs(N / 2 + 1, 0.0), a(N) { for (int i = 0; i < N; i++) win[i] = (float)(0.5 - 0.5 * cos(2 * PI * i / (N - 1))); }
    void setRate(double fs) { fs_ = fs; reset(); }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); std::fill(ps.begin(), ps.end(), 0.0f); for (auto& t : tn) { t.on = false; t.life = 0; t.st = BiquadState(); } cnt = 0; pos = 0; }
    double run(double x) {
        buf[pos] = (float)x; pos = (pos + 1) & (N - 1);
        if (++cnt >= HOP) { cnt = 0; analyse(); }
        double y = x;
        for (auto& t : tn) if (t.on) y = bq(t.bq, t.st, y);
        return y;
    }
    int activeCount() const { int n = 0; for (auto& t : tn) if (t.on) n++; return n; }
private:
    struct Tone { double f = 0, lastF = 0; int life = 0; bool on = false; Biquad bq; BiquadState st; };
    struct Cand { double f, r; };
    void analyse() {
        for (int i = 0; i < N; i++) a[i] = std::complex<float>(buf[(pos + i) & (N - 1)] * win[i], 0.f);
        fft.run(a.data());
        const double bin = fs_ / N; const int k0 = std::max(22, (int)(200.0 / bin)), k1 = std::min(N / 2 - 60, (int)(5500.0 / bin));
        for (int k = 0; k < N / 2; k++) { float p = std::norm(a[k]); ps[k] = 0.5f * ps[k] + 0.5f * p; }
        cs[0] = 0; for (int k = 0; k < N / 2; k++) cs[k + 1] = cs[k] + ps[k];
        Cand cand[MAXT]; int nc = 0;
        for (int k = k0; k < k1; k++) {
            float pk = ps[k]; if (!(pk >= ps[k - 1] && pk >= ps[k - 2] && pk > ps[k + 1] && pk >= ps[k + 2])) continue;
            if (pk < 12.0f * std::max(ps[k - 3], ps[k + 3])) continue;                    // raie etroite (lobe principal de la fenetre seulement)
            double ref = (cs[k - 4] - cs[k - 20] + cs[k + 21] - cs[k + 5]) / 32.0 + 1e-12;      // fond voisin (hors raie)
            double r = pk / ref; if (r < 9.0) continue;                                    // au moins ~9,5 dB au-dessus du fond
            double l = log((double)ps[k - 1] + 1e-20), c0 = log((double)pk + 1e-20), rr = log((double)ps[k + 1] + 1e-20), den = l - 2 * c0 + rr;
            double dlt = fabs(den) > 1e-9 ? 0.5 * (l - rr) / den : 0.0; if (dlt > 0.5) dlt = 0.5; if (dlt < -0.5) dlt = -0.5;
            double f = (k + dlt) * bin;
            int p2 = nc; if (nc < MAXT) nc++; else if (r <= cand[MAXT - 1].r) continue; else p2 = MAXT - 1;
            while (p2 > 0 && cand[p2 - 1].r < r) { cand[p2] = cand[p2 - 1]; p2--; } cand[p2] = { f, r };
        }
        bool used[MAXT] = {};
        for (auto& t : tn) {       // suivi des raies connues
            bool hit = false;
            if (t.life > 0) for (int i = 0; i < nc; i++) if (!used[i] && fabs(cand[i].f - t.f) < 2.5 * bin) { used[i] = true; hit = true; t.f += 0.5 * (cand[i].f - t.f); t.life = std::min(t.life + 1, 40); break; }
            if (!hit && t.life > 0) { t.life -= 2; if (t.life <= 0) { t.on = false; t.life = 0; t.st = BiquadState(); } }
        }
        for (int i = 0; i < nc; i++) {   // nouvelles raies
            if (used[i]) continue;
            for (auto& t : tn) if (t.life <= 0) { t.f = cand[i].f; t.life = 1; t.on = false; break; }
        }
        for (auto& t : tn) {
            if (t.life >= 4 && !t.on) { t.on = true; t.bq.notch(fs_, t.f, std::max(6.0, t.f / 10.0)); t.lastF = t.f; }
            else if (t.on && fabs(t.f - t.lastF) > 0.3) { t.bq.notch(fs_, t.f, std::max(6.0, t.f / 10.0)); t.lastF = t.f; }
        }
    }
    Fft fft; std::vector<float> win, buf, ps; std::vector<double> cs; std::vector<std::complex<float>> a; int cnt = 0, pos = 0; double fs_ = 48000;
    Tone tn[MAXT];
};

// ---------- filtre adaptatif de ligne (ALE, NLMS) : NR = sortie predite, notch automatique = erreur ----------
class AdaptiveLine {
public:
    AdaptiveLine(int taps = 64, int delay = 24) : L(taps), D(delay), w(taps, 0.0), u(taps + delay + 1, 0.0) {}
    double run(double x, double mu, double& err) {
        for (int i = (int)u.size() - 1; i > 0; i--) u[i] = u[i - 1]; u[0] = x;
        double y = 0, p = 1e-9;
        for (int i = 0; i < L; i++) { double v = u[D + i]; y += w[i] * v; p += v * v; }
        err = x - y; double g = mu * err / p;
        for (int i = 0; i < L; i++) w[i] += g * u[D + i];
        return y;
    }
    void reset() { std::fill(w.begin(), w.end(), 0.0); std::fill(u.begin(), u.end(), 0.0); }
private:
    int L, D; std::vector<double> w, u;
};

enum Mode { M_LSB, M_USB, M_CW, M_DIG, M_AM, M_SAM, M_FM, M_COUNT };
static const char* MODE_NAMES[M_COUNT] = { "LSB", "USB", "CW", "DIG", "AM", "SAM", "FM" };
static inline bool isSsb(int m) { return m <= M_DIG; }

class Recorder;

class Receiver {
public:
    Receiver();
    void setInputRate(int fs);                 // debit IQ de la cle
    void process(const float* iq, int n);      // fil de traitement
    AudioRing audio;                           // sortie mono (debit audioRate)
    int audioRate = 48000;

    // ---- parametres (modifiables depuis l'interface) ----
    std::atomic<double> offsetHz{0};           // frequence d'ecoute - centre affiche
    std::atomic<int> mode{M_USB};
    std::atomic<bool> sbSwap{false};           // echange USB/LSB a la demodulation (SDRplay : I/Q de sens oppose)
    std::atomic<bool> invert{false};          // inversion de spectre (miroir, echange I/Q)
    std::atomic<float> bwLo{300}, bwHi{2700};  // bande passante (distance a la porteuse) ; AM/SAM/FM : demi-largeur = bwHi
    std::atomic<float> ifShift{0};             // decalage de la bande passante (Hz)
    std::atomic<int> agcMode{2};               // 0 off, 1 rapide, 2 moyen, 3 lent
    float agcTab[M_COUNT][3][3] = {};          // reglages AGC par mode et par vitesse (rapide, moyen, lent) : attaque, decroissance, maintien en ms ; 0 = valeurs par defaut
    std::atomic<int> agcVer{0};                // a incrementer apres modification de agcTab
    std::atomic<float> rxGainDb{0};            // gain de reception de la bande en cours (spectre, S-metre et son)
    std::atomic<int> attStepCdb{0};            // 1.64 : pas d ATT auto a absorber (centiemes de dB, cumul) : compense aussitot puis efface en ~3 s
    double attComp_ = 0, attCompCur_ = 0;
    std::atomic<float> agcThreshDb{-90};
    std::atomic<bool> agcAuto{false}; std::atomic<float> agcSnrDb{28}, agcAutoDb{-100}; std::atomic<float> agcSnrAdj{0}; std::atomic<bool> volAutoSnr{true};   // 1.61 : S/N de l AGC Auto abaisse par pas de 1 dB quand le volume auto est au gain maximal   // CAG auto : seuil = fond de bruit + S/N (comme ExpertSDR3)       // seuil (dBFS) : gain maximal limite
    std::atomic<float> volume{0.7f};
    std::atomic<bool> volAuto{false}; std::atomic<float> volAutoDb{0}, volInDb{-200}, volAutoTgt{-14}, volAutoMax{30}, volAutoReact{30};   // 1.61 : volume auto : gain total applique (dB), niveau mesure avant volume (dBFS), niveau cible a la sortie (dBFS), gain maximal (dB), reactivite 1 a 100 %
    std::atomic<bool> notchOn{false}; std::atomic<float> notchHz{1000};
    std::atomic<float> notchF[20]; std::atomic<int> notchN{0}; std::atomic<float> notchBw{50};   // jusqu'a 20 notchs manuels
    std::atomic<bool> nbRfOn{false}, nbIfOn{false}; std::atomic<float> nbLevel{6}, nbIfLevel{6};
    std::atomic<int> nrType{0}, nrLevel{5}, dnfType{0}, dnfLevel{5};     // type de DNR (0 = ALE d'origine, 1 IA, 2 Wiener, 3 MMSE-LSA, 4 IA 2) et de DNF (0 = AutoNotch d'origine, 1 d'origine SDRLink, 2 adaptatif, 3 spectral) ; niveaux 1 a 10
    std::atomic<float> nrDelayMs{0}, dnfDelayMs{0};                     // retard theorique des types actifs (ms)
    float fxDelayMs() const { return (nrOn.load() && nrType.load() ? nrDelayMs.load() : 0.f) + (anotchOn.load() && dnfType.load() && mode.load() != M_CW ? dnfDelayMs.load() : 0.f); }
    std::atomic<bool> nrOn{false}; std::atomic<float> nrAmount{0.5f};     // reduction de bruit (ALE)
    std::atomic<bool> anotchOn{false};                                   // notch automatique
    std::atomic<bool> afcOn{false};
    std::atomic<bool> wfm{false};              // FM large (radiodiffusion) : actif seulement avec le mode FM ; chaine a ~192 kHz, passe-bas 15 kHz et desaccentuation 50 us
    std::atomic<float> squelchDb{-200};
    std::atomic<bool> mute{false};
    std::atomic<float> agcAutoSmooth{2.0f};   // 1.53 : lissage du seuil de l AGC Auto (s, 0,2 a 15)
    std::atomic<bool> agcHold{false};          // emission en cours (+ duree reglee) : fond de bruit, seuil auto et enveloppe de l AGC figes (pas de saut de bruit a la reprise)
    std::atomic<bool> txMute{false};           // coupure automatique pendant l'emission du poste
    std::atomic<int> filterOrder{12};
    std::atomic<bool> eqOn{false};             // egaliseur audio 10 bandes
    std::atomic<float> eqDb[10];
    // ---- mesures ----
    std::atomic<float> sShownDb{0};            // niveau AFFICHE par le S-metre (condensateur : retenue + retombee) : c est lui que le squelch compare, comme l aiguille
    std::atomic<float> sMeterDb{-140};         // niveau dans la bande passante (dBFS)
    std::atomic<bool> volGate{true}, sigNow{false}; std::atomic<float> volGateDb{6}, chanNfDb{-200}, sigExcDb{0};   // 1.63 : volume auto : sigNow = signal dans la bande passante au-dessus du bruit moyen du spectre (+-10 kHz) + seuil (calcule par main.cpp) ; sans signal, le gain ne monte pas
    std::atomic<float> peakDb{-140}; std::atomic<float> pepDb{-140};   // pepDb : crete (puissance instantanee maximale sur 20 ms), pour le mode PEP du S-metre
    std::atomic<uint64_t> samplesIn{0};
    std::atomic<int> audioFillTarget{384};
    std::atomic<Recorder*> recAf{nullptr}, recIq{nullptr};
    std::atomic<AudioRing*> netTap{nullptr};   // 1.42 : copie de l'audio demodule (avant volume, 0 pendant la coupure TX) pour le serveur distant
    void afFeed(float s) { uint32_t aw = afW_.load(std::memory_order_relaxed); afRing_[aw & (afRing_.size() - 1)] = s; afW_.store(aw + 1, std::memory_order_release); }   // 1.42 : client distant (spectre audio)

    // instantane du signal IQ (apres inversion), pour le spectre ; renvoie n echantillons
    void snapshot(std::complex<float>* dst, int n);
    // instantane de l'audio demodule (avant volume) pour le spectre audio
    void afSnapshot(float* dst, int n);

private:
    void rebuild();
    void setupDecim(bool wide);                 // decimateur : etroit (48 kHz) ou large (~192 kHz, WFM)
    bool wide_ = false; Biquad wl_[2]; BiquadState wls_[2]; double wde_ = 0, wdeA_ = 0;
    void demodSample(std::complex<double> y);   // y : echantillon a Fi
    int fs_ = 192000, D_ = 4; double Fi_ = 48000;
    // melangeur
    std::complex<double> rot_{1, 0}, rotInc_{1, 0}; double lastOffset_ = 1e99; int mixCount_ = 0;
    // decimateur FIR polyphase
    std::vector<double> taps_; std::vector<double> dI_, dQ_; int dPos_ = 0, dPhase_ = 0;
    // filtre de canal
    int lastMode_ = -1; float lastLo_ = -1, lastHi_ = -1, lastShift_ = -9999; int lastOrder_ = -1, lastAgc_ = -1, lastAgcVer_ = -1; float lastSmooth_ = -1; double autoK_ = 0.03;
    std::vector<Biquad> chan_; std::vector<BiquadState> sI_, sQ_;
    double fcen_ = 0, fout_ = 0; double phC_ = 0, phO_ = 0, wC_ = 0, wO_ = 0;
    bool conj_ = false;
    // AGC
    double env_ = 1e-4; double atk_ = 0, dec_ = 0; int hangN_ = 0, hangCnt_ = 0;
    // DNR / DNF portes de SDRLink
    std::unique_ptr<FxCore> nrFx_, dnfFx_; int nrFxType_ = 0, nrFxLevel_ = 0, dnfFxType_ = 0, dnfFxLevel_ = 0, fxRate_ = 0; bool nrFxReset_ = false, dnfFxReset_ = false;
    double fxRun(std::unique_ptr<FxCore>& core, int& cur, int& curLvl, bool& needReset, bool isNr, int t, int lvl, double in);
    // detecteurs
    double dc_ = 0, samTheta_ = 0, samInt_ = 0; std::complex<double> prev_{1, 0};
    double afcW_ = 0, afcPh_ = 0;
    // notch audio, egaliseur
    Biquad nt_; BiquadState nts_; float lastNotch_ = -1;
    Biquad nt10_[160]; BiquadState nts10_[160]; int ntN_[20] = {}; float lastNF_[20]; float lastNBw_ = -1; double lastNFi_ = 0; AutoNotch an2_;
    Biquad eq_[10]; BiquadState eqs_[10]; float lastEq_[10];
    AdaptiveLine nr_{96, 32}, an_{64, 20};
    // reechantillonneur Fi -> audioRate (Hermite)
    double rsPos_ = 0; double h_[4] = {0, 0, 0, 0};
    // blankers
    double nf_ = 1e-4, nfUp_ = 0, nfDn_ = 0, thrS_ = 1e-5; int autoCnt_ = 0;
    double nbAvg_ = 0.01, nbIfAvg_ = 1e-6; std::complex<double> nbHold_{0, 0};
    // anneaux
    std::vector<std::complex<float>> ring_; std::atomic<uint32_t> ringW_{0};
    std::vector<float> afRing_; std::atomic<uint32_t> afW_{0};
    double sAcc_ = 0, sMax_ = 0; int sCnt_ = 0;
    double volCur_ = 0, sqGate_ = 1.0; AutoLevel lev_; bool levOn_ = false;
};
