#define NOMINMAX
#include "audio.h"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>

template <class T> static void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }
static HRESULT getDev(IMMDeviceEnumerator* en, const std::wstring& id, IMMDevice** d) {
    if (!id.empty()) { HRESULT hr = en->GetDevice(id.c_str(), d); if (SUCCEEDED(hr)) return hr; }
    return en->GetDefaultAudioEndpoint(eRender, eConsole, d);
}
std::vector<std::pair<std::wstring, std::wstring>> AudioOut::listDevices() {
    std::vector<std::pair<std::wstring, std::wstring>> v;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr; IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en)) && SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col))) {
        UINT n = 0; col->GetCount(&n);
        for (UINT i = 0; i < n; i++) {
            IMMDevice* d = nullptr; if (FAILED(col->Item(i, &d))) continue;
            LPWSTR id = nullptr; d->GetId(&id); IPropertyStore* ps = nullptr; std::wstring nm = L"?";
            if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps))) { PROPVARIANT pv; PropVariantInit(&pv); if (SUCCEEDED(ps->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR) nm = pv.pwszVal; PropVariantClear(&pv); ps->Release(); }
            if (id) { v.push_back({ id, nm }); CoTaskMemFree(id); }
            d->Release();
        }
    }
    if (col) col->Release(); if (en) en->Release();
    return v;
}

bool AudioOut::start(AudioRing* ring, std::string& err, bool exclusive) {
    stop();
    ring_ = ring;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    (void)hr;
    IMMDeviceEnumerator* en = nullptr; IMMDevice* dev = nullptr; IAudioClient3* cl3 = nullptr; IAudioClient* cl = nullptr;
    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en);
    if (FAILED(hr)) { err = "WASAPI : énumérateur indisponible"; return false; }
    hr = getDev(en, devId, &dev);
    rel(en);
    if (FAILED(hr)) { err = "aucune sortie audio par défaut"; return false; }
    hr = dev->Activate(__uuidof(IAudioClient3), CLSCTX_ALL, nullptr, (void**)&cl3);
    if (SUCCEEDED(hr)) cl = cl3; else { cl3 = nullptr; hr = dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&cl); }
    rel(dev);
    if (FAILED(hr) || !cl) { err = "sortie audio inaccessible"; return false; }
    exclusiveMode = false; bits_ = 32;
    if (exclusive) {
        // mode exclusif : periode minimale du peripherique (quelques ms), PCM 16 bits 48 kHz stereo
        WAVEFORMATEX f = {}; f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 2; f.nSamplesPerSec = 48000; f.wBitsPerSample = 16; f.nBlockAlign = 4; f.nAvgBytesPerSec = 48000 * 4;
        REFERENCE_TIME defp = 0, minp = 0; cl->GetDevicePeriod(&defp, &minp);
        if (SUCCEEDED(cl->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &f, nullptr))) {
            ev_ = CreateEvent(nullptr, FALSE, FALSE, nullptr);
            REFERENCE_TIME per = minp; if (per < 20000) per = 20000;
            hr = cl->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, per, per, &f, nullptr);
            if (hr == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {
                UINT32 fr = 0; cl->GetBufferSize(&fr); rel(cl); dev = nullptr;
                IMMDeviceEnumerator* en2 = nullptr; IMMDevice* d2 = nullptr;
                CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en2);
                getDev(en2, devId, &d2); rel(en2);
                d2->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&cl); rel(d2); cl3 = nullptr;
                per = (REFERENCE_TIME)(10000000.0 * fr / 48000 + 0.5);
                hr = cl->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, per, per, &f, nullptr);
            }
            if (SUCCEEDED(hr)) {
                rate = 48000; channels_ = 2; isFloat_ = false; bits_ = 16; exclusiveMode = true; lowLatency = true;
                cl->SetEventHandle(ev_);
                UINT32 bf = 0; cl->GetBufferSize(&bf); bufferFrames = (int)bf; periodMs = 1000.0 * bf / 48000;
                IAudioRenderClient* rc = nullptr;
                if (FAILED(cl->GetService(__uuidof(IAudioRenderClient), (void**)&rc))) { err = "service de rendu exclusif indisponible"; rel(cl); return false; }
                client_ = cl; render_ = rc; run_ = true; underruns = 0;
                thr_ = CreateThread(nullptr, 0, proc, this, 0, nullptr);
                return true;
            }
            CloseHandle(ev_); ev_ = nullptr;
            // echec : on retombe sur le mode partage (nouveau client)
            rel(cl); cl3 = nullptr;
            IMMDeviceEnumerator* en3 = nullptr; IMMDevice* d3 = nullptr;
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en3);
            getDev(en3, devId, &d3); rel(en3);
            hr = d3->Activate(__uuidof(IAudioClient3), CLSCTX_ALL, nullptr, (void**)&cl3);
            if (SUCCEEDED(hr)) cl = cl3; else { cl3 = nullptr; d3->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&cl); }
            rel(d3);
        }
    }
    WAVEFORMATEX* wf = nullptr; cl->GetMixFormat(&wf);
    rate = wf->nSamplesPerSec; channels_ = wf->nChannels;
    isFloat_ = (wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) || (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wf->wBitsPerSample == 32);
    if (!ev_) ev_ = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    lowLatency = false;
    if (cl3) {
        UINT32 def = 0, fund = 0, mn = 0, mx = 0;
        if (SUCCEEDED(cl3->GetSharedModeEnginePeriod(wf, &def, &fund, &mn, &mx))) {
            if (SUCCEEDED(cl3->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK, mn, wf, nullptr))) { lowLatency = true; periodMs = 1000.0 * mn / rate; }
        }
    }
    if (!lowLatency) {
        REFERENCE_TIME per = 0, minp = 0; cl->GetDevicePeriod(&per, &minp);
        hr = cl->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, per, 0, wf, nullptr);
        if (FAILED(hr)) { err = "initialisation audio impossible"; CoTaskMemFree(wf); rel(cl); return false; }
        periodMs = per / 10000.0;
    }
    CoTaskMemFree(wf);
    cl->SetEventHandle(ev_);
    { ISimpleAudioVolume* sv = nullptr; if (SUCCEEDED(cl->GetService(__uuidof(ISimpleAudioVolume), (void**)&sv)) && sv) { BOOL m = FALSE; if (SUCCEEDED(sv->GetMute(&m)) && m) sv->SetMute(FALSE, nullptr); sv->Release(); } }   // la session du melangeur Windows est memorisee par chemin d exe : si elle a ete coupee (sourdine), on la remet en marche pour ne pas perdre le son
    UINT32 bf = 0; cl->GetBufferSize(&bf); bufferFrames = (int)bf;
    IAudioRenderClient* rc = nullptr;
    hr = cl->GetService(__uuidof(IAudioRenderClient), (void**)&rc);
    if (FAILED(hr)) { err = "service de rendu audio indisponible"; rel(cl); return false; }
    client_ = cl; render_ = rc;
    run_ = true; underruns = 0;
    thr_ = CreateThread(nullptr, 0, proc, this, 0, nullptr);
    return true;
}

void AudioOut::keepAudible() { IAudioClient* cl = (IAudioClient*)client_; if (!cl || !run_) return; ISimpleAudioVolume* sv = nullptr; if (SUCCEEDED(cl->GetService(__uuidof(ISimpleAudioVolume), (void**)&sv)) && sv) { BOOL m = FALSE; if (SUCCEEDED(sv->GetMute(&m)) && m) sv->SetMute(FALSE, nullptr); sv->Release(); } }
void AudioOut::stop() {
    if (run_) { run_ = false; if (ev_) SetEvent(ev_); if (thr_) { WaitForSingleObject(thr_, 2000); CloseHandle(thr_); thr_ = nullptr; } }
    if (client_) { ((IAudioClient*)client_)->Stop(); }
    IAudioRenderClient* rc = (IAudioRenderClient*)render_; rel(rc); render_ = nullptr;
    IAudioClient* cl = (IAudioClient*)client_; rel(cl); client_ = nullptr;
    if (ev_) { CloseHandle(ev_); ev_ = nullptr; }
}

DWORD WINAPI AudioOut::proc(LPVOID p) { ((AudioOut*)p)->loop(); return 0; }

void AudioOut::loop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    DWORD task = 0; HANDLE mm = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task);
    if (mm) AvSetMmThreadPriority(mm, AVRT_PRIORITY_CRITICAL);
    IAudioClient* cl = (IAudioClient*)client_; IAudioRenderClient* rc = (IAudioRenderClient*)render_;
    // pre-remplissage de silence
    { BYTE* d = nullptr; if (SUCCEEDED(rc->GetBuffer(bufferFrames, &d))) rc->ReleaseBuffer(bufferFrames, AUDCLNT_BUFFERFLAGS_SILENT); }
    cl->Start();
    float last = 0; DWORD holeT = 0, decT = 0, t0 = GetTickCount();
    while (run_) {
        if (WaitForSingleObject(ev_, 200) != WAIT_OBJECT_0) continue;
        UINT32 pad = 0;
        if (!exclusiveMode) { if (FAILED(cl->GetCurrentPadding(&pad))) continue; }
        ring_->devPad.store((int)pad);
        UINT32 space = bufferFrames - pad; if (space == 0) continue;
        { int fl = ring_->fill(); if (fl > dropAbove) { float t; for (int k = fl - keepFrames; k > 0; k--) ring_->pop(t); } }
        // on n'ecrit que ce qui est disponible, en gardant au moins une periode d'avance dans le peripherique
        UINT32 periodFrames = (UINT32)(periodMs * rate / 1000.0 + 0.5); if (periodFrames > (UINT32)bufferFrames) periodFrames = bufferFrames;
        // le peripherique garde toujours ~ une periode d'avance : on ecrit ce qui a ete consomme depuis le dernier evenement
        UINT32 targetPad = std::min((UINT32)bufferFrames, (UINT32)(periodFrames * cushionPeriods + 0.5));
        UINT32 n = (pad < targetPad) ? std::min(space, targetPad - pad) : 0;
        if (n == 0) continue;
        BYTE* d = nullptr; if (FAILED(rc->GetBuffer(n, &d))) continue;
        float* f = (float*)d; short* s16 = (short*)d;
        int holeRun = 0;
        for (UINT32 i = 0; i < n; i++) {
            float v;
            if (ring_->pop(v)) last = v; else { v = last * 0.9f; last = v; underruns++; holeRun++; }
            if (isFloat_) { for (int c = 0; c < channels_; c++) f[i * channels_ + c] = v; }
            else { float q = v * 32767.f; if (q > 32767.f) q = 32767.f; if (q < -32768.f) q = -32768.f; short sv = (short)q; for (int c = 0; c < channels_; c++) s16[i * channels_ + c] = sv; }
        }
        { DWORD tk = GetTickCount(); int e = ring_->extra.load();   // gigue : un trou agrandit la cible de remplissage (jusqu a 240 trames = 5 ms), puis elle redescend d une trame toutes les 2 s apres 8 s sans trou
          if (holeRun && tk - t0 < 2500) { /* remplissage initial : on ne compte pas */ } else if (holeRun) { holeT = tk; ring_->extra.store(std::min(240, e + holeRun + 2)); } else if (e > 0 && tk - holeT > 8000 && tk - decT > 2000) { decT = tk; ring_->extra.store(e - 1); } }
        rc->ReleaseBuffer(n, 0);
        evCount++; padSum += pad; nSum += n;
    }
    cl->Stop();
    if (mm) AvRevertMmThreadCharacteristics(mm);
    CoUninitialize();
}
