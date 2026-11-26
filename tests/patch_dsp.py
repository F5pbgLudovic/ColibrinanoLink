import re
pd = r'J:\claude\colibrinano\src\dsp.h'
pc = r'J:\claude\colibrinano\src\dsp.cpp'
h = open(pd, encoding='utf-8').read()
c = open(pc, encoding='utf-8').read()

def rep(s, a, b):
    assert a in s, a[:70]
    return s.replace(a, b, 1)

# ---- classe AutoNotch (apres bq) ----
auto = r'''
// ---------- notch automatique (annulation de battements) : detecte les raies stables de l'audio et ne filtre que celles-la ----------
// La parole est moyennee dans le temps (0,7 s) : ses harmoniques bougent et n'atteignent pas le seuil ; une porteuse de battement, si.
class AutoNotch {
public:
    static const int N = 4096, HOP = 1024, MAXT = 4;
    AutoNotch() : fft(N), win(N), buf(N, 0.0f), pl(N / 2, 0.0f) { for (int i = 0; i < N; i++) win[i] = (float)(0.5 - 0.5 * cos(2 * PI * i / (N - 1))); }
    void setRate(double fs) { fs_ = fs; reset(); }
    void reset() { std::fill(buf.begin(), buf.end(), 0.0f); std::fill(pl.begin(), pl.end(), 0.0f); for (auto& t : tn) { t.on = false; t.life = 0; t.st = BiquadState(); } cnt = 0; pos = 0; }
    double run(double x) {
        buf[pos] = (float)x; pos = (pos + 1) & (N - 1);
        if (++cnt >= HOP) { cnt = 0; analyse(); }
        double y = x;
        for (auto& t : tn) if (t.on) y = bq(t.bq, t.st, y);
        return y;
    }
    int activeCount() const { int n = 0; for (auto& t : tn) if (t.on) n++; return n; }
private:
    struct Tone { double f = 0; int life = 0; bool on = false; Biquad bq; BiquadState st; };
    void analyse() {
        std::vector<std::complex<float>> a(N);
        for (int i = 0; i < N; i++) a[i] = std::complex<float>(buf[(pos + i) & (N - 1)] * win[i], 0.f);
        fft.run(a.data());
        const double bin = fs_ / N; const int k0 = std::max(8, (int)(180.0 / bin)), k1 = std::min(N / 2 - 30, (int)(5500.0 / bin));
        for (int k = 0; k < N / 2; k++) { float p = std::norm(a[k]); pl[k] += 0.03f * (p - pl[k]); }
        // candidats : maxima locaux nettement au-dessus du voisinage
        struct Cand { double f, r; }; Cand cand[MAXT]; int nc = 0;
        for (int k = k0; k < k1; k++) {
            if (!(pl[k] >= pl[k - 1] && pl[k] > pl[k + 1])) continue;
            double ref = 0; int m = 0;
            for (int d = 6; d <= 26; d++) { ref += pl[k - d] + pl[k + d]; m += 2; } ref = ref / m + 1e-12;
            double r = pl[k] / ref; if (r < 14.0) continue;            // > 11 dB au-dessus du fond
            double l = log(pl[k - 1] + 1e-20), c0 = log(pl[k] + 1e-20), rr = log(pl[k + 1] + 1e-20), den = l - 2 * c0 + rr;
            double dlt = fabs(den) > 1e-9 ? 0.5 * (l - rr) / den : 0.0; double f = (k + dlt) * bin;
            // insere en gardant les MAXT meilleurs
            int pos2 = nc; if (nc < MAXT) nc++; else if (r <= cand[MAXT - 1].r) continue; else pos2 = MAXT - 1;
            while (pos2 > 0 && cand[pos2 - 1].r < r) { cand[pos2] = cand[pos2 - 1]; pos2--; } cand[pos2] = { f, r };
        }
        bool used[MAXT] = {};
        for (auto& t : tn) {       // suivi des raies existantes
            bool hit = false;
            for (int i = 0; i < nc; i++) if (!used[i] && t.life > 0 && fabs(cand[i].f - t.f) < 3 * bin) { used[i] = true; hit = true; t.f += 0.3 * (cand[i].f - t.f); t.life = std::min(t.life + 1, 80); break; }
            if (!hit && t.life > 0) { t.life -= 2; if (t.life <= 0) { t.on = false; t.life = 0; } }
        }
        for (int i = 0; i < nc; i++) {   // nouvelles raies
            if (used[i]) continue;
            for (auto& t : tn) if (t.life <= 0) { t.f = cand[i].f; t.life = 1; t.on = false; break; }
        }
        for (auto& t : tn) {
            if (t.life >= 10 && !t.on) { t.on = true; t.bq.notch(fs_, t.f, std::max(8.0, t.f / 25.0)); t.lastF = t.f; }
            else if (t.on && fabs(t.f - t.lastF) > 0.7) { t.bq.notch(fs_, t.f, std::max(8.0, t.f / 25.0)); t.lastF = t.f; }
        }
    }
    struct ToneX : Tone { double lastF = 0; };
    Fft fft; std::vector<float> win, buf, pl; int cnt = 0, pos = 0; double fs_ = 48000;
public:
    struct T2 : Tone { double lastF = 0; };
private:
    T2 tn[MAXT];
};
'''
# T2 doit etre defini avant d'etre utilise par analyse : simplification -> remplacer Tone par version avec lastF
auto = auto.replace('struct Tone { double f = 0; int life = 0; bool on = false; Biquad bq; BiquadState st; };', 'struct Tone { double f = 0, lastF = 0; int life = 0; bool on = false; Biquad bq; BiquadState st; };')
auto = auto.replace('    struct ToneX : Tone { double lastF = 0; };\n', '').replace('public:\n    struct T2 : Tone { double lastF = 0; };\nprivate:\n    T2 tn[MAXT];', '    Tone tn[MAXT];')
h = rep(h, '// ---------- filtre adaptatif de ligne (ALE, NLMS)', auto + '\n// ---------- filtre adaptatif de ligne (ALE, NLMS)')

# ---- champs de Receiver ----
h = rep(h, 'std::atomic<bool> notchOn{false}; std::atomic<float> notchHz{1000};',
        'std::atomic<bool> notchOn{false}; std::atomic<float> notchHz{1000};\n    std::atomic<float> notchF[10]; std::atomic<int> notchN{0}; std::atomic<float> notchBw{50};   // jusqu\'a 10 notchs manuels')
h = rep(h, 'std::atomic<float> nbLevel{6};', 'std::atomic<float> nbLevel{6}, nbIfLevel{6};')
h = rep(h, 'Biquad nt_; BiquadState nts_; float lastNotch_ = -1;',
        'Biquad nt_; BiquadState nts_; float lastNotch_ = -1;\n    Biquad nt10_[10]; BiquadState nts10_[10]; float lastNF_[10]; float lastNBw_ = -1; AutoNotch an2_;')
# ---- cpp ----
c = rep(c, 'ring_.assign(1 << 16, std::complex<float>(0, 0));', 'ring_.assign(1 << 19, std::complex<float>(0, 0));')
c = rep(c, 'afRing_.assign(1 << 15, 0.0f);', 'afRing_.assign(1 << 16, 0.0f);')
c = rep(c, 'for (int i = 0; i < 10; i++) { eqDb[i] = 0.0f; lastEq_[i] = -999; }',
        'for (int i = 0; i < 10; i++) { eqDb[i] = 0.0f; lastEq_[i] = -999; notchF[i] = 0.f; lastNF_[i] = -1.f; }')
c = rep(c, 'double a = std::abs(z); double k = nbLevel.load();', 'double a = std::abs(z); double k = nbIfLevel.load();')
c = rep(c, 'if (anotchOn.load()) { double e; an_.run(out, 0.004, e); out = e; }', 'if (anotchOn.load() && md != M_CW) out = an2_.run(out);')
c = rep(c, 'if (notchOn.load()) { float f = notchHz.load(); if (f != lastNotch_) { lastNotch_ = f; nt_.notch(Fi_, f, 12.0); } out = bq(nt_, nts_, out); }',
        'if (notchOn.load()) { int nn = notchN.load(); float bw = notchBw.load(); for (int i = 0; i < nn && i < 10; i++) { float f = notchF[i].load(); if (f < 20.f) continue; if (f != lastNF_[i] || bw != lastNBw_) { lastNF_[i] = f; nt10_[i].notch(Fi_, f, std::max(1.0, (double)f / std::max(5.0f, bw))); } out = bq(nt10_[i], nts10_[i], out); } lastNBw_ = bw; }')
c = rep(c, 'Fi_ = (double)fs / D_;', 'Fi_ = (double)fs / D_; an2_.setRate(Fi_);')
open(pd, 'w', encoding='utf-8').write(h)
open(pc, 'w', encoding='utf-8').write(c)
print('dsp ok')
