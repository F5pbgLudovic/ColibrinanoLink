// ColibrinanoLink - source de reception RTL-SDR : voir rtl.h. Code isole, jamais appele si la source choisie n'est pas RTL-SDR.
#define NOMINMAX
#include "rtl.h"
#include <emmintrin.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>

static const double PI_ = 3.14159265358979323846;
static double bessel0(double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
static float dotf(const float* h, const float* x, int L) {
    __m128 a0 = _mm_setzero_ps(), a1 = _mm_setzero_ps(); int k = 0;
    for (; k + 8 <= L; k += 8) { a0 = _mm_add_ps(a0, _mm_mul_ps(_mm_loadu_ps(h + k), _mm_loadu_ps(x + k))); a1 = _mm_add_ps(a1, _mm_mul_ps(_mm_loadu_ps(h + k + 4), _mm_loadu_ps(x + k + 4))); }
    a0 = _mm_add_ps(a0, a1); float t[4]; _mm_storeu_ps(t, a0); float s = t[0] + t[1] + t[2] + t[3]; for (; k < L; k++) s += h[k] * x[k]; return s;
}

bool RtlDecim::init(int D) {
    D_ = D < 1 ? 1 : D; nb_ = 0; pos_ = 0; if (D_ == 1) { L_ = 1; h_.assign(1, 1.f); return true; }
    double df = 0.2 / D_; L_ = (int)ceil(4.32 / df); if (!(L_ & 1)) L_++; if (L_ < 15) L_ = 15;
    h_.assign(L_, 0.f); double wc = 0.5 / D_, M = (L_ - 1) / 2.0, sum = 0, ib = bessel0(7.0); std::vector<double> t(L_);
    for (int k = 0; k < L_; k++) { double x = k - M; double s = (x == 0) ? 2 * wc : sin(2 * PI_ * wc * x) / (PI_ * x); double r = x / M; double w = bessel0(7.0 * sqrt(std::max(0.0, 1 - r * r))) / ib; t[k] = s * w; sum += t[k]; }
    for (int k = 0; k < L_; k++) h_[k] = (float)(t[k] / sum);
    bi_.assign((size_t)L_ + 16384, 0.f); bq_.assign((size_t)L_ + 16384, 0.f); return true;
}
int RtlDecim::process(const float* in, int n, float* out) {
    if (D_ == 1) { memcpy(out, in, (size_t)n * 2 * sizeof(float)); return n; }
    int outN = 0;
    while (n > 0) {
        int m = std::min(n, 8192);
        for (int i = 0; i < m; i++) { bi_[nb_] = in[2 * i]; bq_[nb_] = in[2 * i + 1]; nb_++; }
        in += 2 * m; n -= m;
        while (pos_ + L_ <= nb_) { out[2 * outN] = dotf(h_.data(), bi_.data() + pos_, L_); out[2 * outN + 1] = dotf(h_.data(), bq_.data() + pos_, L_); outN++; pos_ += D_; }
        if (pos_ > 0) { int keep = nb_ - pos_; if (keep > 0) { memmove(bi_.data(), bi_.data() + pos_, keep * sizeof(float)); memmove(bq_.data(), bq_.data() + pos_, keep * sizeof(float)); } nb_ = std::max(0, keep); pos_ = 0; }
    }
    return outN;
}

// ---------------------------------------------------------------- bibliotheque chargee a l'execution
typedef void (*read_cb_t)(unsigned char*, uint32_t, void*);
struct RtlApi {
    HMODULE dll = nullptr;
    uint32_t (*get_device_count)() = nullptr;
    const char* (*get_device_name)(uint32_t) = nullptr;
    int (*open)(void**, uint32_t) = nullptr;
    int (*close)(void*) = nullptr;
    int (*set_center_freq)(void*, uint32_t) = nullptr;
    int (*set_sample_rate)(void*, uint32_t) = nullptr;
    int (*set_tuner_gain_mode)(void*, int) = nullptr;
    int (*set_tuner_gain)(void*, int) = nullptr;
    int (*get_tuner_gains)(void*, int*) = nullptr;
    int (*get_tuner_type)(void*) = nullptr;
    int (*set_agc_mode)(void*, int) = nullptr;
    int (*reset_buffer)(void*) = nullptr;
    int (*read_async)(void*, read_cb_t, void*, uint32_t, uint32_t) = nullptr;
    int (*cancel_async)(void*) = nullptr;
    bool load(std::string& err) {
        if (dll) return true;
        const wchar_t* names[] = { L"rtlsdr.dll", L"librtlsdr.dll" };
        for (auto n : names) { dll = LoadLibraryW(n); if (dll) break; }
        if (!dll) { err = "rtlsdr.dll introuvable (32 bits, avec libusb-1.0.dll) : a placer a cote du programme"; return false; }
#define LD(f) f = (decltype(f))GetProcAddress(dll, "rtlsdr_" #f); if (!f) { err = "rtlsdr.dll incomplete (" #f " absent)"; FreeLibrary(dll); dll = nullptr; return false; }
        LD(get_device_count) LD(get_device_name) LD(open) LD(close) LD(set_center_freq) LD(set_sample_rate) LD(set_tuner_gain_mode) LD(set_tuner_gain) LD(get_tuner_gains) LD(get_tuner_type) LD(set_agc_mode) LD(reset_buffer) LD(read_async) LD(cancel_async)
#undef LD
        return true;
    }
};
static RtlApi g_api;

static int rateOf(int code) { static const int R[7] = { 96000, 192000, 384000, 768000, 1536000, 1920000, 2560000 }; return code >= 1 && code <= 7 ? R[code - 1] : 0; }

RtlDevice::RtlDevice() {}
RtlDevice::~RtlDevice() { close(); }

bool RtlDevice::open(std::string& err) {
    close(); removed = false; info.clear(); model_.clear();
    if (!g_api.load(err)) return false;
    uint32_t n = g_api.get_device_count();
    if (n == 0) { err = "RTL-SDR introuvable : dongle non branche, ou pilote WinUSB absent (a installer avec Zadig, comme pour SDR#)"; return false; }
    void* d = nullptr; if (g_api.open(&d, 0) < 0 || !d) { err = "RTL-SDR : ouverture impossible (un autre logiciel utilise-t-il le dongle ?)"; return false; }
    dev_ = d;
    static const char* tuners[] = { "inconnu", "E4000", "FC0012", "FC0013", "FC2580", "R820T/R820T2", "R828D" };
    int tt = g_api.get_tuner_type(dev_); const char* tn = (tt >= 0 && tt <= 6) ? tuners[tt] : "?";
    const char* nm = g_api.get_device_name(0); model_ = std::string("RTL-SDR ") + (nm ? nm : "");
    info = std::string("dongle ") + (nm ? nm : "?") + ", tuner " + tn + (n > 1 ? " ; plusieurs dongles : le premier est utilise" : "");
    int ng = g_api.get_tuner_gains(dev_, nullptr); gains_.clear(); if (ng > 0) { gains_.resize(ng); g_api.get_tuner_gains(dev_, gains_.data()); }
    return true;
}
void RtlDevice::close() { stop(); if (dev_) { g_api.close(dev_); dev_ = nullptr; } }

void RtlDevice::applyGain() {
    if (!dev_ || gains_.empty()) return;
    int want = (int)floor((36.0 + att_) * 10.0 + 0.5); int best = gains_[0]; for (int g : gains_) if (abs(g - want) < abs(best - want)) best = g;
    g_api.set_tuner_gain_mode(dev_, 1); g_api.set_tuner_gain(dev_, best);
}
bool RtlDevice::setAttenuation(double dB) { att_ = dB; if (dev_ && !removed) applyGain(); return true; }
bool RtlDevice::setFrequency(double hz) {
    if (!dev_) return false; if (hz < 24e6) hz = 24e6; if (hz > 1766e6) hz = 1766e6;
    return g_api.set_center_freq(dev_, (uint32_t)(hz + 0.5)) == 0;
}

bool RtlDevice::start(int rateCode, double freqHz, IQCallback cb, std::string& err) {
    if (!dev_) { err = "RTL-SDR non ouvert"; return false; }
    stop(); rateHz_ = rateOf(rateCode); if (!rateHz_) { err = "cadence inconnue"; return false; }
    inRate_ = rateHz_ >= 1536000 ? rateHz_ : 1536000; D_ = inRate_ / rateHz_; if (D_ * rateHz_ != inRate_) { err = "cadence non realisable"; return false; }
    dec_.init(D_); cb_ = cb; dcInit_ = false; dcI_ = dcQ_ = 0;
    if (g_api.set_sample_rate(dev_, (uint32_t)inRate_) < 0) { err = "RTL-SDR : cadence refusee"; return false; }
    g_api.set_agc_mode(dev_, 0); applyGain();
    if (g_api.set_center_freq(dev_, (uint32_t)(std::min(1766e6, std::max(24e6, freqHz)) + 0.5)) < 0) { err = "RTL-SDR : frequence refusee"; return false; }
    g_api.reset_buffer(dev_);
    lost_ = 0; adcPeak_ = 0.f; running_ = true; removed = false;
    thr_ = CreateThread(nullptr, 0, threadProc, this, 0, nullptr); if (!thr_) { running_ = false; err = "RTL-SDR : fil de lecture impossible"; return false; }
    SetThreadPriority(thr_, THREAD_PRIORITY_HIGHEST);
    return true;
}
void RtlDevice::stop() {
    if (!running_.exchange(false) && !thr_) return;
    if (dev_) g_api.cancel_async(dev_);
    if (thr_) { if (WaitForSingleObject(thr_, 6000) == WAIT_TIMEOUT) { /* lecture bloquee : on abandonne le fil sans le tuer */ } CloseHandle(thr_); thr_ = nullptr; }
}
DWORD WINAPI RtlDevice::threadProc(LPVOID p) {
    RtlDevice* d = (RtlDevice*)p;
    int r = g_api.read_async(d->dev_, &RtlDevice::cbRead, d, 0, 65536);   // rend la main a l'arret (cancel_async) ou sur erreur (dongle debranche)
    if (d->running_) { d->running_ = false; d->removed = true; d->lost_++; (void)r; }
    return 0;
}
void RtlDevice::cbRead(unsigned char* buf, uint32_t len, void* ctx) { ((RtlDevice*)ctx)->onData(buf, (int)len); }
void RtlDevice::onData(const unsigned char* b, int len) {
    if (!running_) return;
    int n = len / 2; if (n <= 0) return;
    if ((int)fbuf_.size() < 2 * n) fbuf_.resize(2 * n); if ((int)obuf_.size() < 2 * (n / D_ + 4)) obuf_.resize(2 * (n / D_ + 4));
    if (!dcInit_) { double si = 0, sq = 0; for (int i = 0; i < n; i++) { si += b[2 * i]; sq += b[2 * i + 1]; } dcI_ = si / n; dcQ_ = sq / n; dcInit_ = true; }
    const double a = 2e-7; double dI = dcI_, dQ = dcQ_; int pk = 0;
    for (int i = 0; i < n; i++) {
        double x = b[2 * i], y = b[2 * i + 1]; int ax = (int)b[2 * i] - 128, ay = (int)b[2 * i + 1] - 128; if (ax < 0) ax = -ax; if (ay < 0) ay = -ay; if (ax > pk) pk = ax; if (ay > pk) pk = ay;
        dI += (x - dI) * a; dQ += (y - dQ) * a; fbuf_[2 * i] = (float)((x - dI) / 127.5); fbuf_[2 * i + 1] = (float)((y - dQ) / 127.5);
    }
    dcI_ = dI; dcQ_ = dQ;
    float pf = pk / 128.0f; float cur = adcPeak_.load(); if (pf > cur) adcPeak_.store(pf);
    int no = dec_.process(fbuf_.data(), n, obuf_.data()); if (no > 0 && cb_) cb_(obuf_.data(), no);
}
