// RX888Test 1.0 - programme de test de la carte RX888 mk2 / mk3 (Cypress FX3) pour ColibrinanoLink.
// Tout est automatique : inventaire USB, chargement du firmware (en RAM, rien n'est ecrit dans la carte),
// lecture de la version, mesure du flux (64 MHz pendant 3 s), rapport complet.
// Rien n'est envoye a une radio : la carte est testee SEULE, sans antenne necessaire.
// Compilation : voir build.bat de ce dossier. Licence : MIT.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <setupapi.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include <complex>
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")

// ---------------------------------------------------------------- journal et rapport
static std::string g_rep;                     // tout ce qui est affiche est aussi garde ici
static DWORD g_t0;
struct Step { std::string name, status, detail; };
static std::vector<Step> g_steps;
static void P(const char* fmt, ...) {
    char b[2048]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    char t[32]; snprintf(t, sizeof t, "[%6.2f] ", (GetTickCount() - g_t0) / 1000.0);
    std::string l = std::string(t) + b + "\n"; g_rep += l; fputs(l.c_str(), stdout); fflush(stdout);
}
static void step(const std::string& name, const std::string& st, const std::string& det) { g_steps.push_back({ name, st, det }); P("=> %s : %s  %s", name.c_str(), st.c_str(), det.c_str()); }
static std::string fmt(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }

// ---------------------------------------------------------------- structures du pilote CYUSB3 (cyioctl.h, document Cypress "CyUsb3.sys Programmer's Reference")
#pragma pack(push, 1)
struct SETUP_PACKET { UCHAR bmRequest, bRequest; USHORT wValue, wIndex, wLength; ULONG ulTimeOut; };
struct SINGLE_TRANSFER {
    union { SETUP_PACKET SetupPacket; struct { USHORT isoId, isoCmd; ULONG p1, p2; } Iso; };
    UCHAR Reserved; UCHAR ucEndpointAddress; ULONG NtStatus, UsbdStatus, IsoPacketOffset, IsoPacketLength, BufferOffset, BufferLength;
};
#pragma pack(pop)   // cyioctl.h inclut PSHPACK1.H : SINGLE_TRANSFER est aussi compacte (38 octets, pas 40)
static_assert(sizeof(SETUP_PACKET) == 12, "SETUP_PACKET");
static_assert(sizeof(SINGLE_TRANSFER) == 38, "SINGLE_TRANSFER");
static const GUID CYUSBDRV_GUID = { 0xae18aa60, 0x7f6a, 0x11d4, { 0x97, 0xdd, 0x00, 0x01, 0x02, 0x29, 0xb9, 0x59 } };
// Les valeurs numeriques des IOCTL ne sont pas dans la documentation publique : le programme les retrouve tout seul
// (essai d'une requete standard inoffensive GET_DESCRIPTOR) ; les valeurs trouvees sont ecrites dans le rapport.
static DWORD g_ioEp0 = 0, g_ioBulk = 0;
static DWORD ioctlCode(int fn) { return (0x22u << 16) | ((unsigned)fn << 2); }   // CTL_CODE(FILE_DEVICE_UNKNOWN, fn, METHOD_BUFFERED, FILE_ANY_ACCESS)

// ---------------------------------------------------------------- inventaire USB
static std::string prop(HDEVINFO h, SP_DEVINFO_DATA& d, DWORD p) { char b[512] = {}; SetupDiGetDeviceRegistryPropertyA(h, &d, p, nullptr, (PBYTE)b, sizeof b - 1, nullptr); return b; }
static std::string regStr(const std::string& key, const char* val) { char b[256] = {}; DWORD n = sizeof b - 1; HKEY k; if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, key.c_str(), 0, KEY_READ, &k) == 0) { RegQueryValueExA(k, val, nullptr, nullptr, (LPBYTE)b, &n); RegCloseKey(k); } return b; }
struct Cy { std::string id, desc, svc, drv; unsigned pid = 0; };
static std::vector<Cy> inventory(int& others) {
    std::vector<Cy> out; others = 0;
    HDEVINFO h = SetupDiGetClassDevsA(nullptr, "USB", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES); if (h == INVALID_HANDLE_VALUE) return out;
    for (DWORD i = 0;; i++) {
        SP_DEVINFO_DATA d; d.cbSize = sizeof d; if (!SetupDiEnumDeviceInfo(h, i, &d)) break;
        char id[512] = {}; SetupDiGetDeviceInstanceIdA(h, &d, id, sizeof id, nullptr); std::string s = id; for (auto& c : s) c = (char)toupper((unsigned char)c);
        if (s.find("VID_04B4") == std::string::npos) { others++; continue; }
        Cy c; c.id = id; c.desc = prop(h, d, SPDRP_DEVICEDESC); c.svc = prop(h, d, SPDRP_SERVICE); std::string dr = prop(h, d, SPDRP_DRIVER);
        if (!dr.empty()) { std::string k = "SYSTEM\\CurrentControlSet\\Control\\Class\\" + dr; c.drv = regStr(k, "ProviderName") + " " + regStr(k, "DriverVersion") + " (" + regStr(k, "DriverDate") + ") " + regStr(k, "InfPath"); }
        size_t p = s.find("PID_"); if (p != std::string::npos) c.pid = (unsigned)strtoul(s.substr(p + 4, 4).c_str(), nullptr, 16);
        out.push_back(c);
    }
    SetupDiDestroyDeviceInfoList(h); return out;
}
static std::string findPath(unsigned pid) {   // chemin d'ouverture de l'interface CYUSB3 du peripherique 04B4:pid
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

// ---------------------------------------------------------------- transferts
// DeviceIoControl recouvrant, avec delai : renvoie true si termine avec succes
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
// requete de commande (endpoint 0). bmReq : 0x40 = fabricant sortie, 0xC0 = fabricant entree, 0x80 = standard entree
static bool ctl(HANDLE h, DWORD code, UCHAR bmReq, UCHAR req, USHORT val, USHORT idx, void* data, USHORT len, DWORD timeoutMs, DWORD* gotData = nullptr, DWORD* errOut = nullptr) {
    std::vector<UCHAR> b(sizeof(SINGLE_TRANSFER) + len + 4, 0); auto* t = (SINGLE_TRANSFER*)b.data();
    t->SetupPacket.bmRequest = bmReq; t->SetupPacket.bRequest = req; t->SetupPacket.wValue = val; t->SetupPacket.wIndex = idx; t->SetupPacket.wLength = len;
    t->SetupPacket.ulTimeOut = std::max<DWORD>(1, timeoutMs / 1000); t->ucEndpointAddress = 0; t->BufferOffset = sizeof(SINGLE_TRANSFER); t->BufferLength = len;
    if (!(bmReq & 0x80) && len) memcpy(b.data() + sizeof(SINGLE_TRANSFER), data, len);
    DWORD got = 0, err = 0; bool ok = ioctlWait(h, code, b.data(), (DWORD)b.size(), timeoutMs + 700, &got, &err);
    if (ok && (bmReq & 0x80) && len) { DWORD n = got > sizeof(SINGLE_TRANSFER) ? got - (DWORD)sizeof(SINGLE_TRANSFER) : 0; if (n > len) n = len; memcpy(data, b.data() + sizeof(SINGLE_TRANSFER), n); if (gotData) *gotData = n; }
    if (errOut) *errOut = err; return ok;
}
// recherche du code IOCTL de l'endpoint 0 : GET_DESCRIPTOR(device) doit rendre 18 octets, VID 04B4
static bool waitPid(unsigned pid, DWORD ms, std::string& path);
static bool findEp0(HANDLE& h, const std::string& path) {
    P("Recherche du code IOCTL (requete standard GET_DESCRIPTOR, sans danger)...");
    std::vector<int> cand; cand.push_back(8); for (int i = 0; i < 0x80; i++) if (i != 8 && i != 0xC) cand.push_back(i);   // 8 = IOCTL_ADAPT_SEND_EP0_CONTROL_TRANSFER (cyioctl.h) ; 0xC = reset du port, evite for (int i = 0x800; i < 0x880; i++) cand.push_back(i);
    int tried = 0;
    for (int fn : cand) {
        UCHAR d[18] = {}; DWORD got = 0, err = 0; tried++;
        bool hit = ctl(h, ioctlCode(fn), 0x80, 6, 0x0100, 0, d, 18, 300, &got, &err);
        if (!hit && (err == ERROR_DEVICE_NOT_CONNECTED || err == ERROR_INVALID_HANDLE || err == ERROR_NO_SUCH_DEVICE || err == ERROR_FILE_NOT_FOUND || err == ERROR_GEN_FAILURE)) {   // un IOCTL a reinitialise la carte : on rouvre
            P("  (fonction 0x%X : la carte s'est reinitialisee, reouverture)", fn); CloseHandle(h); std::string p2; waitPid(0x00F3, 6000, p2); if (p2.empty()) waitPid(0x00F1, 6000, p2); Sleep(500); h = openDev(p2.empty() ? path : p2); if (h == INVALID_HANDLE_VALUE) return false; continue; }
        if (hit && got >= 18 && d[0] == 18 && d[1] == 1 && d[8] == 0xB4 && d[9] == 0x04) {
            g_ioEp0 = ioctlCode(fn); P("IOCTL endpoint 0 : fonction 0x%X (code 0x%08lX) apres %d essais ; descripteur : bcdUSB %02X%02X, PID %02X%02X", fn, g_ioEp0, tried, d[3], d[2], d[11], d[10]); return true;
        }
    }
    P("Aucun code IOCTL n'a repondu (%d essais).", tried); return false;
}
// recherche du code IOCTL des transferts bulk (voisin du precedent) : lecture de 64 Ko sur 0x81
static bool bulkOnce(HANDLE h, DWORD code, DWORD len, DWORD waitMs, DWORD* got, std::vector<UCHAR>* data) {
    std::vector<UCHAR> b(sizeof(SINGLE_TRANSFER) + len, 0); auto* t = (SINGLE_TRANSFER*)b.data(); t->ucEndpointAddress = 0x81; t->BufferOffset = sizeof(SINGLE_TRANSFER); t->BufferLength = len;
    t->SetupPacket.ulTimeOut = 1; DWORD n = 0, err = 0; bool ok = ioctlWait(h, code, b.data(), (DWORD)b.size(), waitMs, &n, &err);
    DWORD dl = (ok && n > sizeof(SINGLE_TRANSFER)) ? n - (DWORD)sizeof(SINGLE_TRANSFER) : 0; if (got) *got = dl; if (data && dl) data->assign(b.begin() + sizeof(SINGLE_TRANSFER), b.begin() + sizeof(SINGLE_TRANSFER) + dl); return ok && dl > 0;
}

// ---------------------------------------------------------------- firmware
struct Fw { std::vector<UCHAR> raw; struct Sec { uint32_t addr; size_t off, len; }; std::vector<Sec> sec; uint32_t entry = 0; };
static std::string sha256(const std::vector<UCHAR>& d) {
    HCRYPTPROV p = 0; HCRYPTHASH h = 0; std::string r; if (!CryptAcquireContextA(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return r;
    if (CryptCreateHash(p, CALG_SHA_256, 0, 0, &h)) { CryptHashData(h, d.data(), (DWORD)d.size(), 0); BYTE o[32]; DWORD n = 32; if (CryptGetHashParam(h, HP_HASHVAL, o, &n, 0)) { char x[3]; for (int i = 0; i < 32; i++) { snprintf(x, 3, "%02x", o[i]); r += x; } } CryptDestroyHash(h); }
    CryptReleaseContext(p, 0); return r;
}
static bool parseFw(Fw& f, std::string& why) {   // format "CY" des images FX3, type 0xB0 : sections (mots, adresse, donnees), fin (0, point d'entree), somme de controle
    auto& d = f.raw; if (d.size() < 16 || d[0] != 'C' || d[1] != 'Y') { why = "signature CY absente"; return false; } if (d[3] != 0xB0) { why = fmt("type d'image 0x%02X (0xB0 attendu)", d[3]); return false; }
    size_t p = 4; uint32_t sum = 0; auto rd = [&](uint32_t& v) { if (p + 4 > d.size()) return false; memcpy(&v, &d[p], 4); p += 4; return true; };
    for (;;) { uint32_t l, a; if (!rd(l) || !rd(a)) { why = "image tronquee"; return false; } if (l == 0) { f.entry = a; break; }
        if (p + (size_t)l * 4 > d.size()) { why = "section trop longue"; return false; } f.sec.push_back({ a, p, (size_t)l * 4 }); for (uint32_t i = 0; i < l; i++) { uint32_t w; memcpy(&w, &d[p + i * 4], 4); sum += w; } p += (size_t)l * 4; }
    uint32_t ck; if (!rd(ck)) { why = "somme de controle absente"; return false; } if (ck != sum) { why = fmt("somme de controle fausse (%08X / %08X)", ck, sum); return false; }
    return true;
}
static bool download(const char* host, const char* path, std::vector<UCHAR>& out) {
    HINTERNET s = WinHttpOpen(L"RX888Test/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0); if (!s) return false;
    wchar_t wh[128], wp[256]; MultiByteToWideChar(CP_ACP, 0, host, -1, wh, 128); MultiByteToWideChar(CP_ACP, 0, path, -1, wp, 256);
    HINTERNET c = WinHttpConnect(s, wh, INTERNET_DEFAULT_HTTPS_PORT, 0); bool ok = false;
    if (c) { HINTERNET r = WinHttpOpenRequest(c, L"GET", wp, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
        if (r && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
            DWORD sc = 0, sl = sizeof sc; WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &sc, &sl, nullptr);
            if (sc == 200) { for (;;) { DWORD n = 0; if (!WinHttpQueryDataAvailable(r, &n) || !n) break; size_t o = out.size(); out.resize(o + n); DWORD g = 0; if (!WinHttpReadData(r, &out[o], n, &g)) break; out.resize(o + g); } ok = !out.empty(); } }
        if (r) WinHttpCloseHandle(r); WinHttpCloseHandle(c); }
    WinHttpCloseHandle(s); return ok;
}

// ---------------------------------------------------------------- analyse des echantillons
static void fft(std::vector<std::complex<double>>& a) {
    size_t n = a.size(); for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { double ang = -2 * 3.14159265358979323846 / (double)len; std::complex<double> w(cos(ang), sin(ang));
        for (size_t i = 0; i < n; i += len) { std::complex<double> u = 1; for (size_t k = 0; k < len / 2; k++) { auto x = a[i + k], y = a[i + k + len / 2] * u; a[i + k] = x + y; a[i + k + len / 2] = x - y; u *= w; } } }
}
struct Ana { size_t n = 0; int mn = 0, mx = 0; double mean = 0, rmsDb = -200, peakHz = 0, peakDb = -200, floorDb = -200; size_t clip = 0; unsigned orMask = 0, andMask = 0xFFFF; };
static Ana analyse(const std::vector<int16_t>& s, double fs) {
    Ana a; a.n = s.size(); if (s.size() < 65536) return a; a.mn = 32767; a.mx = -32768; double sum = 0, sq = 0;
    for (int16_t v : s) { a.mn = std::min<int>(a.mn, v); a.mx = std::max<int>(a.mx, v); sum += v; sq += (double)v * v; if (v >= 32760 || v <= -32760) a.clip++; a.orMask |= (uint16_t)v; a.andMask &= (uint16_t)v; }
    a.mean = sum / s.size(); a.rmsDb = 20 * log10(sqrt(sq / s.size()) / 32768.0 + 1e-12);
    const size_t N = 65536; std::vector<std::complex<double>> x(N); for (size_t i = 0; i < N; i++) { double w = 0.5 - 0.5 * cos(2 * 3.14159265358979323846 * i / (N - 1)); x[i] = (s[i] - a.mean) * w / 32768.0; }
    fft(x); std::vector<double> m(N / 2); size_t pk = 1; for (size_t k = 1; k < N / 2; k++) { m[k] = 20 * log10(std::abs(x[k]) * 4.0 / N + 1e-12); if (m[k] > m[pk]) pk = k; }
    a.peakHz = pk * fs / N; a.peakDb = m[pk]; std::vector<double> t(m.begin() + 1, m.end()); std::nth_element(t.begin(), t.begin() + t.size() / 2, t.end()); a.floorDb = t[t.size() / 2]; return a;
}

// ---------------------------------------------------------------- etapes
static bool waitPid(unsigned pid, DWORD ms, std::string& path) { DWORD t = GetTickCount(); while (GetTickCount() - t < ms) { path = findPath(pid); if (!path.empty()) return true; Sleep(250); } return false; }
static void machineInfo() {
    OSVERSIONINFOEXW v = {}; v.dwOSVersionInfoSize = sizeof v; typedef LONG(WINAPI * RtlGet)(OSVERSIONINFOEXW*); auto f = (RtlGet)GetProcAddress(GetModuleHandleA("ntdll"), "RtlGetVersion"); if (f) f(&v);
    SYSTEM_INFO si; GetSystemInfo(&si); MEMORYSTATUSEX ms = { sizeof ms }; GlobalMemoryStatusEx(&ms);
    P("Windows %lu.%lu build %lu   %lu UC   RAM %.1f Go", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, si.dwNumberOfProcessors, ms.ullTotalPhys / 1073741824.0);
}
static bool selfTest(const std::string& fwPath) {
    P("--- AUTOTEST sans carte ---"); bool ok = true;
    Fw f; FILE* fp = fopen(fwPath.c_str(), "rb"); if (!fp) { P("firmware absent : %s", fwPath.c_str()); return false; } fseek(fp, 0, SEEK_END); long sz = ftell(fp); fseek(fp, 0, SEEK_SET); f.raw.resize(sz); fread(f.raw.data(), 1, sz, fp); fclose(fp);
    std::string why; bool r = parseFw(f, why); P("analyse du firmware : %s %s (%zu sections, point d'entree 0x%08X, SHA-256 %s)", r ? "OK" : "ECHEC", why.c_str(), f.sec.size(), f.entry, sha256(f.raw).c_str()); ok &= r;
    const double fs = 64e6; std::vector<int16_t> s(131072); for (size_t i = 0; i < s.size(); i++) s[i] = (int16_t)(8000 * sin(2 * 3.14159265358979 * 7.1e6 * i / fs) + (rand() % 21 - 10));
    Ana a = analyse(s, fs); bool fr = fabs(a.peakHz - 7.1e6) < 2000; P("FFT synthetique : pic %.1f kHz (attendu 7100) %s", a.peakHz / 1e3, fr ? "OK" : "ECHEC"); ok &= fr;
    P("taille SINGLE_TRANSFER = %zu (attendu 38)", sizeof(SINGLE_TRANSFER)); return ok;
}
static std::string exeDir() { char b[MAX_PATH]; GetModuleFileNameA(nullptr, b, MAX_PATH); std::string s = b; return s.substr(0, s.find_last_of("\\/") + 1); }

int main(int argc, char** argv) {
    g_t0 = GetTickCount(); SetConsoleOutputCP(1252); bool noPause = false, self = false; DWORD ovrEp0 = 0, ovrBulk = 0;
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; if (a == "--nopause") noPause = true; else if (a == "--selftest") self = true; else if (a == "--ioctl-ep0" && i + 1 < argc) ovrEp0 = strtoul(argv[++i], nullptr, 0); else if (a == "--ioctl-bulk" && i + 1 < argc) ovrBulk = strtoul(argv[++i], nullptr, 0); }
    std::string dir = exeDir(), fwPath = dir + "SDDC_FX3.img";
    P("=== RX888Test 1.0 : test de la carte RX888 mk2 / mk3 pour ColibrinanoLink ===");
    P("Rien n'est ecrit dans la carte : le firmware va seulement en memoire (debrancher / rebrancher l'USB = retour a l'etat initial).");
    machineInfo();
    if (self) { bool ok = selfTest(fwPath); P(ok ? "AUTOTEST REUSSI" : "AUTOTEST EN ECHEC"); return ok ? 0 : 1; }

    // 1. inventaire
    int others = 0; auto devs = inventory(others); P("Peripheriques USB Cypress (04B4) presents : %zu (autres peripheriques USB : %d, non listes)", devs.size(), others);
    for (auto& c : devs) P("  %s | %s | service %s | pilote %s", c.id.c_str(), c.desc.c_str(), c.svc.c_str(), c.drv.c_str());
    bool boot = false, run = false; for (auto& c : devs) { if (c.pid == 0x00F3) boot = true; if (c.pid == 0x00F1) run = true; }
    if (!boot && !run) { step("1 Carte detectee", "ECHEC", "aucun 04B4:00F3 ni 04B4:00F1 : carte non branchee ou autre pilote"); goto fin; }
    step("1 Carte detectee", "OK", boot ? "04B4:00F3 (mode chargeur, firmware absent)" : "04B4:00F1 (firmware deja charge)");
    {
        std::string path = findPath(boot ? 0x00F3 : 0x00F1);
        if (path.empty()) { step("2 Pilote CYUSB3", "ECHEC", "carte vue par Windows mais pas d'interface CYUSB3 : installer le pilote Cypress (celui d'ExtIO_sddc / HDSDR)"); goto fin; }
        HANDLE h = openDev(path); if (h == INVALID_HANDLE_VALUE) { step("2 Pilote CYUSB3", "ECHEC", fmt("ouverture impossible, erreur %lu (un autre logiciel utilise-t-il la carte ? fermer HDSDR, SDR#, etc.)", GetLastError())); goto fin; }
        bool f = ovrEp0 ? (g_ioEp0 = ovrEp0, true) : findEp0(h, path);
        if (!f) { step("2 Pilote CYUSB3", "ECHEC", "ouverture OK mais code IOCTL introuvable (envoyer le rapport)"); CloseHandle(h); goto fin; }
        step("2 Pilote CYUSB3", "OK", fmt("code IOCTL endpoint 0 = 0x%08lX", g_ioEp0));
        if (boot) {
            // 3. firmware
            Fw fw; FILE* fp = fopen(fwPath.c_str(), "rb");
            if (fp) { fseek(fp, 0, SEEK_END); long sz = ftell(fp); fseek(fp, 0, SEEK_SET); fw.raw.resize(sz); fread(fw.raw.data(), 1, sz, fp); fclose(fp); P("Firmware lu : %s (%ld octets)", fwPath.c_str(), sz); }
            else { P("SDDC_FX3.img absent : telechargement depuis le depot public de son auteur (github.com/ik1xpv/ExtIO_sddc, licence MIT)..."); if (download("raw.githubusercontent.com", "/ik1xpv/ExtIO_sddc/master/SDDC_FX3.img", fw.raw)) { FILE* o = fopen(fwPath.c_str(), "wb"); if (o) { fwrite(fw.raw.data(), 1, fw.raw.size(), o); fclose(o); } } }
            std::string why; if (fw.raw.empty() || !parseFw(fw, why)) { step("3 Firmware", "ECHEC", fw.raw.empty() ? "fichier absent et telechargement impossible (copier SDDC_FX3.img a cote du programme)" : why); CloseHandle(h); goto fin; }
            step("3 Firmware", "OK", fmt("%zu octets, %zu sections, entree 0x%08X, SHA-256 %s", fw.raw.size(), fw.sec.size(), fw.entry, sha256(fw.raw).c_str()));
            // 4. chargement en RAM
            bool verify = true; size_t total = 0, chunks = 0; bool bad = false;
            for (auto& s : fw.sec) { for (size_t o = 0; o < s.len && !bad; o += 4096) { size_t n = std::min<size_t>(4096, s.len - o); uint32_t a = s.addr + (uint32_t)o; std::vector<UCHAR> d(fw.raw.begin() + s.off + o, fw.raw.begin() + s.off + o + n); DWORD err = 0;
                if (!ctl(h, g_ioEp0, 0x40, 0xA0, (USHORT)(a & 0xFFFF), (USHORT)(a >> 16), d.data(), (USHORT)n, 3000, nullptr, &err)) { P("ecriture RAM refusee a 0x%08X (erreur %lu)", a, err); bad = true; break; }
                if (verify) { std::vector<UCHAR> r(n); DWORD g = 0; if (ctl(h, g_ioEp0, 0xC0, 0xA0, (USHORT)(a & 0xFFFF), (USHORT)(a >> 16), r.data(), (USHORT)n, 3000, &g)) { if (g == n && memcmp(r.data(), d.data(), n) != 0) { P("verification : difference a 0x%08X", a); bad = true; } } else { P("relecture RAM non disponible : verification desactivee"); verify = false; } }
                total += n; chunks++; } }
            if (bad) { step("4 Chargement RAM", "ECHEC", fmt("%zu octets envoyes sur %zu", total, fw.raw.size())); CloseHandle(h); goto fin; }
            P("Lancement du firmware (saut a 0x%08X)...", fw.entry); DWORD err = 0; bool j = ctl(h, g_ioEp0, 0x40, 0xA0, (USHORT)(fw.entry & 0xFFFF), (USHORT)(fw.entry >> 16), nullptr, 0, 1500, nullptr, &err);
            CloseHandle(h); step("4 Chargement RAM", "OK", fmt("%zu octets en %zu blocs, verification %s, saut %s", total, chunks, verify ? "OK" : "non faite", j ? "accepte" : fmt("erreur %lu (normal : la carte se deconnecte)", err).c_str()));
            // 5. reenumeration
            std::string p2; DWORD t = GetTickCount(); if (!waitPid(0x00F1, 20000, p2)) {
                int o2; auto d2 = inventory(o2); std::string st; for (auto& c : d2) st += c.id + " [" + c.svc + "] "; step("5 Re-enumeration", "ECHEC", "04B4:00F1 absent apres 20 s ; etat : " + st + " (si 00F1 apparait sans pilote : installer le pilote Cypress pour 04B4:00F1)"); goto fin; }
            step("5 Re-enumeration", "OK", fmt("04B4:00F1 apparu apres %.1f s", (GetTickCount() - t) / 1000.0)); Sleep(800); path = p2;
            h = openDev(path); if (h == INVALID_HANDLE_VALUE) { step("5 Re-enumeration", "ECHEC", fmt("ouverture de 00F1 impossible, erreur %lu", GetLastError())); goto fin; }
        }
        // 6. version
        { UCHAR v[4] = {}; DWORD g = 0, err = 0; bool ok = ctl(h, g_ioEp0, 0xC0, 0xAC, 0, 0, v, 4, 2000, &g, &err);
          if (ok && g >= 3) step("6 Commande TESTFX3", "OK", fmt("octets %02X %02X %02X %02X : materiel %u, firmware %u.%u", v[0], v[1], v[2], v[3], v[0], v[1], v[2])); else step("6 Commande TESTFX3", "ECHEC", fmt("erreur %lu, %lu octets", err, g)); }
        // 7. flux de donnees 64 MHz pendant 3 s
        {
            const double fs = 64e6; UINT32 clk = (UINT32)fs, gpio = 0x800; DWORD err = 0;
            bool a1 = ctl(h, g_ioEp0, 0x40, 0xAD, 0, 0, &gpio, 4, 2000, nullptr, &err); P("GPIO (LED seule, ADC actif, pas de polarisation d'antenne) : %s", a1 ? "OK" : fmt("erreur %lu", err).c_str());
            bool a2 = ctl(h, g_ioEp0, 0x40, 0xB2, 0, 0, &clk, 4, 2000, nullptr, &err); P("Horloge ADC %.0f MHz : %s", fs / 1e6, a2 ? "OK" : fmt("erreur %lu", err).c_str());
            bool a3 = ctl(h, g_ioEp0, 0x40, 0xAA, 0, 0, nullptr, 0, 2000, nullptr, &err); P("Demarrage du flux : %s", a3 ? "OK" : fmt("erreur %lu", err).c_str());
            Sleep(100);
            bool haveBulk = false; if (ovrBulk) { g_ioBulk = ovrBulk; haveBulk = true; }
            else { int e = (int)((g_ioEp0 >> 2) & 0x3FFF); int order[] = { 1, 2, -1, 3, -2, 4, 5, -3, 6, 7, 8 }; for (int d : order) { int fn = e + d; if (fn < 0) continue; DWORD got = 0; if (bulkOnce(h, ioctlCode(fn), 65536, 500, &got, nullptr)) { g_ioBulk = ioctlCode(fn); haveBulk = true; P("IOCTL bulk : fonction 0x%X (code 0x%08lX), %lu octets recus", fn, g_ioBulk, got); break; } } }
            if (!haveBulk) { step("7 Flux de donnees", "ECHEC", "aucun IOCTL bulk n'a rendu de donnees sur 0x81"); ctl(h, g_ioEp0, 0x40, 0xAB, 0, 0, nullptr, 0, 2000); CloseHandle(h); goto fin; }
            const DWORD CH = 524288; const int NQ = 6; struct Q { std::vector<UCHAR> b; OVERLAPPED ov; bool pend; };
            std::vector<Q> q(NQ); std::vector<UCHAR> all; all.reserve(200u << 20); size_t bytes = 0; DWORD tS = GetTickCount(); size_t errs = 0; bool stop = false;
            auto submit = [&](Q& x) { x.b.assign(sizeof(SINGLE_TRANSFER) + CH, 0); auto* t = (SINGLE_TRANSFER*)x.b.data(); t->ucEndpointAddress = 0x81; t->BufferOffset = sizeof(SINGLE_TRANSFER); t->BufferLength = CH; t->SetupPacket.ulTimeOut = 2;
                memset(&x.ov, 0, sizeof x.ov); x.ov.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr); DWORD n; BOOL r = DeviceIoControl(h, g_ioBulk, x.b.data(), (DWORD)x.b.size(), x.b.data(), (DWORD)x.b.size(), &n, &x.ov); x.pend = true; (void)r; };
            for (auto& x : q) submit(x);
            while (!stop) { for (auto& x : q) { DWORD w = WaitForSingleObject(x.ov.hEvent, 3000); if (w != WAIT_OBJECT_0) { errs++; stop = true; break; } DWORD n = 0; if (!GetOverlappedResult(h, &x.ov, &n, FALSE)) { errs++; } else if (n > sizeof(SINGLE_TRANSFER)) { size_t dl = n - sizeof(SINGLE_TRANSFER); bytes += dl; if (all.size() < (96u << 20)) all.insert(all.end(), x.b.begin() + sizeof(SINGLE_TRANSFER), x.b.begin() + sizeof(SINGLE_TRANSFER) + dl); }
                    CloseHandle(x.ov.hEvent); x.pend = false; if (GetTickCount() - tS < 3000) submit(x); else stop = true; if (stop) break; } if (errs > 5) break; }
            double dt = (GetTickCount() - tS) / 1000.0;
            for (auto& x : q) if (x.pend) { CancelIoEx(h, &x.ov); WaitForSingleObject(x.ov.hEvent, 1000); CloseHandle(x.ov.hEvent); }
            ctl(h, g_ioEp0, 0x40, 0xAB, 0, 0, nullptr, 0, 2000, nullptr, &err); P("Arret du flux envoye.");
            double rate = bytes / 2.0 / dt; P("Recu : %.1f Mo en %.2f s = %.2f Mo/s = %.2f Mech/s (attendu %.0f)  erreurs %zu", bytes / 1048576.0, dt, bytes / 1048576.0 / dt, rate / 1e6, fs / 1e6, errs);
            if (bytes < 200000) step("7 Flux de donnees", "ECHEC", fmt("seulement %zu octets recus", bytes));
            else {
                size_t skip = std::min<size_t>(all.size() / 4, 2u << 20) & ~1u; std::vector<int16_t> s((all.size() - skip) / 2); memcpy(s.data(), all.data() + skip, s.size() * 2); Ana a = analyse(s, fs);
                P("Echantillons analyses : %zu ; min %d max %d moyenne %.1f ; niveau efficace %.1f dBFS ; ecretes %zu", a.n, a.mn, a.mx, a.mean, a.rmsDb, a.clip);
                P("Spectre : plus grande raie %.3f MHz a %.1f dBFS ; plancher median %.1f dBFS ; bits jamais a 1 : 0x%04X, bits jamais a 0 : 0x%04X", a.peakHz / 1e6, a.peakDb, a.floorDb, (~a.orMask) & 0xFFFF, a.andMask);
                bool okRate = fabs(rate - fs) / fs < 0.1; bool okData = a.mx != a.mn;
                step("7 Flux de donnees", okRate && okData ? "OK" : "A VERIFIER", fmt("%.2f Mech/s pour %.0f attendus ; %s", rate / 1e6, fs / 1e6, okData ? "signal present" : "donnees constantes"));
            }
        }
        CloseHandle(h);
    }
fin:
    {   // rapport
        bool allOk = true; for (auto& s : g_steps) if (s.status != "OK") allOk = false;
        std::string head = "RAPPORT RX888Test 1.0\r\nVERDICT : " + std::string(allOk && g_steps.size() >= 6 ? "TOUT EST OK" : "A ANALYSER") + "\r\n";
        for (auto& s : g_steps) head += "  " + s.status + "  " + s.name + " - " + s.detail + "\r\n";
        SYSTEMTIME st; GetLocalTime(&st); char nm[128]; snprintf(nm, sizeof nm, "RX888-rapport-%04d%02d%02d-%02d%02d%02d.txt", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::string text = head + "\r\n--- JOURNAL DETAILLE ---\r\n"; for (char c : g_rep) { if (c == '\n') text += "\r\n"; else text += c; }
        std::string out = dir + nm; FILE* o = fopen(out.c_str(), "wb"); if (o) { fwrite(text.data(), 1, text.size(), o); fclose(o); }
        printf("\n==========================================================\n%s==========================================================\nRapport ecrit : %s\n", head.c_str(), out.c_str());
        if (OpenClipboard(nullptr)) { EmptyClipboard(); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1); if (g) { memcpy(GlobalLock(g), text.c_str(), text.size() + 1); GlobalUnlock(g); SetClipboardData(CF_TEXT, g); } CloseClipboard(); printf("Le rapport est AUSSI COPIE dans le presse-papiers : il suffit de le coller (Ctrl+V) dans un message.\n"); }
        std::string cmd = "/select,\"" + out + "\""; ShellExecuteA(nullptr, "open", "explorer.exe", cmd.c_str(), nullptr, SW_SHOWNORMAL);
        if (!noPause) { printf("\nAppuyez sur Entree pour fermer."); getchar(); }
    }
    return 0;
}
