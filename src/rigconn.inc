// rigconn.inc : liaison directe avec le poste (CAT par port COM, OmniRig, TCI, Ham Radio Deluxe, Hamlib/rigctld),
// en remplacement de HamRadioLink. Meme principe que HamRadioLink : ce fil remplit g_radioHz / g_radioMode / g_txOn / g_hrlConn
// et execute les demandes g_setFreqReq / g_setModeReq / g_pttReq. Inclus dans main.cpp apres hrlProc.
#include "rigs.h"
static std::atomic<int> g_rigGen{0};
static std::mutex g_rigMu; static std::wstring g_rigStatus = L"Non connecté";
static void rigSetStatus(const std::wstring& s) { std::lock_guard<std::mutex> l(g_rigMu); g_rigStatus = s; }
static std::wstring rigGetStatus() { std::lock_guard<std::mutex> l(g_rigMu); return trw(g_rigStatus); }   // 1.64 : etats simples traduits ici
static const wchar_t* RIG_IF_NAMES[] = { L"HamRadioLink (réglages ci-dessus)", L"Port COM (CAT direct)", L"OmniRig", L"TCI", L"Ham Radio Deluxe", L"Hamlib (rigctld)" };

// modes : noms du programme (LSB, CW-R, DATA-U...) <-> modes normalises des interfaces (LSB USB CW CWR AM FM RTTY RTTYR DATAL DATAU)
static std::string rigModeNorm(std::string s) {
    for (auto& c : s) c = (char)toupper((unsigned char)c);
    bool r = s.find("-R") != std::string::npos || s.find("CWR") != std::string::npos || s.find("RTTYR") != std::string::npos, l = s.find("-L") != std::string::npos || s.find("LSB") != std::string::npos || s.find("_L") != std::string::npos;
    if (s.find("FM") != std::string::npos) return "FM";
    if (s.rfind("AM", 0) == 0) return "AM";
    if (s.find("CW") != std::string::npos) return (r || l) ? "CWR" : "CW";
    if (s.find("RTTY") != std::string::npos || s.find("FSK") != std::string::npos) return (r || l) ? "RTTYR" : "RTTY";
    if (s.find("PKT") != std::string::npos || s.find("DATA") != std::string::npos || s.find("DIG") != std::string::npos || s.find("PSK") != std::string::npos) return l ? "DATAL" : "DATAU";
    if (s.find("LSB") != std::string::npos) return "LSB";
    return "USB";
}
static std::string rigModeDisp(const std::string& n) {
    if (n == "CWR") return "CW-R"; if (n == "RTTY") return "RTTY-U"; if (n == "RTTYR") return "RTTY-L"; if (n == "DATAL") return "DATA-L"; if (n == "DATAU") return "DATA-U";
    return n;
}

static std::unique_ptr<rigs::IRig> rigCreate(std::string& err) {
    switch (g_rigIf) {
    case 1: {
        const rigs::RigModel* m = rigs::findModel(g_rigModel); if (!m) { err = "Choisissez un modèle de poste"; return nullptr; }
        rigs::SerialSettings ss; ss.port = g_rigPort; ss.baud = (int)g_rigBaud; ss.stopBits = g_rigStop >= 2 ? 2 : 1; ss.rts = g_rigRts; ss.dtr = g_rigDtr;
        int civ = m->civ; if (m->proto == rigs::Protocol::Icom) { char* e = nullptr; std::string c = g_rigCiv; if (c.rfind("0x", 0) == 0 || c.rfind("0X", 0) == 0) c = c.substr(2); long v = strtol(c.c_str(), &e, 16); if (c.empty() || *e || v < 1 || v > 255) { err = "Adresse CI-V invalide (ex. 70 pour l'IC-7000)"; return nullptr; } civ = (int)v; }
        return rigs::makeSerialRig(*m, ss, civ); }
    case 2: return rigs::makeOmniRig((int)g_omniNum);
    case 3: return rigs::makeTciRig(g_tciHost, (int)g_tciPort);
    case 4: return rigs::makeHrdRig(g_hrdHost, (int)g_hrdPort, g_hrdTx);
    case 5: {
        std::string host = g_hamHost; int port = (int)g_hamPort;
        if (g_hamLaunch) {
            std::wstring exe = rigs::rigctldFind(widen(g_rigctldPath)); if (exe.empty()) { err = "rigctld.exe (Hamlib) introuvable : indiquez son emplacement ou installez Hamlib"; return nullptr; }
            const rigs::RigModel* m = rigs::findModel(g_rigModel); int id = m ? rigs::hamlibModelId(m->name) : 0; if (!id) { err = "Choisissez un modèle de poste (Marque / Modèle)"; return nullptr; }
            std::wstring a = L"-m " + std::to_wstring(id) + L" -r " + g_rigPort + L" -s " + std::to_wstring((int)g_rigBaud) + L" -T 127.0.0.1 -t " + std::to_wstring(port) + L" -C stop_bits=" + std::to_wstring(g_rigStop >= 2 ? 2 : 1) + (g_rigRts ? L",rts_state=ON" : L"") + (g_rigDtr ? L",dtr_state=ON" : L"");
            if (m->proto == rigs::Protocol::Icom) { std::string c = g_rigCiv; if (c.rfind("0x", 0) == 0) c = c.substr(2); if (!c.empty()) a += L" -c 0x" + widen(c); }
            std::string e2; if (!rigs::rigctldStart(exe, a, e2)) { err = "Impossible de lancer rigctld : " + e2; return nullptr; }
            host = "127.0.0.1";
        }
        return rigs::makeHamlibRig(host, port); }
    }
    err = "Interface non prise en charge"; return nullptr;
}

static DWORD WINAPI rigProc(LPVOID) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    while (g_hrlRun) {
        if (!g_rigWant) { Sleep(150); continue; }
        for (int i = 0; i < 40 && g_hrlBusy && g_hrlRun; i++) Sleep(50);   // HamRadioLink lache d'abord la liaison
        int gen = g_rigGen; std::string err; rigSetStatus(L"Connexion…"); std::unique_ptr<rigs::IRig> r = rigCreate(err);
        if (!r) { rigSetStatus(trw(L"Échec : ") + trMsg(widen(err))); g_rigWant = false; continue; }
        if (!r->open(err)) { r.reset(); rigs::rigctldStop(); rigSetStatus(trw(L"Poste ne répond pas : ") + trMsg(widen(err)) + L" " + trw(L"(nouvel essai…)")); for (int i = 0; i < 30 && g_hrlRun && g_rigWant && gen == g_rigGen; i++) Sleep(100); continue; }
        { std::lock_guard<std::mutex> l(g_hrlMu); g_modeList = { "LSB", "USB", "CW", "CW-R", "AM", "FM", "DATA-U", "DATA-L" }; }
        g_hrlConn = true; g_radioHzB = 0; rigSetStatus(L"Connecté"); int fails = 0, tick = 0; std::string lastMode;
        while (g_hrlRun && g_rigWant && gen == g_rigGen) {
            g_setFreqBReq = 0; { std::lock_guard<std::mutex> l(g_hrlMu); g_setModeBReq.clear(); }
            long long sf = g_setFreqReq.exchange(0); if (sf > 0) { r->setFreq(sf); g_holdUntil = GetTickCount() + 700; }
            { int pr = g_pttReq.exchange(-1); if (pr >= 0) r->setPtt(pr != 0); }
            std::string sm; { std::lock_guard<std::mutex> l(g_hrlMu); sm = g_setModeReq; g_setModeReq.clear(); }
            if (!sm.empty()) { r->setMode(rigModeNorm(sm)); g_holdUntil = GetTickCount() + 700; }
            long long f = 0; std::string md;
            if (r->read(f, md)) {
                fails = 0;
                if (f >= 10000 && (long)(GetTickCount() - g_holdUntil) > 0) g_radioHz = f;
                if (!md.empty() && (long)(GetTickCount() - g_holdUntil) > 0) { std::lock_guard<std::mutex> l(g_hrlMu); g_radioMode = rigModeDisp(md); }
                int t = r->readTx(); g_txOn = t == 1;
            } else if (++fails >= 4) { rigSetStatus(L"Le poste ne répond plus (reconnexion…)"); break; }
            (void)tick; (void)lastMode;
            for (int i = 0; i < 6 && g_hrlRun && g_rigWant && gen == g_rigGen && g_setFreqReq.load() <= 0 && g_pttReq.load() < 0; i++) Sleep(15);
        }
        r->close(); r.reset(); rigs::rigctldStop(); g_hrlConn = false; g_txOn = false;
        if (!g_rigWant) rigSetStatus(L"Non connecté"); else for (int i = 0; i < 20 && g_hrlRun && g_rigWant; i++) Sleep(100);
    }
    CoUninitialize(); return 0;
}
static void rigConnect() { if (g_rigIf <= 0) return; g_rigGen++; g_rigWant = true; }
static void rigDisconnect() { g_rigWant = false; }
