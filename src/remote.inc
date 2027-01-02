// ColibrinanoLink 1.42 - ecran deporte : serveur (PC de la station) et client (ColibrinanoLink en source « distant »)
// Inclus dans main.cpp apres doButton (acces direct aux variables globales).
// Protocole (TCP, port 7830 par defaut) : trames [type:1][longueur:4 LE][donnees], voir docs\protocole-distant.md
//   serveur -> client : H bonjour (texte « COLIBRINANOLINK 2 <nonce> <version> »), O accepte, E erreur (texte), S etat (lignes cle=valeur),
//                       L ligne de spectre (f32 S-metre, f32 crete, f32 PEP, u16 W, W octets : dB = o * 0,75 - 180), A son (u32 cadence, int16 mono), T message (texte)
//   client -> serveur : U authentification (« <hex SHA-256 de nonce + mot de passe> <nonce client> »), C commandes (lignes texte), K micro (u32 cadence, int16 mono)
// Version 2 (1.42 etape 4) : apres O, toutes les trames sont chiffrees (AES-256-GCM, trames X) ; son compresse B / micro compresse J (IMA ADPCM) ; commandes opt audio 0|1|2, opt fps N
// Commandes : set <cle> <valeur> | view <centre Hz> <largeur Hz> <pixels> <crete 0/1> | btn <id> | ptt <0/1> | ping
// Securite : mot de passe obligatoire ; PTT relache si plus rien n'arrive du client pendant 1 s ; une seule connexion a la fois.
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <wincrypt.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#include <map>
#include <deque>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <commctrl.h>
#pragma comment(lib, "iphlpapi.lib")

// ---------------- outils ----------------
static std::string remSha256Hex(const std::string& s) {
    std::string out; HCRYPTPROV p = 0; HCRYPTHASH h = 0;
    if (!CryptAcquireContextW(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return out;
    if (CryptCreateHash(p, CALG_SHA_256, 0, 0, &h)) {
        if (CryptHashData(h, (const BYTE*)s.data(), (DWORD)s.size(), 0)) { BYTE d[32]; DWORD n = 32; if (CryptGetHashParam(h, HP_HASHVAL, d, &n, 0)) { static const char* X = "0123456789abcdef"; for (DWORD i = 0; i < n; i++) { out += X[d[i] >> 4]; out += X[d[i] & 15]; } } }
        CryptDestroyHash(h);
    }
    CryptReleaseContext(p, 0); return out;
}
static std::string remNonce() {
    BYTE b[16] = {}; HCRYPTPROV p = 0; if (CryptAcquireContextW(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) { CryptGenRandom(p, 16, b); CryptReleaseContext(p, 0); }
    static const char* X = "0123456789abcdef"; std::string s; for (int i = 0; i < 16; i++) { s += X[b[i] >> 4]; s += X[b[i] & 15]; } return s;
}
static void remWsa() { static bool done = false; if (!done) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); done = true; } }
static void remPut32(std::string& s, uint32_t v) { s += (char)(v & 255); s += (char)((v >> 8) & 255); s += (char)((v >> 16) & 255); s += (char)((v >> 24) & 255); }
static uint32_t remGet32(const char* p) { const unsigned char* u = (const unsigned char*)p; return u[0] | (u[1] << 8) | (u[2] << 16) | ((uint32_t)u[3] << 24); }
static std::string remFrame(char t, const std::string& d) { std::string f; f.reserve(d.size() + 5); f += t; remPut32(f, (uint32_t)d.size()); f += d; return f; }

// ---------------- chiffrement (1.42 etape 4) : AES-256-GCM, cle de session = SHA-256("CLK2" + mot de passe + nonce serveur + nonce client) ----------------
// Chaque trame [type][donnees] est chiffree dans une trame X ; le nonce GCM n'est pas transmis : sens ('S' serveur, 'C' client) + compteur
// (les deux cotes comptent : une trame rejouee, perdue ou modifiee coupe la liaison).
static bool remSha256Raw(const std::string& s, uint8_t out[32]) {
    HCRYPTPROV p = 0; HCRYPTHASH h = 0; bool ok = false;
    if (!CryptAcquireContextW(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return false;
    if (CryptCreateHash(p, CALG_SHA_256, 0, 0, &h)) { DWORD n = 32; ok = CryptHashData(h, (const BYTE*)s.data(), (DWORD)s.size(), 0) && CryptGetHashParam(h, HP_HASHVAL, out, &n, 0); CryptDestroyHash(h); }
    CryptReleaseContext(p, 0); return ok;
}
struct RemAead {
    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_KEY_HANDLE key = nullptr; uint64_t ctrTx = 0, ctrRx = 0; char dTx = 'S', dRx = 'C';
    bool on() const { return key != nullptr; }
    bool init(const std::string& pass, const std::string& nS, const std::string& nC, bool server) {
        close(); uint8_t k[32]; if (!remSha256Raw("CLK2" + pass + nS + nC, k)) return false;
        if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, nullptr, 0) < 0) { alg = nullptr; return false; }
        if (BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0) < 0 || BCryptGenerateSymmetricKey(alg, &key, nullptr, 0, k, 32, 0) < 0) { close(); return false; }
        SecureZeroMemory(k, 32); ctrTx = ctrRx = 0; dTx = server ? 'S' : 'C'; dRx = server ? 'C' : 'S'; return true;
    }
    static void iv(uint8_t* n, char d, uint64_t c) { memset(n, 0, 12); n[0] = (uint8_t)d; for (int i = 0; i < 8; i++) n[4 + i] = (uint8_t)(c >> (8 * i)); }
    bool seal(const std::string& pt, std::string& out) {
        uint8_t n[12], tag[16]; iv(n, dTx, ctrTx++); BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ai; BCRYPT_INIT_AUTH_MODE_INFO(ai); ai.pbNonce = n; ai.cbNonce = 12; ai.pbTag = tag; ai.cbTag = 16;
        out.resize(pt.size() + 16); ULONG r = 0; if (BCryptEncrypt(key, (PUCHAR)pt.data(), (ULONG)pt.size(), &ai, nullptr, 0, (PUCHAR)&out[0], (ULONG)pt.size(), &r, 0) < 0) return false;
        memcpy(&out[pt.size()], tag, 16); return true;
    }
    bool open(const std::string& ct, std::string& pt) {
        if (ct.size() < 17) return false; size_t n_ = ct.size() - 16; uint8_t n[12], tag[16]; iv(n, dRx, ctrRx++); memcpy(tag, ct.data() + n_, 16);
        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO ai; BCRYPT_INIT_AUTH_MODE_INFO(ai); ai.pbNonce = n; ai.cbNonce = 12; ai.pbTag = tag; ai.cbTag = 16;
        pt.resize(n_); ULONG r = 0; return BCryptDecrypt(key, (PUCHAR)ct.data(), (ULONG)n_, &ai, nullptr, 0, (PUCHAR)&pt[0], (ULONG)n_, &r, 0) >= 0;
    }
    void close() { if (key) BCryptDestroyKey(key); if (alg) BCryptCloseAlgorithmProvider(alg, 0); key = nullptr; alg = nullptr; }
    ~RemAead() { close(); }
};

// ---------------- son compresse (1.42 etape 4) : IMA ADPCM 4 bits, chaque paquet se decode seul ----------------
// paquet : u32 cadence, u16 nombre d'echantillons, i16 predicteur, u8 index, u8 0, puis 4 bits par echantillon (le premier dans les bits bas)
static const int REM_IMA_IDX[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };
static const int REM_IMA_STEP[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
struct RemAdpcm { int pred = 0, idx = 0; };
static std::string remAdpcmEnc(RemAdpcm& st, int rate, const std::vector<short>& x) {
    std::string o; remPut32(o, (uint32_t)rate); size_t n = std::min<size_t>(x.size(), 65535); o += (char)(n & 255); o += (char)(n >> 8);
    o += (char)(st.pred & 255); o += (char)((st.pred >> 8) & 255); o += (char)st.idx; o += (char)0;
    unsigned char cur = 0;
    for (size_t i = 0; i < n; i++) {
        int step = REM_IMA_STEP[st.idx], diff = x[i] - st.pred, code = 0; if (diff < 0) { code = 8; diff = -diff; }
        int dq = step >> 3; if (diff >= step) { code |= 4; diff -= step; dq += step; } if (diff >= step >> 1) { code |= 2; diff -= step >> 1; dq += step >> 1; } if (diff >= step >> 2) { code |= 1; dq += step >> 2; }
        st.pred += (code & 8) ? -dq : dq; st.pred = std::max(-32768, std::min(32767, st.pred)); st.idx = std::max(0, std::min(88, st.idx + REM_IMA_IDX[code]));
        if (i & 1) { cur |= (unsigned char)(code << 4); o += (char)cur; } else cur = (unsigned char)code;
    }
    if (n & 1) o += (char)cur; return o;
}
static bool remAdpcmDec(const std::string& d, int& rate, std::vector<short>& y) {
    if (d.size() < 10) return false; const unsigned char* p = (const unsigned char*)d.data(); rate = (int)remGet32(d.data()); size_t n = p[4] | (p[5] << 8);
    int pred = (short)(p[6] | (p[7] << 8)), idx = std::min(88, (int)p[8]); if (d.size() < 10 + (n + 1) / 2) return false; y.resize(n);
    for (size_t i = 0; i < n; i++) {
        int code = (i & 1) ? (p[10 + i / 2] >> 4) : (p[10 + i / 2] & 15), step = REM_IMA_STEP[idx], dq = step >> 3;
        if (code & 4) dq += step; if (code & 2) dq += step >> 1; if (code & 1) dq += step >> 2;
        pred += (code & 8) ? -dq : dq; pred = std::max(-32768, std::min(32767, pred)); idx = std::max(0, std::min(88, idx + REM_IMA_IDX[code])); y[i] = (short)pred;
    }
    return true;
}

// passe-bas Butterworth d'ordre 4 (deux cellules) + decimation entiere
struct RemBq { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; double run(double x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
static void remLp(RemBq& q, double fs, double fc, double Q) { double w = 2 * 3.14159265358979 * fc / fs, c = cos(w), al = sin(w) / (2 * Q), a0 = 1 + al; q.b0 = (1 - c) / 2 / a0; q.b1 = (1 - c) / a0; q.b2 = q.b0; q.a1 = -2 * c / a0; q.a2 = (1 - al) / a0; q.z1 = q.z2 = 0; }
struct RemDecim { int D = 2, k = 0; RemBq q[2]; void init(double fs, int d) { D = std::max(1, d); double fc = 0.45 * fs / D * 0.9; remLp(q[0], fs, fc, 0.5412); remLp(q[1], fs, fc, 1.3066); k = 0; }
    bool run(double x, double& y) { y = q[1].run(q[0].run(x)); if (++k >= D) { k = 0; return true; } return false; } };
// reechantillonnage lineaire asservi sur le remplissage d'une file
struct RemRs { double t = 0, prev = 0; template <class F> void run(double x, double step, F out) { while (t <= 1.0) { out(prev + (x - prev) * t); t += step; } t -= 1.0; prev = x; } };

// ---------------- variables synchronisees (etat) ----------------
// up = le client peut la changer (renvoyee au serveur) ; raw = ecriture simple (client) ; apply = application cote serveur (effets : poste, DSP)
struct RVar { const char* k; bool up; std::function<double()> get; std::function<void(double)> raw; std::function<void(double)> apply; };
static bool g_cliActive = false;   // client distant en marche (source 4)
static std::vector<RVar>& remVars() {
    static std::vector<RVar> v;
    if (!v.empty()) return v;
    auto add = [&](const char* k, bool up, std::function<double()> g, std::function<void(double)> r, std::function<void(double)> a = nullptr) { v.push_back({ k, up, g, r, a ? a : r }); };
    add("lo", false, [] { return g_lo; }, [](double x) { g_lo = x; });
    add("dial", false, [] { return g_dial; }, [](double x) { g_dial = x; });
    add("toff", false, [] { return g_tuneOff; }, [](double x) { g_tuneOff = x; });
    add("ifm", false, [] { return g_ifMode ? 1.0 : 0.0; }, [](double x) { g_ifMode = x != 0; });
    add("lower", false, [] { return g_radioLower ? 1.0 : 0.0; }, [](double x) { g_radioLower = x != 0; });
    add("vfoB", false, [] { return g_vfoB ? 1.0 : 0.0; }, [](double x) { g_vfoB = x != 0; });
    add("tx", false, [] { return g_txOn.load() ? 1.0 : 0.0; }, [](double x) { g_txOn = x != 0; });
    add("hrl", false, [] { return g_hrlConn ? 1.0 : 0.0; }, [](double x) { g_hrlConn = x != 0; });
    add("hrlOn", false, [] { return g_hrlOn ? 1.0 : 0.0; }, [](double x) { g_hrlOn = x != 0; });
    add("ctl", false, [] { return g_hrlCtl ? 1.0 : 0.0; }, [](double x) { g_hrlCtl = x != 0; });
    add("sync", false, [] { return g_sync ? 1.0 : 0.0; }, [](double x) { g_sync = x != 0; });
    add("s9", false, [] { return g_s9Db; }, [](double x) { g_s9Db = x; });
    add("sOff", false, [] { return g_sOff; }, [](double x) { g_sOff = x; });
    add("agcAutoDb", false, [] { return (double)g_rx.agcAutoDb.load(); }, [](double x) { g_rx.agcAutoDb = (float)x; });
    add("wfm", true, [] { return g_wfm ? 1.0 : 0.0; }, [](double x) { if ((x != 0) != g_wfm) wfmSet(x != 0); });
    add("mode", true, [] { return (double)(g_rx.mode.load() + (g_modeAlt[g_vfoB ? 1 : 0] ? 100 : 0)); }, [](double x) { int m = (int)x % 100; if (m < 0 || m >= M_COUNT) return; g_rx.mode = m; g_modeAlt[g_vfoB ? 1 : 0] = x >= 100; },
        [](double x) { int m = (int)x % 100; bool alt = x >= 100; if (m < 0 || m >= M_COUNT) return; if (m != g_rx.mode.load() || alt != g_modeAlt[g_vfoB ? 1 : 0]) { g_modeAlt[g_vfoB ? 1 : 0] = alt; applyMode(m); layoutAll(); radioSetMode(m, alt); } });
    add("rx", true, [] { return g_rxHz; }, [](double x) { g_rxHz = x; }, [](double x) { if (fabs(x - g_rxHz) > 0.5) userTune(x); });
    add("bwlo", true, [] { return (double)g_rx.bwLo.load(); }, [](double x) { g_rx.bwLo = (float)x; g_lohi[g_rx.mode.load()][0] = (float)x; });
    add("bwhi", true, [] { return (double)g_rx.bwHi.load(); }, [](double x) { g_rx.bwHi = (float)x; g_lohi[g_rx.mode.load()][1] = (float)x; });
    add("agc", true, [] { return (double)g_agcSel; }, [](double x) { g_agcSel = (int)x & 3; g_rx.agcMode = g_agcSel; });
    add("agcThr", true, [] { return (double)g_rx.agcThreshDb.load(); }, [](double x) { g_rx.agcThreshDb = (float)x; });
    add("agcAuto", true, [] { return g_rx.agcAuto.load() ? 1.0 : 0.0; }, [](double x) { g_rx.agcAuto = x != 0; });
    add("agcSnr", true, [] { return (double)g_rx.agcSnrDb.load(); }, [](double x) { g_rx.agcSnrDb = (float)x; });
    add("nr", true, [] { return g_rx.nrOn.load() ? 1.0 : 0.0; }, [](double x) { g_rx.nrOn = x != 0; }, [](double x) { g_rx.nrOn = x != 0; dspSelUpdate(1, x != 0); });
    add("nrAmt", true, [] { return (double)g_rx.nrAmount.load(); }, [](double x) { g_rx.nrAmount = (float)x; g_nrAmount = x; });
    add("nrType", true, [] { return (double)g_nrType; }, [](double x) { g_nrType = (int)x; applyFx(); });
    add("nrLvl", true, [] { return (double)g_nrLevel; }, [](double x) { g_nrLevel = (int)x; applyFx(); });
    add("nbRf", true, [] { return g_rx.nbRfOn.load() ? 1.0 : 0.0; }, [](double x) { g_rx.nbRfOn = x != 0; }, [](double x) { g_rx.nbRfOn = x != 0; dspSelUpdate(2, x != 0); });
    add("nbIf", true, [] { return g_rx.nbIfOn.load() ? 1.0 : 0.0; }, [](double x) { g_rx.nbIfOn = x != 0; }, [](double x) { g_rx.nbIfOn = x != 0; dspSelUpdate(3, x != 0); });
    add("nbLvl", true, [] { return (double)g_rx.nbLevel.load(); }, [](double x) { g_rx.nbLevel = (float)x; g_nbLevel = x; });
    add("nbIfLvl", true, [] { return (double)g_rx.nbIfLevel.load(); }, [](double x) { g_rx.nbIfLevel = (float)x; });
    add("anotch", true, [] { return g_rx.anotchOn.load() ? 1.0 : 0.0; }, [](double x) { g_rx.anotchOn = x != 0; }, [](double x) { g_rx.anotchOn = x != 0; dspSelUpdate(4, x != 0); });
    add("dnfType", true, [] { return (double)g_dnfType; }, [](double x) { g_dnfType = (int)x; applyFx(); });
    add("dnfLvl", true, [] { return (double)g_dnfLevel; }, [](double x) { g_dnfLevel = (int)x; applyFx(); });
    add("notch", true, [] { return g_rx.notchOn.load() ? 1.0 : 0.0; }, [](double x) { g_rx.notchOn = x != 0; });
    add("notchBw", true, [] { return (double)g_rx.notchBw.load(); }, [](double x) { g_rx.notchBw = (float)x; });
    add("afc", true, [] { return g_rx.afcOn.load() ? 1.0 : 0.0; }, [](double x) { g_rx.afcOn = x != 0; });
    add("eq", true, [] { return g_eqOn ? 1.0 : 0.0; }, [](double x) { g_eqOn = x != 0; g_rx.eqOn = g_eqOn; });
    static const char* EQK[10] = { "eq0", "eq1", "eq2", "eq3", "eq4", "eq5", "eq6", "eq7", "eq8", "eq9" };
    for (int k = 0; k < 10; k++) add(EQK[k], true, [k] { return g_eq[k]; }, [k](double x) { g_eq[k] = x; g_rx.eqDb[k] = (float)x; });
    add("sq", true, [] { return (double)g_rx.squelchDb.load(); }, [](double x) { g_rx.squelchDb = (float)x; });
    add("att", true, [] { return g_attDb; }, [](double x) { g_attDb = x; }, [](double x) { if (x != g_attDb) { g_attDb = clampf(x, -31.5, 6.0); devSetAtt(g_attDb); g_adcPk = 0.f; } });
    add("attAuto", true, [] { return g_attAuto ? 1.0 : 0.0; }, [](double x) { g_attAuto = x != 0; });
    add("syncNoTx", true, [] { return g_syncNoTx ? 1.0 : 0.0; }, [](double x) { g_syncNoTx = x != 0; });
    add("syncNoMode", true, [] { return g_syncNoMode ? 1.0 : 0.0; }, [](double x) { g_syncNoMode = x != 0; });
    add("muteTx", true, [] { return g_muteOnTx ? 1.0 : 0.0; }, [](double x) { g_muteOnTx = x != 0; });
    add("step", true, [] { return (double)g_step; }, [](double x) { g_step = (int)x; });
    add("lock", true, [] { return g_loLock ? 1.0 : 0.0; }, [](double x) { g_loLock = x != 0; });
    add("cwPitch", true, [] { return g_cwPitch; }, [](double x) { g_cwPitch = x; });
    add("pttTo", true, [] { return g_pttTimeout; }, [](double x) { g_pttTimeout = x; });
    // 1.42 etape 2 : spectre calcule par le serveur (moyenne, taille de FFT, fenetre), cadence IQ
    add("avg", true, [] { return g_avgPct; }, [](double x) { g_avgPct = x; });
    add("fftN", true, [] { return (double)g_fftN; }, [](double x) { g_fftN = (int)x; }, [](double x) { int n = (int)x; if (n >= 256 && n <= 262144 && n != g_fftN) { g_fftN = n; applyFft(); } });
    add("win", true, [] { return (double)g_winType; }, [](double x) { g_winType = (int)x; }, [](double x) { int w = (int)x; if (w >= 0 && w <= 10 && w != g_winType) { g_winType = w; applyFft(); applyAfFft(); } });
    add("rate", true, [] { return (double)g_rateCode; }, [](double x) { g_rateCode = (int)x; }, [](double x) { int r = (int)x; if (r >= 1 && r <= 8 && r != g_rateCode) { g_rateCode = r; if (g_running && g_source != 4) startAll(); std::fill(g_wf.begin(), g_wf.end(), 0); } });
    // tables par mode : largeurs, filtres rapides, USER, CAG ; gain par bande
    static std::deque<std::string> names; auto nm = [&](const std::string& s) { names.push_back(s); return names.back().c_str(); };
    for (int m = 0; m < M_COUNT; m++) for (int e = 0; e < 2; e++) {
        add(nm("lh" + std::to_string(m) + "_" + std::to_string(e)), true, [m, e] { return (double)g_lohi[m][e]; }, [m, e](double x) { g_lohi[m][e] = (float)x; },
            [m, e](double x) { g_lohi[m][e] = (float)x; if (m == g_rx.mode.load()) { if (e == 0) g_rx.bwLo = (float)x; else g_rx.bwHi = (float)x; } });
        add(nm("ub" + std::to_string(m) + "_" + std::to_string(e)), true, [m, e] { return (double)g_userBw[m][e]; }, [m, e](double x) { g_userBw[m][e] = (float)x; });
        for (int i = 0; i < 4; i++) add(nm("fp" + std::to_string(m) + "_" + std::to_string(i) + "_" + std::to_string(e)), true, [m, i, e] { return (double)g_fpre[m][i][e]; }, [m, i, e](double x) { g_fpre[m][i][e] = (float)x; });
    }
    for (int m = 0; m < M_COUNT; m++) for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++)
        add(nm("at" + std::to_string(m) + "_" + std::to_string(l) + "_" + std::to_string(k)), true, [m, l, k] { return (double)g_agcT[m][l][k]; }, [m, l, k](double x) { g_agcT[m][l][k] = (float)x; }, [m, l, k](double x) { g_agcT[m][l][k] = (float)x; pushAgcTab(); });
    for (int b = 0; b < 12; b++) add(nm("bg" + std::to_string(b)), true, [b] { return g_bandGain[b]; }, [b](double x) { g_bandGain[b] = x; });
    return v;
}
static std::string remNotchText() { std::string s; char b[32]; for (size_t i = 0; i < g_notches.size(); i++) { sprintf_s(b, "%s%.1f", i ? "," : "", g_notches[i]); s += b; } return s; }
static void remNotchSet(const std::string& s) { std::vector<double> v; size_t q = 0; while (q < s.size()) { size_t e = s.find(',', q); std::string p = s.substr(q, e == std::string::npos ? std::string::npos : e - q); if (!p.empty()) v.push_back(atof(p.c_str())); if (e == std::string::npos) break; q = e + 1; } if (v.size() > 20) v.resize(20); g_notches = v; pushNotches(); }
static std::map<std::string, std::string> g_srvSent;   // dernier etat envoye (serveur) : seules les differences partent toutes les 100 ms
static std::string remStateText(bool full) {
    std::string s; char b[128];
    auto put = [&](const char* k, const std::string& v) { auto it = g_srvSent.find(k); if (!full && it != g_srvSent.end() && it->second == v) return; g_srvSent[k] = v; s += k; s += '='; s += v; s += '\n'; };
    for (auto& r : remVars()) { sprintf_s(b, "%.12g", r.get()); put(r.k, b); }
    put("run", g_running ? "1" : "0"); put("notches", "#" + remNotchText());
    return s;
}

// ---------------- reglages ----------------
// (g_srvOn, g_srvPort, g_srvPass, g_srvMicDev, g_cliHost, g_cliPort, g_cliPass, g_cliMicDev : declares dans main.cpp, utilises par la fenetre Source)
static void remLoad() {
    auto rs = [](const wchar_t* k, const wchar_t* d) { wchar_t b[512]; GetPrivateProfileStringW(L"Distant", k, d, b, 512, g_ini.c_str()); return std::wstring(b); };
    g_srvOn = rs(L"srvOn", L"0") == L"1"; g_srvPort = clampf(_wtof(rs(L"srvPort", L"7830").c_str()), 1024, 65535); g_srvPass = narrow(rs(L"srvPass", L"")); g_srvMicDev = rs(L"srvMicDev", L"");
    g_cliHost = narrow(rs(L"cliHost", L"192.168.1.10")); g_cliPort = clampf(_wtof(rs(L"cliPort", L"7830").c_str()), 1, 65535); g_cliPass = narrow(rs(L"cliPass", L"")); g_cliMicDev = rs(L"cliMicDev", L""); g_cliAudio = std::max(0, std::min(2, _wtoi(rs(L"cliAudio", L"0").c_str()))); g_cliFps = _wtoi(rs(L"cliFps", L"0").c_str()); if (g_cliFps != 15 && g_cliFps != 8) g_cliFps = 0;
}
static void remSave() {
    auto ws = [](const wchar_t* k, const std::wstring& v) { WritePrivateProfileStringW(L"Distant", k, v.c_str(), g_ini.c_str()); };
    ws(L"srvOn", g_srvOn ? L"1" : L"0"); ws(L"srvPort", W(L"%.0f", g_srvPort)); ws(L"srvPass", widen(g_srvPass)); ws(L"srvMicDev", g_srvMicDev);
    ws(L"cliHost", widen(g_cliHost)); ws(L"cliPort", W(L"%.0f", g_cliPort)); ws(L"cliPass", widen(g_cliPass)); ws(L"cliMicDev", g_cliMicDev); ws(L"cliAudio", W(L"%d", g_cliAudio)); ws(L"cliFps", W(L"%d", g_cliFps));
}
// pendant une session client, les reglages ecrits dans reglages.ini restent ceux d'avant la connexion (frequence, mode, filtres...) : l'etat du serveur n'est pas recopie dans l'ini du client
static std::vector<double> g_cliLocal;
static void remSetAll(const std::vector<double>& v) { auto& vs = remVars(); for (size_t i = 0; i < vs.size() && i < v.size(); i++) { if (!strcmp(vs[i].k, "wfm")) continue; vs[i].raw(v[i]); } }
static std::vector<double> remGetAll() { std::vector<double> v; for (auto& r : remVars()) v.push_back(r.get()); return v; }
static std::vector<double> g_remSwapTmp; static bool g_remSwapped = false;
static void remSaveHook(bool begin) {
    if (begin) { if (!g_cliActive || g_cliLocal.empty()) return; g_remSwapTmp = remGetAll(); remSetAll(g_cliLocal); g_remSwapped = true; }
    else { if (!g_remSwapped) return; remSetAll(g_remSwapTmp); g_remSwapped = false; }
}

// ---------------- connexion (commune) ----------------
struct RemConn {
    SOCKET s = INVALID_SOCKET; std::string in; std::mutex mo; std::string out; std::atomic<uint64_t> rxBytes{0}, txBytes{0};
    RemAead aead;   // 1.42 etape 4 : liaison chiffree des que la cle de session est connue
    void push(char t, const std::string& d) { std::lock_guard<std::mutex> l(mo); if (aead.on()) { std::string ct; if (aead.seal(std::string(1, t) + d, ct)) out += remFrame('X', ct); } else out += remFrame(t, d); }
    size_t pending() { std::lock_guard<std::mutex> l(mo); return out.size(); }
    // envoie ce qui attend, lit ce qui arrive ; false = connexion perdue
    bool pump(int waitMs) {
        fd_set rf, wf; FD_ZERO(&rf); FD_ZERO(&wf); FD_SET(s, &rf); bool hasOut; { std::lock_guard<std::mutex> l(mo); hasOut = !out.empty(); } if (hasOut) FD_SET(s, &wf);
        timeval tv = { 0, waitMs * 1000 }; int r = select(0, &rf, hasOut ? &wf : nullptr, nullptr, &tv); if (r < 0) return false;
        if (FD_ISSET(s, &rf)) { char b[16384]; int n = recv(s, b, sizeof b, 0); if (n <= 0) { if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {} else return false; } else { in.append(b, n); rxBytes += n; } }
        if (hasOut && FD_ISSET(s, &wf)) { std::lock_guard<std::mutex> l(mo); int n = send(s, out.data(), (int)std::min<size_t>(out.size(), 65536), 0); if (n > 0) { out.erase(0, n); txBytes += n; } else if (WSAGetLastError() != WSAEWOULDBLOCK) return false; }
        return true;
    }
    // trame complete suivante ; false s'il n'y en a pas encore ; trame trop longue = connexion invalide (bad = true)
    bool next(char& t, std::string& d, bool& bad) { bad = false; if (in.size() < 5) return false; uint32_t n = remGet32(in.data() + 1); if (n > 4000000) { bad = true; return false; } if (in.size() < 5 + (size_t)n) return false; t = in[0]; d.assign(in.data() + 5, n); in.erase(0, 5 + (size_t)n);
        if (aead.on()) { std::string pt; if (t != 'X' || !aead.open(d, pt) || pt.empty()) { bad = true; return false; } t = pt[0]; d = pt.substr(1); }   // trame en clair, modifiee ou rejouee : liaison coupee
        return true; }
    void close() { if (s != INVALID_SOCKET) { closesocket(s); s = INVALID_SOCKET; } in.clear(); std::lock_guard<std::mutex> l(mo); out.clear(); }
};
static void remNonBlock(SOCKET s) { u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); BOOL nd = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&nd, sizeof nd); int sb = 256 * 1024; setsockopt(s, SOL_SOCKET, SO_SNDBUF, (char*)&sb, sizeof sb); }
static std::string remPcm16(const std::vector<float>& v) { std::string s; s.resize(v.size() * 2); for (size_t i = 0; i < v.size(); i++) { int x = (int)lrintf(std::max(-1.f, std::min(1.f, v[i])) * 32767.f); s[2 * i] = (char)(x & 255); s[2 * i + 1] = (char)((x >> 8) & 255); } return s; }

// ---------------- capture du micro (client) ----------------
struct RemMic {
    std::thread th; std::atomic<bool> run{false}; std::wstring devId; std::wstring err; std::function<void(const float*, int, int)> cb;
    void start() { if (run) return; run = true; th = std::thread([this] { loop(); }); }
    void stop() { run = false; if (th.joinable()) th.join(); }
    void loop() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED); IMMDeviceEnumerator* en = nullptr; IMMDevice* dv = nullptr; IAudioClient* ac = nullptr; IAudioCaptureClient* cc = nullptr; WAVEFORMATEX* wf = nullptr;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en);
        if (SUCCEEDED(hr)) hr = devId.empty() ? en->GetDefaultAudioEndpoint(eCapture, eCommunications, &dv) : en->GetDevice(devId.c_str(), &dv);
        if (SUCCEEDED(hr)) hr = dv->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&ac);
        if (SUCCEEDED(hr)) hr = ac->GetMixFormat(&wf);
        if (SUCCEEDED(hr)) hr = ac->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 400000, 0, wf, nullptr);
        if (SUCCEEDED(hr)) hr = ac->GetService(__uuidof(IAudioCaptureClient), (void**)&cc);
        if (SUCCEEDED(hr)) hr = ac->Start();
        if (FAILED(hr)) err = W(L"micro indisponible (0x%08X)", (unsigned)hr); else err.clear();
        std::vector<float> mono;
        while (run && SUCCEEDED(hr)) {
            Sleep(5); UINT32 pk = 0;
            while (run && SUCCEEDED(cc->GetNextPacketSize(&pk)) && pk > 0) {
                BYTE* data = nullptr; UINT32 fr = 0; DWORD fl = 0; if (FAILED(cc->GetBuffer(&data, &fr, &fl, nullptr, nullptr))) { hr = E_FAIL; break; }
                mono.assign(fr, 0.f); int ch = std::max<int>(1, wf->nChannels);
                if (!(fl & AUDCLNT_BUFFERFLAGS_SILENT)) {
                    if (wf->wBitsPerSample == 32) { const float* f = (const float*)data; for (UINT32 i = 0; i < fr; i++) { float a = 0; for (int c = 0; c < ch; c++) a += f[i * ch + c]; mono[i] = a / ch; } }
                    else if (wf->wBitsPerSample == 16) { const short* f = (const short*)data; for (UINT32 i = 0; i < fr; i++) { float a = 0; for (int c = 0; c < ch; c++) a += f[i * ch + c] / 32768.f; mono[i] = a / ch; } }
                }
                cc->ReleaseBuffer(fr); if (cb && fr) cb(mono.data(), (int)fr, (int)wf->nSamplesPerSec);
            }
        }
        if (ac) ac->Stop(); if (cc) cc->Release(); if (wf) CoTaskMemFree(wf); if (ac) ac->Release(); if (dv) dv->Release(); if (en) en->Release(); CoUninitialize();
    }
};

// =====================================================================
// SERVEUR
// =====================================================================
static std::atomic<bool> g_remRun{true};
static std::atomic<bool> g_srvSession{false};          // un client authentifie est connecte
static std::wstring g_srvPeer, g_srvInfo;              // adresse du client, etat lisible (fenetre Serveur) : lus et ecrits sous g_remTxtMu
static std::mutex g_remTxtMu; static void remSetTxt(std::wstring& d, const std::wstring& v) { std::lock_guard<std::mutex> l(g_remTxtMu); d = v; } static std::wstring remGetTxt(const std::wstring& s) { std::lock_guard<std::mutex> l(g_remTxtMu); return s; }
static std::mutex g_srvConnMu; static std::atomic<uint64_t> g_srvTx{0};
static std::mutex g_srvMu; static std::vector<std::string> g_srvCmds;   // commandes recues, executees dans le fil de l'interface
static RemConn* g_srvConn = nullptr;   // protege par g_srvConnMu (la session le remet a nul avant de detruire la connexion)
static void srvPush(char t, const std::string& d) { std::lock_guard<std::mutex> l(g_srvConnMu); if (g_srvConn) g_srvConn->push(t, d); }
static size_t srvPending() { std::lock_guard<std::mutex> l(g_srvConnMu); return g_srvConn ? g_srvConn->pending() : 0; }
static AudioRing g_srvTap;                            // audio demodule (avant volume) a envoyer
static std::atomic<bool> g_srvPttRemote{false}; static std::atomic<DWORD> g_srvLastRx{0};
static std::atomic<bool> g_srvFullReq{false};   // nouvelle session : le fil de l'interface repart d'un etat complet
static std::atomic<int> g_srvOptAudio{0}, g_srvOptFps{0};   // reglages de la session (commandes opt audio / opt fps du client)
static double g_srvViewC = 0, g_srvViewSpan = 0; static int g_srvViewW = 0; static bool g_srvViewPeak = false;
// micro distant -> carte son du poste
static AudioOut g_srvMicOut; static AudioRing g_srvMicRing; static std::atomic<bool> g_srvMicRun{false}; static RemRs g_srvMicRs; static RemBq g_srvMicLp[2]; static int g_srvMicLpRate = 0;
static std::atomic<uint64_t> g_srvMicBytes{0};
static void srvMicFeed(const std::string& d, bool adpcm) {
    g_srvMicBytes += d.size(); if (d.size() < 4 || !g_srvMicRun.load() || !g_srvPttRemote.load()) return; int rate = (int)remGet32(d.data());
    std::vector<short> dec_; if (adpcm && !remAdpcmDec(d, rate, dec_)) return; if (rate < 4000 || rate > 192000) return;
    std::string pcm_; if (adpcm) { pcm_.resize(dec_.size() * 2); memcpy(&pcm_[0], dec_.data(), pcm_.size()); }
    int outRate = std::max(8000, g_srvMicOut.rate); int n = adpcm ? (int)dec_.size() : (int)((d.size() - 4) / 2); const unsigned char* p = adpcm ? (const unsigned char*)pcm_.data() : (const unsigned char*)d.data() + 4;
    double target = outRate * 0.06, err = g_srvMicRing.fill() - target, step = (double)rate / outRate * (1.0 + std::max(-0.003, std::min(0.003, err * 2e-6)));
    if (g_srvMicRing.fill() > outRate * 0.3) return;   // trop d'avance (rafale reseau) : on jette ce paquet
    for (int i = 0; i < n; i++) { short v = (short)(p[2 * i] | (p[2 * i + 1] << 8)); g_srvMicRs.run(v / 32768.0, step, [](double y) { g_srvMicRing.push((float)y); }); }
}
static void srvSession(SOCKET cs, const std::wstring& peer, SOCKET ls) {
    RemConn c; c.s = cs; remNonBlock(cs);
    std::string nonce = remNonce(); c.push('H', "COLIBRINANOLINK 2 " + nonce + " " + narrow(std::wstring(APP_VER)));
    DWORD t0 = GetTickCount(); bool ok = false; char t; std::string d; bool bad; std::string nonceC;
    while (g_remRun && GetTickCount() - t0 < 6000) {
        if (!c.pump(20)) break;
        if (c.next(t, d, bad)) { if (t == 'U') { size_t sp = d.find(' '); nonceC = sp == std::string::npos ? "" : d.substr(sp + 1); ok = !g_srvPass.empty() && nonceC.size() >= 16 && d.substr(0, sp) == remSha256Hex(nonce + g_srvPass); } break; } if (bad) break;
    }
    if (!ok) { c.push('E', g_srvPass.empty() ? "Mot de passe non défini sur le serveur" : "Mot de passe refusé"); for (int i = 0; i < 20 && c.pending(); i++) c.pump(20); c.close(); logEv(L"Distant : connexion refusée (" + peer + L")"); Sleep(1000); return; }
    c.push('O', narrow(std::wstring(APP_VER))); if (!c.aead.init(g_srvPass, nonce, nonceC, true)) { for (int i = 0; i < 20 && c.pending(); i++) c.pump(20); c.close(); logEv(L"Distant : chiffrement indisponible, connexion fermée"); return; }
    g_srvOptAudio = 0; g_srvOptFps = 0; remSetTxt(g_srvPeer, peer); g_srvLastRx = GetTickCount(); g_srvViewW = 0;
    g_srvTap.clear(); g_rx.netTap.store(&g_srvTap, std::memory_order_release); { std::lock_guard<std::mutex> l(g_srvConnMu); g_srvConn = &c; } g_srvFullReq = true; g_srvSession = true; logEv(L"Distant : client connecté (" + peer + L")");
    RemDecim dec; int decRate = 0, decMode = -1; std::vector<float> pcm; pcm.reserve(4096); RemAdpcm adp;
    while (g_remRun && g_srvOn) {
        // audio a envoyer : cadence de sortie / 2 (22,05 ou 24 kHz), paquets de 20 ms
        int ar = std::max(8000, g_rx.audioRate), am = g_srvOptAudio.load(); if (ar != decRate || am != decMode) { decRate = ar; decMode = am; dec.init(ar, (ar >= 32000 ? 2 : 1) * (am == 2 ? 2 : 1)); pcm.clear(); adp = RemAdpcm(); }   // son : cadence / 2 (/ 4 en tres econome)
        float x; double y; while (g_srvTap.pop(x)) { if (dec.run(x, y)) pcm.push_back((float)y); }
        int orate = decRate / dec.D, chunk = orate / 50; if ((int)pcm.size() >= chunk) { if (c.pending() < 400000) { if (am >= 1) { std::vector<short> s16(pcm.size()); for (size_t i = 0; i < pcm.size(); i++) s16[i] = (short)lrintf(std::max(-1.f, std::min(1.f, pcm[i])) * 32767.f); c.push('B', remAdpcmEnc(adp, orate, s16)); } else { std::string a; remPut32(a, (uint32_t)orate); a += remPcm16(pcm); c.push('A', a); } } pcm.clear(); }
        if (!c.pump(4)) break; g_srvTx = c.txBytes.load();
        bool brk = false; while (c.next(t, d, bad)) { g_srvLastRx = GetTickCount(); if (t == 'C') { std::lock_guard<std::mutex> l(g_srvMu); g_srvCmds.push_back(d); } else if (t == 'K') srvMicFeed(d, false); else if (t == 'J') srvMicFeed(d, true); } if (bad) break; (void)brk;
        // un deuxieme client pendant la session : refuse poliment
        { fd_set rf; FD_ZERO(&rf); FD_SET(ls, &rf); timeval tv = { 0, 0 }; if (select(0, &rf, nullptr, nullptr, &tv) > 0) { SOCKET s2 = accept(ls, nullptr, nullptr); if (s2 != INVALID_SOCKET) { std::string e = remFrame('E', "Un autre client est déjà connecté"); send(s2, e.data(), (int)e.size(), 0); closesocket(s2); } } }
        if (GetTickCount() - g_srvLastRx.load() > 15000) { logEv(L"Distant : plus de nouvelles du client depuis 15 s, déconnexion"); break; }
    }
    g_rx.netTap.store(nullptr, std::memory_order_release); g_srvSession = false; { std::lock_guard<std::mutex> l(g_srvConnMu); g_srvConn = nullptr; } c.close();
    { std::lock_guard<std::mutex> l(g_srvMu); g_srvCmds.push_back("lost"); }   // le fil de l'interface relache le PTT si besoin
    logEv(L"Distant : client déconnecté (" + peer + L")");
}
static std::atomic<int> g_srvListenPort{0};   // port sur lequel ce ColibrinanoLink ecoute (0 = aucun)
static bool remPortFree(int port) {   // vrai si aucun autre programme n'occupe ce port TCP
    remWsa(); SOCKET s = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP); if (s == INVALID_SOCKET) return true; DWORD v6only = 0; setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (char*)&v6only, sizeof v6only); BOOL ex = TRUE; setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&ex, sizeof ex);
    sockaddr_in6 a = {}; a.sin6_family = AF_INET6; a.sin6_port = htons((u_short)port); a.sin6_addr = in6addr_any; bool ok = bind(s, (sockaddr*)&a, sizeof a) == 0; closesocket(s); return ok;
}
static DWORD WINAPI srvProc(LPVOID) {
    remWsa(); SOCKET ls = INVALID_SOCKET; int lport = 0;
    while (g_remRun) {
        if (!g_srvOn) { if (ls != INVALID_SOCKET) { closesocket(ls); ls = INVALID_SOCKET; } g_srvListenPort = 0; remSetTxt(g_srvInfo, trw(L"Serveur arrêté")); Sleep(200); continue; }
        if (ls == INVALID_SOCKET || lport != (int)g_srvPort) {
            if (ls != INVALID_SOCKET) closesocket(ls); lport = (int)g_srvPort; ls = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP); DWORD v6only = 0; setsockopt(ls, IPPROTO_IPV6, IPV6_V6ONLY, (char*)&v6only, sizeof v6only);   // IPv4 et IPv6
            sockaddr_in6 a = {}; a.sin6_family = AF_INET6; a.sin6_port = htons((u_short)lport); a.sin6_addr = in6addr_any; { wchar_t lo_[4] = {}; if (GetEnvironmentVariableW(L"COLIBRI_SRVLOCAL", lo_, 4)) { a.sin6_addr = in6addr_loopback; if (lo_[0] == L'4') { memset(&a.sin6_addr, 0, 16); a.sin6_addr.s6_addr[10] = 0xff; a.sin6_addr.s6_addr[11] = 0xff; a.sin6_addr.s6_addr[12] = 127; a.sin6_addr.s6_addr[15] = 1; } } }   // =4 : 127.0.0.1 (adb reverse)   // essais : ecoute locale seulement (pas de pare-feu)
            if (bind(ls, (sockaddr*)&a, sizeof a) != 0 || listen(ls, 2) != 0) { closesocket(ls); ls = INVALID_SOCKET; g_srvListenPort = 0; remSetTxt(g_srvInfo, W(L"Port %d indisponible (déjà utilisé ?)", lport)); for (int i = 0; i < 20 && g_remRun && g_srvOn; i++) Sleep(100); continue; }
        }
        g_srvListenPort = lport; remSetTxt(g_srvInfo, W(L"En attente d'un client sur le port %d", lport));
        fd_set rf; FD_ZERO(&rf); FD_SET(ls, &rf); timeval tv = { 0, 200000 }; if (select(0, &rf, nullptr, nullptr, &tv) <= 0) continue;
        sockaddr_storage ss = {}; int sl = sizeof ss; SOCKET cs = accept(ls, (sockaddr*)&ss, &sl); if (cs == INVALID_SOCKET) continue;
        wchar_t host[96] = {}; DWORD hl = 96; WSAAddressToStringW((sockaddr*)&ss, sl, nullptr, host, &hl); std::wstring peer = host; if (peer.rfind(L"[", 0) == 0) { size_t e = peer.find(L']'); peer = peer.substr(1, e == std::wstring::npos ? std::wstring::npos : e - 1); } else { size_t e = peer.rfind(L':'); if (e != std::wstring::npos) peer = peer.substr(0, e); } if (peer.rfind(L"::ffff:", 0) == 0) peer = peer.substr(7);
        remSetTxt(g_srvInfo, W(L"Client connecté : %s", peer.c_str())); srvSession(cs, peer, ls);
    }
    if (ls != INVALID_SOCKET) closesocket(ls); return 0;
}
// ligne de spectre pour la vue du client (calculee dans le fil de l'interface, sur les memes moyennes que l'ecran du serveur)
static void srvLine() {
    if (!g_srvSession || g_srvViewW < 16 || g_srvViewSpan <= 0) return; int W_ = std::min(g_srvViewW, 4096);
    { static DWORD tL = 0; int fps = g_srvOptFps.load(); DWORD now = GetTickCount(); if (fps > 0 && now - tL < (DWORD)(1000 / fps)) return; tL = now; }   // images par seconde choisies par le client
    if (srvPending() > 300000) return;   // liaison lente : on saute des images plutot que d'accumuler du retard
    std::string d; auto pf = [&](float f) { char b[4]; memcpy(b, &f, 4); d.append(b, 4); };
    pf(g_rx.sMeterDb.load()); pf(g_rx.peakDb.load()); pf(g_rx.pepDb.load()); d += (char)(W_ & 255); d += (char)((W_ >> 8) & 255);
    const std::vector<float>& src = g_srvViewPeak ? g_peak : g_sm; double span = g_srvViewSpan, c0 = g_srvViewC - span / 2;
    for (int x = 0; x < W_; x++) {
        float m = -200.f;
        if (g_running) { double f1 = c0 + (double)x / W_ * span, f2 = c0 + (double)(x + 1) / W_ * span; int b1 = (int)floor(binOf(f1)), b2 = (int)ceil(binOf(f2)); if (b2 <= b1) b2 = b1 + 1;
            for (int b = b1; b < b2; b++) if (b >= 0 && b < g_fftN && b < (int)src.size()) m = std::max(m, src[b]);
            if (b2 - b1 <= 1) { double fb = binOf(0.5 * (f1 + f2)); int i0 = (int)floor(fb); double fr = fb - i0; if (i0 >= 0 && i0 + 1 < g_fftN && i0 + 1 < (int)src.size()) m = (float)(src[i0] * (1 - fr) + src[i0 + 1] * fr); } }
        int o = (int)lrint((m + 180.0) / 0.75); d += (char)(unsigned char)std::max(0, std::min(255, o));
    }
    srvPush('L', d);
}
static void srvMicStart() {
    if (g_srvMicRun) return; std::string e; g_srvMicOut.devId = g_srvMicDev.empty() ? g_imdTxDev : g_srvMicDev; g_srvMicRing.clear(); g_srvMicRs = RemRs();
    if (g_srvMicOut.devId.empty()) { srvPush('T', "Serveur : aucune sortie audio vers le poste n'est choisie (Options > Serveur distant), le micro distant n'est pas transmis"); return; }
    if (g_srvMicOut.start(&g_srvMicRing, e, false)) g_srvMicRun = true; else srvPush('T', "Serveur : sortie audio vers le poste impossible à ouvrir (" + e + ")");
}
static void srvMicStop() { if (!g_srvMicRun) return; g_srvMicRun = false; g_srvMicOut.stop(); g_srvMicRing.clear(); }
static void srvPttOff(const char* why) { if (!g_srvPttRemote) return; g_srvPttRemote = false; g_pttReq = 0; g_pttByBtn = false; srvMicStop(); g_status = widen(why); logEv(widen(why)); }
static bool remBtnAllowed(int id) { return id == B_LOEQ || id == B_HRL || id == B_CTL || id == B_VFO || id == B_SYNC || id == B_ATTAUTO || id == B_AGCAUTO || id == B_INV || (id >= B_RATE && id < B_RATE + 7); }
static void srvTick() {
    std::vector<std::string> cmds; { std::lock_guard<std::mutex> l(g_srvMu); cmds.swap(g_srvCmds); }
    for (auto& blk : cmds) {
        size_t q = 0; while (q < blk.size()) { size_t e = blk.find('\n', q); std::string ln = blk.substr(q, e == std::string::npos ? std::string::npos : e - q); q = e == std::string::npos ? blk.size() : e + 1;
            char k[64] = {}; double v = 0, v2 = 0, v3 = 0, v4 = 0;
            if (ln == "lost") srvPttOff("Distant : liaison perdue, PTT relâché");
            else if (sscanf_s(ln.c_str(), "set %63s %lf", k, (unsigned)sizeof k, &v) == 2) { for (auto& r : remVars()) if (r.up && !strcmp(r.k, k)) { r.apply(v); break; } }
            else if (ln.rfind("notches ", 0) == 0) remNotchSet(ln.substr(8));
            else if (sscanf_s(ln.c_str(), "opt audio %lf", &v) == 1) g_srvOptAudio = std::max(0, std::min(2, (int)v));
            else if (sscanf_s(ln.c_str(), "opt fps %lf", &v) == 1) g_srvOptFps = std::max(0, std::min(60, (int)v));
            else if (sscanf_s(ln.c_str(), "view %lf %lf %lf %lf", &v, &v2, &v3, &v4) == 4) { g_srvViewC = v; g_srvViewSpan = v2; g_srvViewW = (int)v3; g_srvViewPeak = v4 != 0; }
            else if (sscanf_s(ln.c_str(), "btn %lf", &v) == 1) { int id = (int)v; if (remBtnAllowed(id)) doButton(id); }
            else if (sscanf_s(ln.c_str(), "ptt %lf", &v) == 1) {
                if (v != 0) { static int fakePtt = -1; if (fakePtt < 0) { wchar_t e_[4] = {}; fakePtt = GetEnvironmentVariableW(L"COLIBRI_FAKEPTT", e_, 4) > 0 ? 1 : 0; }   // essais : PTT accepte sans poste (aucune commande envoyee)
                  if (fakePtt) { g_srvPttRemote = true; g_srvLastRx = GetTickCount(); srvMicStart(); g_status = L"PTT distant (essai sans poste)"; }
                  else if (!g_sync) { srvPush('T', "PTT refusé : Sync coupé sur le serveur"); }
                  else if (!g_hrlConn || !g_hrlCtl) { srvPush('T', "PTT refusé : HamRadioLink non connecté ou « Piloter » coupé sur le serveur"); }
                              else { g_srvPttRemote = true; g_srvLastRx = GetTickCount(); srvMicStart(); g_pttReq = 1; g_pttByBtn = true; g_pttT0 = GetTickCount(); g_status = L"PTT distant : émission"; } }
                else srvPttOff("PTT distant : retour en réception");
            }
        }
    }
    if (g_srvPttRemote && GetTickCount() - g_srvLastRx.load() > 1000) srvPttOff("Distant : plus rien du client depuis 1 s, PTT relâché par sécurité");
    if (g_srvPttRemote && !g_txOn.load() && !g_pttByBtn && !GetEnvironmentVariableW(L"COLIBRI_FAKEPTT", nullptr, 0)) srvPttOff("PTT distant : émission terminée (délai de sécurité ou poste)");
    if (!g_srvSession) return;
    if (g_srvFullReq.exchange(false)) g_srvSent.clear();
    srvLine();
    static DWORD tS = 0, tF = 0; DWORD now = GetTickCount(); if (now - tS >= 100) { tS = now; bool full = now - tF >= 2000 || g_srvSent.empty(); if (full) tF = now; std::string st = remStateText(full); if (!st.empty()) srvPush('S', st); }
}

// =====================================================================
// CLIENT
// =====================================================================
static std::thread g_cliThr; static std::atomic<bool> g_cliRun{false}, g_cliConn{false};
static std::wstring g_cliInfo; static std::atomic<bool> g_cliReset{false};   // g_cliInfo sous g_remTxtMu ; g_cliReset : nouvelle liaison, le fil de l'interface oublie les valeurs connues
static RemConn* g_cliConnP = nullptr; static std::mutex g_cliMu;
static std::string g_cliState; static bool g_cliStateNew = false;
static std::vector<float> g_cliLine; static bool g_cliLineNew = false; static std::wstring g_cliMsg;
static std::string g_cliNotchLast; static bool g_cliNotchKnown = false;   // notchs manuels (liste) : derniere valeur connue
static std::map<std::string, double> g_cliLast; static std::map<std::string, DWORD> g_cliHold;
static RemRs g_cliRs; static double g_cliVolCur = 0; static RemMic g_cliMic; static std::atomic<bool> g_cliPtt{false};
static RemDecim g_cliMicDec; static int g_cliMicDecRate = 0; static std::vector<float> g_cliMicBuf; static std::mutex g_cliMicMu;
static double g_cliKbps = 0; static AutoLevel g_cliLev; static bool g_cliLevOn = false;   // 1.61 : volume auto aussi pour le son recu du serveur
static void cliAudio(const std::string& d, bool adpcm) {   // fil reseau : son recu (PCM ou ADPCM) -> sortie audio locale (volume, Mute, spectre audio, enregistrement)
    if (d.size() < 4) return; int rate = (int)remGet32(d.data()); std::vector<short> dec_; if (adpcm && !remAdpcmDec(d, rate, dec_)) return; if (rate < 4000 || rate > 192000) return; int outRate = std::max(8000, g_aud.rate);
    std::string pcm_; if (adpcm) { pcm_.resize(dec_.size() * 2); if (!pcm_.empty()) memcpy(&pcm_[0], dec_.data(), pcm_.size()); }
    int n = adpcm ? (int)dec_.size() : (int)((d.size() - 4) / 2); const unsigned char* p = adpcm ? (const unsigned char*)pcm_.data() : (const unsigned char*)d.data() + 4;
    double target = g_rx.audioFillTarget.load() + g_rx.audio.extra.load() + outRate * 0.05, err = g_rx.audio.fill() - target;
    double step = (double)rate / outRate * (1.0 + std::max(-0.003, std::min(0.003, err * 2e-6)));
    if (g_rx.audio.fill() > target + outRate * 0.25) return;   // rafale apres un trou : on rattrape le retard en jetant ce paquet
    float v = g_rx.volume.load(); double vol = (double)v * v * 4.0; if (g_rx.mute.load()) vol = 0;
    { bool au = g_rx.volAuto.load(); if (au != g_cliLevOn) { g_cliLevOn = au; if (au) { g_cliLev.start(g_cliVolCur > 0 ? g_cliVolCur : (double)v * v * 4.0); g_cliVolCur = g_rx.mute.load() ? 0 : 1.0; } else g_cliVolCur = g_cliLev.g * g_cliVolCur; } if (au) vol = g_rx.mute.load() ? 0 : 1.0; }   // 1.61 : volume auto
    for (int i = 0; i < n; i++) { short s16 = (short)(p[2 * i] | (p[2 * i + 1] << 8));
        g_cliRs.run(s16 / 32768.0, step, [&](double y) { float s = (float)y; g_rx.afFeed(s); if (Recorder* r = g_rx.recAf.load()) r->push(&s, 1); g_cliVolCur += 0.0005 * (vol - g_cliVolCur); g_rx.audio.push((float)tanh(g_cliLev.run(s, outRate, g_cliLevOn, false, g_rx.volAutoTgt.load(), g_rx.volAutoMax.load(), g_rx.volAutoReact.load()) * g_cliVolCur)); }); }
    g_rx.volAutoDb = g_cliLev.gainDb; g_rx.volInDb = g_cliLev.inDb;
}
static void cliSend(const std::string& cmd) { std::lock_guard<std::mutex> l(g_cliMu); if (g_cliConnP && g_cliConn) g_cliConnP->push('C', cmd); }
static void cliProc() {
    remWsa(); int fails = 0;
    while (g_cliRun) {
        remSetTxt(g_cliInfo, W(L"%s:%.0f : connexion…", widen(g_cliHost).c_str(), g_cliPort));
        addrinfoW hints = {}, *res = nullptr; hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM; hints.ai_protocol = IPPROTO_TCP;
        SOCKET s = INVALID_SOCKET;
        if (GetAddrInfoW(widen(g_cliHost).c_str(), W(L"%.0f", g_cliPort).c_str(), &hints, &res) == 0) {
            for (addrinfoW* a = res; a && s == INVALID_SOCKET; a = a->ai_next) { SOCKET t = socket(a->ai_family, a->ai_socktype, a->ai_protocol); if (t == INVALID_SOCKET) continue; u_long nb = 1; ioctlsocket(t, FIONBIO, &nb); connect(t, a->ai_addr, (int)a->ai_addrlen);
                fd_set wf, ef; FD_ZERO(&wf); FD_ZERO(&ef); FD_SET(t, &wf); FD_SET(t, &ef); timeval tv = { 3, 0 }; if (select(0, nullptr, &wf, &ef, &tv) > 0 && FD_ISSET(t, &wf)) s = t; else closesocket(t); }
            FreeAddrInfoW(res);
        }
        if (s == INVALID_SOCKET) { fails++; remSetTxt(g_cliInfo, W(L"%s:%.0f : serveur injoignable (nouvel essai dans 3 s)", widen(g_cliHost).c_str(), g_cliPort)); for (int i = 0; i < 30 && g_cliRun; i++) Sleep(100); continue; }
        RemConn c; c.s = s; remNonBlock(s); bool ok = false, refused = false; char t; std::string d; bool bad; DWORD t0 = GetTickCount(); std::string nonceS, nonceC;
        while (g_cliRun && GetTickCount() - t0 < 6000) { if (!c.pump(20)) break; if (c.next(t, d, bad)) {
                if (t == 'H') { std::string nonce; size_t a = d.find(' '), b = a == std::string::npos ? a : d.find(' ', a + 1); if (b != std::string::npos) { size_t e = d.find(' ', b + 1); nonce = d.substr(b + 1, e == std::string::npos ? std::string::npos : e - b - 1); } nonceS = nonce; nonceC = remNonce(); c.push('U', remSha256Hex(nonce + g_cliPass) + " " + nonceC); }
                else if (t == 'O') { ok = !nonceC.empty() && c.aead.init(g_cliPass, nonceS, nonceC, false); if (!ok) remSetTxt(g_cliInfo, trw(L"Serveur ColibrinanoLink trop ancien ou chiffrement indisponible")), refused = true; break; } else if (t == 'E') { refused = true; remSetTxt(g_cliInfo, trw(L"Serveur : ") + trMsg(widen(d))); break; } } if (bad) break; }
        if (!ok) { c.close(); if (!refused) remSetTxt(g_cliInfo, W(L"%s : pas de réponse du serveur ColibrinanoLink", widen(g_cliHost).c_str())); for (int i = 0; i < (refused ? 100 : 30) && g_cliRun; i++) Sleep(100); continue; }
        fails = 0; { std::lock_guard<std::mutex> l(g_cliMu); g_cliConnP = &c; g_cliConn = true; } g_cliRs = RemRs(); g_rx.audio.clear();
        g_cliReset = true; remSetTxt(g_cliInfo, W(L"Connecté à %s (chiffré)", widen(g_cliHost).c_str())); g_cliOptDirty = true; RemAdpcm micAdp;
        DWORD tPing = GetTickCount(), tRate = GetTickCount(); uint64_t b0 = 0;
        while (g_cliRun) {
            if (!c.pump(4)) break;
            while (c.next(t, d, bad)) {
                if (t == 'A') cliAudio(d, false); else if (t == 'B') cliAudio(d, true);
                else if (t == 'S') { std::lock_guard<std::mutex> l(g_cliMu); g_cliState = d; g_cliStateNew = true; }
                else if (t == 'L' && d.size() >= 14) { float sm, pk, pp; memcpy(&sm, d.data(), 4); memcpy(&pk, d.data() + 4, 4); memcpy(&pp, d.data() + 8, 4); g_rx.sMeterDb = sm; g_rx.peakDb = pk; g_rx.pepDb = pp;
                    int W_ = (unsigned char)d[12] | ((unsigned char)d[13] << 8); if ((int)d.size() >= 14 + W_) { std::vector<float> ln(W_); for (int x = 0; x < W_; x++) { int o = (unsigned char)d[14 + x]; ln[x] = o == 0 ? -200.f : (float)(o * 0.75 - 180.0); } std::lock_guard<std::mutex> l(g_cliMu); g_cliLine.swap(ln); g_cliLineNew = true; } }
                else if (t == 'T') { std::lock_guard<std::mutex> l(g_cliMu); g_cliMsg = trMsg(widen(d)); }
                else if (t == 'E') { std::lock_guard<std::mutex> l(g_cliMu); g_cliMsg = trw(L"Serveur : ") + trMsg(widen(d)); }
            }
            if (bad) break;
            { std::vector<float> mb; { std::lock_guard<std::mutex> l(g_cliMicMu); mb.swap(g_cliMicBuf); } if (!mb.empty() && g_cliPtt) { int mr = g_cliMicDecRate / g_cliMicDec.D; if (g_cliAudio >= 1) { std::vector<short> s16(mb.size()); for (size_t i = 0; i < mb.size(); i++) s16[i] = (short)lrintf(std::max(-1.f, std::min(1.f, mb[i])) * 32767.f); c.push('J', remAdpcmEnc(micAdp, mr, s16)); } else { std::string k; remPut32(k, (uint32_t)mr); k += remPcm16(mb); c.push('K', k); } } }
            if (g_cliOptDirty.exchange(false)) c.push('C', "opt audio " + std::to_string(g_cliAudio) + "\nopt fps " + std::to_string(g_cliFps));
            DWORD now = GetTickCount(); if (now - tPing >= (g_cliPtt ? 200u : 2000u)) { tPing = now; c.push('C', "ping"); }
            if (now - tRate >= 2000) { uint64_t b = c.rxBytes.load(); g_cliKbps = (b - b0) * 8.0 / (now - tRate); b0 = b; tRate = now; }
        }
        { std::lock_guard<std::mutex> l(g_cliMu); g_cliConn = false; g_cliConnP = nullptr; } c.close();
        remSetTxt(g_cliInfo, W(L"%s : liaison perdue, reconnexion…", widen(g_cliHost).c_str())); { std::lock_guard<std::mutex> l(g_cliMu); g_cliLine.clear(); g_cliLineNew = true; }
        for (int i = 0; i < 10 && g_cliRun; i++) Sleep(100);
    }
}
static void cliMicOn(bool on) {
    if (on) { g_cliMic.devId = g_cliMicDev; g_cliMic.cb = [](const float* x, int n, int rate) {
            static int lastMode = -1; if (rate != g_cliMicDecRate || g_cliAudio != lastMode) { g_cliMicDecRate = rate; lastMode = g_cliAudio; g_cliMicDec.init(rate, (rate >= 32000 ? 2 : 1) * (g_cliAudio == 2 ? 2 : 1)); }
            std::lock_guard<std::mutex> l(g_cliMicMu); double y; for (int i = 0; i < n; i++) if (g_cliMicDec.run(x[i], y)) g_cliMicBuf.push_back((float)y); if (g_cliMicBuf.size() > 48000) g_cliMicBuf.clear(); };
        { std::lock_guard<std::mutex> l(g_cliMicMu); g_cliMicBuf.clear(); } g_cliMic.start(); }
    else g_cliMic.stop();
}
static std::wstring cliPre() { return trw(L"Distant") + L" : "; }   // 1.68 : debut des etats du client distant, traduit
static bool remClientStart() {
    std::string err; g_aud.devId = g_audioDev;
    if (!g_aud.start(&g_rx.audio, err, g_audioExcl)) { g_status = trw(L"Erreur audio : ") + trMsg(widen(err)); return false; }
    g_rx.audioRate = g_aud.rate; g_rx.audio.clear(); int framesPer = (int)(g_aud.periodMs * g_aud.rate / 1000.0 + 0.5);
    g_aud.cushionPeriods = g_aud.exclusiveMode ? 1.0 : 1.5; g_rx.audioFillTarget = framesPer / 2 + 70; g_aud.keepFrames = framesPer + 120;
    g_aud.dropAbove = g_rx.audioFillTarget.load() + (int)(g_aud.rate * 0.40);   // la file du son distant garde ~50 ms de reserve contre la gigue du reseau
    if (!g_cliActive) { g_cliLocal = remGetAll(); g_cliActive = true; }
    g_cliRun = true; g_cliThr = std::thread(cliProc);
    g_running = true; g_runStart = GetTickCount(); g_baseSet = true; g_status = cliPre() + W(L"connexion au serveur %s", widen(g_cliHost).c_str());
    return true;
}
static void remClientStop() {
    if (!g_cliRun && !g_cliThr.joinable()) return;
    if (g_cliPtt) { cliSend("ptt 0"); Sleep(100); } g_cliPtt = false; cliMicOn(false);
    g_cliRun = false; if (g_cliThr.joinable()) g_cliThr.join();
    if (g_cliActive) { remSetAll(g_cliLocal); g_cliActive = false; g_cliLocal.clear(); g_hrlConn = false; g_txOn = false; layoutAll(); }
}
static void cliPtt(bool on) {
    if (!g_cliConn) { g_status = L"Distant : pas de liaison avec le serveur"; return; }
    g_cliPtt = on; cliMicOn(on); cliSend(on ? "ptt 1" : "ptt 0"); g_status = on ? L"PTT distant : émission demandée" : L"PTT distant : retour en réception";
}
static bool remPtt() { if (g_source != 4) return false; cliPtt(!(g_txOn.load() || g_cliPtt)); return true; }
static bool remButton(int id) {   // client : true = bouton traite ici (envoye au serveur ou refuse)
    if (g_source != 4) return false;
    if (id == B_PTT) { remPtt(); return true; }
    if (id == B_IMD3 || id == B_RECIQ || id == B_IF) { g_status = L"Non disponible en mode distant (à faire sur le PC de la station)"; return true; }
    if (remBtnAllowed(id)) { cliSend("btn " + std::to_string(id)); return true; }
    return false;
}
static void remLine(int W_) {
    std::vector<float> ln; { std::lock_guard<std::mutex> l(g_cliMu); ln = g_cliLine; }
    g_line.assign(W_, -200.f); if (ln.empty()) return; int n = (int)ln.size();
    for (int x = 0; x < W_; x++) { int a = (int)((double)x * n / W_), b = std::max(a + 1, (int)((double)(x + 1) * n / W_)); float m = -200.f; for (int i = a; i < b && i < n; i++) m = std::max(m, ln[i]); g_line[x] = m; }
}
static void cliTick() {
    DWORD now = GetTickCount(); auto& vs = remVars();
    { std::wstring m; { std::lock_guard<std::mutex> l(g_cliMu); m.swap(g_cliMsg); } if (!m.empty()) g_status = m; }
    if (!g_cliConn) { static DWORD tI = 0; if (now - tI > 500) { tI = now; g_status = cliPre() + remGetTxt(g_cliInfo); } return; }
    if (g_cliReset.exchange(false)) { g_cliLast.clear(); g_cliHold.clear(); g_cliNotchKnown = false; }
    // 1) changements faits ici (boutons, reglettes, molette, clavier, fenetres) -> serveur
    { std::string nt = remNotchText(); if (g_cliNotchKnown && nt != g_cliNotchLast) { cliSend("notches " + nt); g_cliNotchLast = nt; g_cliHold["notches"] = now + 900; } }
    for (auto& r : vs) { if (!r.up) continue; auto it = g_cliLast.find(r.k); if (it == g_cliLast.end()) continue; double cur = r.get(); if (cur != it->second) { char b[96]; sprintf_s(b, "set %s %.12g", r.k, cur); cliSend(b); it->second = cur; g_cliHold[r.k] = now + 900; } }
    // 2) etat du serveur -> ici
    std::string st; { std::lock_guard<std::mutex> l(g_cliMu); if (g_cliStateNew) { st = g_cliState; g_cliStateNew = false; } }
    if (!st.empty()) {
        std::map<std::string, double> mv; std::string notchTxt; bool hasNotch = false; size_t q = 0; while (q < st.size()) { size_t e = st.find('\n', q); std::string ln = st.substr(q, e == std::string::npos ? std::string::npos : e - q); q = e == std::string::npos ? st.size() : e + 1; size_t eq = ln.find('='); if (eq == std::string::npos) continue; std::string k = ln.substr(0, eq); if (k == "notches") { hasNotch = true; notchTxt = ln.substr(eq + 2); } else mv[k] = atof(ln.c_str() + eq + 1); }
        if (hasNotch) { auto h = g_cliHold.find("notches"); if (!(h != g_cliHold.end() && (long)(now - h->second) < 0)) { if (notchTxt != remNotchText()) remNotchSet(notchTxt); g_cliNotchLast = remNotchText(); g_cliNotchKnown = true; } }
        int oldMode = g_rx.mode.load(); double oldRx = g_rxHz, oldLo = g_lo; int oldRate = g_rateCode, oldFft = g_fftN, oldWin = g_winType;
        for (auto& r : vs) { auto it = mv.find(r.k); if (it == mv.end()) continue; if (r.up) { auto h = g_cliHold.find(r.k); if (h != g_cliHold.end() && (long)(now - h->second) < 0) continue; }
            if (r.get() != it->second) r.raw(it->second); g_cliLast[r.k] = r.get(); }
        if (g_rx.mode.load() != oldMode || g_rateCode != oldRate) layoutAll();
        if (g_fftN != oldFft || g_winType != oldWin) { applyFft(); applyAfFft(); }
        if (g_rxHz != oldRx || g_lo != oldLo || g_rateCode != oldRate) { double span = viewFs() / g_zoom; if (!g_specFixed) g_viewC = (g_zoom == 1) ? viewHome() : g_rxHz; else if (g_zoom == 1) g_viewC = viewHome(); else if (fabs(g_rxHz - g_viewC) > 0.40 * span) g_viewC = g_rxHz; }
        { static DWORD tp = 0; if (g_cliPtt && !g_txOn.load()) { if (!tp) tp = now; if (now - tp > 3000) { g_cliPtt = false; cliMicOn(false); cliSend("ptt 0"); tp = 0; } } else tp = 0; }   // le poste ne passe pas en emission dans les 3 s (ou repasse en reception) : PTT distant relache
    }
    // 3) vue du spectre demandee au serveur
    { int W_ = R_spec.right - R_spec.left; double span = viewFs() / g_zoom; static std::string lastV; char b[128]; sprintf_s(b, "view %.3f %.3f %d %d", g_viewC, span, W_, g_peakHold ? 1 : 0); if (lastV != b || now % 2000 < 40) { lastV = b; cliSend(b); } }
    { static DWORD tI = 0; if (now - tI > 1000) { tI = now; std::wstring m = cliPre() + W(L"connecté à %s  (%.0f kbit/s)", widen(g_cliHost).c_str(), g_cliKbps); if (g_cliMic.run && !g_cliMic.err.empty()) m += L"  —  " + g_cliMic.err; if (g_status.rfind(L"Distant : ", 0) == 0 || g_status.rfind(cliPre(), 0) == 0 || g_status.empty()) g_status = m; } }
}
static std::wstring remTitle() {
    if (g_source == 4) return L"  |  " + trw(L"Distant") + L" : " + (g_cliConn ? widen(g_cliHost) : trw(L"non connecté"));
    if (g_srvOn) return L"  |  " + trw(L"Serveur") + L" : " + (g_srvSession ? remGetTxt(g_srvPeer) : trw(L"en attente")) + (g_srvPttRemote ? W(trw(L" (PTT distant, micro %.0f ko)").c_str(), g_srvMicBytes.load() / 1024.0) : L"");
    return L"";
}
static void remSrvToggle(); static void essSet(bool on, int ex, int ey);
static void remTick() { srvTick(); if (g_source == 4 && g_running) cliTick();
    static DWORD t0 = GetTickCount(); static bool tst = GetEnvironmentVariableW(L"COLIBRI_TESTPORT", nullptr, 0) > 0; if (tst && GetTickCount() - t0 > 3000) { tst = false; remSrvToggle(); }   // essais : active le serveur comme le menu
    static bool tess = GetEnvironmentVariableW(L"COLIBRI_TESTESS", nullptr, 0) > 0; if (tess && GetTickCount() - t0 > 5000) { tess = false; essSet(!g_ess, INT_MIN, INT_MIN); }   // essais : bascule l affichage essentiel comme le menu
    // essais : COLIBRI_REMSET="cle=valeur;..." applique ces reglages 8 s apres le lancement (comme un clic) ; COLIBRI_REMDUMP=fichier ecrit toutes les valeurs toutes les 2 s
    static std::string setS = [] { char b[4096] = {}; GetEnvironmentVariableA("COLIBRI_REMSET", b, sizeof b); return std::string(b); }();
    if (!setS.empty() && GetTickCount() - t0 > 8000) { std::string s = setS; setS.clear(); size_t p = 0;
        while (p < s.size()) { size_t e = s.find(';', p); if (e == std::string::npos) e = s.size(); std::string kv = s.substr(p, e - p); p = e + 1; size_t q = kv.find('='); if (q == std::string::npos) continue;
            std::string k = kv.substr(0, q), v = kv.substr(q + 1); if (k == "notches") { remNotchSet(v); continue; } for (auto& r : remVars()) if (k == r.k) r.apply(atof(v.c_str())); } }
    static std::string dumpF = [] { char b[MAX_PATH] = {}; GetEnvironmentVariableA("COLIBRI_REMDUMP", b, sizeof b); return std::string(b); }();
    static DWORD tD = 0; if (!dumpF.empty() && GetTickCount() - tD > 2000) { tD = GetTickCount(); std::string o = "notches=" + remNotchText() + "\n"; char b[160];
        for (auto& r : remVars()) { sprintf_s(b, "%s=%.12g\n", r.k, r.get()); o += b; } FILE* fp = nullptr; if (fopen_s(&fp, dumpF.c_str(), "wb") == 0 && fp) { fwrite(o.data(), 1, o.size(), fp); fclose(fp); } }
}
static void remInit() { static bool done = false; if (done) return; done = true; CreateThread(nullptr, 0, srvProc, nullptr, 0, nullptr); }
static void remShutdown() { if (g_srvPttRemote) { g_pttReq = 0; g_srvPttRemote = false; } srvMicStop(); remClientStop(); g_remRun = false; }

// ---------------- fenetres de reglage ----------------
static std::wstring remLocalIps() {   // adresses IPv4 de ce PC (reseau local), pour les saisir sur le client
    remWsa(); char hn[256] = {}; if (gethostname(hn, sizeof hn) != 0) return L"?"; addrinfo hints = {}, *res = nullptr; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    std::wstring out; if (getaddrinfo(hn, nullptr, &hints, &res) == 0) { for (addrinfo* a = res; a; a = a->ai_next) { char b[64] = {}; inet_ntop(AF_INET, &((sockaddr_in*)a->ai_addr)->sin_addr, b, sizeof b); std::wstring w = widen(b); if (w.rfind(L"127.", 0) == 0 || w.rfind(L"169.254.", 0) == 0 || out.find(w) != std::wstring::npos) continue; if (!out.empty()) out += L"   "; out += w; } freeaddrinfo(res); }
    return out.empty() ? L"?" : out;
}
static bool remSrvOn() { return g_srvOn; }
static void openRemoteServer();
static bool remPortCheck(double& port) {   // port pris par un autre programme : le dire et proposer le premier port libre au-dessus ; faux = serveur non active
    if ((int)port == g_srvListenPort.load() || remPortFree((int)port)) return true;
    int fr = 0; for (int p = (int)port + 1; p < (int)port + 200 && p <= 65535; p++) if (remPortFree(p)) { fr = p; break; }
    std::wstring m = W(trw(L"Le port %.0f est déjà utilisé par un autre programme.").c_str(), port);
    if (!fr) { MessageBoxW(g_hwnd, (m + L"\n\n" + trw(L"Choisissez un autre port dans la fenêtre Serveur distant.")).c_str(), L"Serveur distant", MB_OK | MB_ICONWARNING); return false; }
    if (MessageBoxW(g_hwnd, (m + L"\n\n" + W(trw(L"Utiliser le port libre %d ? (à reporter aussi sur l'autre appareil)").c_str(), fr)).c_str(), L"Serveur distant", MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    port = fr; return true;
}
static void remSrvToggle() {   // Options > « Serveur distant activé » : sans mot de passe, la fenetre de reglage s ouvre
    if (g_srvOn) { g_srvOn = false; remSave(); g_status = trw(L"Serveur distant désactivé"); return; }
    if (g_srvPass.empty()) { openRemoteServer(); return; }
    if (!remPortCheck(g_srvPort)) return;   // port occupe : proposer un port libre
    g_srvOn = true; remSave(); remInit(); g_status = trw(L"Serveur distant activé") + W(L" (port %.0f)", g_srvPort);
}
// ---------------- 1.44 : recherche des appareils du reseau local (loupe a cote de « Adresse du PC serveur ») ----------------
// ping (ICMP), ARP (repond meme si le pare-feu bloque le ping), nom (DNS / NetBIOS), port du serveur ouvert ; progression, arret a tout moment
struct LanHost { uint32_t ip = 0; std::wstring name, detail; };
struct LanScan {
    std::atomic<bool> stop{false}; std::atomic<int> next{0}, done{0}, running{0};
    std::vector<uint32_t> targets; std::vector<uint32_t> own, gw; std::vector<std::pair<uint32_t, uint32_t>> nets;   // adresses en ordre hote ; reseaux (adresse, masque)
    int port = 7830; bool kiwi = false; std::mutex mu; std::vector<LanHost> found;   // kiwi : seuls les KiwiSDR (page /status) sont gardes
};
static std::wstring lanIpTxt(uint32_t ip) { return W(L"%u.%u.%u.%u", (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255); }
static std::wstring lanNbName(uint32_t ip, std::wstring& group, std::wstring& mac) {   // nom NetBIOS (PC Windows, NAS...) : requete NBSTAT sur le port UDP 137
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (s == INVALID_SOCKET) return L"";
    unsigned char q[50] = { 0x12, 0x34, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0x20, 'C', 'K' }; for (int i = 15; i < 45; i++) q[i] = 'A'; q[45] = 0; q[46] = 0; q[47] = 0x21; q[48] = 0; q[49] = 1;
    sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_port = htons(137); a.sin_addr.s_addr = htonl(ip); sendto(s, (const char*)q, 50, 0, (sockaddr*)&a, sizeof a);
    fd_set rs; FD_ZERO(&rs); FD_SET(s, &rs); timeval tv = { 0, 600000 }; std::wstring name; unsigned char b[1024];
    if (select(0, &rs, nullptr, nullptr, &tv) == 1) { int n = recv(s, (char*)b, sizeof b, 0);
        if (n > 57) { int cnt = b[56], p = 57;
            for (int i = 0; i < cnt && p + 18 <= n; i++, p += 18) { char nm[16] = {}; memcpy(nm, b + p, 15); for (int k = 14; k >= 0 && nm[k] == ' '; k--) nm[k] = 0; unsigned char suf = b[p + 15]; bool grp = (b[p + 16] & 0x80) != 0;
                if (suf == 0 && !grp && name.empty()) name = widen(nm); else if (suf == 0 && grp && group.empty()) group = widen(nm); }
            if (p + 6 <= n) { wchar_t m[32]; swprintf(m, 32, L"%02X-%02X-%02X-%02X-%02X-%02X", b[p], b[p + 1], b[p + 2], b[p + 3], b[p + 4], b[p + 5]); if (wcscmp(m, L"00-00-00-00-00-00")) mac = m; } } }
    closesocket(s); return name;
}
static bool lanPortOpen(uint32_t ip, int port) {   // connexion TCP tentee 0,5 s puis refermee aussitot (rien n'est envoye)
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == INVALID_SOCKET) return false; u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
    sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(ip); connect(s, (sockaddr*)&a, sizeof a);
    fd_set ws, es; FD_ZERO(&ws); FD_SET(s, &ws); FD_ZERO(&es); FD_SET(s, &es); timeval tv = { 0, 500000 }; bool ok = select(0, nullptr, &ws, &es, &tv) == 1 && FD_ISSET(s, &ws);
    closesocket(s); return ok;
}
static std::wstring lanKiwi(uint32_t ip, int port) {   // KiwiSDR : lit sa page d'etat /status (nom, modele, auditeurs) ; vide = pas un KiwiSDR
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == INVALID_SOCKET) return L""; u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
    sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(ip); connect(s, (sockaddr*)&a, sizeof a);
    fd_set ws; FD_ZERO(&ws); FD_SET(s, &ws); timeval tv = { 0, 600000 }; if (select(0, nullptr, &ws, nullptr, &tv) != 1) { closesocket(s); return L""; }
    nb = 0; ioctlsocket(s, FIONBIO, &nb); DWORD to = 1500; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
    const char rq[] = "GET /status HTTP/1.0\r\nUser-Agent: ColibrinanoLink\r\n\r\n"; send(s, rq, (int)sizeof rq - 1, 0);
    std::string r; char b[2048]; for (int i = 0; i < 16; i++) { int n = recv(s, b, sizeof b, 0); if (n <= 0) break; r.append(b, n); if (r.size() > 16384) break; } closesocket(s);
    auto val = [&](const char* k) { std::string key = std::string("\n") + k + "="; size_t q = r.find(key); if (q == std::string::npos) return std::string(); q += key.size(); size_t e = r.find_first_of("\r\n", q); return r.substr(q, e == std::string::npos ? std::string::npos : e - q); };
    std::string hw = val("sdr_hw"); if (hw.find("KiwiSDR") == std::string::npos) return L"";
    { size_t c = 0; while (c < hw.size() && (unsigned char)hw[c] < 0x80) c++; hw = hw.substr(0, c); while (!hw.empty() && hw.back() == ' ') hw.pop_back(); }
    std::string nm = val("name"), us = val("users"), um = val("users_max"); std::wstring d = widen(hw); if (!nm.empty()) d += L"   ·   " + widen(nm.size() > 70 ? nm.substr(0, 67) + "..." : nm);
    if (!um.empty()) d += W(trw(L"   ·   auditeurs %s / %s").c_str(), widen(us).c_str(), widen(um).c_str()); return d;
}
static DWORD WINAPI lanWorker(LPVOID p) {
    std::shared_ptr<LanScan>* hold = (std::shared_ptr<LanScan>*)p; std::shared_ptr<LanScan> S = *hold; delete hold;
    HANDLE ic = IcmpCreateFile();
    for (;;) { int i = S->next++; if (i >= (int)S->targets.size() || S->stop) break; uint32_t ip = S->targets[i];
        bool own = std::find(S->own.begin(), S->own.end(), ip) != S->own.end(), isGw = std::find(S->gw.begin(), S->gw.end(), ip) != S->gw.end();
        bool alive = own; int ms = -1; std::wstring mac;
        if (!own && ic != INVALID_HANDLE_VALUE) { char data[8] = "colibri"; unsigned char rep[sizeof(ICMP_ECHO_REPLY) + 64]; IPAddr dst = htonl(ip);
            if (IcmpSendEcho(ic, dst, data, 8, nullptr, rep, sizeof rep, 500) > 0 && ((ICMP_ECHO_REPLY*)rep)->Status == IP_SUCCESS) { alive = true; ms = (int)((ICMP_ECHO_REPLY*)rep)->RoundTripTime; } }
        if (!own && !S->stop) { ULONG m[2] = {}, len = 6; if (SendARP(htonl(ip), 0, m, &len) == NO_ERROR && len == 6) { unsigned char* c = (unsigned char*)m; wchar_t t[32]; swprintf(t, 32, L"%02X-%02X-%02X-%02X-%02X-%02X", c[0], c[1], c[2], c[3], c[4], c[5]); mac = t; alive = true; } }
        if (alive && !S->stop) {
            LanHost h; h.ip = ip; std::wstring grp, nbMac; h.name = lanNbName(ip, grp, nbMac); if (mac.empty()) mac = nbMac;
            if (h.name.empty() && !S->stop) { sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(ip); wchar_t hn[NI_MAXHOST] = {}; if (GetNameInfoW((sockaddr*)&a, sizeof a, hn, NI_MAXHOST, nullptr, 0, NI_NAMEREQD) == 0) h.name = hn; }
            std::wstring kw; if (S->kiwi) { kw = S->stop ? L"" : lanKiwi(ip, S->port); if (kw.empty()) { S->done++; continue; } }   // recherche des KiwiSDR : les autres appareils ne sont pas listes
            bool srv = !S->kiwi && !S->stop && lanPortOpen(ip, S->port);
            std::wstring d; auto add = [&](const std::wstring& t) { if (t.empty()) return; if (!d.empty()) d += L"   ·   "; d += t; };
            add(kw); if (srv) add(W(trw(L"port %d ouvert : serveur ColibrinanoLink probable").c_str(), S->port));
            if (own) add(trw(L"ce PC")); if (isGw) add(trw(L"passerelle (box / routeur)"));
            if (!grp.empty()) add(trw(L"groupe ") + grp); if (ms >= 0) add(W(L"ping %d ms", ms)); else if (!own) add(trw(L"ne répond pas au ping (pare-feu)"));
            if (!mac.empty()) { add(L"MAC " + mac); unsigned b0 = wcstoul(mac.substr(0, 2).c_str(), nullptr, 16); std::wstring o = mac.substr(0, 8);
                if (o == L"B8-27-EB" || o == L"DC-A6-32" || o == L"D8-3A-DD" || o == L"E4-5F-01" || o == L"2C-CF-67" || o == L"28-CD-C1") add(L"Raspberry Pi");
                else if (o == L"00-50-56" || o == L"00-0C-29" || o == L"00-05-69") add(trw(L"VMware (carte réseau virtuelle)"));
                else if (o == L"00-15-5D") add(trw(L"Hyper-V (carte réseau virtuelle)"));
                else if (b0 & 2) add(trw(L"adresse MAC privée (smartphone, tablette ?)")); }
            h.detail = d; std::lock_guard<std::mutex> lk(S->mu); S->found.push_back(h); }
        S->done++; }
    if (ic != INVALID_HANDLE_VALUE) IcmpCloseHandle(ic);
    S->running--; return 0;
}
static void lanPrepare(LanScan& S) {   // reseaux IPv4 des cartes actives : on balaie le /24 de chaque adresse (celles qui ont une passerelle d'abord)
    ULONG sz = 32768; std::vector<unsigned char> buf(sz); IP_ADAPTER_ADDRESSES* aa = (IP_ADAPTER_ADDRESSES*)buf.data();
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_ANYCAST, nullptr, aa, &sz) == ERROR_BUFFER_OVERFLOW) { buf.resize(sz); aa = (IP_ADAPTER_ADDRESSES*)buf.data(); if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr, aa, &sz) != NO_ERROR) return; }
    std::vector<std::pair<uint32_t, uint32_t>> withGw, noGw;
    for (IP_ADAPTER_ADDRESSES* a = aa; a; a = a->Next) { if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue; bool hasGw = false;
        for (IP_ADAPTER_GATEWAY_ADDRESS_LH* g = a->FirstGatewayAddress; g; g = g->Next) if (g->Address.lpSockaddr->sa_family == AF_INET) { uint32_t v = ntohl(((sockaddr_in*)g->Address.lpSockaddr)->sin_addr.s_addr); if (v) { S.gw.push_back(v); hasGw = true; } }
        for (IP_ADAPTER_UNICAST_ADDRESS* u = a->FirstUnicastAddress; u; u = u->Next) { if (u->Address.lpSockaddr->sa_family != AF_INET) continue; uint32_t v = ntohl(((sockaddr_in*)u->Address.lpSockaddr)->sin_addr.s_addr);
            if ((v >> 24) == 127 || (v >> 16) == 0xA9FE) continue; S.own.push_back(v); int pl = std::max(24, (int)u->OnLinkPrefixLength); if (pl > 30) continue; uint32_t mask = 0xFFFFFFFFu << (32 - pl);
            auto net = std::make_pair(v & mask, mask); auto& L = hasGw ? withGw : noGw; if (std::find(L.begin(), L.end(), net) == L.end()) L.push_back(net); } }
    for (auto* L : { &withGw, &noGw }) for (auto& n : *L) { if (std::find(S.nets.begin(), S.nets.end(), n) != S.nets.end()) continue; S.nets.push_back(n); for (uint32_t ip = n.first + 1; ip < (n.first | ~n.second); ip++) S.targets.push_back(ip); }
}
struct LanUi { std::shared_ptr<LanScan> S; HWND list = nullptr, prog = nullptr, stat = nullptr, bStop = nullptr; size_t shown = 0; bool done = false, ok = false, kiwi = false; std::string ip; };
enum { LAN_LIST = 300, LAN_STOP, LAN_CLOSE };
static void lanStart(LanUi* u, int port) {
    bool kw = u->kiwi; u->S = std::make_shared<LanScan>(); u->S->port = port; u->S->kiwi = kw; lanPrepare(*u->S); remWsa(); u->shown = 0; ListView_DeleteAllItems(u->list);
    SendMessageW(u->prog, PBM_SETRANGE32, 0, std::max(1, (int)u->S->targets.size())); SendMessageW(u->prog, PBM_SETPOS, 0, 0);
    int n = std::min(160, std::max(1, (int)u->S->targets.size())); u->S->running = n;
    for (int i = 0; i < n; i++) { HANDLE t = CreateThread(nullptr, 128 * 1024, lanWorker, new std::shared_ptr<LanScan>(u->S), STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr); if (t) CloseHandle(t); else u->S->running--; }
    SetWindowTextW(u->bStop, trw(L"Arrêter la recherche").c_str()); EnableWindow(u->bStop, TRUE);
}
static LRESULT CALLBACK LanProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    LanUi* u = (LanUi*)GetWindowLongPtrW(h, GWLP_USERDATA); if (!u) return DefWindowProcW(h, m, wp, lp);
    switch (m) {
    case WM_TIMER: {
        LanScan& S = *u->S; std::vector<LanHost> nw; { std::lock_guard<std::mutex> lk(S.mu); for (size_t i = u->shown; i < S.found.size(); i++) nw.push_back(S.found[i]); u->shown = S.found.size(); }
        for (auto& x : nw) { int cnt = ListView_GetItemCount(u->list), pos = cnt; for (int i = 0; i < cnt; i++) { LVITEMW it = {}; it.mask = LVIF_PARAM; it.iItem = i; ListView_GetItem(u->list, &it); if ((uint32_t)it.lParam > x.ip) { pos = i; break; } }
            std::wstring t = lanIpTxt(x.ip); LVITEMW it = {}; it.mask = LVIF_TEXT | LVIF_PARAM; it.iItem = pos; it.pszText = (LPWSTR)t.c_str(); it.lParam = (LPARAM)x.ip; int r = ListView_InsertItem(u->list, &it);
            std::wstring nm = x.name.empty() ? trw(L"(sans nom)") : x.name; ListView_SetItemText(u->list, r, 1, (LPWSTR)nm.c_str()); ListView_SetItemText(u->list, r, 2, (LPWSTR)x.detail.c_str()); }
        int tot = (int)S.targets.size(), dn = std::min(tot, S.done.load()); SendMessageW(u->prog, PBM_SETPOS, dn, 0); bool fin = S.running.load() == 0;
        std::wstring st = tot == 0 ? trw(L"Aucun réseau local trouvé (carte réseau active ?)") : fin ? (S.stop ? W(trw(L"Recherche arrêtée : %d appareil(s) trouvé(s) sur %d adresses essayées.").c_str(), ListView_GetItemCount(u->list), dn) : W(trw(L"Recherche terminée : %d appareil(s) trouvé(s) sur %d adresses.").c_str(), ListView_GetItemCount(u->list), tot))
            : W(trw(L"Recherche en cours : %d / %d adresses, %d appareil(s) trouvé(s)…").c_str(), dn, tot, ListView_GetItemCount(u->list));
        wchar_t o[256] = {}; GetWindowTextW(u->stat, o, 256); if (st != o) SetWindowTextW(u->stat, st.c_str());
        if (fin) { std::wstring bt = trw(L"Relancer la recherche"); wchar_t ob[64] = {}; GetWindowTextW(u->bStop, ob, 64); if (bt != ob) { SetWindowTextW(u->bStop, bt.c_str()); EnableWindow(u->bStop, TRUE); } }
        return 0; }
    case WM_NOTIFY: { NMHDR* nh = (NMHDR*)lp; if (nh->idFrom == LAN_LIST && (nh->code == NM_CLICK || nh->code == NM_DBLCLK)) { int i = ((NMITEMACTIVATE*)lp)->iItem; if (i >= 0) { LVITEMW it = {}; it.mask = LVIF_PARAM; it.iItem = i; ListView_GetItem(u->list, &it);
            std::wstring t = lanIpTxt((uint32_t)it.lParam); u->ip.assign(t.begin(), t.end()); u->ok = true; u->done = true; } return 0; } break; }
    case WM_COMMAND:
        if (LOWORD(wp) == LAN_STOP) { if (u->S->running.load() > 0) { u->S->stop = true; EnableWindow(u->bStop, FALSE); } else { int port = u->S->port; lanStart(u, port); } return 0; }
        if (LOWORD(wp) == LAN_CLOSE || LOWORD(wp) == IDCANCEL) { u->done = true; return 0; }
        break;
    case WM_CLOSE: u->done = true; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static bool remScanLan(HWND parent, int port, std::string& outIp, bool kiwi) {   // renvoie vrai si une ligne a ete cliquee (outIp = son adresse)
    static bool reg = false; if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = LanProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLLanScan"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS }; InitCommonControlsEx(&ic);
    LanUi u; u.kiwi = kiwi; RECT pr = { 0, 0, 800, 600 }; if (parent) GetWindowRect(parent, &pr); RECT wr = { 0, 0, 860, 520 }; AdjustWindowRect(&wr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top; RECT wa = monWork(parent); int wx = std::max((int)wa.left, std::min((int)wa.right - ww, (int)(pr.left + 40))), wy = std::max((int)wa.top, std::min((int)wa.bottom - wh, (int)(pr.top + 60)));
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CLLanScan", trw(kiwi ? L"Recherche des KiwiSDR du réseau local" : L"Recherche des appareils du réseau local").c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, wx, wy, ww, wh, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    HFONT f = (HFONT)SendMessageW(parent, WM_GETFONT, 0, 0); { LOGFONTW l = {}; l.lfHeight = -15; wcscpy_s(l.lfFaceName, L"Segoe UI"); l.lfQuality = CLEARTYPE_QUALITY; f = CreateFontIndirectW(&l); }
    auto mk = [&](HWND c) { SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE); return c; };
    u.stat = mk(CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT, 12, 10, 836, 22, h, nullptr, nullptr, nullptr));
    u.prog = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 12, 36, 836, 18, h, nullptr, nullptr, nullptr);
    u.list = mk(CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 12, 62, 836, 346, h, (HMENU)LAN_LIST, nullptr, nullptr));
    ListView_SetExtendedListViewStyle(u.list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_LABELTIP | LVS_EX_INFOTIP);
    { const wchar_t* cn[] = { L"Adresse IP", L"Nom", L"Détail" }; int cw[] = { 120, 200, 490 }; for (int i = 0; i < 3; i++) { std::wstring t = trw(cn[i]); LVCOLUMNW c = {}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)t.c_str(); c.cx = cw[i]; ListView_InsertColumn(u.list, i, &c); } }
    mk(CreateWindowW(L"STATIC", trw(kiwi ? L"Cliquez sur un KiwiSDR pour placer son adresse. Aucun KiwiSDR trouvé : vérifier qu'il est allumé et relié par câble Ethernet à la même box (ou switch) que ce PC." : L"Cliquez sur un appareil pour placer son adresse IP dans la case « Adresse du PC serveur ». Le PC de la station a souvent le port du serveur ouvert, si son serveur distant est activé.").c_str(), WS_CHILD | WS_VISIBLE | SS_LEFT, 12, 414, 560, 100, h, nullptr, nullptr, nullptr));
    u.bStop = mk(CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 584, 428, 170, 32, h, (HMENU)LAN_STOP, nullptr, nullptr));
    mk(CreateWindowW(L"BUTTON", trw(L"Fermer").c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 762, 428, 86, 32, h, (HMENU)LAN_CLOSE, nullptr, nullptr));
    if (!g_formAuditDir.empty()) {   // controle des textes : fenetre photographiee avec les textes les plus longs, sans recherche sur le reseau
        for (int i = 0; i < 2; i++) { SetWindowTextW(u.bStop, trw(i ? L"Relancer la recherche" : L"Arrêter la recherche").c_str()); SetWindowTextW(u.stat, (i ? W(trw(L"Recherche arrêtée : %d appareil(s) trouvé(s) sur %d adresses essayées.").c_str(), 12, 254) : W(trw(L"Recherche en cours : %d / %d adresses, %d appareil(s) trouvé(s)…").c_str(), 120, 254, 12)).c_str()); auditWindow(h, kiwi ? L"RechercheKiwi" : L"RechercheReseau"); }
        DestroyWindow(h); DeleteObject(f); return false; }
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)&u); lanStart(&u, port);
    if (parent) EnableWindow(parent, FALSE); ShowWindow(h, SW_SHOW); UpdateWindow(h); SetTimer(h, 1, 150, nullptr); SendMessageW(h, WM_TIMER, 1, 0);
    MSG msg; bool quit = false; while (!u.done) { BOOL gr = GetMessageW(&msg, nullptr, 0, 0); if (gr <= 0) { quit = gr == 0; break; } if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    u.S->stop = true;   // les fils en cours finissent seuls (ils gardent leur copie de l'etat)
    if (parent && IsWindow(parent)) EnableWindow(parent, TRUE); KillTimer(h, 1); SetWindowLongPtrW(h, GWLP_USERDATA, 0); DestroyWindow(h); DeleteObject(f); if (quit) PostQuitMessage(0); else if (parent && IsWindow(parent)) SetForegroundWindow(parent);
    if (u.ok) outIp = u.ip; return u.ok;
}
static bool startAll();
static void openRemoteServer() {   // 1.44 : Options > « Choix Serveur distant / Client » : Activation Client en haut (grise la partie serveur), puis le serveur
    bool on = g_srvOn; double port = g_srvPort; std::string pass = g_srvPass;
    bool cli = g_source == 4 || g_remPreCli; g_remPreCli = false; std::string cHost = g_cliHost, cPass = g_cliPass; double cPort = g_cliPort;   // g_remPreCli : ouverte depuis Source de reception > « ColibrinanoLink distant »
    auto isCli = [&cli] { return cli; }; auto notCli = [&cli] { return !cli; };
    auto mics = aiList(); std::vector<std::wstring> micNames = { L"Micro par défaut de Windows (communications)" }; int micSel = 0; for (size_t i = 0; i < mics.size(); i++) { micNames.push_back(mics[i].name); if (mics[i].id == g_cliMicDev) micSel = (int)i + 1; }
    int cAud = std::max(0, std::min(2, g_cliAudio)), cFps = g_cliFps == 15 ? 1 : g_cliFps == 8 ? 2 : 0;
    std::vector<std::wstring> audN = { L"Normal (non compressé, environ 400 kbit/s : réseau local)", L"Économe (compressé, environ 100 kbit/s : Internet)", L"Très économe (compressé, bande 5 kHz, environ 50 kbit/s : liaison lente, 4G)" };
    std::vector<std::wstring> fpsN = { L"Toutes (environ 30)", L"15", L"8 (liaison lente)" };
    auto devs = AudioOut::listDevices(); std::vector<std::wstring> names = { L"(même sortie que le Test Émission de l'IMD3)" }; int sel = 0;
    for (size_t i = 0; i < devs.size(); i++) { names.push_back(devs[i].second); if (devs[i].first == g_srvMicDev) sel = (int)i + 1; }
    std::vector<FormField> F = { FormField::Section(L"Client (ce PC affiche un ColibrinanoLink distant)"),
        FormField::Check(L"Activation Client : ce PC affiche et commande le ColibrinanoLink d'un autre PC (le serveur)", &cli),
        [&] { FormField t = FormField::Text(L"Adresse du PC serveur (IP ou nom)", &cHost); t.sideTip = L"Rechercher les adresses IP du réseau local"; t.side = [&cHost, &cPort] { std::string ip; if (!remScanLan(formTop(g_hwnd), (int)cPort, ip)) return false; cHost = ip; return true; }; return t; }(), FormField::Num(L"Port TCP du serveur", &cPort, 1, 65535), FormField::Password(L"Mot de passe du serveur", &cPass),
        FormField::Combo(L"Micro de ce PC (envoyé au poste pendant le PTT)", &micSel, micNames), FormField::Combo(L"Son (débit de la liaison)", &cAud, audN), FormField::Combo(L"Spectre et cascade : images par seconde", &cFps, fpsN),
        FormField::Label(L"Décocher « Activation Client » reprend le récepteur local utilisé avant. Même réglage que SDR-Device > Source de réception > « ColibrinanoLink distant »."),
        FormField::Section(L"Serveur distant (écran déporté)"),
        FormField::Check(L"Activer le serveur : un autre PC ou un smartphone peut afficher et commander ColibrinanoLink", &on),
        FormField::Num(L"Port TCP", &port, 1024, 65535),
        FormField::Password(L"Mot de passe (obligatoire)", &pass),
        FormField::Combo(L"Sortie audio vers le poste (micro distant)", &sel, names),
        FormField::Label(trw(L"Adresse(s) IP de ce PC à saisir sur l'autre appareil : ") + remLocalIps()),
        FormField::Live([] { std::wstring t = g_srvOn ? remGetTxt(g_srvInfo) : trw(L"Serveur arrêté"); if (g_srvSession) t += W(L"   —   %.0f ko envoyés, micro reçu %.0f ko", g_srvTx.load() / 1024.0, g_srvMicBytes.load() / 1024.0); return t; }),
        FormField::Label(L"Réseau local : sur l'autre PC, cocher « Activation Client » dans cette même fenêtre avec l'adresse IP de ce PC et le même mot de passe. Au premier lancement, Windows demande d'autoriser ColibrinanoLink dans le pare-feu : accepter pour les réseaux privés."),
        FormField::Label(L"Le PTT distant passe par HamRadioLink (« Piloter » actif) ; il est relâché si la liaison se tait pendant 1 s. Le micro distant est joué sur la sortie audio choisie ci-dessus (entrée audio USB du poste)."),
        FormField::Label(L"Par Internet : la liaison est toujours chiffrée (AES-256, clé tirée du mot de passe). Sur la box du PC de la station, rediriger le port TCP ci-dessus vers ce PC ; sur l'autre appareil, saisir l'adresse publique de la box (ou un nom DynDNS / No-IP). Choisir un mot de passe long (12 caractères ou plus) et, côté client, le son « Économe » ou « Très économe ».") };
    for (int k = 2; k <= 7; k++) F[k].enabled = isCli; for (int k = 9; k <= 13; k++) F[k].enabled = notCli;
    if (!runForm(formTop(g_hwnd), L"Choix Serveur distant / Client", F)) return;
    if (cli && cHost.empty()) { MessageBoxW(g_hwnd, trw(L"Indiquez l'adresse du PC serveur pour activer le client.").c_str(), L"ColibrinanoLink", MB_OK | MB_ICONWARNING); cli = false; }
    bool remCh = cHost != g_cliHost || cPass != g_cliPass || cPort != g_cliPort; g_cliHost = cHost; g_cliPass = cPass; g_cliPort = cPort; g_cliMicDev = micSel > 0 ? mics[micSel - 1].id : L"";
    { int nf = cFps == 1 ? 15 : cFps == 2 ? 8 : 0; if (cAud != g_cliAudio || nf != g_cliFps) { g_cliAudio = cAud; g_cliFps = nf; g_cliOptDirty = true; } }
    if (cli) on = false;   // client : le serveur de ce PC est arrete
    if (cli != (g_source == 4) || (cli && remCh)) { if (cli && g_source != 4) g_srcPrev = g_source; bool wasCli = g_source == 4; g_source = cli ? 4 : g_srcPrev;
        g_status = cli ? trw(L"Client activé : affichage du ColibrinanoLink distant") : trw(L"Client désactivé : retour au récepteur local"); saveSettings(); if (cli || wasCli || g_running) startAll(); }
    if (on && !remPortCheck(port)) on = false;
    if (on && pass.empty()) { MessageBoxW(g_hwnd, trw(L"Un mot de passe est obligatoire pour activer le serveur.").c_str(), L"Serveur distant", MB_OK | MB_ICONWARNING); on = false; }
    g_srvOn = on; g_srvPort = port; g_srvPass = pass; g_srvMicDev = sel > 0 ? devs[sel - 1].first : L""; remSave(); remInit();
}

// ---------------- essais : IQ synthetique (COLIBRI_FAKEIQ) : porteuse a +1 kHz modulee a 600 Hz, deux tons, bruit ----------------
static std::thread g_fakeThr; static std::atomic<bool> g_fakeRun{false};
static void remFakeStart(int rate) {
    remFakeStop(); g_fakeRun = true;
    g_fakeThr = std::thread([rate] { std::vector<float> b(2 * 2048); double ph1 = 0, ph2 = 0, ph3 = 0, am = 0; unsigned rnd = 12345; auto nz = [&] { rnd = rnd * 1664525u + 1013904223u; return ((rnd >> 9) / 4194304.0 - 1.0) * 0.0005; };
        LARGE_INTEGER fq, t0, tn; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0); long long sent = 0;
        while (g_fakeRun) { QueryPerformanceCounter(&tn); long long due = (long long)((tn.QuadPart - t0.QuadPart) * (double)rate / fq.QuadPart); if (due - sent < 2048) { Sleep(2); continue; }
            for (int i = 0; i < 2048; i++) { double s1 = 0.01 * (1 + 0.8 * sin(am)), s2 = 0.003, s3 = 0.002; am += 2 * 3.14159265 * 600.0 / rate;
                ph1 += 2 * 3.14159265 * 1000.0 / rate; ph2 += 2 * 3.14159265 * 25000.0 / rate; ph3 += 2 * 3.14159265 * -40000.0 / rate;
                b[2 * i] = (float)(s1 * cos(ph1) + s2 * cos(ph2) + s3 * cos(ph3) + nz()); b[2 * i + 1] = (float)(s1 * sin(ph1) + s2 * sin(ph2) + s3 * sin(ph3) + nz()); }
            sent += 2048; g_iq.push(b.data(), 4096); SetEvent(g_dspEv); } });
}
static void remFakeStop() { g_fakeRun = false; if (g_fakeThr.joinable()) g_fakeThr.join(); }