#define NOMINMAX
#include "aincap.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <math.h>
#include <algorithm>
#include <complex>

template <class T> static void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }
static const double PI_ = 3.14159265358979323846;

std::vector<InDev> aiList() {
    std::vector<InDev> v; CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr; IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en)) && SUCCEEDED(en->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &col))) {
        UINT n = 0; col->GetCount(&n);
        for (UINT i = 0; i < n; i++) {
            IMMDevice* d = nullptr; if (FAILED(col->Item(i, &d))) continue;
            InDev x; LPWSTR id = nullptr; d->GetId(&id); if (id) { x.id = id; CoTaskMemFree(id); }
            IPropertyStore* ps = nullptr; x.name = L"?";
            if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps))) { PROPVARIANT pv; PropVariantInit(&pv); if (SUCCEEDED(ps->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR) x.name = pv.pwszVal; PropVariantClear(&pv); ps->Release(); }
            IAudioClient* ac = nullptr; if (SUCCEEDED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&ac))) { WAVEFORMATEX* wf = nullptr; if (SUCCEEDED(ac->GetMixFormat(&wf)) && wf) { x.channels = wf->nChannels; x.rate = (int)wf->nSamplesPerSec; CoTaskMemFree(wf); } ac->Release(); }
            v.push_back(x); d->Release();
        }
    }
    rel(col); rel(en); return v;
}

static void fft(std::vector<std::complex<double>>& a) {      // FFT radix 2 en place (taille = puissance de 2)
    size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) {
        double ang = -2 * PI_ / (double)len; std::complex<double> wl(cos(ang), sin(ang));
        for (size_t i = 0; i < n; i += len) { std::complex<double> w(1, 0); for (size_t k = 0; k < len / 2; k++) { auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl; } }
    }
}
static double db(double v) { return 20.0 * log10(v + 1e-12); }

void aiRun(const std::wstring& id, double seconds, InTest& r) {
    r = InTest(); CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr; IMMDevice* dev = nullptr; IAudioClient* ac = nullptr; IAudioCaptureClient* cc = nullptr; WAVEFORMATEX* wf = nullptr; HRESULT hr;
    auto fail = [&](const wchar_t* m, HRESULT h) { r.err = m; if (h == E_ACCESSDENIED || h == (HRESULT)0x80070005) r.denied = true; wchar_t b[32]; swprintf(b, 32, L" (0x%08lX)", (unsigned long)h); r.err += b; if (wf) CoTaskMemFree(wf); rel(cc); rel(ac); rel(dev); rel(en); };
    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en); if (FAILED(hr)) { fail(L"enumerator", hr); return; }
    hr = en->GetDevice(id.c_str(), &dev); if (FAILED(hr)) { fail(L"device not found", hr); return; }
    hr = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&ac); if (FAILED(hr)) { fail(L"activate refused", hr); return; }
    hr = ac->GetMixFormat(&wf); if (FAILED(hr) || !wf) { fail(L"mix format", hr); return; }
    int ch = wf->nChannels, bits = wf->wBitsPerSample; bool isFloat = wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
    if (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wf->cbSize >= 22) { auto* e = (WAVEFORMATEXTENSIBLE*)wf; isFloat = e->SubFormat.Data1 == WAVE_FORMAT_IEEE_FLOAT; }
    r.channels = ch; r.rate = (int)wf->nSamplesPerSec; r.mono = ch < 2;
    hr = ac->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 10000000, 0, wf, nullptr); if (FAILED(hr)) { fail(L"initialize refused", hr); return; }
    hr = ac->GetService(__uuidof(IAudioCaptureClient), (void**)&cc); if (FAILED(hr)) { fail(L"capture service", hr); return; }
    int bytes = wf->nBlockAlign; std::vector<float> L, R; size_t cap = (size_t)(seconds * r.rate) + 48000; L.reserve(cap); R.reserve(cap);
    hr = ac->Start(); if (FAILED(hr)) { fail(L"start refused", hr); return; }
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < (DWORD)(seconds * 1000)) {
        Sleep(10); UINT32 pk = 0;
        while (SUCCEEDED(cc->GetNextPacketSize(&pk)) && pk > 0) {
            BYTE* d = nullptr; UINT32 n = 0; DWORD fl = 0; if (FAILED(cc->GetBuffer(&d, &n, &fl, nullptr, nullptr))) break;
            for (UINT32 i = 0; i < n; i++) {
                float v[2] = { 0, 0 };
                if (!(fl & AUDCLNT_BUFFERFLAGS_SILENT)) for (int c = 0; c < std::min(ch, 2); c++) {
                    const BYTE* p = d + (size_t)i * bytes + (size_t)c * (bits / 8);
                    if (isFloat && bits == 32) v[c] = *(const float*)p;
                    else if (bits == 16) v[c] = *(const short*)p / 32768.0f;
                    else if (bits == 24) { int x = (p[0] << 8) | (p[1] << 16) | (p[2] << 24); v[c] = (x >> 8) / 8388608.0f; }
                    else if (bits == 32) v[c] = *(const int*)p / 2147483648.0f; }
                L.push_back(v[0]); R.push_back(ch >= 2 ? v[1] : 0.f);
            }
            cc->ReleaseBuffer(n);
        }
    }
    ac->Stop(); CoTaskMemFree(wf); wf = nullptr; rel(cc); rel(ac); rel(dev); rel(en);
    r.frames = (long)L.size(); r.seconds = (double)L.size() / std::max(1, r.rate);
    if (L.size() < 4096) { r.err = L"not enough samples captured"; return; }
    // niveaux par voie
    for (int c = 0; c < 2; c++) {
        const std::vector<float>& x = c ? R : L; double s = 0, s2 = 0, pk = 0; for (float f : x) { s += f; s2 += (double)f * f; pk = std::max(pk, (double)fabsf(f)); }
        double m = s / x.size(); r.dcDb[c] = db(fabs(m)); r.rmsDb[c] = db(sqrt(s2 / x.size())); r.peakDb[c] = db(pk); if (pk > 0.98) r.clipped = true; }
    r.balanceDb = r.rmsDb[0] - r.rmsDb[1];
    // spectre complexe I + jQ sur le dernier bloc (puissance de 2, au plus 65536)
    size_t N = 4096; while (N * 2 <= L.size() && N < 65536) N *= 2; size_t off = L.size() - N;
    std::vector<std::complex<double>> z(N); double ws = 0;
    for (size_t i = 0; i < N; i++) { double w = 0.5 - 0.5 * cos(2 * PI_ * i / (N - 1)); ws += w; z[i] = std::complex<double>(L[off + i] * w, R[off + i] * w); }
    fft(z); std::vector<double> P(N); for (size_t k = 0; k < N; k++) P[k] = std::norm(z[k]) / (ws * ws);
    double binHz = (double)r.rate / N; size_t guard = (size_t)(150.0 / binHz) + 2; size_t best = 0; double bp = 0;
    for (size_t k = 0; k < N; k++) { size_t dist = std::min(k, N - k); if (dist <= guard) continue; if (P[k] > bp) { bp = P[k]; best = k; } }
    std::vector<double> sorted = P; std::nth_element(sorted.begin(), sorted.begin() + N / 2, sorted.end()); r.noiseDb = 10 * log10(sorted[N / 2] + 1e-24);
    r.peakHz = (best > N / 2 ? (double)best - (double)N : (double)best) * binHz; r.peakDbfs = 10 * log10(bp + 1e-24);
    size_t im = (N - best) % N; double ip = 0; size_t ib = im; for (long d = -3; d <= 3; d++) { size_t k = (im + N + d) % N; if (P[k] > ip) { ip = P[k]; ib = k; } }
    r.imageHz = (ib > N / 2 ? (double)ib - (double)N : (double)ib) * binHz; r.imageDbfs = 10 * log10(ip + 1e-24); r.rejectDb = r.peakDbfs - r.imageDbfs;
    r.tone = (r.peakDbfs - r.noiseDb) > 15.0; r.ok = true;
}
