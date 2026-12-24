#define NOMINMAX
#include "dsp.h"
#include "rec.h"
#include <string.h>

typedef std::complex<double> cd;

Receiver::Receiver() {
    ring_.assign(1 << 19, std::complex<float>(0, 0));
    afRing_.assign(1 << 16, 0.0f);
    for (int i = 0; i < 10; i++) { eqDb[i] = 0.0f; lastEq_[i] = -999; notchF[i] = 0.f; }
    for (int i = 0; i < 20; i++) { notchF[i] = 0.f; lastNF_[i] = -1.f; }
    setInputRate(192000);
}

void Receiver::setInputRate(int fs) {
    fs_ = fs;
    setupDecim(wfm.load() && mode.load() == M_FM);
}

void Receiver::setupDecim(bool wide) {
    const int fs = fs_; wide_ = wide;
    D_ = std::max(1, (int)std::lround(fs / (wide ? 200000.0 : 48000.0)));
    Fi_ = (double)fs / D_; an2_.setRate(Fi_); nfDn_ = 1.0 - exp(-1.0 / (0.05 * Fi_)); nfUp_ = 1.0 - exp(-1.0 / (10.0 * Fi_)); lastSmooth_ = -1;
    // filtre de decimation : passe-bas 16 kHz, Blackman (WFM : 0,42 x Fi, soit ~80 kHz)
    double cut = wide ? 0.42 * Fi_ : 16000.0, trans = std::max(4000.0, Fi_ - 2 * cut);
    int T = (int)(5.5 * fs / trans) | 1; if (T < 15) T = 15;
    taps_.assign(T, 0.0);
    double sum = 0;
    for (int i = 0; i < T; i++) {
        double m = i - (T - 1) / 2.0, x = 2 * PI * cut / fs * m;
        double s = (m == 0) ? 2 * cut / fs : sin(x) / (PI * m);
        double w = 0.42 - 0.5 * cos(2 * PI * i / (T - 1)) + 0.08 * cos(4 * PI * i / (T - 1));
        taps_[i] = s * w; sum += taps_[i];
    }
    for (auto& t : taps_) t /= sum;
    dI_.assign(2 * T, 0.0); dQ_.assign(2 * T, 0.0); dPos_ = 0; dPhase_ = 0;
    lastMode_ = -1; lastOffset_ = 1e99; rsPos_ = 0;
    if (wide) { wl_[0].lowpass(Fi_, 15000.0, 0.5412); wl_[1].lowpass(Fi_, 15000.0, 1.3066); wls_[0] = BiquadState(); wls_[1] = BiquadState(); wdeA_ = 1.0 - exp(-1.0 / (50e-6 * Fi_)); wde_ = 0; }
    for (int i = 0; i < 10; i++) { lastEq_[i] = -999; lastNF_[i] = -1.f; } lastNBw_ = -1.f;   // coefficients des filtres audio a refaire au nouveau debit
    rebuild();
}

void Receiver::rebuild() {
    int m = mode.load(); float lo = bwLo.load(), hi = bwHi.load(), sh = ifShift.load(); int ord = filterOrder.load();
    double width, cen;
    conj_ = (m == M_LSB);
    if (isSsb(m)) { width = std::max(50.0f, hi - lo); cen = (lo + hi) / 2.0 + sh; fout_ = (lo + hi) / 2.0; }
    else { width = std::max(100.0f, 2.0f * hi); cen = sh; fout_ = 0; }
    fcen_ = cen; wC_ = 2 * PI * fcen_ / Fi_; wO_ = 2 * PI * fout_ / Fi_;
    double fc = std::min(width / 2.0, 0.45 * Fi_);
    if (ord < 2) ord = 2; if (ord > 16) ord = 16; ord &= ~1;
    int ns = ord / 2;
    chan_.assign(ns, Biquad()); if ((int)sI_.size() != ns) { sI_.assign(ns, BiquadState()); sQ_.assign(ns, BiquadState()); }
    for (int k = 1; k <= ns; k++) { double q = 1.0 / (2.0 * sin((2 * k - 1) * PI / (2.0 * ord))); chan_[k - 1].lowpass(Fi_, fc, q); }
    lastMode_ = m; lastLo_ = lo; lastHi_ = hi; lastShift_ = sh; lastOrder_ = ord;
    int a = agcMode.load(); lastAgc_ = a; lastAgcVer_ = agcVer.load();
    double att = 0.002, decT = 0.4; int hang = 0;
    if (a >= 1 && a <= 3) {
        static const float DEF[3][3] = { { 2, 80, 0 }, { 2, 400, 100 }, { 2, 2000, 500 } };   // attaque, decroissance, maintien (ms)
        float p[3] = { DEF[a - 1][0], DEF[a - 1][1], DEF[a - 1][2] }; const float* t = agcTab[(m >= 0 && m < M_COUNT) ? m : 0][a - 1];
        if (t[0] > 0) { p[0] = t[0]; p[1] = t[1]; p[2] = t[2]; }
        att = std::max(0.00005, p[0] / 1000.0); decT = std::max(0.001, p[1] / 1000.0); hang = (int)(std::max(0.0f, p[2]) / 1000.0 * Fi_);
    }
    atk_ = 1.0 - exp(-1.0 / (att * Fi_)); dec_ = 1.0 - exp(-1.0 / (decT * Fi_)); hangN_ = hang;
}

void Receiver::snapshot(std::complex<float>* dst, int n) {
    uint32_t w = ringW_.load(std::memory_order_acquire);
    uint32_t mask = (uint32_t)ring_.size() - 1;
    for (int i = 0; i < n; i++) dst[i] = ring_[(w - n + i) & mask];
}
void Receiver::afSnapshot(float* dst, int n) {
    uint32_t w = afW_.load(std::memory_order_acquire);
    uint32_t mask = (uint32_t)afRing_.size() - 1;
    for (int i = 0; i < n; i++) dst[i] = afRing_[(w - n + i) & mask];
}

void Receiver::process(const float* iq, int n) {
    int m = mode.load(); double off = offsetHz.load();
    { const bool wd = wfm.load() && m == M_FM; if (wd != wide_) setupDecim(wd); }
    if (m != lastMode_ || bwLo.load() != lastLo_ || bwHi.load() != lastHi_ || ifShift.load() != lastShift_ || filterOrder.load() != lastOrder_ || agcMode.load() != lastAgc_ || agcVer.load() != lastAgcVer_) rebuild();
    if (off != lastOffset_) { lastOffset_ = off; double w = 2 * PI * off / fs_; rotInc_ = cd(cos(w), sin(w)); }
    if (Recorder* r = recIq.load()) r->push(iq, n * 2);
    const bool inv = invert.load(), nb = nbRfOn.load(); const double nbk = (double)nbLevel.load() * nbLevel.load();
    const int T = (int)taps_.size();
    uint32_t w = ringW_.load(std::memory_order_relaxed); const uint32_t mask = (uint32_t)ring_.size() - 1;
    const float rg = powf(10.0f, rxGainDb.load() / 20.0f);
    // 1.64 : pas d ATT auto compense par un gain numerique qui s efface progressivement (plus d a-coup dans le son)
    { int st = attStepCdb.exchange(0); if (st) attComp_ = std::max(-40.0, std::min(40.0, attComp_ + st / 100.0)); }
    const double c0 = attCompCur_; const double dt = (double)n / std::max(1, fs_);
    attComp_ *= exp(-dt / 1.2);                                   // efface en ~3 s
    if (fabs(attComp_) < 0.01) attComp_ = 0;
    attCompCur_ += (attComp_ - attCompCur_) * (1.0 - exp(-dt / 0.03));   // entree sur ~30 ms (latence USB de la cle)
    const float cg0 = (float)pow(10.0, c0 / 20.0), cg1 = (float)pow(10.0, attCompCur_ / 20.0), cgk = n > 0 ? (cg1 - cg0) / n : 0.f;
    for (int i = 0; i < n; i++) {
        const float g = rg * (cg0 + cgk * i);
        float re = iq[2 * i] * g, im = iq[2 * i + 1] * g;
        if (inv) std::swap(re, im);                       // inversion de spectre
        ring_[w & mask] = std::complex<float>(re, im); w++;
        double xr = re, xi = im;
        if (nb) {   // blanker d'impulsions (RF, debit complet)
            double p = xr * xr + xi * xi;
            if (p > nbk * nbAvg_ && nbAvg_ > 1e-14) { xr = xi = 0; } else nbAvg_ += 0.0005 * (p - nbAvg_);
        }
        // melange vers la frequence d'ecoute : x * conj(rot)
        double vr = xr * rot_.real() + xi * rot_.imag(), vi = xi * rot_.real() - xr * rot_.imag();
        rot_ *= rotInc_;
        if ((++mixCount_ & 1023) == 0) rot_ /= std::abs(rot_);
        if (--dPos_ < 0) dPos_ = T - 1;
        dI_[dPos_] = dI_[dPos_ + T] = vr; dQ_[dPos_] = dQ_[dPos_ + T] = vi;
        if (++dPhase_ >= D_) {
            dPhase_ = 0;
            const double* pi = &dI_[dPos_]; const double* pq = &dQ_[dPos_]; const double* h = taps_.data();
            double sr = 0, si = 0;
            for (int k = 0; k < T; k++) { sr += h[k] * pi[k]; si += h[k] * pq[k]; }
            demodSample(cd(sr, si));
        }
    }
    ringW_.store(w, std::memory_order_release);
    samplesIn += n;
}

// DNR / DNF portes de SDRLink : cree le traitement a la demande (dans le fil DSP), applique niveau et remise a zero, traite un echantillon
double Receiver::fxRun(std::unique_ptr<FxCore>& core, int& cur, int& curLvl, bool& needReset, bool isNr, int t, int lvl, double in) {
    int rate = (int)floor(Fi_ + 0.5);
    if (rate != fxRate_) { nrFx_.reset(); dnfFx_.reset(); nrFxType_ = dnfFxType_ = 0; fxRate_ = rate; }
    if (!core || cur != t) { core.reset(isNr ? makeDnr(t, rate) : makeDnf(t, rate)); cur = t; curLvl = -1; needReset = false; if (core) { float d = (float)(core->delaySamples() * 1000.0 / rate); if (isNr) nrDelayMs = d; else dnfDelayMs = d; } }
    if (!core) return in;
    if (curLvl != lvl) { core->setLevel(lvl); curLvl = lvl; }
    if (needReset) { core->reset(); needReset = false; }
    float xi = (float)in, yo = 0; core->process(&xi, 1, &yo);
    if (yo != yo || yo > 1e6f || yo < -1e6f) { core->reset(); return 0; }
    return yo;
}

void Receiver::demodSample(cd y) {
    const int md = mode.load();
    if (conj_ != sbSwap.load()) y = std::conj(y);
    // AFC : correction lente de frequence (alimentee par la PLL du SAM)
    if (afcOn.load() && md == M_SAM) { y *= cd(cos(-afcPh_), sin(-afcPh_)); afcPh_ += afcW_; if (afcPh_ > PI) afcPh_ -= 2 * PI; else if (afcPh_ < -PI) afcPh_ += 2 * PI; }
    // decalage vers le centre de la bande passante
    cd rc(cos(phC_), -sin(phC_)); phC_ += wC_; if (phC_ > PI) phC_ -= 2 * PI; else if (phC_ < -PI) phC_ += 2 * PI;
    cd z = y * rc;
    // NB IF : blanker avant le filtre de canal
    if (nbIfOn.load()) {
        double a = std::abs(z); double k = nbIfLevel.load();
        if (nbIfAvg_ <= 1e-6) nbIfAvg_ = std::max(a, 1e-6) * 1.0001;   // premiere mesure : on part du niveau reel (sinon tout etait coupe)
        bool imp = a > k * nbIfAvg_;                          // impulsion : on garde l ancien echantillon
        nbIfAvg_ += 0.001 * (std::min(a, k * nbIfAvg_) - nbIfAvg_);   // la moyenne suit toujours le niveau (limitee), donc ne reste jamais bloquee
        if (imp) z = nbHold_; else nbHold_ = z;
    }
    double zr = z.real(), zi = z.imag();
    for (size_t k = 0; k < chan_.size(); k++) { zr = bq(chan_[k], sI_[k], zr); zi = bq(chan_[k], sQ_[k], zi); }
    double mag2 = zr * zr + zi * zi, mag = sqrt(mag2);
    // S-metre
    sAcc_ += mag2; if (mag2 > sMax_) sMax_ = mag2; if (++sCnt_ >= (int)(Fi_ * 0.02)) {
        double avg = sAcc_ / sCnt_; sAcc_ = 0; sCnt_ = 0;
        float db = (float)(10 * log10(avg + 1e-20)); sMeterDb.store(db);
        float pk = peakDb.load(); peakDb.store(std::max(db, pk - 0.5f));
        { float pd = (float)(10 * log10(sMax_ + 1e-20)); sMax_ = 0; pepDb.store(std::max(pd, pepDb.load() - 1.0f)); }
    }
    // AGC (enveloppe)
    const bool hold = agcHold.load();
    if (!hold) { if (mag < nf_) nf_ += nfDn_ * (mag - nf_); else nf_ += nfUp_ * (mag - nf_); }     // fond de bruit : descend vite, remonte lentement ; fige pendant l emission
    int a = agcMode.load(); double thr = pow(10.0, agcThreshDb.load() / 20.0);
    if (agcAuto.load()) {      // CAG auto : seuil = fond de bruit + rapport S/N
        { float sm = agcAutoSmooth.load(); if (sm != lastSmooth_) { lastSmooth_ = sm; double tau = std::max(0.2, std::min(15.0, (double)sm)); autoK_ = 1.0 - exp(-(256.0 / Fi_) / tau); nfDn_ = 1.0 - exp(-1.0 / (std::max(0.05, tau / 4.0) * Fi_)); } }   // 1.53 : lissage reglable (seuil et descente du fond de bruit)
        if (!hold && (++autoCnt_ & 255) == 0) { double tg = std::max(1e-7, nf_ * pow(10.0, (agcSnrDb.load() + agcSnrAdj.load()) / 20.0)); thrS_ += autoK_ * (tg - thrS_); agcAutoDb.store((float)(20.0 * log10(thrS_ + 1e-12))); }
        thr = std::max(thrS_, 1e-7);
    }
    double gain;
    if (a == 0 || md == M_FM) { gain = 0.2 / thr; if (md == M_FM) gain = 1.0 / std::max(mag, thr); }
    else {
        if (hold) {}                                                   // emission : enveloppe figee (gain garde)
        else if (mag > env_) { env_ += atk_ * (mag - env_); hangCnt_ = hangN_; }
        else if (hangCnt_ > 0) hangCnt_--; else env_ += dec_ * (mag - env_);
        gain = 0.2 / std::max(env_, thr);
    }
    double out = 0;
    cd zc(zr, zi);
    if (isSsb(md)) {
        cd ro(cos(phO_), sin(phO_)); phO_ += wO_; if (phO_ > PI) phO_ -= 2 * PI; else if (phO_ < -PI) phO_ += 2 * PI;
        out = (zc * ro).real() * gain;
    } else if (md == M_AM) {
        double e = mag * gain; dc_ += 0.0005 * (e - dc_); out = (e - dc_);
    } else if (md == M_SAM) {
        cd s = zc * cd(cos(-samTheta_), sin(-samTheta_));
        double err = (mag > 1e-12) ? s.imag() / mag : 0;
        samInt_ += 0.0004 * err; if (samInt_ > 0.05) samInt_ = 0.05; if (samInt_ < -0.05) samInt_ = -0.05;
        samTheta_ += samInt_ + 0.02 * err; if (samTheta_ > PI) samTheta_ -= 2 * PI; else if (samTheta_ < -PI) samTheta_ += 2 * PI;
        if (afcOn.load()) { double tr = 2e-5 * samInt_; afcW_ += tr; samInt_ -= tr; double lim = 2 * PI * 150.0 / Fi_; if (afcW_ > lim) afcW_ = lim; if (afcW_ < -lim) afcW_ = -lim; }
        double e = s.real() * gain; dc_ += 0.0005 * (e - dc_); out = e - dc_;
    } else { // FM
        cd d = zc * std::conj(prev_); prev_ = zc;
        if (wide_) { out = atan2(d.imag(), d.real()) * Fi_ / (2 * PI * 50000.0) * 0.5; out = bq(wl_[0], wls_[0], out); out = bq(wl_[1], wls_[1], out); wde_ += wdeA_ * (out - wde_); out = wde_; }   // WFM : audio 15 kHz puis desaccentuation 50 us
        else out = atan2(d.imag(), d.real()) * Fi_ / (2 * PI * 5000.0) * 0.5;
    }
    // squelch
    float sq = squelchDb.load(); double target = (sShownDb.load() >= sq) ? 1.0 : 0.0;   /* meme niveau que l aiguille (avec retenue) : sinon le squelch se declenche alors que l aiguille de squelch est sous le S-metre */ sqGate_ += 0.002 * (target - sqGate_); out *= sqGate_;
    // notch automatique puis reduction de bruit (ALE)
    if (anotchOn.load() && md != M_CW && !wide_) { int t = dnfType.load(); if (t == 0) out = an2_.run(out); else out = fxRun(dnfFx_, dnfFxType_, dnfFxLevel_, dnfFxReset_, false, t, dnfLevel.load(), out); } else dnfFxReset_ = true;
    if (nrOn.load() && !wide_) { int t = nrType.load(); if (t == 0) { double e; double y2 = nr_.run(out, 0.006, e); double am = nrAmount.load(); out = am * y2 + (1.0 - am) * out; } else out = fxRun(nrFx_, nrFxType_, nrFxLevel_, nrFxReset_, true, t, nrLevel.load(), out); } else nrFxReset_ = true;
    // notch manuel
    if (notchOn.load() && Fi_ >= 8000) { int nn = notchN.load(); float bw = notchBw.load(); bool redo = (bw != lastNBw_ || Fi_ != lastNFi_); for (int i = 0; i < nn && i < 20; i++) { float f = notchF[i].load(); if (f < 20.f) continue; if (redo || f != lastNF_[i]) { lastNF_[i] = f; ntN_[i] = notchDesign(Fi_, f, bw, &nt10_[i * 8]); } for (int k = 0; k < ntN_[i]; k++) out = bq(nt10_[i * 8 + k], nts10_[i * 8 + k], out); } lastNBw_ = bw; lastNFi_ = Fi_; if (!(fabs(out) < 1e6)) { for (int k = 0; k < 160; k++) nts10_[k] = BiquadState(); lastNBw_ = -1; out = 0; } }   // garde-fou : sortie non finie = filtres remis a zero et recalcules
    // egaliseur 10 bandes
    if (eqOn.load()) {
        static const double fc[10] = { 31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 12000 };
        for (int k = 0; k < 10; k++) { float g = eqDb[k].load(); if (g != lastEq_[k]) { lastEq_[k] = g; eq_[k].peaking(Fi_, std::min(fc[k], 0.45 * Fi_), 1.4, g); } if (g != 0) out = bq(eq_[k], eqs_[k], out); }
    }
    // reechantillonnage Hermite vers audioRate, avec asservissement du remplissage
    h_[0] = h_[1]; h_[1] = h_[2]; h_[2] = h_[3]; h_[3] = out;
    double err = (double)audio.fill() - (audioFillTarget.load() + audio.extra.load());
    double adj = 1.0 + std::max(-0.01, std::min(0.01, err * 1e-5));
    double ratio = Fi_ / audioRate * adj;
    float v = volume.load(); double vol = (double)v * v * 4.0; if (mute.load()) vol = 0;
    { bool au = volAuto.load(std::memory_order_relaxed);   // 1.61 : volume auto = gain total ; passage sans saut de niveau
      if (au != levOn_) { levOn_ = au; if (au) { lev_.start(volCur_ > 0 ? volCur_ : (double)v * v * 4.0); volCur_ = mute.load() ? 0 : 1.0; } else volCur_ = lev_.g * volCur_; }
      if (au) vol = mute.load() ? 0 : 1.0; }
    if (txMute.load()) { vol = 0; volCur_ = 0; }
    while (rsPos_ < 1.0) {
        double t = rsPos_, xm1 = h_[0], x0 = h_[1], x1 = h_[2], x2 = h_[3];
        double c0 = x0, c1 = 0.5 * (x1 - xm1), c2 = xm1 - 2.5 * x0 + 2 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
        float s = (float)(((c3 * t + c2) * t + c1) * t + c0);
        uint32_t aw = afW_.load(std::memory_order_relaxed); afRing_[aw & (afRing_.size() - 1)] = s; afW_.store(aw + 1, std::memory_order_release);
        if (Recorder* r = recAf.load()) r->push(&s, 1);
        if (AudioRing* nt = netTap.load(std::memory_order_acquire)) nt->push(txMute.load() ? 0.f : s);
        volCur_+= 0.0005 * (vol - volCur_);
        audio.push((float)tanh(lev_.run(s, audioRate, levOn_, txMute.load(std::memory_order_relaxed) || agcHold.load(std::memory_order_relaxed), volAutoTgt.load(std::memory_order_relaxed), volAutoMax.load(std::memory_order_relaxed), volAutoReact.load(std::memory_order_relaxed), volGate.load(std::memory_order_relaxed) ? (sigNow.load(std::memory_order_relaxed) ? 1 : 0) : -1) * volCur_));   // 1.61 : volume auto avant le volume
        rsPos_ += ratio;
    }
    rsPos_ -= 1.0; volAutoDb.store(lev_.gainDb, std::memory_order_relaxed); volInDb.store(lev_.inDb, std::memory_order_relaxed);
}
