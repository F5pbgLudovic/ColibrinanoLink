// ColibrinanoLink - source SDRplay (ESSAI). Voir sdrplay.h. Declarations ecrites d'apres la specification publique de l'API SDRplay v3.14 / v3.15.
#define NOMINMAX
#include "sdrplay.h"
#include <vector>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {
// ---- declarations compatibles avec sdrplay_api v3.15 (alignement naturel, sans #pragma pack) ----
struct spDevice { char SerNo[64]; unsigned char hwVer; int tuner; int rspDuoMode; unsigned char valid; double rspDuoSampleFreq; HANDLE dev; };
struct spFsFreq { double fsHz; unsigned char syncUpdate; unsigned char reCal; };
struct spSyncUpdate { unsigned int sampleNum; unsigned int period; };
struct spResetFlags { unsigned char resetGainUpdate; unsigned char resetRfUpdate; unsigned char resetFsUpdate; };
struct spRsp1aParams { unsigned char rfNotchEnable; unsigned char rfDabNotchEnable; };
struct spRsp2Params { unsigned char extRefOutputEn; };
struct spRspDuoParams { int extRefOutputEn; };
struct spRspDxParams { unsigned char hdrEnable; unsigned char biasTEnable; int antennaSel; unsigned char rfNotchEnable; unsigned char rfDabNotchEnable; };
struct spDevParams { double ppm; spFsFreq fsFreq; spSyncUpdate syncUpdate; spResetFlags resetFlags; int mode; unsigned int samplesPerPkt; spRsp1aParams rsp1aParams; spRsp2Params rsp2Params; spRspDuoParams rspDuoParams; spRspDxParams rspDxParams; };
struct spGainValues { float curr; float max; float min; };
struct spGain { int gRdB; unsigned char LNAstate; unsigned char syncUpdate; int minGr; spGainValues gainVals; };
struct spRfFreq { double rfHz; unsigned char syncUpdate; };
struct spDcOffsetTuner { unsigned char dcCal; unsigned char speedUp; int trackTime; int refreshRateTime; };
struct spTunerParams { int bwType; int ifType; int loMode; spGain gain; spRfFreq rfFreq; spDcOffsetTuner dcOffsetTuner; };
struct spDcOffset { unsigned char DCenable; unsigned char IQenable; };
struct spDecimation { unsigned char enable; unsigned char decimationFactor; unsigned char wideBandSignal; };
struct spAgc { int enable; int setPoint_dBfs; unsigned short attack_ms; unsigned short decay_ms; unsigned short decay_delay_ms; unsigned short decay_threshold_dB; int syncUpdate; };
struct spControlParams { spDcOffset dcOffset; spDecimation decimation; spAgc agc; int adsbMode; };
struct spRsp1aTunerParams { unsigned char biasTEnable; };
struct spRsp2TunerParams { unsigned char biasTEnable; int amPortSel; int antennaSel; unsigned char rfNotchEnable; };
struct spRspDuoResetSlave { unsigned char resetGainUpdate; unsigned char resetRfUpdate; };
struct spRspDuoTunerParams { unsigned char biasTEnable; int tuner1AmPortSel; unsigned char tuner1AmNotchEnable; unsigned char rfNotchEnable; unsigned char rfDabNotchEnable; spRspDuoResetSlave resetSlaveFlags; };
struct spRspDxTunerParams { int hdrBw; };
struct spRxChannelParams { spTunerParams tunerParams; spControlParams ctrlParams; spRsp1aTunerParams rsp1aTunerParams; spRsp2TunerParams rsp2TunerParams; spRspDuoTunerParams rspDuoTunerParams; spRspDxTunerParams rspDxTunerParams; };
struct spDeviceParams { spDevParams* devParams; spRxChannelParams* rxChannelA; spRxChannelParams* rxChannelB; };
struct spStreamCbParams { unsigned int firstSampleNum; int grChanged; int rfChanged; int fsChanged; unsigned int numSamples; };
typedef void (*spStreamCb)(short* xi, short* xq, spStreamCbParams* params, unsigned int numSamples, unsigned int reset, void* cbContext);
typedef void (*spEventCb)(int eventId, int tuner, void* params, void* cbContext);
struct spCallbackFns { spStreamCb StreamACbFn; spStreamCb StreamBCbFn; spEventCb EventCbFn; };

typedef int (*fnVoid)();
typedef int (*fnApiVersion)(float*);
typedef int (*fnGetDevices)(spDevice*, unsigned int*, unsigned int);
typedef int (*fnDev)(spDevice*);
typedef int (*fnGetParams)(HANDLE, spDeviceParams**);
typedef int (*fnInit)(HANDLE, spCallbackFns*, void*);
typedef int (*fnUninit)(HANDLE);
typedef int (*fnUpdate)(HANDLE, int, int, int);
typedef const char* (*fnErrStr)(int);

struct Api { HMODULE h = nullptr; fnVoid Open = nullptr, Close = nullptr, Lock = nullptr, Unlock = nullptr; fnApiVersion ApiVersion = nullptr; fnGetDevices GetDevices = nullptr; fnDev Select = nullptr, Release = nullptr;
    fnGetParams GetParams = nullptr; fnInit Init = nullptr; fnUninit Uninit = nullptr; fnUpdate Update = nullptr; fnErrStr ErrStr = nullptr; } g;

enum { REASON_FS = 0x1, REASON_GR = 0x8000, REASON_FRF = 0x20000, REASON_AGC = 0x1000000, REASON_OVLACK = 0x4000000, TUNER_A = 1, AGC_DISABLE = 0, AGC_5HZ = 3, IF_ZERO = 0, LO_AUTO = 1 };

const char* sehErrStr(fnErrStr f, int e) { __try { return f(e); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; } }
std::string errName(int e) {
    static const char* n[] = { "Success", "Fail", "InvalidParam", "OutOfRange", "GainUpdateError", "RfUpdateError", "FsUpdateError", "HwError", "AliasingError", "AlreadyInitialised", "NotInitialised", "NotEnabled",
        "HwVerError", "OutOfMemError", "ServiceNotResponding", "StartPending", "StopPending", "InvalidMode", "FailedVerification1", "FailedVerification2", "FailedVerification3", "FailedVerification4",
        "FailedVerification5", "FailedVerification6", "InvalidServiceVersion" };
    // la table suit l'ordre de sdrplay_api_ErrT (0 a 24) ; AliasingError = 8
    static const char* ord[] = { "Success", "Fail", "InvalidParam", "OutOfRange", "GainUpdateError", "RfUpdateError", "FsUpdateError", "HwError", "AliasingError", "AlreadyInitialised", "NotInitialised", "NotEnabled",
        "HwVerError", "OutOfMemError", "ServiceNotResponding", "StartPending", "StopPending", "InvalidMode", "FailedVerification1", "FailedVerification2", "FailedVerification3", "FailedVerification4",
        "FailedVerification5", "FailedVerification6", "InvalidServiceVersion" }; (void)n;
    char b[96]; snprintf(b, sizeof b, "%s (%d)", (e >= 0 && e < 25) ? ord[e] : "code inconnu", e); std::string s = b;
    if (g.ErrStr) { const char* t = sehErrStr(g.ErrStr, e); if (t && t[0]) { s += " : "; s += t; } }
    return s;
}
bool loadApi(std::string& err) {
    if (g.h) return true;
    wchar_t pf[MAX_PATH] = {}, pf6[MAX_PATH] = {}; GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH); GetEnvironmentVariableW(L"ProgramW6432", pf6, MAX_PATH);
    std::vector<std::wstring> cand;   // l'installation officielle SDRplay d'abord (DLL et service de la meme version), une DLL a cote du programme en dernier recours
    for (const wchar_t* base : { pf6, pf }) if (base[0]) { cand.push_back(std::wstring(base) + L"\\SDRplay\\API\\x86\\sdrplay_api.dll"); }
    cand.push_back(L"C:\\Program Files\\SDRplay\\API\\x86\\sdrplay_api.dll"); cand.push_back(L"C:\\Program Files (x86)\\SDRplay\\API\\x86\\sdrplay_api.dll"); cand.push_back(L"sdrplay_api.dll");
    HMODULE h = nullptr; for (auto& c : cand) { h = LoadLibraryW(c.c_str()); if (h) break; }
    if (!h) { err = "sdrplay_api.dll introuvable : installez l'API SDRplay (sdrplay.com, \"Hardware API\") puis relancez"; return false; }
    Api a; a.h = h;
    a.Open = (fnVoid)GetProcAddress(h, "sdrplay_api_Open"); a.Close = (fnVoid)GetProcAddress(h, "sdrplay_api_Close"); a.Lock = (fnVoid)GetProcAddress(h, "sdrplay_api_LockDeviceApi"); a.Unlock = (fnVoid)GetProcAddress(h, "sdrplay_api_UnlockDeviceApi");
    a.ApiVersion = (fnApiVersion)GetProcAddress(h, "sdrplay_api_ApiVersion"); a.GetDevices = (fnGetDevices)GetProcAddress(h, "sdrplay_api_GetDevices"); a.Select = (fnDev)GetProcAddress(h, "sdrplay_api_SelectDevice"); a.Release = (fnDev)GetProcAddress(h, "sdrplay_api_ReleaseDevice");
    a.GetParams = (fnGetParams)GetProcAddress(h, "sdrplay_api_GetDeviceParams"); a.Init = (fnInit)GetProcAddress(h, "sdrplay_api_Init"); a.Uninit = (fnUninit)GetProcAddress(h, "sdrplay_api_Uninit"); a.Update = (fnUpdate)GetProcAddress(h, "sdrplay_api_Update");
    a.ErrStr = (fnErrStr)GetProcAddress(h, "sdrplay_api_GetErrorString");
    if (!a.Open || !a.Close || !a.Lock || !a.Unlock || !a.ApiVersion || !a.GetDevices || !a.Select || !a.Release || !a.GetParams || !a.Init || !a.Uninit || !a.Update) { err = "sdrplay_api.dll incomplete (fonctions manquantes)"; FreeLibrary(h); return false; }
    g = a; return true;
}
const char* modelName(int hw) { switch (hw) { case 1: return "RSP1"; case 255: return "RSP1A"; case 2: return "RSP2"; case 3: return "RSPduo"; case 4: return "RSPdx"; case 6: return "RSP1B"; case 7: return "RSPdx-R2"; default: return "RSP ?"; } }

// appels de l'API proteges : une faute (structure incompatible...) devient une erreur, pas un arret du programme
bool seh0(fnVoid f, int& r) { __try { r = f(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
bool sehU(fnUpdate f, HANDLE d, int t, int a, int b, int& r) { __try { r = f(d, t, a, b); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
bool sehInit(fnInit f, HANDLE d, spCallbackFns* c, void* x, int& r) { __try { r = f(d, c, x); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
bool sehUninit(fnUninit f, HANDLE d, int& r) { __try { r = f(d); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
bool sehGD(fnGetDevices f, spDevice* v, unsigned int* n, int& r) { __try { r = f(v, n, 16); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
bool sehDev(fnDev f, spDevice* d, int& r) { __try { r = f(d); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
bool sehParams(fnGetParams f, HANDLE d, spDeviceParams** p, int& r) { __try { r = f(d, p); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }

void streamA(short* xi, short* xq, spStreamCbParams*, unsigned int n, unsigned int reset, void* ctx) {
    SdrplayDevice* d = (SdrplayDevice*)ctx; if (!d || !d->running_ || n == 0) return;
    if (reset) d->resets_++;
    static thread_local std::vector<float> buf; if (buf.size() < (size_t)n * 2) buf.resize((size_t)n * 2);
    const float k = 1.0f / 32768.0f; for (unsigned int i = 0; i < n; i++) { buf[2 * (size_t)i] = xi[i] * k; buf[2 * (size_t)i + 1] = xq[i] * k; }
    if (d->cb_) d->cb_(buf.data(), (int)n);
}
void eventCb(int eventId, int, void* params, void* ctx) { SdrplayDevice* d = (SdrplayDevice*)ctx; if (!d) return; if (eventId == 2) d->removed = true;   // 2 = DeviceRemoved
    else if (eventId == 1 && d->running_) { if (params && *(int*)params == 0) d->overloads++; d->ackOverload(); } }   // 1 = PowerOverloadChange (0 = detectee, 1 = corrigee) : l'API attend un acquittement
int rateOf(int code) { static const int r[] = { 0, 96000, 192000, 384000, 768000, 1536000, 1920000, 2560000 }; return (code >= 1 && code <= 7) ? r[code] : 0; }
}   // namespace

bool SdrplayDevice::apiAvailable(std::string& err) { err.clear(); return loadApi(err); }
bool SdrplayDevice::open(std::string& err) {
    if (open_) return true; err.clear(); lastInfo.clear(); removed = false;
    if (!loadApi(err)) return false;
    int r = 0;
    if (!seh0(g.Open, r)) { err = "sdrplay_api_Open : faute interne de l'API"; return false; }
    if (r != 0) { err = "sdrplay_api_Open : " + errName(r) + " (service SDRplay absent ou arrete : service sdrplay_api)"; return false; }
    apiOpen_ = true;
    float ver = 0; r = g.ApiVersion(&ver); char b[160]; snprintf(b, sizeof b, "API SDRplay %.2f", ver); lastInfo = b;
    if (ver < 3.139f || ver > 3.151f) { snprintf(b, sizeof b, "version de l'API SDRplay non prise en charge : %.2f (3.14 ou 3.15 requise)", ver); err = b; close(); return false; }
    g.Lock();
    spDevice devs[16]; memset(devs, 0, sizeof devs); unsigned int n = 0;
    if (!sehGD(g.GetDevices, devs, &n, r) || r != 0) { g.Unlock(); err = "sdrplay_api_GetDevices : " + (r ? errName(r) : std::string("faute interne")); close(); return false; }
    int pick = -1; for (unsigned int i = 0; i < n && i < 16; i++) { if (devs[i].valid) { pick = (int)i; break; } }
    snprintf(b, sizeof b, " ; %u appareil(s)", n); lastInfo += b;
    if (pick < 0) { g.Unlock(); err = n ? "aucun SDRplay libre (utilise par un autre logiciel ?)" : "aucun SDRplay detecte (branche ? pilote installe ?)"; close(); return false; }
    spDevice* d = new spDevice(devs[pick]); d->tuner = TUNER_A;
    if (!sehDev(g.Select, d, r) || r != 0) { g.Unlock(); err = "sdrplay_api_SelectDevice : " + (r ? errName(r) : std::string("faute interne")); delete d; close(); return false; }
    g.Unlock(); dev_ = d; selected_ = true; model_ = modelName(d->hwVer);
    snprintf(b, sizeof b, " ; %s n/s %.64s", model_.c_str(), d->SerNo); lastInfo += b;
    spDeviceParams* P = nullptr;
    if (!sehParams(g.GetParams, d->dev, &P, r) || r != 0 || !P || !P->devParams || !P->rxChannelA) { err = "sdrplay_api_GetDeviceParams : " + (r ? errName(r) : std::string("parametres absents")); close(); return false; }
    params_ = P; open_ = true; return true;
}

bool SdrplayDevice::start(int rateCode, double freqHz, IQCallback cb, std::string& err) {
    err.clear(); if (!open_) { err = "SDRplay non ouvert"; return false; }
    int R = rateOf(rateCode); if (!R) { err = "debit invalide"; return false; }
    double fs = R >= 2000000 ? (double)R : 3072000.0 * (R == 1920000 ? 1.25 : 1.0); int decim = 1;
    if (R < 2000000) { decim = (int)floor(fs / R + 0.5); }
    int bw = R <= 192000 ? 200 : R <= 384000 ? 300 : R <= 768000 ? 600 : 1536;
    spDeviceParams* P = (spDeviceParams*)params_; spRxChannelParams* ch = P->rxChannelA; spDevice* d = (spDevice*)dev_;
    P->devParams->fsFreq.fsHz = fs;
    ch->tunerParams.bwType = bw; ch->tunerParams.ifType = IF_ZERO; ch->tunerParams.loMode = LO_AUTO; ch->tunerParams.gain.gRdB = gainReductionDb; ch->tunerParams.gain.LNAstate = (unsigned char)lnaState; ch->tunerParams.rfFreq.rfHz = freqHz;
    ch->ctrlParams.decimation.enable = decim > 1 ? 1 : 0; ch->ctrlParams.decimation.decimationFactor = (unsigned char)decim; ch->ctrlParams.decimation.wideBandSignal = 0;
    ch->ctrlParams.agc.enable = agc ? AGC_5HZ : AGC_DISABLE; ch->ctrlParams.agc.setPoint_dBfs = -60;
    cb_ = cb; resets_ = 0; running_ = true;
    spCallbackFns fns = { streamA, nullptr, eventCb }; int r = 0;
    if (!sehInit(g.Init, d->dev, &fns, this, r)) { running_ = false; err = "sdrplay_api_Init : faute interne de l'API"; return false; }
    if (r != 0) { running_ = false; char b[120]; snprintf(b, sizeof b, "sdrplay_api_Init (fs %.0f Hz, decimation %d, bande %d kHz) : ", fs, decim, bw); err = b + errName(r); return false; }
    char b[120]; snprintf(b, sizeof b, " ; flux : fs %.0f Hz, decimation %d, bande %d kHz", fs, decim, bw); lastInfo += b;
    return true;
}
void SdrplayDevice::stop() { if (running_) { running_ = false; int r = 0; if (dev_) sehUninit(g.Uninit, ((spDevice*)dev_)->dev, r); } }
void SdrplayDevice::close() {
    stop(); int r = 0;
    if (selected_ && dev_) { sehDev(g.Release, (spDevice*)dev_, r); delete (spDevice*)dev_; dev_ = nullptr; selected_ = false; }
    if (apiOpen_) { seh0(g.Close, r); apiOpen_ = false; }
    open_ = false; params_ = nullptr;
}
bool SdrplayDevice::setFrequency(double hz) {
    if (!running_ || !params_) return false; spDeviceParams* P = (spDeviceParams*)params_; P->rxChannelA->tunerParams.rfFreq.rfHz = hz; int r = 0;
    return sehU(g.Update, ((spDevice*)dev_)->dev, TUNER_A, REASON_FRF, 0, r) && r == 0;
}
void SdrplayDevice::ackOverload() { if (!dev_ || !running_) return; int r = 0; sehU(g.Update, ((spDevice*)dev_)->dev, TUNER_A, REASON_OVLACK, 0, r); }
int SdrplayDevice::lnaMax(const std::string& m, double hz) {   // tables de gain de la specification publique de l'API
    if (m == "RSP1") return 3;
    if (m == "RSP1A" || m == "RSP1B" || m == "RSPduo") return hz < 60e6 ? 6 : hz < 1000e6 ? 9 : 8;
    if (m == "RSP2") return hz < 420e6 ? 8 : hz < 1000e6 ? 5 : 4;
    if (m == "RSPdx" || m == "RSPdx-R2") return hz < 60e6 ? 18 : hz < 420e6 ? 26 : 20;
    return 6;
}
bool SdrplayDevice::setGain(bool a, int lna, int gr) {
    agc = a; lnaState = lna; gainReductionDb = gr; if (!running_ || !params_) return true;
    spDeviceParams* P = (spDeviceParams*)params_; spRxChannelParams* ch = P->rxChannelA; ch->tunerParams.gain.gRdB = gr; ch->tunerParams.gain.LNAstate = (unsigned char)lna; ch->ctrlParams.agc.enable = a ? AGC_5HZ : AGC_DISABLE; int r = 0;
    return sehU(g.Update, ((spDevice*)dev_)->dev, TUNER_A, REASON_GR | REASON_AGC, 0, r) && r == 0;
}
