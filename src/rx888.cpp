// ColibrinanoLink - source de reception RX888 mk2 / mk3 : voir rx888.h. Code isole, jamais appele si la source choisie est la ColibriNANO.
#define NOMINMAX
#include <stdarg.h>
#include "rx888.h"
#include <setupapi.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <emmintrin.h>
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include <memory>
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "advapi32.lib")

double Rx888Device::adcClk = 61440000.0;
bool Rx888Device::vhfAllowed = true;
std::vector<std::wstring> Rx888Device::fwDirs;

// ---------------------------------------------------------------- DDC
static const double PI_ = 3.14159265358979323846;
static float dotf(const float* h, const float* x, int L) {
    __m128 a0 = _mm_setzero_ps(), a1 = _mm_setzero_ps(); int k = 0;
    for (; k + 8 <= L; k += 8) { a0 = _mm_add_ps(a0, _mm_mul_ps(_mm_loadu_ps(h + k), _mm_loadu_ps(x + k))); a1 = _mm_add_ps(a1, _mm_mul_ps(_mm_loadu_ps(h + k + 4), _mm_loadu_ps(x + k + 4))); }
    a0 = _mm_add_ps(a0, a1); float t[4]; _mm_storeu_ps(t, a0); float s = t[0] + t[1] + t[2] + t[3]; for (; k < L; k++) s += h[k] * x[k]; return s;
}
static double bessel0(double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }

Rx888Ddc::Rx888Ddc() {}
Rx888Ddc::~Rx888Ddc() {}

bool Rx888Ddc::reconf(int) {   // remet les etats a zero
    nb_ = 0; pos_ = 0; std::fill(bi_.begin(), bi_.end(), 0.f); std::fill(bq_.begin(), bq_.end(), 0.f);
    phase_ = 0; cnt_ = 0; for (int c = 0; c < 2; c++) { i1_[c] = i2_[c] = i3_[c] = i4_[c] = 0; for (int s = 0; s < 4; s++) z_[c][s] = 0; }
    double G = pow((double)R1_, 4.0); scale_ = (float)(2.0 / (G * 32768.0)); return true;
}
bool Rx888Ddc::init(double adcClk, int rateHz) {
    clk_ = adcClk; rate_ = rateHz;
    R1_ = (int)floor(adcClk / 7.68e6 + 0.5); if (R1_ != 8 && R1_ != 16) return false;
    double fs1 = adcClk / R1_; double d = fs1 / rateHz; D2_ = (int)floor(d + 0.5); if (D2_ < 2 || fabs(d - D2_) > 1e-6) return false;
    // FIR passe-bas Kaiser (beta 7, environ 70 dB) : bande passante 0,4 x cadence de sortie, bande coupee des 0,6 x cadence de sortie
    double df = 0.2 / D2_; L_ = (int)ceil(4.32 / df); if (!(L_ & 1)) L_++; if (L_ < 15) L_ = 15;
    h_.assign(L_, 0.f); double wc = 0.5 / D2_, M = (L_ - 1) / 2.0, sum = 0, ib = bessel0(7.0); std::vector<double> t(L_);
    for (int k = 0; k < L_; k++) { double x = k - M; double s = (x == 0) ? 2 * wc : sin(2 * PI_ * wc * x) / (PI_ * x); double r = x / M; double w = bessel0(7.0 * sqrt(std::max(0.0, 1 - r * r))) / ib; t[k] = s * w; sum += t[k]; }
    for (int k = 0; k < L_; k++) h_[k] = (float)(t[k] / sum);
    bi_.assign((size_t)L_ + 8192, 0.f); bq_.assign((size_t)L_ + 8192, 0.f);
    cos_.assign(16384 * 4, 0); for (int i = 0; i < 16384; i++) { cos_[4 * i] = (int16_t)floor(32767.0 * cos(2 * PI_ * i / 16384.0) + 0.5); cos_[4 * i + 2] = (int16_t)(-floor(32767.0 * sin(2 * PI_ * i / 16384.0) + 0.5)); }   // table [cos, 0, -sin, 0] : un seul chargement de 64 bits, produit double avec pmaddwd
    dc_ = 0; dcAcc_ = 0; fHz_.store(0.0); return reconf(1);
}
void Rx888Ddc::setFrequency(double hz) {
    if (hz < 0) hz = 0; double f = fmod(hz, clk_); fHz_.store(f); inc_.store((uint32_t)(uint64_t)floor(f / clk_ * 4294967296.0 + 0.5));
}
int Rx888Ddc::cic(const int16_t* y, int ny, uint32_t inc, float* out) {   // melange NCO + CIC + FIR sur un bloc deja pre-decime ; les integrateurs restent dans les registres SSE
    int outN = 0;
    uint32_t ph = phase_; const int R = R1_; const __m128i dcv = _mm_set1_epi16((short)std::max(-32768, std::min(32767, dc_)));
    __m128i v1 = _mm_loadl_epi64((const __m128i*)i1_), v2 = _mm_loadl_epi64((const __m128i*)i2_), v3 = _mm_loadl_epi64((const __m128i*)i3_), v4 = _mm_loadl_epi64((const __m128i*)i4_);   // integrateurs (I, Q) dans les registres SSE
    const char* T = (const char*)cos_.data(); const int16_t* xx = y; int nn = ny;
    while (nn > 0) {
        int m = std::min(nn, 16384);
        while (m > 0) {
            int g = std::min(m, R - cnt_);
            for (int j = 0; j < g; j++) {
                __m128i sv = _mm_subs_epi16(_mm_set1_epi16(xx[j]), dcv); __m128i t = _mm_loadl_epi64((const __m128i*)(T + ((ph >> 18) << 3))); ph += inc;
                __m128i mq = _mm_srai_epi32(_mm_madd_epi16(t, sv), 15);
                v1 = _mm_add_epi32(v1, mq); v2 = _mm_add_epi32(v2, v1); v3 = _mm_add_epi32(v3, v2); v4 = _mm_add_epi32(v4, v3);
            }
            xx += g; m -= g; nn -= g; cnt_ += g;
            if (cnt_ == R) {
                cnt_ = 0; uint32_t yi = (uint32_t)_mm_cvtsi128_si32(v4), yq = (uint32_t)_mm_cvtsi128_si32(_mm_srli_si128(v4, 4)), d;
                d = yi - z_[0][0]; z_[0][0] = yi; yi = d; d = yi - z_[0][1]; z_[0][1] = yi; yi = d; d = yi - z_[0][2]; z_[0][2] = yi; yi = d; d = yi - z_[0][3]; z_[0][3] = yi; yi = d;
                d = yq - z_[1][0]; z_[1][0] = yq; yq = d; d = yq - z_[1][1]; z_[1][1] = yq; yq = d; d = yq - z_[1][2]; z_[1][2] = yq; yq = d; d = yq - z_[1][3]; z_[1][3] = yq; yq = d;
                if (nb_ >= (int)bi_.size()) { bi_.resize(nb_ + 8192); bq_.resize(nb_ + 8192); }
                bi_[nb_] = (float)(int32_t)yi * scale_; bq_[nb_] = (float)(int32_t)yq * scale_; nb_++;
            }
        }
        // FIR + decimation sur les sorties du CIC accumulees
        while (pos_ + L_ <= nb_) { out[2 * outN] = dotf(h_.data(), bi_.data() + pos_, L_); out[2 * outN + 1] = dotf(h_.data(), bq_.data() + pos_, L_); outN++; pos_ += D2_; }
        if (pos_ > 0) { int keep = nb_ - pos_; if (keep > 0) { memmove(bi_.data(), bi_.data() + pos_, keep * sizeof(float)); memmove(bq_.data(), bq_.data() + pos_, keep * sizeof(float)); } nb_ = std::max(0, keep); pos_ = 0; }
    }
    phase_ = ph; _mm_storel_epi64((__m128i*)i1_, v1); _mm_storel_epi64((__m128i*)i2_, v2); _mm_storel_epi64((__m128i*)i3_, v3); _mm_storel_epi64((__m128i*)i4_, v4);
    return outN;
}
int Rx888Ddc::process(const int16_t* x, int n, float* out, float* peak) {
    // statistiques du bloc brut (SSE2) : minimum, maximum, somme (pour la composante continue et la crete)
    int mn = 32767, mx = -32768; int64_t sumAll = 0; {
        __m128i vmn = _mm_set1_epi16(32767), vmx = _mm_set1_epi16(-32768), one = _mm_set1_epi16(1), acc = _mm_setzero_si128(); int i = 0;
        for (; i + 8 <= n; i += 8) { __m128i v = _mm_loadu_si128((const __m128i*)(x + i)); vmn = _mm_min_epi16(vmn, v); vmx = _mm_max_epi16(vmx, v); acc = _mm_add_epi32(acc, _mm_madd_epi16(v, one)); if ((i & 0x3FF8) == 0x3FF8) { int32_t t[4]; _mm_storeu_si128((__m128i*)t, acc); sumAll += (int64_t)t[0] + t[1] + t[2] + t[3]; acc = _mm_setzero_si128(); } }
        int32_t t[4]; _mm_storeu_si128((__m128i*)t, acc); sumAll += (int64_t)t[0] + t[1] + t[2] + t[3]; int16_t a[8], b[8]; _mm_storeu_si128((__m128i*)a, vmn); _mm_storeu_si128((__m128i*)b, vmx);
        for (int k = 0; k < 8; k++) { if (a[k] < mn) mn = a[k]; if (b[k] > mx) mx = b[k]; }
        for (; i < n; i++) { int v = x[i]; sumAll += v; if (v < mn) mn = v; if (v > mx) mx = v; } }
    int outN = cic(x, n, inc_.load(), out);
    if (n > 0) { double mean = (double)sumAll / n; dcAcc_ = dcAcc_ == 0 ? mean : dcAcc_ * 0.97 + mean * 0.03; dc_ = (int)floor(dcAcc_ + 0.5); }
    if (peak) { int a = std::max(abs(mn - dc_), abs(mx - dc_)); *peak = a / 32768.0f; } return outN;
}

// ---------------------------------------------------------------- pilote CYUSB3 (cyioctl.h de Cypress)
#pragma pack(push, 1)
struct SETUP_PACKET_ { UCHAR bmRequest, bRequest; USHORT wValue, wIndex, wLength; ULONG ulTimeOut; };
struct SINGLE_TRANSFER_ {
    union { SETUP_PACKET_ SetupPacket; struct { USHORT isoId, isoCmd; ULONG p1, p2; } Iso; };
    UCHAR Reserved; UCHAR ucEndpointAddress; ULONG NtStatus, UsbdStatus, IsoPacketOffset, IsoPacketLength, BufferOffset, BufferLength;
};
#pragma pack(pop)
static_assert(sizeof(SINGLE_TRANSFER_) == 38, "SINGLE_TRANSFER");
static const GUID CYUSBDRV_GUID = { 0xae18aa60, 0x7f6a, 0x11d4, { 0x97, 0xdd, 0x00, 0x01, 0x02, 0x29, 0xb9, 0x59 } };
static const DWORD IOCTL_EP0 = 0x00220020, IOCTL_BULK = 0x00220024;   // IOCTL_ADAPT_SEND_EP0_CONTROL_TRANSFER (fonction 8), IOCTL_ADAPT_SEND_NON_EP0_TRANSFER (fonction 9)

static std::string findPath(unsigned pid) {
    std::string res; HDEVINFO h = SetupDiGetClassDevsA(&CYUSBDRV_GUID, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (h == INVALID_HANDLE_VALUE) return res;
    char tag[64]; snprintf(tag, sizeof tag, "vid_04b4&pid_%04x", pid);
    for (DWORD i = 0;; i++) {
        SP_DEVICE_INTERFACE_DATA ifd; ifd.cbSize = sizeof ifd; if (!SetupDiEnumDeviceInterfaces(h, nullptr, &CYUSBDRV_GUID, i, &ifd)) break;
        DWORD need = 0; SetupDiGetDeviceInterfaceDetailA(h, &ifd, nullptr, 0, &need, nullptr); std::vector<char> b(need);
        auto* det = (PSP_DEVICE_INTERFACE_DETAIL_DATA_A)b.data(); det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);
        if (!SetupDiGetDeviceInterfaceDetailA(h, &ifd, det, need, nullptr, nullptr)) continue;
        std::string p = det->DevicePath; for (auto& c : p) c = (char)tolower((unsigned char)c);
        if (p.find(tag) != std::string::npos) { res = det->DevicePath; break; }
    }
    SetupDiDestroyDeviceInfoList(h); return res;
}
static HANDLE openDev(const std::string& path) { return CreateFileA(path.c_str(), GENERIC_WRITE | GENERIC_READ, FILE_SHARE_WRITE | FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr); }
static bool ioctlWait(HANDLE h, DWORD code, void* buf, DWORD size, DWORD waitMs, DWORD* got, DWORD* err) {
    OVERLAPPED ov = {}; ov.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr); DWORD n = 0; bool ok = false; *err = 0;
    BOOL r = DeviceIoControl(h, code, buf, size, buf, size, &n, &ov);
    if (r) ok = true;
    else if (GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ov.hEvent, waitMs) == WAIT_OBJECT_0) { ok = GetOverlappedResult(h, &ov, &n, FALSE) != 0; if (!ok) *err = GetLastError(); }
        else { CancelIoEx(h, &ov); WaitForSingleObject(ov.hEvent, 2000); GetOverlappedResult(h, &ov, &n, FALSE); *err = WAIT_TIMEOUT; }
    } else *err = GetLastError();
    CloseHandle(ov.hEvent); if (got) *got = n; return ok;
}
static bool ctlH(HANDLE h, UCHAR bmReq, UCHAR req, USHORT val, USHORT idx, void* data, USHORT len, DWORD timeoutMs, DWORD* gotData, DWORD* errOut) {
    std::vector<UCHAR> b(sizeof(SINGLE_TRANSFER_) + len + 4, 0); auto* t = (SINGLE_TRANSFER_*)b.data();
    t->SetupPacket.bmRequest = bmReq; t->SetupPacket.bRequest = req; t->SetupPacket.wValue = val; t->SetupPacket.wIndex = idx; t->SetupPacket.wLength = len;
    t->SetupPacket.ulTimeOut = std::max<DWORD>(1, timeoutMs / 1000); t->ucEndpointAddress = 0; t->BufferOffset = sizeof(SINGLE_TRANSFER_); t->BufferLength = len;
    if (!(bmReq & 0x80) && len) memcpy(b.data() + sizeof(SINGLE_TRANSFER_), data, len);
    DWORD got = 0, err = 0; bool ok = ioctlWait(h, IOCTL_EP0, b.data(), (DWORD)b.size(), timeoutMs + 700, &got, &err);
    if (ok && (bmReq & 0x80) && len) { DWORD n = got > sizeof(SINGLE_TRANSFER_) ? got - (DWORD)sizeof(SINGLE_TRANSFER_) : 0; if (n > len) n = len; memcpy(data, b.data() + sizeof(SINGLE_TRANSFER_), n); if (gotData) *gotData = n; }
    if (errOut) *errOut = err; return ok;
}

// ---------------------------------------------------------------- firmware
struct FwImg { std::vector<UCHAR> raw; struct Sec { uint32_t addr; size_t off, len; }; std::vector<Sec> sec; uint32_t entry = 0; };
static std::string sha256(const std::vector<UCHAR>& d) {
    HCRYPTPROV p = 0; HCRYPTHASH h = 0; std::string r; if (!CryptAcquireContextA(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return r;
    if (CryptCreateHash(p, CALG_SHA_256, 0, 0, &h)) { CryptHashData(h, d.data(), (DWORD)d.size(), 0); BYTE o[32]; DWORD n = 32; if (CryptGetHashParam(h, HP_HASHVAL, o, &n, 0)) { char x[3]; for (int i = 0; i < 32; i++) { snprintf(x, 3, "%02x", o[i]); r += x; } } CryptDestroyHash(h); }
    CryptReleaseContext(p, 0); return r;
}
static const char* KNOWN_SHA = "d5cefa943bc425dc0d46e32be666b9a2e966411c94cae7e1738bcb591febc6ce";   // SDDC_FX3.img du depot ik1xpv/ExtIO_sddc (146268 octets)
static bool parseFw(FwImg& f, std::string& why) {   // format "CY" des images FX3, type 0xB0 : sections (mots, adresse, donnees), fin (0, point d'entree), somme de controle
    auto& d = f.raw; if (d.size() < 16 || d[0] != 'C' || d[1] != 'Y') { why = "signature CY absente"; return false; } if (d[3] != 0xB0) { why = "type d'image inattendu"; return false; }
    size_t p = 4; uint32_t sum = 0; auto rd = [&](uint32_t& v) { if (p + 4 > d.size()) return false; memcpy(&v, &d[p], 4); p += 4; return true; };
    for (;;) { uint32_t l, a; if (!rd(l) || !rd(a)) { why = "image tronquee"; return false; } if (l == 0) { f.entry = a; break; }
        if (p + (size_t)l * 4 > d.size()) { why = "section trop longue"; return false; } f.sec.push_back({ a, p, (size_t)l * 4 }); for (uint32_t i = 0; i < l; i++) { uint32_t w; memcpy(&w, &d[p + i * 4], 4); sum += w; } p += (size_t)l * 4; }
    uint32_t ck; if (!rd(ck)) { why = "somme de controle absente"; return false; } if (ck != sum) { why = "somme de controle fausse"; return false; }
    return true;
}
static bool readFile(const std::wstring& p, std::vector<UCHAR>& out) { FILE* f = _wfopen(p.c_str(), L"rb"); if (!f) return false; fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET); if (sz <= 0 || sz > (8 << 20)) { fclose(f); return false; } out.resize(sz); size_t g = fread(out.data(), 1, sz, f); fclose(f); return g == (size_t)sz; }

std::wstring Rx888Device::findFirmware() {
    for (auto& d : fwDirs) { std::wstring p = d + L"SDDC_FX3.img"; if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p; }
    return L"";
}
static bool httpsGet(const wchar_t* host, const wchar_t* path, std::vector<UCHAR>& out) {
    HINTERNET s = WinHttpOpen(L"ColibrinanoLink", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0); if (!s) return false;
    HINTERNET c = WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0); bool ok = false;
    if (c) { HINTERNET r = WinHttpOpenRequest(c, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
        if (r && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
            DWORD sc = 0, sl = sizeof sc; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &sc, &sl, nullptr);
            if (sc == 200) { for (;;) { DWORD n = 0; if (!WinHttpQueryDataAvailable(r, &n) || !n) break; if (out.size() + n > (4u << 20)) break; size_t o = out.size(); out.resize(o + n); DWORD g = 0; if (!WinHttpReadData(r, &out[o], n, &g)) break; out.resize(o + g); } ok = !out.empty(); } }
        if (r) WinHttpCloseHandle(r); WinHttpCloseHandle(c); }
    WinHttpCloseHandle(s); return ok;
}
bool Rx888Device::downloadFirmware(std::string& err) {
    if (fwDirs.empty()) { err = "dossier de destination inconnu"; return false; }
    FwImg fw; if (!httpsGet(L"raw.githubusercontent.com", L"/ik1xpv/ExtIO_sddc/master/SDDC_FX3.img", fw.raw)) { err = "telechargement impossible (pas de connexion ?)"; return false; }
    std::string why; if (!parseFw(fw, why)) { err = "fichier recu invalide : " + why; return false; }
    if (sha256(fw.raw) != KNOWN_SHA) { err = "le fichier du depot n'est plus celui qui a ete verifie (empreinte differente) : copiez SDDC_FX3.img a la main"; return false; }
    CreateDirectoryW(fwDirs[0].substr(0, fwDirs[0].size() - (fwDirs[0].size() && (fwDirs[0].back() == L'\\' || fwDirs[0].back() == L'/') ? 1 : 0)).c_str(), nullptr);
    std::wstring p = fwDirs[0] + L"SDDC_FX3.img"; FILE* f = _wfopen(p.c_str(), L"wb"); if (!f) { err = "ecriture impossible dans le dossier de donnees"; return false; }
    bool ok = fwrite(fw.raw.data(), 1, fw.raw.size(), f) == fw.raw.size(); fclose(f); if (!ok) err = "ecriture incomplete"; return ok;
}

// ---------------------------------------------------------------- carte
Rx888Device::Rx888Device() {}
Rx888Device::~Rx888Device() { close(); }
bool Rx888Device::ctl(UCHAR bmReq, UCHAR req, USHORT val, USHORT idx, void* data, USHORT len, DWORD timeoutMs, DWORD* got, DWORD* errOut) { return ctlH(h_, bmReq, req, val, idx, data, len, timeoutMs, got, errOut); }

static bool loadFw(HANDLE h, const std::vector<UCHAR>& raw, std::string& err) {
    FwImg fw; fw.raw = raw; std::string why; if (!parseFw(fw, why)) { err = "firmware invalide (" + why + ")"; return false; }
    for (auto& s : fw.sec) for (size_t o = 0; o < s.len; o += 4096) {
        size_t n = std::min<size_t>(4096, s.len - o); uint32_t a = s.addr + (uint32_t)o; std::vector<UCHAR> d(fw.raw.begin() + s.off + o, fw.raw.begin() + s.off + o + n); DWORD e = 0;
        if (!ctlH(h, 0x40, 0xA0, (USHORT)(a & 0xFFFF), (USHORT)(a >> 16), d.data(), (USHORT)n, 3000, nullptr, &e)) { char b[96]; snprintf(b, sizeof b, "ecriture en memoire de la carte refusee (adresse %08X, erreur %lu)", a, e); err = b; return false; }
        std::vector<UCHAR> r(n); DWORD g = 0; if (ctlH(h, 0xC0, 0xA0, (USHORT)(a & 0xFFFF), (USHORT)(a >> 16), r.data(), (USHORT)n, 3000, &g, nullptr) && g == n && memcmp(r.data(), d.data(), n) != 0) { err = "verification du firmware charge : difference"; return false; }
    }
    DWORD e = 0; ctlH(h, 0x40, 0xA0, (USHORT)(fw.entry & 0xFFFF), (USHORT)(fw.entry >> 16), nullptr, 0, 1500, nullptr, &e);   // saut : la carte se deconnecte puis reapparait en 04B4:00F1
    return true;
}

bool Rx888Device::open(std::string& err) {
    if (openOnce(err)) return true;
    std::string e2; Sleep(1500); if (openOnce(e2)) { info += " ; 2e essai OK (" + err + ")"; return true; }
    err += " ; 2e essai : " + e2; return false;
}
bool Rx888Device::openOnce(std::string& err) {
    close(); removed = false; info.clear(); model_.clear();
    std::string path = findPath(0x00F1); bool boot = false;
    if (path.empty()) { path = findPath(0x00F3); boot = !path.empty(); }
    if (path.empty()) { err = "RX888 introuvable (ni 04B4:00F3 ni 04B4:00F1) : carte non branchee en USB 3 ou pilote Cypress CYUSB3 absent"; return false; }
    HANDLE h = openDev(path); if (h == INVALID_HANDLE_VALUE) { char b[160]; snprintf(b, sizeof b, "RX888 : ouverture impossible (erreur %lu) ; un autre logiciel utilise-t-il la carte ?", GetLastError()); err = b; return false; }
    if (boot) {
        std::wstring fp = findFirmware(); std::vector<UCHAR> raw;
        if (fp.empty() || !readFile(fp, raw)) { CloseHandle(h); err = "RX888 : firmware SDDC_FX3.img introuvable"; return false; }
        info += "firmware " + sha256(raw).substr(0, 8) + " ; ";
        bool ok = loadFw(h, raw, err); CloseHandle(h); if (!ok) return false;
        std::string p2; DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < 20000) { p2 = findPath(0x00F1); if (!p2.empty()) break; Sleep(250); }
        if (p2.empty()) { err = "RX888 : la carte n'est pas revenue en 04B4:00F1 apres le chargement du firmware (20 s)"; return false; }
        Sleep(800); h = openDev(p2); if (h == INVALID_HANDLE_VALUE) { err = "RX888 : ouverture impossible apres le chargement du firmware (pilote Cypress pour 04B4:00F1 ?)"; return false; }
    }
    h_ = h;
    UCHAR v[4] = {}; DWORD g = 0; if (ctl(0xC0, 0xAC, 0, 0, v, 4, 2000, &g) && g >= 3) { const char* nm = v[0] == 4 ? "RX888 mk2" : v[0] == 7 ? "RX888 mk3" : v[0] == 3 ? "RX888" : "carte FX3 (modele inconnu)"; char b[96]; snprintf(b, sizeof b, "%s, firmware %u.%u", nm, v[1], v[2]); model_ = nm; info += b; }
    else if (!boot) {   // 1.53 : firmware reste en place mais muet (premier lancement apres demarrage du PC) : RESETFX3, la carte repart en 04B4:00F3, le 2e essai recharge le firmware
        ctl(0x40, 0xB1, 0, 0, nullptr, 0, 1000); CloseHandle(h_); h_ = INVALID_HANDLE_VALUE;
        DWORD t0 = GetTickCount(); while (GetTickCount() - t0 < 10000 && findPath(0x00F3).empty()) Sleep(250);
        err = "RX888 : firmware sans reponse, carte remise a zero"; return false; }
    else { info += "TESTFX3 sans reponse"; }
    return true;
}
void Rx888Device::close() { stop(); if (h_ != INVALID_HANDLE_VALUE) { CloseHandle(h_); h_ = INVALID_HANDLE_VALUE; } }

static int rateOf(int code) { static const int R[8] = { 96000, 192000, 384000, 768000, 1536000, 1920000, 2560000, 3840000 }; return code >= 1 && code <= 8 ? R[code - 1] : 0; }   // 8 = 3,84 MHz (CIC / 8 puis FIR / 2)

bool Rx888Device::present() { return !findPath(0x00F1).empty() || !findPath(0x00F3).empty(); }
void Rx888Device::enableWide(bool on) {
    if (on && ring_.empty()) { ring_.assign((size_t)1 << 21, 0); ringW_ = 0; }   // 2 097 152 echantillons = 4 Mo (34 ms a 61,44 MHz)
    wide_ = on;
}
bool Rx888Device::snapshotAdc(int16_t* dst, int n) {
    if (!wide_ || ring_.empty() || n <= 0 || n > (1 << 20)) { snapFail_++; return false; }
    const uint64_t mask = ring_.size() - 1; uint64_t w0 = ringW_.load(std::memory_order_acquire); if (w0 < (uint64_t)n) { snapFail_++; return false; }
    uint64_t st = w0 - n; size_t i0 = (size_t)(st & mask), first = std::min<size_t>((size_t)n, ring_.size() - i0);
    memcpy(dst, ring_.data() + i0, first * 2); if (first < (size_t)n) memcpy(dst + first, ring_.data(), ((size_t)n - first) * 2);
    uint64_t w1 = ringW_.load(std::memory_order_acquire);
    if (w1 - st > ring_.size() - 65536) { snapFail_++; return false; }   // l'ecriture a rattrape la zone copiee : image abandonnee
    snapOk_++; return true;
}
double Rx888Device::measuredMsps() const { DWORD dt = GetTickCount() - startTick_; return (running_ && dt > 500) ? samples_.load() / (dt / 1000.0) / 1e6 : 0.0; }
double Rx888Device::takeLoadPct() { DWORD t = GetTickCount(); uint64_t u = procUs_.load(); DWORD dt = t - lastTick_; double r = (running_ && lastTick_ && dt > 400) ? 100.0 * (double)(u - lastUs_) / (dt * 1000.0) : 0.0; if (!lastTick_ || dt > 400) { lastTick_ = t ? t : 1; lastUs_ = u; } return r; }
double Rx888Device::ddcLoadPct() const { DWORD dt = GetTickCount() - startTick_; return (running_ && dt > 500) ? 100.0 * procUs_.load() / (dt * 1000.0) : 0.0; }

void Rx888Device::logV(const char* fmt, ...) {
    char b[200]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (vhfLog.size() < 6000) { vhfLog += b; vhfLog += '\n'; }
}
void Rx888Device::applyGain() {
    UCHAR z = 0;
    if (vhf_) {   // VHF : attenuateur HF au maximum, VGA AD8340 fixe, gains du tuner R828D (indice 0..28 pour LNA/melangeur, 0..15 pour le VGA de FI)
        vhfRf_ = std::max(0, std::min(28, (int)floor(24.0 + att_ / 1.7 + 0.5))); vhfVga_ = att_ > 0.25 ? 12 : 8;
        DWORD e1 = 0, e2 = 0; bool a = ctl(0x40, 0xB6, (USHORT)vhfRf_, 1, &z, 1, 2000, nullptr, &e1), b = ctl(0x40, 0xB6, (USHORT)vhfVga_, 2, &z, 1, 2000, nullptr, &e2);
        if (!a || !b) logV("gain VHF refuse (rf %d : %s err %lu ; vga %d : %s err %lu)", vhfRf_, a ? "ok" : "ECHEC", e1, vhfVga_, b ? "ok" : "ECHEC", e2);
        return;
    }
    // attenuateur DAT-31 (reglage 10) : 0 a 63 = 0 a 31,5 dB ; VGA AD8340 (reglage 11) : octet 0x00|(i+1) (bas) ou 0x80|(i-15) (haut) pour l'indice i ; 18 = point de depart d'ExtIO_sddc
    int a = att_ > 0.25 ? 0 : std::max(0, std::min(63, (int)floor(-att_ * 2.0 + 0.5)));
    auto vdb = [](int gi) { return gi > 18 ? 20.0 * log10(0.409 * (gi - 15)) : 20.0 * log10(0.059 * (gi + 1)); };
    int gi = 18; if (att_ > 0.25) { double want = vdb(18) + std::min(att_, 6.0), best = 1e9; for (int i = 18; i <= 30; i++) { double e = fabs(vdb(i) - want); if (e < best) { best = e; gi = i; } } }
    UCHAR dat = (UCHAR)(gi > 18 ? (0x80 | (gi - 15)) : (gi + 1));
    ctl(0x40, 0xB6, (USHORT)a, 10, &z, 1, 2000);
    ctl(0x40, 0xB6, (USHORT)dat, 11, &z, 1, 2000);
}
bool Rx888Device::setAttenuation(double dB) { att_ = dB; if (!isOpen() || removed) return true; applyGain(); return true; }
bool Rx888Device::enterVhf() {   // meme sequence qu'ExtIO_sddc (RX888R2Radio::UpdatemodeRF) : HF coupee, antenne VHF, VGA, init du tuner avec sa reference 16 MHz
    UCHAR z = 0; DWORD e = 0; UINT32 gpio = 0x800 | 0x8000;
    ctl(0x40, 0xB6, 63, 10, &z, 1, 2000);
    if (!ctl(0x40, 0xAD, 0, 0, &gpio, 4, 2000, nullptr, &e)) { logV("entree VHF : GPIO VHF_EN refuse (erreur %lu)", e); return false; }
    ctl(0x40, 0xB6, 0x83, 11, &z, 1, 2000);
    UINT32 ref = 16000000; DWORD t0 = GetTickCount();
    if (!ctl(0x40, 0xB4, 0, 0, &ref, 4, 6000, nullptr, &e)) { logV("entree VHF : TUNERINIT refuse (erreur %lu)", e); UINT32 g0 = 0x800; ctl(0x40, 0xAD, 0, 0, &g0, 4, 2000); return false; }
    vhf_ = true; logV("entree VHF : tuner initialise en %lu ms", GetTickCount() - t0); applyGain(); return true;
}
void Rx888Device::leaveVhf() {
    UCHAR z = 0; UINT32 g0 = 0x800; vhf_ = false;
    ctl(0x40, 0xB8, 0, 0, &z, 1, 3000);
    ctl(0x40, 0xAD, 0, 0, &g0, 4, 2000); applyGain(); logV("retour HF : tuner en veille");
}
bool Rx888Device::setFrequency(double hz) {
    bool want = vhfCapable() && hz >= adcClk / 2.0 && hz <= 1750e6;
    if (isOpen() && !removed) { if (want && !vhf_) { if (!enterVhf()) { ddc_.setFrequency(std::min(hz, adcClk / 2.0 - 1000.0)); return false; } } else if (!want && vhf_) leaveVhf(); }
    if (vhf_) {
        UINT64 f = (UINT64)(hz + 0.5); DWORD e = 0; static int nerr = 0;
        if (!ctl(0x40, 0xB5, 0, 0, &f, 8, 3000, nullptr, &e) && nerr++ < 5) logV("TUNERTUNE %.0f Hz refuse (erreur %lu)", hz, e);
        ddc_.setFrequency(vhfIfHz);
    } else ddc_.setFrequency(hz);
    return true;
}

bool Rx888Device::start(int rateCode, double freqHz, IQCallback cb, std::string& err) {
    if (!isOpen()) { err = "RX888 non ouverte"; return false; }
    stop(); rateHz_ = rateOf(rateCode); if (!ddc_.init(adcClk, rateHz_)) { err = "cadence non realisable avec cette horloge"; return false; }
    cb_ = cb; DWORD e = 0; vhf_ = false; vhfLog.clear(); ddc_.setFrequency(freqHz < adcClk / 2.0 ? freqHz : adcClk / 2.0 - 1000.0);
    ctl(0x40, 0xAB, 0, 0, nullptr, 0, 1500);                                   // arret d'un flux eventuel d'une session precedente
    UINT32 gpio = 0x800, clk = (UINT32)adcClk;                                 // LED seule (pas de polarisation d'antenne)
    if (!ctl(0x40, 0xAD, 0, 0, &gpio, 4, 2000, nullptr, &e)) { err = "RX888 : commande GPIO refusee"; return false; }
    if (!ctl(0x40, 0xB2, 0, 0, &clk, 4, 2000, nullptr, &e)) { err = "RX888 : reglage de l'horloge du convertisseur refuse"; return false; }
    applyGain();
    if (freqHz >= adcClk / 2.0) setFrequency(freqHz);   // demarrage direct en VHF
    resyncs_ = 0; adcPeak_ = 0.f; blocks_ = samples_ = procUs_ = procMaxUs_ = errCount_ = 0; lastErr_ = 0; startTick_ = GetTickCount(); lastTick_ = 0; lastUs_ = 0; running_ = true; removed = false;
    if (!ctl(0x40, 0xAA, 0, 0, nullptr, 0, 2000, nullptr, &e)) { running_ = false; err = "RX888 : demarrage du flux refuse"; return false; }
    thr_ = CreateThread(nullptr, 0, threadProc, this, 0, nullptr); if (!thr_) { running_ = false; err = "RX888 : fil de lecture impossible"; return false; }
    SetThreadPriority(thr_, THREAD_PRIORITY_HIGHEST);
    return true;
}
void Rx888Device::stop() {
    bool was = running_.exchange(false);
    if (thr_) { WaitForSingleObject(thr_, 8000); CloseHandle(thr_); thr_ = nullptr; }
    if (was && isOpen() && !removed) { ctl(0x40, 0xAB, 0, 0, nullptr, 0, 1500); if (vhf_) leaveVhf(); }
}
DWORD WINAPI Rx888Device::threadProc(LPVOID p) { ((Rx888Device*)p)->readLoop(); return 0; }

void Rx888Device::readLoop() {
    const DWORD CH = 131072; const int NQ = 12; struct Q { std::vector<UCHAR> b; OVERLAPPED ov; HANDLE ev; bool pend; }; std::vector<Q> q(NQ);
    std::vector<float> out((CH / 2) / 8 + 256);
    auto submit = [&](Q& x) {
        if (x.b.size() != sizeof(SINGLE_TRANSFER_) + CH) x.b.assign(sizeof(SINGLE_TRANSFER_) + CH, 0); else memset(x.b.data(), 0, sizeof(SINGLE_TRANSFER_)); auto* t = (SINGLE_TRANSFER_*)x.b.data(); t->ucEndpointAddress = 0x81; t->BufferOffset = sizeof(SINGLE_TRANSFER_); t->BufferLength = CH; t->SetupPacket.ulTimeOut = 2;
        memset(&x.ov, 0, sizeof x.ov); x.ov.hEvent = x.ev; ResetEvent(x.ev);
        DWORD n; DeviceIoControl(h_, IOCTL_BULK, x.b.data(), (DWORD)x.b.size(), x.b.data(), (DWORD)x.b.size(), &n, &x.ov); x.pend = true; };
    for (auto& x : q) { x.ev = CreateEventA(nullptr, TRUE, FALSE, nullptr); x.pend = false; }
    for (auto& x : q) submit(x);
    uint64_t samples = 0; DWORD t0 = GetTickCount(); int bad = 0;
    while (running_) {
        for (auto& x : q) {
            if (!running_) break;
            DWORD w = WaitForSingleObject(x.ev, 3000);
            if (w != WAIT_OBJECT_0) { resyncs_++; errCount_++; lastErr_ = WAIT_TIMEOUT; running_ = false; removed = true; break; }
            DWORD n = 0; BOOL ok = GetOverlappedResult(h_, &x.ov, &n, FALSE); x.pend = false;
            if (!ok) { resyncs_++; errCount_++; lastErr_ = GetLastError(); if (++bad > 4) { running_ = false; removed = true; break; } submit(x); continue; }
            bad = 0;
            if (n > sizeof(SINGLE_TRANSFER_)) {
                size_t bytes = n - sizeof(SINGLE_TRANSFER_); const UCHAR* src = x.b.data() + sizeof(SINGLE_TRANSFER_);
                size_t ns = bytes / 2; samples += ns;
                const int16_t* s = (const int16_t*)src;
                if (out.size() < ns / 8 + 256) out.resize(ns / 8 + 256);
                if (wide_ && !ring_.empty()) {   // tampon circulaire du mode large bande (copie brute, tres rapide)
                    const uint64_t mask = ring_.size() - 1; uint64_t w = ringW_.load(std::memory_order_relaxed); size_t i0 = (size_t)(w & mask), first = std::min(ns, ring_.size() - i0);
                    memcpy(ring_.data() + i0, s, first * 2); if (first < ns) memcpy(ring_.data(), s + first, (ns - first) * 2); ringW_.store(w + ns, std::memory_order_release); }
                LARGE_INTEGER q0, q1, qf; QueryPerformanceCounter(&q0);
                float pk = 0.f; int no = ddc_.process(s, (int)ns, out.data(), &pk);
                QueryPerformanceCounter(&q1); QueryPerformanceFrequency(&qf); uint64_t us = (uint64_t)((q1.QuadPart - q0.QuadPart) * 1000000LL / qf.QuadPart); procUs_ += us; blocks_++; samples_ += ns; if (us > procMaxUs_.load()) procMaxUs_ = us;
                float cur = adcPeak_.load(); if (pk > cur) adcPeak_.store(pk);
                if (no > 0 && cb_) cb_(out.data(), no);
            }
            if (running_) submit(x);
        }
    }
    DWORD dt = GetTickCount() - t0; for (auto& x : q) { if (x.pend) { CancelIoEx(h_, &x.ov); WaitForSingleObject(x.ev, 1500); } CloseHandle(x.ev); }
    if (dt > 1500) { char b[96]; snprintf(b, sizeof b, " ; debit mesure %.2f Mech/s (attendu %.2f)", samples / (dt / 1000.0) / 1e6, adcClk / 1e6); info += b; }
}
