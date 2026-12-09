// ColibrinanoLink - source KiwiSDR (voir kiwi.h). Client WebSocket minimal (RFC 6455) sur Winsock, sans bibliotheque externe.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include "kiwi.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include <algorithm>
#pragma comment(lib, "ws2_32.lib")

const KiwiModel KIWI_MODELS[] = {
    { L"Détection automatique (modèle lu sur la page d'état du KiwiSDR)", 30e6, false },
    { L"KiwiSDR 1 (BeagleBone Green ou AI : 0 à 30 MHz, 4 ou 8 canaux, IQ 12 kHz)", 30e6, false },
    { L"KiwiSDR 2 (BeagleBone Green ou AI-64 : 0 à 30 MHz, 4 ou 8 canaux, IQ 12 kHz)", 30e6, true },
    { L"KiwiSDR 1 en mode 3 canaux larges (rx3 : IQ 20,25 kHz)", 30e6, false },
    { L"KiwiSDR 2 en mode 3 canaux larges (rx3 : IQ 20,25 kHz)", 30e6, true },
};
const int KIWI_MODEL_COUNT = (int)(sizeof(KIWI_MODELS) / sizeof(KIWI_MODELS[0]));

static const double OUT_RATE = 96000.0;   // cadence IQ rendue au logiciel (code de cadence 1 de la ColibriNANO)

bool KiwiDevice::parseAddr(const std::string& in0, std::string& h, int& p) {
    std::string in = in0; while (!in.empty() && (in.back() == ' ' || in.back() == '/')) in.pop_back(); while (!in.empty() && in[0] == ' ') in.erase(0, 1);
    size_t k = in.find("://"); bool scheme = k != std::string::npos; if (scheme) in = in.substr(k + 3);
    k = in.find('/'); if (k != std::string::npos) in = in.substr(0, k);
    k = in.find('?'); if (k != std::string::npos) in = in.substr(0, k);
    k = in.rfind(':'); if (k != std::string::npos && in.find(':') == k) { int v = atoi(in.substr(k + 1).c_str()); if (v > 0 && v < 65536) p = v; in = in.substr(0, k); }
    (void)scheme;   // adresse web sans port (« http://nom.proxy.kiwisdr.com ») : le KiwiSDR et son proxy repondent sur 8073
    h = in; return !h.empty();
}

bool KiwiDevice::hasRfAttn() const {
    if (model > 0 && model < KIWI_MODEL_COUNT) return KIWI_MODELS[model].rfAttn;
    if (hwAttn) return true;
    return hw.find("KiwiSDR 2") != std::string::npos || hw.find("Kiwi-2") != std::string::npos || hw.find("KiwiSDR2") != std::string::npos;
}

bool KiwiDevice::connectTcp(SOCKET& s, std::string& err, int timeoutMs) {
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
    addrinfo hints = {}, *res = nullptr; hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
    char ps[16]; snprintf(ps, sizeof ps, "%d", port);
    if (getaddrinfo(host.c_str(), ps, &hints, &res) != 0 || !res) { err = "adresse introuvable : " + host; return false; }
    s = INVALID_SOCKET;
    for (addrinfo* a = res; a && s == INVALID_SOCKET; a = a->ai_next) {
        SOCKET t = socket(a->ai_family, a->ai_socktype, a->ai_protocol); if (t == INVALID_SOCKET) continue;
        u_long nb = 1; ioctlsocket(t, FIONBIO, &nb); connect(t, a->ai_addr, (int)a->ai_addrlen);
        fd_set w; FD_ZERO(&w); FD_SET(t, &w); fd_set e; FD_ZERO(&e); FD_SET(t, &e); timeval tv = { timeoutMs / 1000, (timeoutMs % 1000) * 1000 };
        if (select(0, nullptr, &w, &e, &tv) == 1 && FD_ISSET(t, &w)) { nb = 0; ioctlsocket(t, FIONBIO, &nb); s = t; }
        else closesocket(t);
    }
    freeaddrinfo(res);
    if (s == INVALID_SOCKET) { err = "pas de réponse de " + host + ":" + std::to_string(port); return false; }
    int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
    DWORD to = 1000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
    return true;
}

static std::string urlDecode(const std::string& v) {
    std::string o; for (size_t i = 0; i < v.size(); i++) { if (v[i] == '%' && i + 2 < v.size()) { o += (char)strtol(v.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; } else o += v[i] == '+' ? ' ' : v[i]; } return o;
}

bool KiwiDevice::open(std::string& err) {
    removed = false; info.clear(); hw.clear(); name.clear(); users = usersMax = -1; bandMax_ = (model > 0 && model < KIWI_MODEL_COUNT) ? KIWI_MODELS[model].maxHz : 30e6;
    if (host.empty()) { err = "adresse du KiwiSDR non renseignée (SDR-Device > Source de réception)"; return false; }
    SOCKET s; if (!connectTcp(s, err, 5000)) return false;
    std::string rq = "GET /status HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) + "\r\nUser-Agent: ColibrinanoLink\r\nConnection: close\r\n\r\n";
    send(s, rq.data(), (int)rq.size(), 0);
    std::string r; char b[4096]; DWORD t0 = GetTickCount();
    for (;;) { int n = recv(s, b, sizeof b, 0); if (n > 0) r.append(b, n); else if (n == 0 || WSAGetLastError() != WSAETIMEDOUT || GetTickCount() - t0 > 5000) break; if (r.size() > 65536) break; }
    closesocket(s);
    size_t hb = r.find("\r\n\r\n"); std::string body = hb == std::string::npos ? "" : r.substr(hb + 4);
    bool offline = false;
    size_t p = 0; while (p < body.size()) { size_t e = body.find('\n', p); if (e == std::string::npos) e = body.size(); std::string l = body.substr(p, e - p); p = e + 1; if (!l.empty() && l.back() == '\r') l.pop_back();
        size_t q = l.find('='); if (q == std::string::npos) continue; std::string k = l.substr(0, q), v = l.substr(q + 1);
        if (k == "name") name = urlDecode(v); else if (k == "sdr_hw") hw = urlDecode(v); else if (k == "users") users = atoi(v.c_str()); else if (k == "users_max") usersMax = atoi(v.c_str());
        else if (k == "offline") offline = v == "yes"; else if (k == "status") offline = offline || v == "offline";
        else if (k == "bands") { size_t d = v.rfind('-'); double mx = d == std::string::npos ? 0 : atof(v.substr(d + 1).c_str()); if (mx > 1e6 && mx < 2e9) bandMax_ = mx; } }
    { size_t c = 0; while (c < hw.size() && (unsigned char)hw[c] < 0x80) c++; hw = hw.substr(0, c); while (!hw.empty() && hw.back() == ' ') hw.pop_back(); }   // sdr_hw : « KiwiSDR 2 v1.xxx » suivi de symboles (GPS...) non repris
    info = "KiwiSDR " + host + ":" + std::to_string(port) + (name.empty() ? "" : " | " + name) + (hw.empty() ? "" : " | " + hw) + (usersMax > 0 ? " | utilisateurs " + std::to_string(std::max(0, users)) + "/" + std::to_string(usersMax) : "");
    if (offline) { err = "KiwiSDR hors service (page d'état : offline)"; return false; }
    if (usersMax > 0 && users >= usersMax) { err = "KiwiSDR complet (" + std::to_string(users) + "/" + std::to_string(usersMax) + ") : réessayer plus tard ou choisir un autre KiwiSDR"; return false; }
    return true;
}

bool KiwiDevice::wsOpen(const std::string& path, std::string& err) {
    if (!connectTcp(s_, err, 5000)) return false;
    unsigned char key[16]; for (auto& c : key) c = (unsigned char)(rand() ^ GetTickCount());
    static const char* B = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string k64;
    for (int i = 0; i < 16; i += 3) { unsigned v = key[i] << 16 | (i + 1 < 16 ? key[i + 1] << 8 : 0) | (i + 2 < 16 ? key[i + 2] : 0); k64 += B[(v >> 18) & 63]; k64 += B[(v >> 12) & 63]; k64 += i + 1 < 16 ? B[(v >> 6) & 63] : '='; k64 += i + 2 < 16 ? B[v & 63] : '='; }
    std::string rq = "GET " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + k64 + "\r\nSec-WebSocket-Version: 13\r\nUser-Agent: ColibrinanoLink\r\n\r\n";
    send(s_, rq.data(), (int)rq.size(), 0);
    std::string r; char c; DWORD t0 = GetTickCount();
    while (r.size() < 8192 && GetTickCount() - t0 < 5000) { int n = recv(s_, &c, 1, 0); if (n == 1) { r += c; if (r.size() >= 4 && r.compare(r.size() - 4, 4, "\r\n\r\n") == 0) break; } else if (n == 0 || WSAGetLastError() != WSAETIMEDOUT) break; }
    if (r.find(" 101") == std::string::npos) { closesocket(s_); s_ = INVALID_SOCKET; err = "le KiwiSDR refuse la liaison (" + r.substr(0, r.find('\r')) + ")"; return false; }
    return true;
}

void KiwiDevice::sendText(const std::string& t) {
    if (t.compare(0, 13, "SET keepalive") && t.compare(0, 8, "SET auth")) logLine("ENVOI " + t);
    std::lock_guard<std::mutex> lk(sendMx_); if (s_ == INVALID_SOCKET) return;
    std::vector<unsigned char> f; f.push_back(0x81); size_t n = t.size();
    if (n < 126) f.push_back((unsigned char)(0x80 | n)); else { f.push_back(0x80 | 126); f.push_back((unsigned char)(n >> 8)); f.push_back((unsigned char)n); }
    unsigned char m[4]; DWORD r = GetTickCount() * 2654435761u; memcpy(m, &r, 4); f.insert(f.end(), m, m + 4);
    for (size_t i = 0; i < n; i++) f.push_back((unsigned char)t[i] ^ m[i & 3]);
    send(s_, (const char*)f.data(), (int)f.size(), 0);
}

void KiwiDevice::sendSetup() {
    char b[256];
    sendText("SET squelch=0 max=0"); sendText("SET genattn=0"); sendText("SET gen=0 mix=-1");
    sendText("SET ident_user=" + ident);
    snprintf(b, sizeof b, "SET mod=iq low_cut=%d high_cut=%d freq=%.3f", -cutHz(), cutHz(), freqKHz_.load()); sendText(b);
    setAttenuation(gainDb_);
    sendText("SET compression=0");
    setupDone_ = true;
}

void KiwiDevice::setAttenuation(double dB) {
    gainDb_ = dB; mg_ = (int)floor(std::max(0.0, std::min(120.0, 30 + std::max(-31.5, std::min(6.0, dB)))) + 0.5); if (!run_ || s_ == INVALID_SOCKET) return;
    char b[160];   // gain manuel fixe (le niveau et le S-metre restent proportionnels a l'antenne) : curseur +6 a -31,5 dB -> gain 36 a 0 dB (pleine echelle vers -24 dBm a 30 dB)
    mg_ = (int)floor(std::max(0.0, std::min(120.0, 30 + std::max(-31.5, std::min(6.0, dB)))) + 0.5);
    snprintf(b, sizeof b, "SET agc=0 hang=0 thresh=-100 slope=6 decay=1000 manGain=%d", mg_.load()); sendText(b);
    // pas de « SET rf_attn » : l'attenuateur du KiwiSDR 2 est commun a tous les auditeurs, le KiwiSDR expulse un auditeur qui le change
}

bool KiwiDevice::setFrequency(double hz) {
    hz = std::max(10000.0, std::min(bandMax_, hz)); freqKHz_ = hz / 1000.0;
    if (run_ && setupDone_) { char b[160]; snprintf(b, sizeof b, "SET mod=iq low_cut=%d high_cut=%d freq=%.3f", -cutHz(), cutHz(), hz / 1000.0); sendText(b); }
    return true;
}

void KiwiDevice::resampInit(double rIn) {
    rIn_ = rIn; tab_.assign((size_t)(NP + 1) * NT, 0.f);
    double fc = 0.46;   // coupure : 0,46 x la cadence du KiwiSDR (environ +/- 5,5 kHz a 12 kHz, +/- 9,3 kHz a 20,25 kHz)   // coupure en cycles par echantillon d'entree
    auto bessel0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
    const double beta = 8.0, half = NT / 2.0, i0b = bessel0(beta);
    for (int p = 0; p <= NP; p++) { double fr = (double)p / NP;
        for (int k = 0; k < NT; k++) { double u = (k - (NT / 2 - 1)) - fr; double x = u / half; double w = fabs(x) >= 1 ? 0 : bessel0(beta * sqrt(1 - x * x)) / i0b;
            double s = fabs(u) < 1e-9 ? 2 * fc : sin(2 * 3.14159265358979 * fc * u) / (3.14159265358979 * u); tab_[(size_t)p * NT + k] = (float)(10.0 * s * w); } }   // +20 dB (en flottant, sans saturation) : le bruit du KiwiSDR tombe dans l echelle habituelle du spectre
}

void KiwiDevice::logLine(const std::string& s) { if (logPath.empty()) return; FILE* f = nullptr; if (fopen_s(&f, logPath.c_str(), "a") == 0 && f) { fprintf(f, "%lu %s\n", (unsigned long)GetTickCount(), s.c_str()); fclose(f); } }
void KiwiDevice::onMessage(const uint8_t* d, size_t n) {
    if (n < 3) return;
    if (n >= 3 && !memcmp(d, "MSG", 3)) logLine("MSG" + std::string((const char*)d + 3, std::min<size_t>(n - 3, 300)));
    else if (n >= 3 && memcmp(d, "SND", 3)) logLine("TRAME " + std::string((const char*)d, 3) + " " + std::to_string(n) + " octets");
    if (!memcmp(d, "MSG", 3)) {
        gotMsg_ = true;
        std::string m((const char*)d + 3, n - 3);
        size_t p = 0; while (p < m.size()) { while (p < m.size() && m[p] == ' ') p++; size_t e = m.find(' ', p); if (e == std::string::npos) e = m.size(); std::string tok = m.substr(p, e - p); p = e;
            size_t q = tok.find('='); std::string k = tok.substr(0, q), v = q == std::string::npos ? "" : tok.substr(q + 1);
            if (k == "audio_rate") { char b[96]; snprintf(b, sizeof b, "SET AR OK in=%d out=48000", atoi(v.c_str())); sendText(b); if (!setupDone_) sendSetup(); }
            else if (k == "model") { hwModel = atoi(v.c_str()); }
            else if (k == "has_attn") { hwAttn = v == "1"; }
            else if (k == "sample_rate") { double r = atof(v.c_str()); if (r > 1000 && r < 200000) { bool ch = fabs(r - inRate.load()) > 100; inRate = r; if (ch && setupDone_) setFrequency(freqKHz_.load() * 1000.0); } }
            else if (k == "too_busy" && atoi(v.c_str()) > 0) { lastMsg = "KiwiSDR complet (" + v + ") : réessayer plus tard ou choisir un autre KiwiSDR"; removed = true; }
            else if (k == "badp" && v == "1") { lastMsg = "mot de passe refusé par le KiwiSDR"; removed = true; }
            else if (k == "down") { lastMsg = "KiwiSDR arrêté"; removed = true; }
            else if (k == "redirect") { lastMsg = "KiwiSDR redirigé vers " + urlDecode(v); removed = true; }
            else if (k == "inactivity_timeout" || k == "kiwi_kick") { if (k == "kiwi_kick") { lastMsg = "déconnecté par le KiwiSDR"; removed = true; } } }
        return;
    }
    if (!memcmp(d, "SND", 3) && n >= 3 + 7 + 10) {
        unsigned sm = (unsigned)d[3 + 5] << 8 | d[3 + 6]; rssi = (float)(0.1 * sm - 127.0);
        const uint8_t* s = d + 3 + 7 + 10; int cnt = (int)((n - 20) / 4);   // apres l'en-tete : 10 octets GPS, puis I,Q en 16 bits gros-boutiste
        std::lock_guard<std::mutex> lk(fifoMx_);
        size_t o = fifo_.size(); fifo_.resize(o + (size_t)cnt * 2);
        for (int i = 0; i < cnt; i++) { short I = (short)(s[4 * i] << 8 | s[4 * i + 1]), Q = (short)(s[4 * i + 2] << 8 | s[4 * i + 3]); fifo_[o + 2 * i] = I / 32768.f; fifo_[o + 2 * i + 1] = -Q / 32768.f; }   // spectre du KiwiSDR inverse par rapport a la convention du logiciel (verifie sur la bande FT8 du 40 m)
        if (fifo_.size() - rd_ > (size_t)(inRate.load() * 2 * 2.0)) { rd_ = fifo_.size() - (size_t)(inRate.load() * 2 * 0.3) & ~(size_t)1; lost_++; }   // plus de 2 s de retard : on rattrape
    }
}

void KiwiDevice::netLoop() {
    std::vector<uint8_t> rx, frag; char b[16384]; DWORD lastKa = GetTickCount(), lastData = GetTickCount(), t0 = GetTickCount();
    while (run_) {
        int n = recv(s_, b, sizeof b, 0);
        if (n > 0) { rx.insert(rx.end(), b, b + n); lastData = GetTickCount(); }
        else if (n == 0 || WSAGetLastError() != WSAETIMEDOUT) { logLine("recv=" + std::to_string(n) + " erreur=" + std::to_string(WSAGetLastError())); if (run_) { if (lastMsg.empty()) lastMsg = "liaison avec le KiwiSDR perdue"; removed = true; } break; }
        if (GetTickCount() - lastKa > 5000) { lastKa = GetTickCount(); sendText("SET keepalive"); }
        if (!gotMsg_ && GetTickCount() - t0 > 6000) { lastMsg = "ce KiwiSDR n'accepte pas les applications : si c'est le vôtre, les autoriser dans sa page d'administration ; sinon, choisir un autre KiwiSDR"; logLine("aucune reponse : applications refusees"); noRetry = true; removed = true; break; }
        if (GetTickCount() - lastData > 10000) { logLine("plus de donnees depuis 10 s"); lastMsg = "le KiwiSDR ne répond plus"; removed = true; break; }
        size_t p = 0;
        for (;;) {
            if (rx.size() - p < 2) break; uint8_t b0 = rx[p], b1 = rx[p + 1]; size_t h = 2; uint64_t len = b1 & 0x7f;
            if (len == 126) { if (rx.size() - p < 4) break; len = (uint64_t)rx[p + 2] << 8 | rx[p + 3]; h = 4; }
            else if (len == 127) { if (rx.size() - p < 10) break; len = 0; for (int i = 0; i < 8; i++) len = len << 8 | rx[p + 2 + i]; h = 10; }
            bool masked = (b1 & 0x80) != 0; if (masked) h += 4;
            if (rx.size() - p < h + len) break;
            uint8_t* pl = rx.data() + p + h; if (masked) { const uint8_t* m = rx.data() + p + h - 4; for (uint64_t i = 0; i < len; i++) pl[i] ^= m[i & 3]; }
            int op = b0 & 0x0f; bool fin = (b0 & 0x80) != 0;
            if (op == 8) { logLine("FERMETURE par le KiwiSDR (code " + std::to_string(len >= 2 ? (pl[0] << 8 | pl[1]) : 0) + ") " + std::string((const char*)pl + (len >= 2 ? 2 : 0), len > 2 ? (size_t)len - 2 : 0)); if (lastMsg.empty()) lastMsg = "le KiwiSDR a fermé la liaison"; removed = true; run_ = false; break; }
            else if (op == 9) { std::lock_guard<std::mutex> lk(sendMx_); uint8_t pong[6] = { 0x8A, 0x80, 0, 0, 0, 0 }; send(s_, (const char*)pong, 6, 0); }
            else if (op == 1 || op == 2) { if (fin) onMessage(pl, (size_t)len); else frag.assign(pl, pl + len); }
            else if (op == 0) { frag.insert(frag.end(), pl, pl + len); if (fin) { onMessage(frag.data(), frag.size()); frag.clear(); } }
            p += h + (size_t)len;
        }
        if (p) rx.erase(rx.begin(), rx.begin() + p);
        if (removed) break;
    }
}

void KiwiDevice::pacerLoop() {
    LARGE_INTEGER fq, t0, tn; QueryPerformanceFrequency(&fq);
    bool started = false; long long made = 0; double t = 0, corr = 0; std::vector<float> out(2 * 2048); DWORD lastCorr = 0;
    double curRate = 0; timeBeginPeriod(1);
    while (run_) {
        Sleep(2);
        double r = inRate.load(); if (r != curRate) { std::lock_guard<std::mutex> lk(fifoMx_); resampInit(r); curRate = r; }
        const double target = 0.30 * r;   // reserve visee : 0,3 s
        size_t avail; { std::lock_guard<std::mutex> lk(fifoMx_); avail = (fifo_.size() - rd_) / 2; }
        double fill = avail - t; fillMs = (int)(fill * 1000.0 / r);
        if (!started) { if (fill >= target) { started = true; QueryPerformanceCounter(&t0); made = 0; corr = 0; } else continue; }
        if (fill < NT + 4) { started = false; lost_++; continue; }   // file vide : on attend que la reserve se reconstitue
        if (GetTickCount() - lastCorr > 100) { lastCorr = GetTickCount(); double e = (fill - target) / target; corr += 0.1 * (std::max(-0.02, std::min(0.02, 0.01 * e)) - corr); }
        QueryPerformanceCounter(&tn); long long due = (long long)((tn.QuadPart - t0.QuadPart) * OUT_RATE / fq.QuadPart) - made;
        if (due <= 0) continue; if (due > 2048) due = 2048;
        const double step = r / OUT_RATE * (1.0 + corr); int nOut = 0;
        {
            std::lock_guard<std::mutex> lk(fifoMx_);
            const float* x = fifo_.data() + rd_; size_t av = (fifo_.size() - rd_) / 2;
            for (; nOut < due; nOut++) {
                double tb = floor(t); int base = (int)tb; if ((size_t)(base + NT) >= av) break;
                double fp = (t - tb) * NP; int ph = (int)fp; float a = (float)(fp - ph);
                const float* h0 = tab_.data() + (size_t)ph * NT; const float* h1 = h0 + NT; const float* xs = x + 2 * base;
                float si = 0, sq = 0; for (int k = 0; k < NT; k++) { float h = h0[k] + a * (h1[k] - h0[k]); si += h * xs[2 * k]; sq += h * xs[2 * k + 1]; }
                out[2 * nOut] = si; out[2 * nOut + 1] = sq; t += step;
            }
            int drop = (int)floor(t); if (drop > 0) { rd_ += (size_t)drop * 2; t -= drop; }
            if (rd_ > 1 << 20) { fifo_.erase(fifo_.begin(), fifo_.begin() + rd_); rd_ = 0; }
        }
        made += due; if (nOut < due) lost_++;
        if (nOut > 0) { double pw = 0; for (int i = 0; i < nOut; i++) pw += out[2 * i] * out[2 * i] + out[2 * i + 1] * out[2 * i + 1]; pw /= nOut;   // etalonnage continu du S-metre : dBm du KiwiSDR (toute sa bande IQ) - puissance recue (meme bande)
            if (pw > 1e-14) { double k = rssi.load() - 10 * log10(pw), cur = kOff_.load(); kOff_ = cur < -900 ? k : cur + (k - cur) * std::min(1.0, nOut / (OUT_RATE * 3.0)); } }
        if (!logPath.empty()) { static DWORD tl = 0; static double acc = 0; static int na = 0; for (int i = 0; i < nOut; i++) { acc += out[2 * i] * out[2 * i] + out[2 * i + 1] * out[2 * i + 1]; } na += nOut;
            if (GetTickCount() - tl > 1000 && na) { tl = GetTickCount(); FILE* f = nullptr; if (fopen_s(&f, logPath.c_str(), "a") == 0 && f) { fprintf(f, "%lu cadence=%.3f reserve_ms=%d corr=%.5f rssi_dBm=%.1f puissance_dBFS=%.1f pertes=%llu kHz=%.3f\n", (unsigned long)tl, r, (int)fillMs, corr, rssi.load(), 10 * log10(acc / na + 1e-20), (unsigned long long)lost_.load(), freqKHz_.load()); fclose(f); } acc = 0; na = 0; } }
        if (nOut > 0 && cb_) cb_(out.data(), nOut);
    }
    timeEndPeriod(1);
}

bool KiwiDevice::start(int, double freqHz, IQCallback cb, std::string& err) {
    stop(); removed = false; noRetry = false; gotMsg_ = false; lastMsg.clear(); setupDone_ = false; cb_ = cb; freqKHz_ = std::max(10000.0, std::min(bandMax_, freqHz)) / 1000.0;
    { std::lock_guard<std::mutex> lk(fifoMx_); fifo_.clear(); rd_ = 0; } inRate = 12000.0; lost_ = 0; kOff_ = -999.0;
    FILETIME ft; GetSystemTimeAsFileTime(&ft); long long ts = (long long)((((unsigned long long)ft.dwHighDateTime << 32 | ft.dwLowDateTime) - 116444736000000000ULL) / 10000ULL);   // horodatage en ms
    // adresse prevue par le KiwiSDR pour les applications : « /<horodatage>/SND ». Le proprietaire peut limiter ou refuser
    // les applications (reglage du KiwiSDR) : on le respecte, on n'imite pas son interface web.
    if (!wsOpen("/" + std::to_string(ts) + "/SND", err)) return false;
    run_ = true;
    sendText("SET auth t=kiwi p=" + pass);
    net_ = std::thread([this] { netLoop(); }); pacer_ = std::thread([this] { pacerLoop(); });
    SetThreadPriority(pacer_.native_handle(), THREAD_PRIORITY_HIGHEST);
    return true;
}

void KiwiDevice::stop() {
    run_ = false;
    if (net_.joinable()) net_.join(); if (pacer_.joinable()) pacer_.join();
    if (s_ != INVALID_SOCKET) { closesocket(s_); s_ = INVALID_SOCKET; }
    setupDone_ = false;
}

void KiwiDevice::restartAsync() {   // reconnexion en tache de fond (la fenetre reste utilisable)
    if (busy_.exchange(true)) return;
    std::thread([this] { std::string e; IQCallback cb = cb_; stop(); if (!(open(e) && start(0, freqKHz_.load() * 1000.0, cb, e))) { lastMsg = e; removed = true; } busy_ = false; }).detach();
}
