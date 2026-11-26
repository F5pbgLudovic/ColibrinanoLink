import re
# ======================= pilote : atténuateur / préampli =======================
h = open(r'J:\claude\colibrinano\src\colibri.h', encoding='utf-8').read()
if 'setAttenuation' not in h:
    h = h.replace('    bool setFrequency(double hz);                // pendant l\'ecoute',
                  '    bool setFrequency(double hz);                // pendant l\'ecoute\n    // ATT / preampli (releve sur ExpertSDR3) : dB de -31,5 a 0 = attenuateur par pas de 0,5 dB (ordre 04 = 2 x |dB|) ; > 0 = preampli +6 dB (registre 25 = 0xC0)\n    bool setAttenuation(double dB);\n    double attenuationDb() const { return att_; }')
    h = h.replace('    double clock_ = 122880000.0;', '    double clock_ = 122880000.0;\n    double att_ = 0.0;                           // ATT/preampli courant (dB)\n    void attCodes(uint8_t& code, uint8_t& pre) const { if (att_ > 0.25) { code = 0; pre = 0xC0; } else { int c = (int)(-att_ * 2.0 + 0.5); if (c < 0) c = 0; if (c > 63) c = 63; code = (uint8_t)c; pre = 0x00; } }')
    open(r'J:\claude\colibrinano\src\colibri.h', 'w', encoding='utf-8').write(h)
c = open(r'J:\claude\colibrinano\src\colibri.cpp', encoding='utf-8').read()
if 'setAttenuation' not in c:
    old = '''    frame(v, 0x04, 0, 0, 0, 0);
    c02(8, 0x40); frame(v, 0x03, 0x00, 0x25, 0, 0); c02(8, 0);
    if (!writeFrames(v)) { err = "échec d'envoi des commandes à la clé"; return false; }'''
    assert old in c
    c = c.replace(old, '''    { uint8_t ac, ap; attCodes(ac, ap); frame(v, 0x04, ac, 0, 0, 0);      // ATT / preampli courant
      c02(8, 0x40); frame(v, 0x03, ap, 0x25, 0, 0); c02(8, 0); }
    if (!writeFrames(v)) { err = "échec d'envoi des commandes à la clé"; return false; }''')
    c = c.replace('bool ColibriDevice::setFrequency(double hz) {', '''bool ColibriDevice::setAttenuation(double dB) {
    if (dB < -31.5) dB = -31.5; if (dB > 6.0) dB = 6.0; att_ = dB;
    if (!h_ || !running_) return true;                // pris en compte au prochain demarrage
    uint8_t ac, ap; attCodes(ac, ap); std::vector<uint8_t> v; uint8_t d2 = (uint8_t)(R_ | 8 | hf_);
    frame(v, 0x02, (uint8_t)rateCode_, 0x00, d2, 0x00); frame(v, 0x04, ac, 0, 0, 0); frame(v, 0x02, (uint8_t)rateCode_, 0x00, d2, 0x40); frame(v, 0x03, ap, 0x25, 0, 0); frame(v, 0x02, (uint8_t)rateCode_, 0x00, d2, 0x00);
    return writeFrames(v);
}
bool ColibriDevice::setFrequency(double hz) {''', 1)
    open(r'J:\claude\colibrinano\src\colibri.cpp', 'w', encoding='utf-8').write(c)

# ======================= main.cpp =======================
p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()
def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# etat ATT + crete du convertisseur
rep('static bool g_tuneLock = false;', 'static double g_attDb = 0.0; static bool g_attAuto = false; static std::atomic<float> g_adcPk{0.f};   // ATT / preampli de la cle ; crete recente du signal IQ (0..1)\nstatic bool g_tuneLock = false;')
rep('[](const float* iq, int n) { g_iq.push(iq, n * 2); SetEvent(g_dspEv); }',
    '[](const float* iq, int n) { float pk = 0.f; for (int i = 0; i < n * 2; i++) { float a = fabsf(iq[i]); if (a > pk) pk = a; } float cur = g_adcPk.load(); cur = std::max(cur * 0.985f, pk); g_adcPk.store(cur); g_iq.push(iq, n * 2); SetEvent(g_dspEv); }')
# application au demarrage de la cle
rep('    if (!g_dev.start(g_rateCode, hwLo(),', '    g_dev.setAttenuation(g_attDb);\n    if (!g_dev.start(g_rateCode, hwLo(),')
# enregistrement
rep('    wi(L"muteOnTx", g_muteOnTx);', '    wi(L"muteOnTx", g_muteOnTx); wd(L"attDb", g_attDb); wi(L"attAuto", g_attAuto ? 1 : 0);')
rep('    g_muteOnTx = ri(L"muteOnTx", 1) != 0;', '    g_muteOnTx = ri(L"muteOnTx", 1) != 0; g_attDb = rd(L"attDb", 0.0); if (g_attDb < -31.5 || g_attDb > 6.0) g_attDb = 0.0; g_attAuto = ri(L"attAuto", 0) != 0;')

# regulation automatique (minuterie)
rep('static void alignStart(bool full, const std::wstring& out = L"") {', r'''static void attAutoTick() {   // ATT/preampli automatique : plus d'attenuation si le convertisseur sature, moins quand le signal est faible
    static DWORD tLast = 0, tLow = 0, tVeryLow = 0; if (!g_attAuto || !g_running) { tLow = tVeryLow = 0; return; }
    DWORD now = GetTickCount(); float pk = g_adcPk.load(); double db = 20.0 * log10((double)pk + 1e-9);
    if (db > -3.0) { if (now - tLast > 120) { double nd = g_attDb > 0.25 ? 0.0 : std::max(-31.5, g_attDb - 3.0); if (nd != g_attDb) { g_attDb = nd; g_dev.setAttenuation(g_attDb); g_adcPk = 0.f; } tLast = now; } tLow = tVeryLow = 0; return; }   // pres de la pleine echelle
    if (db < -22.0 && g_attDb < -0.25) { if (!tLow) tLow = now; if (now - tLow > 5000) { g_attDb = std::min(0.0, g_attDb + 1.5); g_dev.setAttenuation(g_attDb); tLow = now; } } else tLow = 0;     // signal faible : on relache l'attenuation
    if (db < -28.0 && g_attDb > -0.25 && g_attDb < 0.25) { if (!tVeryLow) tVeryLow = now; if (now - tVeryLow > 12000) { g_attDb = 6.0; g_dev.setAttenuation(g_attDb); tVeryLow = now; } } else if (db > -12.0 && g_attDb > 0.25) { g_attDb = 0.0; g_dev.setAttenuation(0.0); tVeryLow = 0; } else tVeryLow = 0;
}
static void alignStart(bool full, const std::wstring& out = L"") {''')
rep('alignTick();\n        { static bool osInit', 'alignTick(); attAutoTick();\n        { static bool osInit')

# fenetre SDR-Device : ATT / preampli
a = s.index('static void openDevice() {'); b = s.index('static void openAudio() {')
s = s[:a] + r'''static void openDevice() {
    std::vector<std::wstring> rates; for (int i = 0; i < 7; i++) rates.push_back(RATE_NAMES[i]);
    int rateSel = g_rateCode - 1; double att = g_attDb; bool au = g_attAuto;
    std::vector<FormField> F = { FormField::Section(L"SDR-Device : clé ColibriNANO"),
        FormField::Combo(L"Cadence d'échantillonnage IQ", &rateSel, rates),
        FormField::Num(L"ATT / Preamp (−31,5 à +6 dB)", &att, -31.5, 6.0, L"dB"),
        FormField::Check(L"Auto : l'atténuation suit le niveau du convertisseur (sature = plus d'atténuation)", &au),
        FormField::Label(L"Négatif = atténuateur par pas de 0,5 dB ; positif = préampli +6 dB. Fréquence FI, décalages, miroir : Options > Calibration Settings.") };
    if (!runForm(g_hwnd, L"SDR-Device", F)) return;
    bool restart = (rateSel + 1) != g_rateCode; g_rateCode = rateSel + 1;
    att = std::floor(att * 2.0 + 0.5) / 2.0; if (att > 0.25) att = 6.0; g_attAuto = au; g_attDb = att; g_dev.setAttenuation(g_attDb);
    if (g_running && restart) startAll(); saveSettings();
}
''' + s[b:]

# bouton et raccourci F8
rep('L"SDR-Device [F8]", B_SDRDEV', 'L"SDR-Device", B_SDRDEV')
rep('F2 : marche/arrêt, F7 : options, F8 : cadence de la clé, M : muet.', 'F2 : marche/arrêt, F7 : options, M : muet. SDR-Device (bouton) : cadence IQ et ATT/Preamp.')
open(p, 'w', encoding='utf-8').write(s)
k = open(r'J:\claude\colibrinano\src\keys.inc', encoding='utf-8').read()
k = k.replace(' if (wp == VK_F8) { doButton(B_SDRDEV); return true; }', '', 1)
k = k.replace("    if (wp == 'H') { doButton(B_SDRDEV); return true; }\n", '', 1)
open(r'J:\claude\colibrinano\src\keys.inc', 'w', encoding='utf-8').write(k)
print('att ok', 'F8' in k, "'H')" in k)
