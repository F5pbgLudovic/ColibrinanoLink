p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# liste des modes du poste (lue a la connexion) et reessai de Mode2
rep('static std::atomic<bool> g_hrlNoMode2{false};', 'static std::atomic<bool> g_hrlNoMode2{false}; static std::vector<std::string> g_modeList;   // noms de modes du poste (« get dropdown-list Mode »)')
rep('        g_hrlConn = true; int tick = 0; std::string rep;',
    '        g_hrlConn = true; int tick = 0; std::string rep; g_hrlNoMode2 = false;\n'
    '        if (hrlAsk(s, "get dropdown-list Mode", rep) && rep != "ERROR") { std::vector<std::string> v; size_t q = 0; while (true) { size_t c = rep.find(\',\', q); v.push_back(rep.substr(q, c == std::string::npos ? std::string::npos : c - q)); if (c == std::string::npos) break; q = c + 1; } std::lock_guard<std::mutex> l(g_hrlMu); g_modeList = v; }')
rep('            if ((tick++ % 5) == 0) { if (!hrlAsk(s, "get dropdown-text Mode", rep)) break;', '            if ((tick % 100) == 7) g_hrlNoMode2 = false;     // reessaie Mode2 de temps en temps (HamRadioLink mis a jour entre-temps)\n            if ((tick++ % 5) == 0) { if (!hrlAsk(s, "get dropdown-text Mode", rep)) break;')

# noms de modes : choisis dans la liste du poste
a = s.index('static const char* radioModeName(int m)'); b = s.index('\n', a)
s = s[:a] + '''static std::string radioModeName(int m) {   // nom de mode accepte par le poste (ex. FT-2000 : CW, PKT-U ; FTdx10 : CW-U, DATA-U)
    static const char* cand[M_COUNT][8] = { { "LSB", "" }, { "USB", "" }, { "CW", "CW-U", "CW-USB", "" }, { "PKT-U", "DATA-U", "DATA-USB", "USB-D", "RTTY-USB", "USB", "" }, { "AM", "" }, { "AM", "" }, { "FM", "FM-N", "" } };
    std::vector<std::string> lst; { std::lock_guard<std::mutex> l(g_hrlMu); lst = g_modeList; }
    for (int i = 0; i < 8 && cand[m][i][0]; i++) for (auto& n : lst) { std::string a2 = n, b2 = cand[m][i]; for (auto& ch : a2) ch = (char)toupper((unsigned char)ch); if (a2 == b2) return n; }
    return cand[m][0];
}''' + s[b:]
# radioSetMode : pas de refus, et nom calcule hors verrou
a = s.index('static void radioSetMode(int m) {'); b = s.index('// ---- listes deroulantes comme HDSDR ----')
s = s[:a] + '''static void radioSetMode(int m) {   // mode du VFO choisi (A : « Mode », B : « Mode2 » ; Sync et Piloter requis)
    if (!(g_sync && g_hrlCtl && g_hrlConn)) return;
    std::string nm = radioModeName(m);
    std::lock_guard<std::mutex> l(g_hrlMu); if (g_vfoB) g_setModeBReq = nm; else g_setModeReq = nm;
}
''' + s[b:]
rep('static void radioSetMode(int m);\nstatic std::string radioModeName(int m) {', 'static void radioSetMode(int m);\nstatic std::string radioModeName(int m) {') if False else None
open(p, 'w', encoding='utf-8').write(s)
print('modenames ok')
