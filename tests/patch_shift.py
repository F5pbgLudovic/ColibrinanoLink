p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:80]
    s = s.replace(a, b, 1)

# 1. zone morte pour le glisser clic droit (decalage de la FI) : un simple clic droit ne decale plus
rep('static void ifShiftSet(float v)', 'static bool g_dragMoved = false;\nstatic void ifShiftSet(float v)')
rep('else if (g_drag == 4) { double fs = ColibriDevice::rateHz(g_rateCode) / g_zoom;', 'else if (g_drag == 4) { if (!g_dragMoved && abs(x - g_dragX) < 12) return 0; g_dragMoved = true; double fs = ColibriDevice::rateHz(g_rateCode) / g_zoom;')
rep('g_drag = 4; g_dragX = x; g_dragShift0 = g_rx.ifShift.load(); SetCapture(h); }', 'g_drag = 4; g_dragX = x; g_dragMoved = false; g_dragShift0 = g_rx.ifShift.load(); SetCapture(h); }')
# 2. interpolation : le centre de la case est a l'entier (pas de demi-case)
rep('double fb = binOf(0.5 * (f1 + f2)) - 0.5;', 'double fb = binOf(0.5 * (f1 + f2));')
# 3. indicateur du decalage de FI
rep('txt(dc, sp.right - 6, sp.top + 3, W(L"AF %d dBFS", (int)mx), RGB(0, 255, 0), fTiny, TA_RIGHT);',
    'txt(dc, sp.right - 6, sp.top + 3, W(L"AF %d dBFS", (int)mx), RGB(0, 255, 0), fTiny, TA_RIGHT);\n'
    '    if (fabs(g_rx.ifShift.load()) > 0.5f) txt(dc, sp.right - 6, sp.top + 17, W(L"IF shift %+.0f Hz (clic milieu = 0)", (double)g_rx.ifShift.load()), RGB(255, 170, 0), fTiny, TA_RIGHT);')
open(p, 'w', encoding='utf-8').write(s)
print('ok')
