pd = r'J:\claude\colibrinano\src\dsp.h'
pc = r'J:\claude\colibrinano\src\dsp.cpp'
p = r'J:\claude\colibrinano\src\main.cpp'

def rep(s, a, b):
    assert a in s, a[:80]
    return s.replace(a, b, 1)

h = open(pd, encoding='utf-8').read()
h = rep(h, 'std::atomic<float> agcThreshDb{-90};', 'std::atomic<float> agcThreshDb{-90};\n    std::atomic<bool> agcAuto{false}; std::atomic<float> agcSnrDb{28}, agcAutoDb{-100};   // CAG auto : seuil = fond de bruit + S/N (comme ExpertSDR3)')
h = rep(h, 'double nbAvg_ = 0.01, nbIfAvg_ = 1e-6;', 'double nf_ = 1e-4, nfUp_ = 0, nfDn_ = 0, thrS_ = 1e-5; int autoCnt_ = 0;\n    double nbAvg_ = 0.01, nbIfAvg_ = 1e-6;')
open(pd, 'w', encoding='utf-8').write(h)

c = open(pc, encoding='utf-8').read()
c = rep(c, 'Fi_ = (double)fs / D_; an2_.setRate(Fi_);', 'Fi_ = (double)fs / D_; an2_.setRate(Fi_); nfDn_ = 1.0 - exp(-1.0 / (0.05 * Fi_)); nfUp_ = 1.0 - exp(-1.0 / (10.0 * Fi_));')
c = rep(c, 'int a = agcMode.load(); double thr = pow(10.0, agcThreshDb.load() / 20.0);',
        'if (mag < nf_) nf_ += nfDn_ * (mag - nf_); else nf_ += nfUp_ * (mag - nf_);     // fond de bruit : descend vite, remonte lentement\n'
        '    int a = agcMode.load(); double thr = pow(10.0, agcThreshDb.load() / 20.0);\n'
        '    if (agcAuto.load()) {      // CAG auto : seuil = fond de bruit + rapport S/N\n'
        '        if ((++autoCnt_ & 255) == 0) { double tg = std::max(1e-7, nf_ * pow(10.0, agcSnrDb.load() / 20.0)); thrS_ += 0.03 * (tg - thrS_); agcAutoDb.store((float)(20.0 * log10(thrS_ + 1e-12))); }\n'
        '        thr = std::max(thrS_, 1e-7);\n'
        '    }')
open(pc, 'w', encoding='utf-8').write(c)

s = open(p, encoding='utf-8').read()
s = rep(s, 'sld(cx, y0 + 124, sw, 16, L"AGC Thresh.", 0, -130, -50, [] { return (double)g_rx.agcThreshDb.load(); }, [](double v) { g_rx.agcThreshDb = (float)v; },',
        'sld(cx, y0 + 124, sw, 16, L"AGC Thresh.", 0, -130, -50, [] { return (double)(g_rx.agcAuto.load() ? g_rx.agcAutoDb.load() : g_rx.agcThreshDb.load()); }, [](double v) { g_rx.agcThreshDb = (float)v; g_rx.agcAuto = false; },')
s = rep(s, 'int lw = 92, vw = 44; txt(dc, r.left, r.top + 1, s.label, RGB(255, 255, 255), fSmall);',
        'int lw = 92, vw = 44; txt(dc, r.left, r.top + 1, (s.label == L"AGC Thresh." && g_rx.agcAuto.load()) ? std::wstring(L"AGC Auto") : s.label, RGB(255, 255, 255), fSmall);')
s = rep(s, '        for (auto& b : g_btns) if (b.id == B_RECDIR && PtInRect(&b.r, pt)) {',
        '        for (auto& sd : g_slds) if (sd.label == L"AGC Thresh." && PtInRect(&sd.r, pt)) {    // clic droit sur la ligne AGC : CAG auto (comme ExpertSDR3)\n'
        '            bool au = g_rx.agcAuto.load(); double snr = g_rx.agcSnrDb.load();\n'
        '            std::vector<FormField> F = { FormField::Section(L"AGC"), FormField::Check(L"Auto gain (le seuil suit le bruit de fond)", &au), FormField::Num(L"Signal/Noise", &snr, 6, 60, L"dB") };\n'
        '            if (runForm(g_hwnd, L"AGC", F)) { g_rx.agcSnrDb = (float)snr; g_rx.agcAuto = au; saveSettings(); } return 0; }\n'
        '        for (auto& b : g_btns) if (b.id == B_RECDIR && PtInRect(&b.r, pt)) {')
s = rep(s, 'wd(L"agcThr", g_rx.agcThreshDb.load());', 'wd(L"agcThr", g_rx.agcThreshDb.load()); wi(L"agcAuto", g_rx.agcAuto.load() ? 1 : 0); wd(L"agcSnr", g_rx.agcSnrDb.load());')
s = rep(s, 'g_rx.agcThreshDb = (float)rd(L"agcThr", -105);', 'g_rx.agcThreshDb = (float)rd(L"agcThr", -105); g_rx.agcAuto = ri(L"agcAuto", 0) != 0; g_rx.agcSnrDb = (float)rd(L"agcSnr", 28);')
open(p, 'w', encoding='utf-8').write(s)
print('agc auto ok')
