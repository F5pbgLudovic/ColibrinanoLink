import re
p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# ---------- 1. valeurs d'origine (calibration seulement) deplacees avant la sauvegarde ----------
a = s.index("// ===== valeurs d'origine de la cle (integrees a l'exe")
b = s.index('// ===== realignement automatique')
s = s[:a] + s[b:]
rep('static bool g_offInvert = false; static bool g_mirror = true, g_mirrorHigh = false; static double g_mirrorKHz = 0;',
    '''static bool g_offInvert = false; static bool g_mirror = true, g_mirrorHigh = false; static double g_mirrorKHz = 0;
// ===== CALIBRATION de la cle : ces valeurs ne se modifient QUE dans la fenetre « Calibration Settings » (Options) =====
// Valeurs d'origine de cette ColibriNANO, integrees a l'exe (bouton « Reinit ») ; les valeurs courantes sont dans calibration.ini, protege par une somme de controle.
static const struct FactoryCfg { bool ifMode; double ifHz, ifGlobal, off[OFF_COUNT]; bool offInvert, mirror, mirrorHigh; double mirrorKHz, clock, s9; }
    FACTORY = { true, 69450000.0, -6.8, { 60, 60, 1520, -1400, 60, 60, -1440, 1560 }, false, true, false, 0.0, 122880000.0, -60.0 };
static std::wstring g_calFile;
static void calFactory() { g_ifMode = FACTORY.ifMode; g_ifHz = FACTORY.ifHz; g_ifGlobal = FACTORY.ifGlobal; for (int k = 0; k < OFF_COUNT; k++) g_off[k] = FACTORY.off[k]; g_offInvert = FACTORY.offInvert; g_mirror = FACTORY.mirror; g_mirrorHigh = FACTORY.mirrorHigh; g_mirrorKHz = FACTORY.mirrorKHz; g_clock = FACTORY.clock; g_s9Db = FACTORY.s9; }
static std::string calBody() {
    char b[1200]; int n = snprintf(b, sizeof b, "ifMode=%d\\nifHz=%.4f\\nifGlobal=%.4f\\nclock=%.4f\\noffInvert=%d\\nmirror=%d\\nmirrorHigh=%d\\nmirrorKHz=%.4f\\ns9Db=%.4f\\n", g_ifMode ? 1 : 0, g_ifHz, g_ifGlobal, g_clock, g_offInvert ? 1 : 0, g_mirror ? 1 : 0, g_mirrorHigh ? 1 : 0, g_mirrorKHz, g_s9Db);
    for (int k = 0; k < OFF_COUNT; k++) n += snprintf(b + n, sizeof b - n, "off%d=%.4f\\n", k, g_off[k]);
    return std::string(b, n);
}
static unsigned calHash(const std::string& t) { unsigned h = 2166136261u; for (unsigned char c : t) { h ^= c; h *= 16777619u; } h ^= 0x5A17C0DEu; return h; }
static void saveCalibration() { if (g_calFile.empty()) return; std::string body = calBody(); char c[40]; snprintf(c, sizeof c, "chk=%08x\\n", calHash(body)); FILE* f = _wfopen(g_calFile.c_str(), L"wb"); if (f) { fwrite(body.data(), 1, body.size(), f); fwrite(c, 1, strlen(c), f); fclose(f); } }
static void loadCalibration() {   // fichier absent, modifie a la main ou abime : valeurs d'origine
    FILE* f = g_calFile.empty() ? nullptr : _wfopen(g_calFile.c_str(), L"rb"); std::string all; if (f) { char buf[2048]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) all.append(buf, n); fclose(f); }
    size_t ck = all.rfind("chk="); bool ok = false; double v[32]; std::string keys[32]; int nk = 0;
    if (ck != std::string::npos && ck > 0) { std::string body = all.substr(0, ck); unsigned want = (unsigned)strtoul(all.c_str() + ck + 4, nullptr, 16); ok = (calHash(body) == want);
        if (ok) { size_t q = 0; while (q < body.size() && nk < 32) { size_t e = body.find('\\n', q); if (e == std::string::npos) break; std::string ln = body.substr(q, e - q); q = e + 1; size_t eq = ln.find('='); if (eq == std::string::npos) continue; keys[nk] = ln.substr(0, eq); v[nk] = atof(ln.c_str() + eq + 1); nk++; } } }
    calFactory();
    if (ok) { auto get = [&](const char* k, double d) { for (int i = 0; i < nk; i++) if (keys[i] == k) return v[i]; return d; };
        g_ifMode = get("ifMode", 1) != 0; g_ifHz = get("ifHz", g_ifHz); g_ifGlobal = get("ifGlobal", g_ifGlobal); g_clock = get("clock", g_clock); g_offInvert = get("offInvert", 0) != 0; g_mirror = get("mirror", 1) != 0; g_mirrorHigh = get("mirrorHigh", 0) != 0; g_mirrorKHz = get("mirrorKHz", 0); g_s9Db = get("s9Db", g_s9Db);
        for (int k = 0; k < OFF_COUNT; k++) g_off[k] = get((std::string("off") + std::to_string(k)).c_str(), g_off[k]); }
    else saveCalibration();
}''')

# ---------- 2. plus de sauvegarde / chargement de la calibration dans reglages.ini ----------
rep('    wi(L"ifMode", g_ifMode); wd(L"ifHz", g_ifHz); wd(L"ifGlobal", g_ifGlobal); wd(L"clock", g_clock);\n    for (int k = 0; k < OFF_COUNT; k++) wd(W(L"off%d", k).c_str(), g_off[k]);\n    wi(L"mirror", g_mirror); wi(L"muteOnTx", g_muteOnTx); wi(L"offInvert", g_offInvert); wi(L"mirrorHigh", g_mirrorHigh); wd(L"mirrorKHz", g_mirrorKHz);',
    '    wi(L"muteOnTx", g_muteOnTx);')
rep('    g_ifMode = ri(L"ifMode", 1) != 0; g_ifHz = rd(L"ifHz", 69450000); g_ifGlobal = rd(L"ifGlobal", 0); g_clock = rd(L"clock", 122880000);\n    for (int k = 0; k < OFF_COUNT; k++) g_off[k] = rd(W(L"off%d", k).c_str(), g_off[k]);\n    g_mirror = ri(L"mirror", 1) != 0; g_muteOnTx = ri(L"muteOnTx", 1) != 0; g_offInvert = ri(L"offInvert", 0) != 0; g_mirrorHigh = ri(L"mirrorHigh", 0) != 0; g_mirrorKHz = rd(L"mirrorKHz", 0);',
    '    g_muteOnTx = ri(L"muteOnTx", 1) != 0;')
s = re.sub(r'\s*wd\(L"s9Db", g_s9Db\);', '', s)
s = re.sub(r'\s*g_s9Db = rd\(L"s9Db", [^)]*\);', '', s)
# chemin du fichier de calibration
rep('g_ini = d + L"\\\\reglages.ini"; }', 'g_ini = d + L"\\\\reglages.ini"; g_calFile = d + L"\\\\calibration.ini"; }')

# ---------- 3. alignApply enregistre dans calibration.ini ----------
rep('    ifRecenter(); updateMirror(); if (g_running) g_dev.setFrequency(hwLo()); saveSettings(); return d;', '    ifRecenter(); updateMirror(); if (g_running) g_dev.setFrequency(hwLo()); saveCalibration(); return d;')
rep('ifRecenter(); updateMirror(); if (g_running) g_dev.setFrequency(hwLo()); saveSettings(); g_al.meas = 3; return; }', 'ifRecenter(); updateMirror(); if (g_running) g_dev.setFrequency(hwLo()); saveCalibration(); g_al.meas = 3; return; }')

# ---------- 4. fenetres : reglages (sans calibration) + Calibration Settings ----------
a = s.index('static void openSettings() {'); b = s.index('static void openFilters();')
s = s[:a] + r'''static void openSettings() {
    g_devs = AudioOut::listDevices();
    std::vector<std::wstring> devNames = { L"Sortie par défaut de Windows" }; int devSel = 0;
    for (size_t i = 0; i < g_devs.size(); i++) { devNames.push_back(g_devs[i].second); if (g_devs[i].first == g_audioDev) devSel = (int)i + 1; }
    std::vector<std::wstring> rates; for (int i = 0; i < 7; i++) rates.push_back(RATE_NAMES[i]);
    int rateSel = g_rateCode - 1; double port = g_hrlPort; std::string host = g_hrlHost; bool hon = g_hrlOn, hctl = g_hrlCtl, aex = g_audioExcl, mtx = g_muteOnTx; double nbl = g_nbLevel, nra = g_nrAmount;
    std::vector<FormField> F = {
        FormField::Section(L"HamRadioLink (fréquence et mode du poste)"),
        FormField::Check(L"Se connecter à HamRadioLink pour suivre le poste", &hon),
        FormField::Check(L"Piloter le poste (envoyer fréquence et mode)", &hctl),
        FormField::Check(L"Couper le son pendant mon émission (lu via HamRadioLink)", &mtx),
        FormField::Text(L"Adresse du serveur", &host), FormField::Num(L"Port", &port, 1, 65535),
        FormField::Section(L"Audio et réception"),
        FormField::Combo(L"Sortie audio", &devSel, devNames),
        FormField::Check(L"Mode exclusif (latence minimale, bloque les autres sons)", &aex),
        FormField::Combo(L"Cadence IQ de la clé", &rateSel, rates),
        FormField::Num(L"Seuil du blanker NB (× niveau moyen)", &nbl, 2, 50),
        FormField::Num(L"Réduction de bruit NR (0 à 1)", &nra, 0, 1),
        FormField::Label(L"Fréquence FI, décalages, miroir, horloge et niveau S9 : menu Options > Calibration Settings.") };
    if (!runForm(g_hwnd, L"Réglages ColibrinanoLink", F)) return;
    bool restart = aex != g_audioExcl || (rateSel + 1) != g_rateCode;
    std::wstring dev = devSel > 0 ? g_devs[devSel - 1].first : L""; if (dev != g_audioDev) restart = true;
    g_muteOnTx = mtx; g_hrlOn = hon; g_hrlCtl = hctl; g_hrlHost = host; g_hrlPort = port; g_audioExcl = aex; g_audioDev = dev; g_rateCode = rateSel + 1;
    g_nbLevel = nbl; g_rx.nbLevel = (float)nbl; g_nrAmount = nra; g_rx.nrAmount = (float)nra;
    if (g_running && restart) startAll();
    saveSettings();
}
static void openCalibration() {   // SEUL endroit ou la calibration de la cle se modifie
    bool ifm = g_ifMode, mir = g_mirror, mirh = g_mirrorHigh, offInv = g_offInvert; double ifHz = g_ifHz, ifG = g_ifGlobal, clk = g_clock, mirk = g_mirrorKHz, s9 = g_s9Db, off[OFF_COUNT]; for (int k = 0; k < OFF_COUNT; k++) off[k] = g_off[k];
    std::vector<FormField> F = {
        FormField::Section(L"Calibration de la ColibriNANO (seul endroit où ces valeurs se modifient)"),
        FormField::Check(L"La clé est sur la sortie FI du poste (affichage = fréquence du poste)", &ifm),
        FormField::Num(L"Fréquence FI", &ifHz, 1000, 120e6, L"Hz"),
        FormField::Num(L"Décalage global", &ifG, -1e6, 1e6, L"Hz"),
        FormField::Label(L"Décalages par mode (Hz) :"),
        FormField::Num(L"AM / SAM", &off[OFF_AM]), FormField::Num(L"FM", &off[OFF_FM]), FormField::Num(L"LSB", &off[OFF_LSB]), FormField::Num(L"USB", &off[OFF_USB]),
        FormField::Num(L"CW (bande haute)", &off[OFF_CWU]), FormField::Num(L"CW (bande basse, CW-R)", &off[OFF_CWL]), FormField::Num(L"DIG (bande haute, PKT-U)", &off[OFF_DIGU]), FormField::Num(L"DIG (bande basse, PKT-L)", &off[OFF_DIGL]),
        FormField::Check(L"Inverser le signe des décalages de mode", &offInv),
        FormField::Check(L"Miroir du spectre RF en général (inversion de spectre)", &mir),
        FormField::Check(L"Miroir seulement à partir d'une fréquence :", &mirh),
        FormField::Num(L"… fréquence limite", &mirk, 0, 1e6, L"kHz"),
        FormField::Num(L"Horloge du convertisseur de la clé", &clk, 1e6, 500e6, L"Hz"),
        FormField::Num(L"Niveau correspondant à S9", &s9, -130, 0, L"dBFS"),
        FormField::Section(L"Valeurs d'origine et alignement"),
        FormField::Button(L"Réinit : valeurs d'origine de cette clé", [&] {
            ifm = FACTORY.ifMode; ifHz = FACTORY.ifHz; ifG = FACTORY.ifGlobal; for (int k = 0; k < OFF_COUNT; k++) off[k] = FACTORY.off[k]; offInv = FACTORY.offInvert; mir = FACTORY.mirror; mirh = FACTORY.mirrorHigh; mirk = FACTORY.mirrorKHz; clk = FACTORY.clock; s9 = FACTORY.s9; return false; }),
        FormField::Button(L"Réalignement automatique (tous les modes, commande le poste)", [&] { g_alignWant = 2; return true; }),
        FormField::Button(L"Réalignement rapide (mode en cours seulement)", [&] { g_alignWant = 1; return true; }) };
    if (!runForm(g_hwnd, L"Calibration Settings", F)) { g_alignWant = 0; return; }
    bool restart = (ifm != g_ifMode) || offInv != g_offInvert || ifHz != g_ifHz || ifG != g_ifGlobal || clk != g_clock;
    g_offInvert = offInv; g_ifMode = ifm; g_ifHz = ifHz; g_ifGlobal = ifG; g_clock = clk; g_mirror = mir; g_mirrorHigh = mirh; g_mirrorKHz = mirk; g_s9Db = s9; for (int k = 0; k < OFF_COUNT; k++) g_off[k] = off[k];
    saveCalibration(); ifRecenter(); updateMirror(); if (g_running) { if (restart) startAll(); else g_dev.setFrequency(hwLo()); }
    if (g_alignWant) { int w = g_alignWant; g_alignWant = 0; alignStart(w == 2); }
}
''' + s[b:]

# SDR-Device : plus d'horloge
rep('int rateSel = g_rateCode - 1; double clk = g_clock;', 'int rateSel = g_rateCode - 1;')
rep('        FormField::Num(L"Horloge du convertisseur", &clk, 1e6, 500e6, L"Hz"),\n        FormField::Label(L"Fréquence FI, décalages et miroir : menu Options > RF Front-End Configuration.") };',
    '        FormField::Label(L"Fréquence FI, décalages, miroir, horloge : menu Options > Calibration Settings.") };')
rep('bool restart = (rateSel + 1) != g_rateCode || clk != g_clock; g_rateCode = rateSel + 1; g_clock = clk;', 'bool restart = (rateSel + 1) != g_rateCode; g_rateCode = rateSel + 1;')

# ---------- 5. menu Options : calibration separee ; plus d'interrupteurs miroir / FI ----------
rep('AppendMenuW(mn, MF_STRING, 1, L"RF Front-End Configuration"); AppendMenuW(mn, MF_STRING, 2, L"Calibration Settings");', 'AppendMenuW(mn, MF_STRING, 1, L"RF Front-End Configuration"); AppendMenuW(mn, MF_STRING, 2, L"Calibration Settings");')
rep('    if (c == 1 || c == 2) openSettings();', '    if (c == 1) openSettings(); else if (c == 2) openCalibration();')
s = re.sub(r'\s*AppendMenuW\(mn, MF_STRING \| \(g_mirror \? MF_CHECKED : 0\), 3, L"Mirror RF Spectrum"\); AppendMenuW\(mn, MF_STRING \| \(g_ifMode \? MF_CHECKED : 0\), 4, L"SDR on IF output of the radio"\);', '', s)
s = s.replace('    else if (c == 3) { g_mirror = !g_mirror; updateMirror(); }\n', '', 1)
s = re.sub(r'    else if \(c == 4\) \{ g_ifMode = !g_ifMode;[^\n]*\n', '', s, count=1)
rep('    else if (id == B_INV) { g_mirror = !g_mirror; updateMirror(); }\n', '')
s = re.sub(r'    else if \(id == B_IF\) \{ g_ifMode = !g_ifMode;[^\n]*\n', '', s, count=1)
rep('        if (PtInRect(&R_meter, pt) || PtInRect(&R_dial, pt)) { g_s9Db -= d; return 0; }', '        if (PtInRect(&R_meter, pt) || PtInRect(&R_dial, pt)) return 0;   // le niveau S9 ne se regle que dans Calibration Settings')

# ---------- 6. declencheurs d'essai : plus de modification de la calibration hors fenetre ----------
a = s.index('        { static bool alInit = false;'); b = s.index('} }', s.index('alignStart(full, fn);', a)) + 3
s = s[:a] + s[b:].lstrip('\n')
rep('openSettings(); }\n          if (osOn', 'if (os[0] == L\'2\') openCalibration(); else openSettings(); }\n          if (osOn')

# ---------- 7. demarrage : charger la calibration ----------
rep('g_status = L"Arrêtée"; ensureDirs(); buildPalette(); loadSettings();', 'g_status = L"Arrêtée"; ensureDirs(); loadCalibration(); buildPalette(); loadSettings();')
open(p, 'w', encoding='utf-8').write(s)
print('calib ok')
