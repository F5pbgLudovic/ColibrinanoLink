// rig_net.cpp - liaisons reseau de pilotage de postes : TCI (WebSocket), Ham Radio Deluxe (TCP), Hamlib rigctld (TCP texte).
// Port de TciRig.cs / HrdRig.cs / HamlibRig.cs (SDRLink). Messages d'erreur en francais sans accents (ASCII/UTF-8 sur).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include "rigs.h"
#include <string>
#include <vector>
#include <atomic>
#include <mutex>
#include <thread>
#include <random>
#include <chrono>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#pragma comment(lib, "ws2_32.lib")

namespace rigs {
namespace {

// ---------------------------------------------------------------- utilitaires
struct IoError : std::runtime_error { explicit IoError(const char* m) : std::runtime_error(m) {} };

void wsaInit() {
    static std::once_flag f;
    std::call_once(f, [] { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); });
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}
std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
std::string upper(std::string s) { for (auto& c : s) c = (char)toupper((unsigned char)c); return s; }
bool startsWith(const std::string& s, const char* p) { return s.compare(0, strlen(p), p) == 0; }
bool contains(const std::string& s, const char* p) { return s.find(p) != std::string::npos; }
bool endsWith(const std::string& s, const char* p) {
    size_t n = strlen(p); return s.size() >= n && s.compare(s.size() - n, n, p) == 0;
}
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> r; size_t a = 0;
    for (;;) { size_t b = s.find(sep, a); if (b == std::string::npos) { r.push_back(s.substr(a)); break; } r.push_back(s.substr(a, b - a)); a = b + 1; }
    return r;
}
bool parseLong(const std::string& in, long long& v) {
    std::string s = trim(in); if (s.empty()) return false;
    char* e = nullptr; errno = 0; long long x = strtoll(s.c_str(), &e, 10);
    if (*e || errno) return false; v = x; return true;
}
bool parseDouble(const std::string& in, double& v) {
    std::string s = trim(in); if (s.empty()) return false;
    char* e = nullptr; double x = strtod(s.c_str(), &e);
    if (*e) return false; v = x; return true;
}
long long roundLL(double d) { return (long long)(d < 0 ? d - 0.5 : d + 0.5); }

// Socket TCP bloquant avec delais.
struct Sock {
    SOCKET s = INVALID_SOCKET;
    bool isOpen() const { return s != INVALID_SOCKET; }
    bool connectTo(const std::string& host, int port, int timeoutMs) {
        wsaInit();
        addrinfo hints = {}; hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM; hints.ai_protocol = IPPROTO_TCP;
        addrinfo* res = nullptr;
        if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) return false;
        auto t0 = std::chrono::steady_clock::now();
        for (addrinfo* a = res; a; a = a->ai_next) {
            long long used = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
            long long left = timeoutMs - used; if (left < 1) break;
            SOCKET c = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
            if (c == INVALID_SOCKET) continue;
            u_long nb = 1; ioctlsocket(c, FIONBIO, &nb);
            int r = connect(c, a->ai_addr, (int)a->ai_addrlen);
            bool ok = (r == 0);
            if (!ok && WSAGetLastError() == WSAEWOULDBLOCK) {
                fd_set w, x; FD_ZERO(&w); FD_ZERO(&x); FD_SET(c, &w); FD_SET(c, &x);
                timeval tv; tv.tv_sec = (long)(left / 1000); tv.tv_usec = (long)(left % 1000) * 1000;
                if (select(0, nullptr, &w, &x, &tv) > 0 && FD_ISSET(c, &w)) {
                    int er = 0, l = sizeof(er); getsockopt(c, SOL_SOCKET, SO_ERROR, (char*)&er, &l); ok = (er == 0);
                }
            }
            if (!ok) { closesocket(c); continue; }
            nb = 0; ioctlsocket(c, FIONBIO, &nb);
            int one = 1; setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
            s = c; freeaddrinfo(res); return true;
        }
        freeaddrinfo(res); return false;
    }
    void setTimeouts(int rcvMs, int sndMs) {
        if (rcvMs >= 0) { DWORD v = rcvMs; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&v, sizeof(v)); }
        if (sndMs >= 0) { DWORD v = sndMs; setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&v, sizeof(v)); }
    }
    bool sendAll(const void* d, size_t n) {
        const char* p = (const char*)d;
        while (n) { int r = send(s, p, (int)std::min<size_t>(n, 1 << 20), 0); if (r <= 0) return false; p += r; n -= r; }
        return true;
    }
    bool recvAll(void* d, size_t n) {
        char* p = (char*)d;
        while (n) { int r = recv(s, p, (int)std::min<size_t>(n, 1 << 20), 0); if (r <= 0) return false; p += r; n -= r; }
        return true;
    }
    int available() { u_long n = 0; if (s == INVALID_SOCKET || ioctlsocket(s, FIONREAD, &n) != 0) return 0; return (int)n; }
    void shut() { if (s != INVALID_SOCKET) shutdown(s, SD_BOTH); }
    void close() { if (s != INVALID_SOCKET) { closesocket(s); s = INVALID_SOCKET; } }
};

// ---------------------------------------------------------------- rigctld (processus)
std::mutex g_rcMutex;
HANDLE g_rcProcess = nullptr;
HANDLE g_rcPipe = nullptr;       // extremite de lecture
std::thread g_rcThread;
std::string g_rcLastError;

std::string rigctldLastError() {   // non vide seulement si rigctld s'est arrete
    std::lock_guard<std::mutex> lk(g_rcMutex);
    if (g_rcProcess && WaitForSingleObject(g_rcProcess, 0) == WAIT_OBJECT_0)
        return g_rcLastError.empty() ? "arrete" : g_rcLastError;
    return "";
}

// ---------------------------------------------------------------- TCI (WebSocket)
std::string base64(const unsigned char* d, size_t n) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = d[i] << 16; if (i + 1 < n) v |= d[i + 1] << 8; if (i + 2 < n) v |= d[i + 2];
        o += T[(v >> 18) & 63]; o += T[(v >> 12) & 63];
        o += i + 1 < n ? T[(v >> 6) & 63] : '='; o += i + 2 < n ? T[v & 63] : '=';
    }
    return o;
}

class TciRig : public IRig {
public:
    TciRig(const std::string& h, int p) : host_(h), port_(p) {}
    ~TciRig() override { close(); }

    bool open(std::string& err) override {
        close();
        std::string where = "ws://" + host_ + ":" + std::to_string(port_) + "/";
        if (!sock_.connectTo(host_, port_, 5000)) { err = "Pas de serveur TCI sur " + where; return false; }
        sock_.setTimeouts(5000, 2000);
        // poignee de main HTTP Upgrade
        std::random_device rd; std::mt19937 g(rd());
        unsigned char k[16]; for (auto& b : k) b = (unsigned char)(g() & 0xFF);
        std::string req = "GET / HTTP/1.1\r\nHost: " + host_ + ":" + std::to_string(port_) +
            "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + base64(k, 16) +
            "\r\nSec-WebSocket-Version: 13\r\n\r\n";
        std::string resp;
        bool ok = sock_.sendAll(req.data(), req.size());
        while (ok && !endsWith(resp, "\r\n\r\n") && resp.size() < 16384) {
            char c; int r = recv(sock_.s, &c, 1, 0);
            if (r <= 0) ok = false; else resp += c;
        }
        if (!ok || !contains(resp, " 101")) {
            sock_.close(); err = "Pas de serveur TCI sur " + where + " (poignee de main refusee)"; return false;
        }
        sock_.setTimeouts(0, 2000);   // reception sans delai (fil dedie)
        connected_ = true; running_ = true;
        { std::lock_guard<std::mutex> lk(m_); freq_ = 0; mode_.clear(); tx_ = -1; }
        rx_ = std::thread([this] { receiveLoop(); });
        sendText("vfo:0,0;");
        sendText("modulation:0;");
        sendText("trx:0;");
        sendText("volume;");
        return true;
    }

    void close() override {
        if (sock_.isOpen()) {
            if (connected_) { const unsigned char cl[2] = { 0x03, 0xE8 }; sendFrame(8, cl, 2); }
            running_ = false; connected_ = false;
            sock_.shut();
            if (rx_.joinable()) rx_.join();
            sock_.close();
        } else {
            running_ = false; connected_ = false;
            if (rx_.joinable()) rx_.join();
        }
    }

    bool read(long long& f, std::string& mode) override {
        f = 0; mode.clear();
        if (!connected_) return false;   // "Connexion TCI perdue"
        std::lock_guard<std::mutex> lk(m_);
        f = freq_; mode = mode_;
        return f > 0;
    }
    int readTx() override { std::lock_guard<std::mutex> lk(m_); return tx_; }
    void setPtt(bool tx) override { sendText(std::string("trx:0,") + (tx ? "true" : "false") + ";"); }
    void setFreq(long long hz) override { sendText("vfo:0,0," + std::to_string(hz) + ";"); }
    void setMode(const std::string& m) override { const char* t = toTci(m); if (t) sendText(std::string("modulation:0,") + t + ";"); }

private:
    std::string host_; int port_;
    Sock sock_;
    std::thread rx_;
    std::atomic<bool> running_{ false }, connected_{ false };
    std::mutex m_, sendM_;
    long long freq_ = 0; std::string mode_; int tx_ = -1;

    void sendFrame(int op, const unsigned char* p, size_t n) {
        std::lock_guard<std::mutex> lk(sendM_);
        if (!sock_.isOpen()) return;
        std::vector<unsigned char> f;
        f.push_back((unsigned char)(0x80 | op));
        if (n < 126) f.push_back((unsigned char)(0x80 | n));
        else if (n < 65536) { f.push_back(0x80 | 126); f.push_back((unsigned char)(n >> 8)); f.push_back((unsigned char)n); }
        else { f.push_back(0x80 | 127); for (int i = 7; i >= 0; i--) f.push_back((unsigned char)((uint64_t)n >> (8 * i))); }
        static std::mt19937 g{ std::random_device{}() };
        unsigned char mk[4]; for (auto& b : mk) b = (unsigned char)(g() & 0xFF);
        f.insert(f.end(), mk, mk + 4);
        for (size_t i = 0; i < n; i++) f.push_back(p[i] ^ mk[i & 3]);
        if (!sock_.sendAll(f.data(), f.size())) connected_ = false;
    }
    void sendText(const std::string& t) { if (connected_) sendFrame(1, (const unsigned char*)t.data(), t.size()); }

    void receiveLoop() {
        std::string msg; bool binary = false;
        while (running_) {
            unsigned char h[2];
            if (!sock_.recvAll(h, 2)) break;
            bool fin = (h[0] & 0x80) != 0; int op = h[0] & 0x0F;
            bool masked = (h[1] & 0x80) != 0; uint64_t len = h[1] & 0x7F;
            if (len == 126) { unsigned char e[2]; if (!sock_.recvAll(e, 2)) break; len = (e[0] << 8) | e[1]; }
            else if (len == 127) { unsigned char e[8]; if (!sock_.recvAll(e, 8)) break; len = 0; for (int i = 0; i < 8; i++) len = (len << 8) | e[i]; }
            unsigned char mk[4] = { 0, 0, 0, 0 };
            if (masked && !sock_.recvAll(mk, 4)) break;
            if (len > (16u << 20)) break;
            std::vector<unsigned char> pl((size_t)len);
            if (len && !sock_.recvAll(pl.data(), pl.size())) break;
            if (masked) for (size_t i = 0; i < pl.size(); i++) pl[i] ^= mk[i & 3];
            if (op == 8) break;
            if (op == 9) { sendFrame(10, pl.data(), pl.size()); continue; }
            if (op == 10) continue;
            if (op == 1) { binary = false; msg.assign((const char*)pl.data(), pl.size()); }
            else if (op == 2) { binary = true; continue; }
            else if (op == 0) { if (binary) continue; msg.append((const char*)pl.data(), pl.size()); }
            else continue;
            if (!fin) continue;
            for (const std::string& c : split(msg, ';')) handle(trim(c));
            msg.clear();
        }
        connected_ = false;
    }

    void handle(const std::string& cmd) {
        size_t colon = cmd.find(':');
        if (colon == std::string::npos) return;
        std::string name = lower(cmd.substr(0, colon));
        std::vector<std::string> a = split(cmd.substr(colon + 1), ',');
        std::lock_guard<std::mutex> lk(m_);
        if (name == "vfo" && a.size() >= 3 && a[0] == "0" && a[1] == "0") {
            long long f; if (parseLong(a[2], f)) freq_ = f;
        } else if (name == "modulation" && a.size() >= 2 && a[0] == "0") {
            mode_ = fromTci(a[1]);
        } else if (name == "trx" && a.size() >= 2 && a[0] == "0") {
            std::string v = lower(trim(a[1]));
            tx_ = v == "true" ? 1 : v == "false" ? 0 : tx_;
        }
    }

    static std::string fromTci(const std::string& m) {
        std::string s = lower(trim(m));
        if (s == "lsb") return "LSB"; if (s == "usb") return "USB"; if (s == "cw") return "CW";
        if (s == "am" || s == "sam" || s == "dsb") return "AM";
        if (s == "nfm" || s == "wfm") return "FM";
        if (s == "digl") return "DATAL"; if (s == "digu") return "DATAU";
        return "";
    }
    static const char* toTci(const std::string& m) {
        if (m == "LSB") return "lsb"; if (m == "USB") return "usb";
        if (m == "CW" || m == "CWR") return "cw"; if (m == "AM") return "am"; if (m == "FM") return "nfm";
        if (m == "DATAL" || m == "RTTY") return "digl"; if (m == "DATAU" || m == "RTTYR") return "digu";
        return nullptr;
    }
};

// ---------------------------------------------------------------- Ham Radio Deluxe
class HrdRig : public IRig {
public:
    HrdRig(const std::string& h, int p, int tx) : host_(h), port_(p), txDetect_(tx) {}
    ~HrdRig() override { close(); }

    bool open(std::string& err) override {
        close();
        if (!sock_.connectTo(host_, port_, 5000)) {
            err = "Pas de serveur HRD sur " + host_ + ":" + std::to_string(port_) + " (activez le serveur IP dans HRD Rig Control).";
            return false;
        }
        sock_.setTimeouts(3000, 3000);
        nextCheck_ = std::chrono::steady_clock::time_point();
        try { probe(); }
        catch (const std::exception& e) { err = e.what(); sock_.close(); return false; }
        return true;
    }
    void close() override { sock_.close(); }

    bool read(long long& f, std::string& mode) override {
        f = 0; mode.clear();
        try {
            auto now = std::chrono::steady_clock::now();
            if (now >= nextCheck_) {
                nextCheck_ = now + std::chrono::seconds(5);
                std::string radio = trim(command("get radio"));
                if (radio != "" && radio != radioName_) probe();
            }
            long long v;
            if (!parseLong(command("get frequency"), v) || v <= 0) return false;
            f = v;
            std::string m = command("get dropdown-text {" + modeDropdown_ + "}");
            size_t colon = m.find(':');
            mode = fromHrd(colon != std::string::npos ? m.substr(colon + 1) : m);
            return true;
        } catch (const std::exception&) { sock_.close(); return false; }
    }

    int readTx() override {
        try {
            int result = -1;
            if (hasVox_) {
                if (trim(command("get button-select VOX")) != voxBaseline_) return 1;
                result = 0;
            }
            for (const std::string& b : txButtons_) {
                std::string r = trim(command("get button-select " + b));
                if (r == "1") return 1;
                if (r == "0") result = 0;
            }
            return result;
        } catch (const std::exception&) { sock_.close(); return -1; }
    }

    void setPtt(bool tx) override {
        const char* b = has("MOX") ? "MOX" : has("TX") ? "TX" : nullptr;
        if (!b) return;
        try { command(std::string("set button-select ") + b + " " + (tx ? "1" : "0")); } catch (const std::exception&) { sock_.close(); }
    }
    void setFreq(long long hz) override {
        try { command("set frequency-hz " + std::to_string(hz)); } catch (const std::exception&) { sock_.close(); }
    }
    void setMode(const std::string& mode) override {
        try {
            for (const std::string& cand : candidates(mode))
                for (size_t i = 0; i < modeList_.size(); i++)
                    if (upper(trim(modeList_[i])) == upper(cand)) {
                        command("set dropdown " + replSpace(modeDropdown_) + " " + replSpace(trim(modeList_[i])) + " " + std::to_string(i));
                        return;
                    }
        } catch (const std::exception&) { sock_.close(); }
    }

private:
    std::string host_; int port_, txDetect_;
    Sock sock_;
    std::string prefix_, modeDropdown_ = "Mode", radioName_, voxBaseline_;
    std::vector<std::string> modeList_, allButtons_, txButtons_;
    bool hasVox_ = false;
    std::chrono::steady_clock::time_point nextCheck_;

    bool has(const char* b) const { return std::find(allButtons_.begin(), allButtons_.end(), b) != allButtons_.end(); }
    static std::string replSpace(std::string s) { for (auto& c : s) if (c == ' ') c = '~'; return s; }

    static std::vector<std::string> distinct(const std::string& list) {
        std::vector<std::string> r;
        for (const std::string& x : split(list, ',')) {
            std::string t = trim(x);
            if (!t.empty() && std::find(r.begin(), r.end(), t) == r.end()) r.push_back(t);
        }
        return r;
    }

    void probe() {
        prefix_.clear(); voxBaseline_.clear(); hasVox_ = false;
        std::string ctx = command("get context");
        if (!ctx.empty() && trim(ctx) != "0") prefix_ = "[" + trim(ctx) + "] ";
        std::string exact, mainM, first;
        for (const std::string& name : distinct(command("get dropdowns"))) {
            std::string u = upper(name);
            if (u == "MODE") exact = name;
            else if (u == "MAIN MODE") mainM = name;
            else if (first.empty() && contains(u, "MODE")) first = name;
        }
        modeDropdown_ = !exact.empty() ? exact : !mainM.empty() ? mainM : !first.empty() ? first : "Mode";
        std::string list = command("get dropdown-list {" + modeDropdown_ + "}");
        if (!list.empty()) modeList_ = split(list, ',');
        allButtons_ = distinct(command("get buttons"));
        txButtons_.clear();
        for (const char* w : { "MOX", "TX", "PTT" }) if (has(w)) txButtons_.push_back(w);
        if (txDetect_ == 1 && has("VOX")) { voxBaseline_ = trim(command("get button-select VOX")); hasVox_ = true; }
        radioName_ = trim(command("get radio"));
    }

    // Trame : taille(4) 0x1234ABCD 0xABCD1234 0(4) + texte UTF-16 terminé par \0.
    std::string command(const std::string& text) {
        if (!sock_.isOpen()) throw IoError("Connexion HRD fermee");
        std::string u8 = prefix_ + text;
        std::wstring w;
        if (!u8.empty()) {
            int n = MultiByteToWideChar(CP_UTF8, 0, u8.data(), (int)u8.size(), nullptr, 0);
            w.resize(n); MultiByteToWideChar(CP_UTF8, 0, u8.data(), (int)u8.size(), &w[0], n);
        }
        w.push_back(L'\0');
        size_t pn = w.size() * 2, total = 16 + pn;
        std::vector<unsigned char> msg(total, 0);
        uint32_t hdr[3] = { (uint32_t)total, 0x1234ABCDu, 0xABCD1234u };
        memcpy(msg.data(), hdr, 12);
        memcpy(msg.data() + 16, w.data(), pn);
        if (!sock_.sendAll(msg.data(), msg.size())) throw IoError("Connexion HRD fermee");
        uint32_t h[4];
        if (!sock_.recvAll(h, 16)) throw IoError("Connexion HRD fermee ou sans reponse");
        if (h[1] != 0x1234ABCDu || h[0] < 16 || h[0] > (1u << 20)) throw IoError("Reponse HRD invalide");
        size_t bn = h[0] - 16;
        std::vector<unsigned char> body(bn);
        if (bn && !sock_.recvAll(body.data(), bn)) throw IoError("Connexion HRD fermee ou sans reponse");
        std::wstring rw((const wchar_t*)body.data(), bn / 2);
        while (!rw.empty() && rw.back() == L'\0') rw.pop_back();
        if (rw.empty()) return "";
        int n = WideCharToMultiByte(CP_UTF8, 0, rw.data(), (int)rw.size(), nullptr, 0, nullptr, nullptr);
        std::string o(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, rw.data(), (int)rw.size(), &o[0], n, nullptr, nullptr);
        return o;
    }

    static std::string fromHrd(const std::string& s) {
        std::string m = upper(trim(s));
        if (m == "PKT") return "DATAL";
        if (startsWith(m, "PKT") && contains(m, "FM")) return "FM";
        if (contains(m, "PKT") || contains(m, "DATA") || endsWith(m, "-D") || startsWith(m, "DIG"))
            return contains(m, "L") && !contains(m, "USB") ? "DATAL" : "DATAU";
        if (startsWith(m, "RTTY") || startsWith(m, "FSK"))
            return endsWith(m, "-R") || endsWith(m, "-U") || endsWith(m, "USB") ? "RTTYR" : "RTTY";
        if (startsWith(m, "CW"))
            return (m == "CW-R" || m == "CWR" || m == "CW-L" || m == "CW-LSB") ? "CWR" : "CW";
        if (startsWith(m, "LSB")) return "LSB";
        if (startsWith(m, "USB")) return "USB";
        if (contains(m, "FM")) return "FM";
        if (contains(m, "AM")) return "AM";
        return "";
    }

    static std::vector<std::string> candidates(const std::string& m) {
        if (m == "LSB") return { "LSB" };
        if (m == "USB") return { "USB" };
        if (m == "CW") return { "CW", "CW-U", "CW-USB" };
        if (m == "CWR") return { "CW-R", "CWR", "CW-L", "CW-LSB" };
        if (m == "AM") return { "AM" };
        if (m == "FM") return { "FM", "FM-N" };
        if (m == "RTTY") return { "RTTY", "RTTY-L", "RTTY-LSB", "FSK" };
        if (m == "RTTYR") return { "RTTY-R", "RTTY-U", "RTTY-USB", "FSK-R" };
        if (m == "DATAL") return { "PKT-L", "DATA-L", "LSB-D", "DATA-LSB", "PKT-LSB", "PKT" };
        if (m == "DATAU") return { "PKT-U", "DATA-U", "USB-D", "DATA-USB", "PKT-USB" };
        return {};
    }
};

// ---------------------------------------------------------------- Hamlib rigctld
class HamlibRig : public IRig {
public:
    HamlibRig(const std::string& h, int p) : host_(h), port_(p) {}
    ~HamlibRig() override { close(); }

    bool open(std::string& err) override {
        close();
        if (!sock_.connectTo(host_, port_, 5000)) {
            std::string why = rigctldLastError();
            err = "Pas de rigctld sur " + host_ + ":" + std::to_string(port_) + " (lancez rigctld, ou cochez \"Lancer rigctld\")." +
                  (why.empty() ? "" : " rigctld : " + why);
            return false;
        }
        sock_.setTimeouts(2500, 2500);
        buf_.clear(); passbandNoChange_ = true;
        try { std::vector<std::string> v; command("_", 1, v); }   // nom du poste (get_info)
        catch (const std::exception& e) { err = e.what(); sock_.close(); return false; }
        return true;
    }
    void close() override { sock_.close(); buf_.clear(); }

    bool read(long long& f, std::string& mode) override {
        f = 0; mode.clear();
        try {
            std::vector<std::string> r; double d;
            if (!command("f", 1, r) || !parseDouble(r[0], d) || d <= 0) return false;
            f = roundLL(d);
            if (command("m", 2, r)) mode = fromHamlib(r[0]);
            return true;
        } catch (const std::exception&) { sock_.close(); f = 0; return false; }
    }
    int readTx() override {
        try {
            std::vector<std::string> t;
            if (!command("t", 1, t)) return -1;
            return t[0] == "0" ? 0 : (t[0] == "1" || t[0] == "2" || t[0] == "3") ? 1 : -1;
        } catch (const std::exception&) { sock_.close(); return -1; }
    }
    void setPtt(bool tx) override { simple(std::string("T ") + (tx ? "1" : "0")); }
    void setFreq(long long hz) override { simple("F " + std::to_string(hz)); }
    void setMode(const std::string& mode) override {
        std::string m = toHamlib(mode);
        if (m.empty()) return;
        try {
            std::vector<std::string> r;
            // Largeur -1 = inchangee ; anciens rigctld : 0 = largeur normale.
            if (passbandNoChange_ && !command("M " + m + " -1", 0, r)) { passbandNoChange_ = false; command("M " + m + " 0", 0, r); }
            else if (!passbandNoChange_) command("M " + m + " 0", 0, r);
        } catch (const std::exception&) { sock_.close(); }
    }

private:
    std::string host_; int port_;
    Sock sock_;
    std::string buf_;
    bool passbandNoChange_ = true;

    void simple(const std::string& c) {
        try { std::vector<std::string> r; command(c, 0, r); } catch (const std::exception&) { sock_.close(); }
    }

    std::string readLine() {
        for (;;) {
            size_t p = buf_.find('\n');
            if (p != std::string::npos) {
                std::string l = buf_.substr(0, p); buf_.erase(0, p + 1);
                if (!l.empty() && l.back() == '\r') l.pop_back();
                return l;
            }
            char tmp[1024]; int r = recv(sock_.s, tmp, sizeof(tmp), 0);
            if (r <= 0) throw IoError("Connexion rigctld fermee ou sans reponse");
            buf_.append(tmp, r);
        }
    }

    // false si rigctld repond par une erreur (RPRT -n) ; lines = nombre de lignes de reponse attendues.
    bool command(const std::string& cmd, int lines, std::vector<std::string>& out) {
        if (!sock_.isOpen()) throw IoError("Connexion rigctld fermee");
        buf_.clear();                                   // reponse en retard d'une commande precedente
        while (sock_.available() > 0) { char t[512]; if (recv(sock_.s, t, sizeof(t), 0) <= 0) break; }
        std::string c = cmd + "\n";
        if (!sock_.sendAll(c.data(), c.size())) throw IoError("Connexion rigctld fermee");
        std::string first = readLine();
        out.clear();
        if (startsWith(first, "RPRT")) return trim(first) == "RPRT 0" && lines == 0;
        if (lines == 0) return true;
        out.push_back(trim(first));
        for (int i = 1; i < lines; i++) out.push_back(trim(readLine()));
        return true;
    }

    static std::string fromHamlib(const std::string& in) {
        std::string m = upper(in);
        if (m == "USB") return "USB"; if (m == "LSB") return "LSB"; if (m == "CW") return "CW"; if (m == "CWR") return "CWR";
        if (m == "RTTY") return "RTTY"; if (m == "RTTYR") return "RTTYR";
        if (m == "AM" || m == "AMS" || m == "SAM" || m == "AMN" || m == "PKTAM" || m == "DSB") return "AM";
        if (m == "FM" || m == "FMN" || m == "WFM" || m == "PKTFM" || m == "PKTFMN") return "FM";
        if (m == "PKTUSB") return "DATAU"; if (m == "PKTLSB") return "DATAL";
        return "";
    }
    static std::string toHamlib(const std::string& m) {
        if (m == "USB") return "USB"; if (m == "LSB") return "LSB"; if (m == "CW") return "CW"; if (m == "CWR") return "CWR";
        if (m == "RTTY") return "RTTY"; if (m == "RTTYR") return "RTTYR"; if (m == "AM") return "AM"; if (m == "FM") return "FM";
        if (m == "DATAU") return "PKTUSB"; if (m == "DATAL") return "PKTLSB";
        return "";
    }
};

bool fileExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
std::wstring joinPath(const std::wstring& a, const std::wstring& b) {
    if (a.empty()) return b;
    return (a.back() == L'\\' || a.back() == L'/') ? a + b : a + L"\\" + b;
}
std::wstring envVar(const wchar_t* n) {
    wchar_t buf[4096]; DWORD r = GetEnvironmentVariableW(n, buf, 4096);
    return (r > 0 && r < 4096) ? std::wstring(buf, r) : std::wstring();
}
std::vector<std::wstring> subDirs(const std::wstring& root, const std::wstring& pattern) {
    std::vector<std::wstring> r; WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(joinPath(root, pattern).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return r;
    do { if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && wcscmp(fd.cFileName, L".") && wcscmp(fd.cFileName, L".."))
            r.push_back(joinPath(root, fd.cFileName)); } while (FindNextFileW(h, &fd));
    FindClose(h); return r;
}
std::wstring wtrim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1);
}

} // namespace

std::unique_ptr<IRig> makeTciRig(const std::string& host, int port) { return std::unique_ptr<IRig>(new TciRig(host, port)); }
std::unique_ptr<IRig> makeHrdRig(const std::string& host, int port, int txDetect) { return std::unique_ptr<IRig>(new HrdRig(host, port, txDetect)); }
std::unique_ptr<IRig> makeHamlibRig(const std::string& host, int port) { return std::unique_ptr<IRig>(new HamlibRig(host, port)); }

// Emplacements habituels : installation de Hamlib, puis le PATH, puis WSJT-X / JTDX (rigctld-wsjtx).
std::wstring rigctldFind(const std::wstring& configured) {
    if (!configured.empty() && fileExists(configured)) return configured;
    std::vector<std::wstring> roots;
    for (const wchar_t* v : { L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432" }) {
        std::wstring r = envVar(v);
        if (!r.empty() && std::find(roots.begin(), roots.end(), r) == roots.end()) roots.push_back(r);
    }
    for (const auto& root : roots)
        for (const auto& dir : subDirs(root, L"hamlib*")) {
            std::wstring exe = joinPath(joinPath(dir, L"bin"), L"rigctld.exe");
            if (fileExists(exe)) return exe;
        }
    std::wstring path = envVar(L"PATH"); size_t a = 0;
    while (a <= path.size()) {
        size_t b = path.find(L';', a); if (b == std::wstring::npos) b = path.size();
        std::wstring p = wtrim(path.substr(a, b - a));
        if (!p.empty()) { std::wstring exe = joinPath(p, L"rigctld.exe"); if (fileExists(exe)) return exe; }
        a = b + 1;
    }
    std::vector<std::wstring> wsjt;
    for (const auto& root : roots)
        for (const wchar_t* app : { L"wsjtx", L"JTDX", L"jtdx" })
            wsjt.push_back(joinPath(joinPath(joinPath(root, app), L"bin"), L"rigctld-wsjtx.exe"));
    for (const auto& dir : subDirs(L"C:\\WSJT", L"*")) wsjt.push_back(joinPath(joinPath(dir, L"bin"), L"rigctld-wsjtx.exe"));
    for (const auto& e : wsjt) if (fileExists(e)) return e;
    return L"";
}

bool rigctldStart(const std::wstring& exe, const std::wstring& args, std::string& err) {
    rigctldStop();
    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) { err = "Impossible de lancer rigctld (tube)"; return false; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si = {}; si.cb = sizeof(si); si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = wr;
    std::wstring cmd = L"\"" + exe + L"\"" + (args.empty() ? L"" : L" " + args);
    std::wstring dir = exe; size_t sl = dir.find_last_of(L"\\/");
    dir = sl == std::wstring::npos ? L"" : dir.substr(0, sl);
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                             dir.empty() ? nullptr : dir.c_str(), &si, &pi);
    DWORD le = GetLastError();
    CloseHandle(wr); if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { CloseHandle(rd); err = "Impossible de lancer rigctld (erreur " + std::to_string(le) + ")"; return false; }
    CloseHandle(pi.hThread);
    std::lock_guard<std::mutex> lk(g_rcMutex);
    g_rcProcess = pi.hProcess; g_rcPipe = rd; g_rcLastError.clear();
    g_rcThread = std::thread([rd] {
        std::string acc; char buf[1024]; DWORD n;
        while (ReadFile(rd, buf, sizeof(buf), &n, nullptr) && n) {
            acc.append(buf, n);
            size_t p;
            while ((p = acc.find('\n')) != std::string::npos) {
                std::string l = trim(acc.substr(0, p)); acc.erase(0, p + 1);
                if (!l.empty()) { std::lock_guard<std::mutex> l2(g_rcMutex); g_rcLastError = l; }
            }
            if (acc.size() > 8192) acc.clear();
        }
        std::string l = trim(acc);
        if (!l.empty()) { std::lock_guard<std::mutex> l2(g_rcMutex); g_rcLastError = l; }
    });
    return true;
}

void rigctldStop() {
    HANDLE p, rd; std::thread t;
    { std::lock_guard<std::mutex> lk(g_rcMutex); p = g_rcProcess; rd = g_rcPipe; g_rcProcess = nullptr; g_rcPipe = nullptr; t = std::move(g_rcThread); }
    if (!p) { if (t.joinable()) t.join(); return; }
    if (WaitForSingleObject(p, 0) != WAIT_OBJECT_0) { TerminateProcess(p, 0); WaitForSingleObject(p, 2000); }
    if (t.joinable()) t.join();
    CloseHandle(rd); CloseHandle(p);
}

} // namespace rigs
