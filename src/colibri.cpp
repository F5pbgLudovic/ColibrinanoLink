#include "colibri.h"
#include <string.h>
#include <math.h>

typedef unsigned long (__stdcall *tCreate)(unsigned long*);
typedef unsigned long (__stdcall *tDetail)(unsigned long,unsigned long*,unsigned long*,unsigned long*,unsigned long*,char*,char*,void*);
typedef unsigned long (__stdcall *tOpen)(void*,void**);
typedef unsigned long (__stdcall *tClose)(void*);
typedef unsigned long (__stdcall *tRW)(void*,void*,unsigned long,unsigned long*);
typedef unsigned long (__stdcall *tRes)(void*);
typedef unsigned long (__stdcall *tBM)(void*,unsigned char,unsigned char);
typedef unsigned long (__stdcall *tLT)(void*,unsigned char);
typedef unsigned long (__stdcall *tUSB)(void*,unsigned long,unsigned long);
typedef unsigned long (__stdcall *tFC)(void*,unsigned short,unsigned char,unsigned char);
typedef unsigned long (__stdcall *tTO)(void*,unsigned long,unsigned long);
typedef unsigned long (__stdcall *tPurge)(void*,unsigned long);
typedef unsigned long (__stdcall *tStat)(void*,unsigned long*,unsigned long*,unsigned long*);

enum { F_CREATE, F_DETAIL, F_OPEN, F_CLOSE, F_READ, F_WRITE, F_RESET, F_BITMODE, F_LAT, F_USB, F_FLOW, F_TIMEO, F_PURGE, F_STATUS, F_COUNT };
static const char* NAMES[F_COUNT] = { "FT_CreateDeviceInfoList","FT_GetDeviceInfoDetail","FT_Open","FT_Close","FT_Read","FT_Write",
  "FT_ResetDevice","FT_SetBitMode","FT_SetLatencyTimer","FT_SetUSBParameters","FT_SetFlowControl","FT_SetTimeouts","FT_Purge","FT_GetStatus" };

ColibriDevice::ColibriDevice() {}
ColibriDevice::~ColibriDevice() { stop(); close(); if (dll_) FreeLibrary(dll_); }

int ColibriDevice::rateHz(int code) {
    static const int r[] = {0, 96000, 192000, 384000, 768000, 1536000, 1920000, 2560000, 3840000};
    return (code >= 1 && code <= 8) ? r[code] : 0;
}

bool ColibriDevice::open(std::string& err) {
    if (h_) return true;
    if (!dll_) {
        dll_ = LoadLibraryA("ftd2xx.dll");
        if (!dll_) { err = "ftd2xx.dll introuvable"; return false; }
        for (int i = 0; i < F_COUNT; i++) { fn_[i] = (void*)GetProcAddress(dll_, NAMES[i]); if (!fn_[i]) { err = std::string("fonction FTDI manquante : ") + NAMES[i]; return false; } }
    }
    unsigned long n = 0;
    if (((tCreate)fn_[F_CREATE])(&n) != 0 || n == 0) { err = "aucun peripherique FTDI"; return false; }
    int idx = -1;
    for (unsigned long i = 0; i < n; i++) {
        unsigned long fl, ty, id, loc; char s[64] = {0}, d[64] = {0}; void* hh;
        ((tDetail)fn_[F_DETAIL])(i, &fl, &ty, &id, &loc, s, d, &hh);
        if (strncmp(d, "Colibri", 7) == 0) { if (fl & 1) { err = "la ColibriNANO est deja ouverte par un autre programme (ExpertSDR3, HDSDR...)"; return false; } idx = (int)i; break; }
    }
    if (idx < 0) { err = "ColibriNANO non trouvee (verifier le cordon USB)"; return false; }
    void* h = nullptr;
    if (((tOpen)fn_[F_OPEN])((void*)(INT_PTR)idx, &h) != 0 || !h) { err = "ouverture de la ColibriNANO impossible"; return false; }
    // Reglages identiques a ceux de la DLL officielle
    ((tRes)fn_[F_RESET])(h);
    ((tBM)fn_[F_BITMODE])(h, 0xff, 0x00);
    ((tBM)fn_[F_BITMODE])(h, 0xff, 0x40);          // FIFO synchrone
    ((tLT)fn_[F_LAT])(h, 2);                        // latence minimale (officiel : 16)
    ((tUSB)fn_[F_USB])(h, 65536, 65536);
    ((tFC)fn_[F_FLOW])(h, 0x0100, 0, 0);
    ((tTO)fn_[F_TIMEO])(h, 16, 5);
    ((tPurge)fn_[F_PURGE])(h, 3);
    h_ = h;
    return true;
}

void ColibriDevice::close() {
    if (!h_) return;
    ((tClose)fn_[F_CLOSE])(h_);
    h_ = nullptr;
}

void ColibriDevice::frame(std::vector<uint8_t>& v, uint8_t cmd, uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    const uint8_t f[11] = {0x55,0x55,0x55,0x55,0x55,0x01,cmd,a,b,c,d};
    v.insert(v.end(), f, f + 11);
}
// commande 02 : a = code de debit, c = R (bit 1 = hauts debits) | 8 si en marche, d = impulsions 0x40/0x80
void ColibriDevice::ctrl(std::vector<uint8_t>& v, uint8_t d3) { (void)v; (void)d3; }

void ColibriDevice::freqFrame(std::vector<uint8_t>& v, double hz) {
    double w = hz * 4294967296.0 / clock_;
    uint32_t word = (uint32_t)llround(fmod(w, 4294967296.0));
    frame(v, 0x01, word & 0xff, (word >> 8) & 0xff, (word >> 16) & 0xff, (word >> 24) & 0xff);
}

bool ColibriDevice::writeFrames(const std::vector<uint8_t>& f) {
    unsigned long w = 0;
    return ((tRW)fn_[F_WRITE])(h_, (void*)f.data(), (unsigned long)f.size(), &w) == 0 && w == f.size();
}

bool ColibriDevice::setAttenuation(double dB) {
    if (dB < -31.5) dB = -31.5; if (dB > 6.0) dB = 6.0; att_ = dB;
    if (!h_ || !running_) return true;                // pris en compte au prochain demarrage
    uint8_t ac, ap; attCodes(ac, ap); std::vector<uint8_t> v; uint8_t d2 = (uint8_t)(R_ | 8 | hf_);
    frame(v, 0x02, (uint8_t)rateCode_, 0x00, d2, 0x00); frame(v, 0x04, ac, 0, 0, 0); frame(v, 0x02, (uint8_t)rateCode_, 0x00, d2, 0x40); frame(v, 0x03, ap, 0x25, 0, 0); frame(v, 0x02, (uint8_t)rateCode_, 0x00, d2, 0x00);
    return writeFrames(v);
}
bool ColibriDevice::setFrequency(double hz) {
    if (!h_) return false;
    std::vector<uint8_t> v;
    uint8_t nh = (hz > 55e6) ? 1 : 0;
    if (running_ && nh != hf_) { hf_ = nh; frame(v, 0x02, (uint8_t)rateCode_, 0x00, (uint8_t)(R_ | 8 | hf_), 0); }
    freqFrame(v, hz);
    return writeFrames(v);
}

bool ColibriDevice::start(int rateCode, double freqHz, IQCallback cb, std::string& err) {
    if (!h_) { err = "clé non ouverte"; return false; }
    stop();
    if (rateHz(rateCode) == 0) { err = "débit invalide"; return false; }
    rateCode_ = rateCode; R_ = (rateCode >= 5) ? 0x02 : 0x00; cb_ = cb;
    hf_ = (freqHz > 55e6) ? 1 : 0;
    const uint8_t A = (uint8_t)rateCode, R = R_;
    std::vector<uint8_t> v;
    auto c02 = [&](uint8_t run, uint8_t d3) { frame(v, 0x02, A, 0x00, (uint8_t)(R | run | (run ? hf_ : 0)), d3); };
    auto spi = [&](uint8_t lo, uint8_t hi) { c02(0, 0x40); frame(v, 0x03, lo, hi, 0, 0); c02(0, 0x00); };
    // --- sequence relevee (voir tests/log_id3.txt) ---
    c02(0, 0);
    freqFrame(v, freqHz); freqFrame(v, freqHz);
    c02(0, 0); c02(0, 0); c02(0, 0);
    frame(v, 0x04, 0, 0, 0, 0);
    c02(0, 0x40); frame(v, 0x03, 0x00, 0x25, 0, 0); c02(0, 0); c02(0, 0); c02(0, 0x80); c02(0, 0);
    spi(0x03, 0x00);
    spi(0x00, 0x01);
    spi(0x01, 0x03);
    spi(0x00, 0x25);
    spi(0xa0, 0x3d);
    spi(0xc0, 0x41);
    spi(0x08, 0x42);
    spi(0x00, 0x43);
    spi(0x01, 0x4a);
    c02(0, 0);
    c02(8, 0);
    freqFrame(v, freqHz);
    c02(8, 0); c02(8, 0);
    { uint8_t ac, ap; attCodes(ac, ap); frame(v, 0x04, ac, 0, 0, 0);      // ATT / preampli courant
      c02(8, 0x40); frame(v, 0x03, ap, 0x25, 0, 0); c02(8, 0); }
    if (!writeFrames(v)) { err = "échec d'envoi des commandes à la clé"; return false; }
    // taille des transferts USB entrants ~ 2 ms de signal (sinon le pilote ne rend les donnees que par blocs de 64 Ko : saccades et latence)
    { int spp0 = (R_ & 2) ? 126 : 84; int pk = (int)((double)rateHz(rateCode) * 0.002 / spp0 + 0.5); if (pk < 2) pk = 2; if (pk > 64) pk = 64; ((tUSB)fn_[F_USB])(h_, (unsigned long)(pk * 512), 65536); }
    bytes_ = 0; resyncs_ = 0;
    running_ = true;
    thr_ = CreateThread(nullptr, 0, threadProc, this, 0, nullptr);
    SetThreadPriority(thr_, THREAD_PRIORITY_TIME_CRITICAL);
    return true;
}

void ColibriDevice::stop() {
    if (!running_ && !thr_) return;
    running_ = false;
    if (thr_) { WaitForSingleObject(thr_, 3000); CloseHandle(thr_); thr_ = nullptr; }
    if (h_) { std::vector<uint8_t> v; frame(v, 0x02, (uint8_t)rateCode_, 0, (uint8_t)(R_ | hf_), 0); writeFrames(v); }
}

DWORD WINAPI ColibriDevice::threadProc(LPVOID p) { ((ColibriDevice*)p)->readLoop(); return 0; }

static inline float s24(const uint8_t* p) { int32_t v = (p[0] | (p[1] << 8) | (p[2] << 16)); if (v & 0x800000) v |= ~0xFFFFFF; return (float)v * (1.0f / 8388608.0f); }

void ColibriDevice::readLoop() {
    // Flux : paquets USB de 512 octets = en-tete 8 octets (55 55 55 55 01 + compteur + 2) puis
    //   cadences <= 768 kHz : 84 echantillons I24,Q24 (6 octets) ; cadences >= 1,5 MHz : 126 echantillons I16,Q16 (4 octets).
    // Blocs lus : ~2 ms de signal (faible latence).
    int rate = rateHz(rateCode_);
    const bool is16 = (R_ & 2) != 0; const int spp = is16 ? 126 : 84;
    int pk = (int)((double)rate * 0.002 / spp + 0.5); if (pk < 2) pk = 2; if (pk > 64) pk = 64;
    const int BYTES = pk * 512;
    std::vector<uint8_t> buf(BYTES * 2), pend; pend.reserve(BYTES * 2);
    std::vector<float> out(pk * spp * 2 + 16);
    int lastCnt = -1;
    while (running_) {
        unsigned long got = 0;
        unsigned long r = ((tRW)fn_[F_READ])(h_, buf.data(), BYTES, &got);
        if (r != 0) { Sleep(1); continue; }
        if (got == 0) continue;
        bytes_ += got;
        if (rawCb) { rawCb(buf.data(), got); continue; }
        pend.insert(pend.end(), buf.begin(), buf.begin() + got);
        size_t pos = 0, ns = 0;
        while (pend.size() - pos >= 512) {
            const uint8_t* p = pend.data() + pos;
            if (p[0] != 0x55 || p[1] != 0x55 || p[2] != 0x55 || p[3] != 0x55 || p[4] != 0x01) { resyncs_++; pos++; continue; }
            int cnt = p[5];
            if (lastCnt >= 0 && cnt != ((lastCnt + 1) & 0xff)) resyncs_++;
            lastCnt = cnt;
            const uint8_t* s = p + 8;
            if (is16) { for (int k = 0; k < spp; k++) { int16_t i16 = (int16_t)(s[4*k] | (s[4*k+1] << 8)), q16 = (int16_t)(s[4*k+2] | (s[4*k+3] << 8)); out[2*ns] = (float)i16 * (1.0f / 32768.0f); out[2*ns+1] = (float)q16 * (1.0f / 32768.0f); ns++; } }
            else { for (int k = 0; k < spp; k++) { out[2*ns] = s24(s + 6*k); out[2*ns+1] = s24(s + 6*k + 3); ns++; } }
            pos += 512;
        }
        pend.erase(pend.begin(), pend.begin() + pos);
        if (ns && cb_) cb_(out.data(), (int)ns);
    }
}
