// rigcore.cpp : port serie, catalogue des postes, aiguillage vers les protocoles.
#include "rigs.h"
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstring>

namespace rigs {

#include "rigcat.inc"

// ================= port serie =================
bool SerialIO::open(const SerialSettings& s, std::string& err) {
    close();
    std::wstring name = s.port; if (name.rfind(L"\\\\.\\", 0) != 0) name = L"\\\\.\\" + name;
    HANDLE h = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { DWORD e = GetLastError(); err = (e == ERROR_ACCESS_DENIED ? "Port COM occupe par un autre programme" : e == ERROR_FILE_NOT_FOUND ? "Port COM introuvable" : "Ouverture du port COM impossible (erreur " + std::to_string(e) + ")"); return false; }
    DCB d = {}; d.DCBlength = sizeof d; GetCommState(h, &d);
    d.BaudRate = s.baud; d.ByteSize = 8; d.Parity = NOPARITY; d.StopBits = s.stopBits == 2 ? TWOSTOPBITS : ONESTOPBIT;
    d.fBinary = TRUE; d.fParity = FALSE; d.fOutxCtsFlow = FALSE; d.fOutxDsrFlow = FALSE; d.fDsrSensitivity = FALSE; d.fOutX = FALSE; d.fInX = FALSE; d.fNull = FALSE;
    d.fDtrControl = DTR_CONTROL_DISABLE; d.fRtsControl = RTS_CONTROL_DISABLE; d.fAbortOnError = FALSE;
    if (!SetCommState(h, &d)) { err = "Reglage du port COM impossible (vitesse ?)"; CloseHandle(h); return false; }
    SetupComm(h, 4096, 4096);
    COMMTIMEOUTS to = {}; to.ReadTotalTimeoutConstant = 400; to.WriteTotalTimeoutConstant = 1000; SetCommTimeouts(h, &to);
    h_ = h;
    // RTS/DTR apres ouverture : certains postes (FTdx10, FT-2000) n'acceptent le CAT qu'avec RTS actif
    setRts(s.rts); setDtr(s.dtr);
    Sleep(100); PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
    return true;
}
void SerialIO::close() { if (h_) { CloseHandle((HANDLE)h_); h_ = nullptr; } }
void SerialIO::setRts(bool on) { if (h_) EscapeCommFunction((HANDLE)h_, on ? SETRTS : CLRRTS); }
void SerialIO::setDtr(bool on) { if (h_) EscapeCommFunction((HANDLE)h_, on ? SETDTR : CLRDTR); }
bool SerialIO::write(const void* data, size_t n) {
    if (!h_) return false; const char* p = (const char*)data; size_t done = 0;
    while (done < n) { DWORD w = 0; if (!WriteFile((HANDLE)h_, p + done, (DWORD)(n - done), &w, nullptr) || w == 0) return false; done += w; }
    return true;
}
int SerialIO::read(void* buf, size_t max, int timeoutMs) {
    if (!h_ || max == 0) return 0;
    COMMTIMEOUTS to = {}; to.ReadIntervalTimeout = 0; to.ReadTotalTimeoutMultiplier = 0; to.ReadTotalTimeoutConstant = timeoutMs > 0 ? (DWORD)timeoutMs : 1; to.WriteTotalTimeoutConstant = 1000; SetCommTimeouts((HANDLE)h_, &to);
    DWORD n = 0; if (!ReadFile((HANDLE)h_, buf, (DWORD)max, &n, nullptr)) return 0; return (int)n;
}
bool SerialIO::readExact(void* buf, size_t n, int timeoutMs) {
    char* p = (char*)buf; size_t got = 0; DWORD t0 = GetTickCount();
    while (got < n) { int left = timeoutMs - (int)(GetTickCount() - t0); if (left <= 0) return false; int r = read(p + got, n - got, left); if (r > 0) got += r; }
    return true;
}
std::string SerialIO::readUntil(char term, int timeoutMs) {
    std::string s; DWORD t0 = GetTickCount();
    while (true) { int left = timeoutMs - (int)(GetTickCount() - t0); if (left <= 0) return ""; char c; if (read(&c, 1, left) == 1) { s.push_back(c); if (c == term) return s; } }
}
void SerialIO::flushIn() { if (h_) PurgeComm((HANDLE)h_, PURGE_RXCLEAR); }

// ================= catalogue =================
const std::vector<RigModel>& models() { static std::vector<RigModel> v(std::begin(kModels), std::end(kModels)); return v; }
std::vector<std::string> brands() { return { "Yaesu", "Icom", "Kenwood", "Elecraft", "Xiegu" }; }

// tri « naturel » : lettres du debut (tirets ignores), puis le numero, puis le reste
static long long splitName(const std::string& s, std::string& prefix, std::string& rest) {
    size_t i = 0; prefix.clear();
    while (i < s.size() && !isdigit((unsigned char)s[i])) { if (isalpha((unsigned char)s[i])) prefix.push_back((char)toupper((unsigned char)s[i])); i++; }
    long long n = 0; size_t st = i; while (i < s.size() && isdigit((unsigned char)s[i]) && i - st < 9) n = n * 10 + (s[i++] - '0');
    rest = s.substr(i); return n;
}
static bool nameLess(const std::string& a, const std::string& b) {
    std::string pa, ra, pb, rb; long long na = splitName(a, pa, ra), nb = splitName(b, pb, rb);
    int c = pa.compare(pb); if (c) return c < 0; if (na != nb) return na < nb;
    std::string x = ra, y = rb; for (auto& ch : x) ch = (char)tolower((unsigned char)ch); for (auto& ch : y) ch = (char)tolower((unsigned char)ch); return x < y;
}
std::vector<const RigModel*> forBrand(const std::string& brand) {
    std::vector<const RigModel*> v; for (auto& m : models()) if (brand == m.brand) v.push_back(&m);
    std::sort(v.begin(), v.end(), [](const RigModel* a, const RigModel* b) { return nameLess(a->name, b->name); }); return v;
}
const RigModel* findModel(const std::string& name) { for (auto& m : models()) if (name == m.name) return &m; return nullptr; }
int hamlibModelId(const std::string& name) { for (auto& e : kHamlib) if (name == e.name) return e.id; return 0; }

// ================= aiguillage =================
std::unique_ptr<IRig> makeSerialRig(const RigModel& m, const SerialSettings& ss, int civ) {
    switch (m.proto) {
    case Protocol::Yaesu: case Protocol::Kenwood: case Protocol::Elecraft: return makeAsciiRig(m, ss);
    case Protocol::Icom: return makeIcomRig(ss, civ, m.shortFreq);
    default: return makeYaesuBinaryRig(m, ss);
    }
}

} // namespace rigs
