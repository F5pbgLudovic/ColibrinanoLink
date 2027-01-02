// 1.45 : source KiwiSDR (reseau) : reglages, champs de la fenetre Source, titre, reconnexion. Inclus par main.cpp juste avant openSource.
// (g_kiwi, g_kiwiAddr, g_kiwiPass, g_kiwiModel, kiwiApply : declares en haut de main.cpp, utilises par devOpen/devStart...)
static void kiwiLoad() {
    auto rs = [](const wchar_t* k, const wchar_t* d) { wchar_t b[512]; GetPrivateProfileStringW(L"KiwiSDR", k, d, b, 512, g_ini.c_str()); return std::wstring(b); };
    g_kiwiAddr = narrow(rs(L"addr", L"")); g_kiwiPass = narrow(rs(L"pass", L"")); g_kiwiModel = std::max(0, std::min(KIWI_MODEL_COUNT - 1, _wtoi(rs(L"model", L"0").c_str())));
}
static void kiwiSave() {
    auto ws = [](const wchar_t* k, const std::wstring& v) { WritePrivateProfileStringW(L"KiwiSDR", k, v.c_str(), g_ini.c_str()); };
    ws(L"addr", widen(g_kiwiAddr)); ws(L"pass", widen(g_kiwiPass)); ws(L"model", W(L"%d", g_kiwiModel));
}
static std::wstring kiwiTitle() {   // titre : nom du KiwiSDR et modele lu sur sa page d'etat
    if (g_kiwi.host.empty()) return L"  |  KiwiSDR";
    std::wstring n = widen(g_kiwi.name.empty() ? g_kiwi.host : g_kiwi.name); if (n.size() > 60) n = n.substr(0, 57) + L"...";
    return L"  |  KiwiSDR : " + n + (g_kiwi.hw.empty() ? L"" : L" (" + widen(g_kiwi.hw) + L")");
}
static bool remScanLan(HWND parent, int port, std::string& outIp, bool kiwi = false);   // remote.inc : recherche du reseau local (kiwi = seuls les KiwiSDR)
static std::wstring kiwiTr(const std::string& m) {   // messages du KiwiSDR traduits ; partie variable (adresse, nombre) gardee telle quelle
    static const char* P[] = { "pas de réponse de ", "adresse introuvable : ", "le KiwiSDR refuse la liaison (", "KiwiSDR redirigé vers ", "KiwiSDR complet (" };
    for (const char* p : P) if (m.compare(0, strlen(p), p) == 0) { std::string rest = m.substr(strlen(p)); size_t k = rest.find(") : ");
        if (k != std::string::npos) return trw(widen(p)) + widen(rest.substr(0, k + 1)) + L" : " + trw(widen(rest.substr(k + 4)));
        return trw(widen(p)) + widen(rest); }
    return trMsg(widen(m));
}

static void kiwiTick() {   // flux KiwiSDR coupe (reseau, KiwiSDR complet, expulsion...) : nouvel essai toutes les 15 s sans bloquer la fenetre
    static DWORD t0 = 0; DWORD now = GetTickCount();
    if (g_kiwi.restarting()) { g_status = trw(L"KiwiSDR : reconnexion..."); t0 = 0; return; }
    if (!t0) { t0 = now; logEv(L"KiwiSDR : " + kiwiTr(g_kiwi.lastMsg)); }
    if (g_kiwi.host.empty()) { g_status = L"KiwiSDR : " + kiwiTr("adresse du KiwiSDR non renseignée (SDR-Device > Source de réception)"); return; }   // rien a essayer
    if (g_kiwi.noRetry) { g_status = L"KiwiSDR : " + kiwiTr(g_kiwi.lastMsg); return; }   // refus du proprietaire : on n insiste pas
    int left = 15 - (int)((now - t0) / 1000);
    g_status = L"KiwiSDR : " + kiwiTr(g_kiwi.lastMsg.empty() ? std::string("liaison avec le KiwiSDR perdue") : g_kiwi.lastMsg) + W(trw(L" ; nouvel essai dans %d s").c_str(), std::max(0, left));
    if (left <= 0) { t0 = 0; g_kiwi.restartAsync(); }
}
static void kiwiPublicList() {   // loupe de l'adresse : liste publique des KiwiSDR (carte et annuaire) dans le navigateur
    ShellExecuteW(nullptr, L"open", L"http://kiwisdr.com/public/", nullptr, nullptr, SW_SHOWNORMAL);
}
