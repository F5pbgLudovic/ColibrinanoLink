p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:80]
    s = s.replace(a, b, 1)

# etat
rep('static std::vector<MemItem> g_mems;', 'static std::vector<MemItem> g_mems;\nstatic double g_rfSplit = 0.79, g_afSplit = 0.26; static bool g_swap = false, g_collapse = false;')
# layout RF
rep('const int BP = 372;                                   // hauteur du panneau de commandes (comme HDSDR)\n    int top = H_ - BP; if (top < 200) top = 200;',
    'const int BP = g_collapse ? 0 : 372;                  // hauteur du panneau de commandes (comme HDSDR)\n    int top = H_ - BP; if (top < 200 && !g_collapse) top = 200;')
rep('int rfH = top - 22; int wfH = rfH * 79 / 100;\n    SetRect(&R_wf, 0, 0, W_, wfH); SetRect(&R_scale, 0, wfH, W_, wfH + 20); SetRect(&R_spec, 0, wfH + 20, W_, top);',
    'int rfH = top - 22; int wfH = (int)(rfH * g_rfSplit);\n'
    '    if (!g_swap) { SetRect(&R_wf, 0, 0, W_, wfH); SetRect(&R_scale, 0, wfH, W_, wfH + 20); SetRect(&R_spec, 0, wfH + 20, W_, top); }\n'
    '    else { int spH = rfH - wfH; SetRect(&R_spec, 0, 0, W_, spH); SetRect(&R_scale, 0, spH, W_, spH + 20); SetRect(&R_wf, 0, spH + 20, W_, top); }')
# layout AF
rep('int wfh = std::max(24, avail * 26 / 100);\n    SetRect(&R_afWf, rx, ay, rx + aw, ay + wfh); SetRect(&R_afScale, rx, ay + wfh, rx + aw, ay + wfh + 18); SetRect(&R_afSpec, rx, ay + wfh + 18, rx + aw, afBottom);',
    'int wfh = std::max(24, (int)(avail * g_afSplit));\n'
    '    if (!g_swap) { SetRect(&R_afWf, rx, ay, rx + aw, ay + wfh); SetRect(&R_afScale, rx, ay + wfh, rx + aw, ay + wfh + 18); SetRect(&R_afSpec, rx, ay + wfh + 18, rx + aw, afBottom); }\n'
    '    else { int sh2 = avail - wfh - 18; SetRect(&R_afSpec, rx, ay, rx + aw, ay + sh2); SetRect(&R_afScale, rx, ay + sh2, rx + aw, ay + sh2 + 18); SetRect(&R_afWf, rx, ay + sh2 + 18, rx + aw, afBottom); }')
# persistance
rep('wi(L"zoom", g_zoom);', 'wi(L"zoom", g_zoom); wd(L"rfSplit", g_rfSplit); wd(L"afSplit", g_afSplit); wi(L"swap", g_swap);')
rep('g_zoom = (int)ri(L"zoom", 1);', 'g_zoom = (int)ri(L"zoom", 1); g_rfSplit = rd(L"rfSplit", 0.79); g_afSplit = rd(L"afSplit", 0.26); g_swap = ri(L"swap", 0) != 0; if (g_rfSplit < 0.1 || g_rfSplit > 0.9) g_rfSplit = 0.79; if (g_afSplit < 0.1 || g_afSplit > 0.9) g_afSplit = 0.26;')
# glisser les separateurs : bords du bandeau d'echelle
rep('        if (PtInRect(&R_afSpec, pt) || PtInRect(&R_afWf, pt)) {\n            int e = PtInRect(&R_afSpec, pt) ? afEdgeAt(x) : 0;',
    '        { RECT a = R_scale; InflateRect(&a, 0, 3); if (PtInRect(&a, pt) && (y <= R_scale.top + 4 || y >= R_scale.bottom - 4 || true)) { g_drag = 9; SetCapture(h); return 0; } }\n'
    '        { RECT a = R_afScale; InflateRect(&a, 0, 3); if (PtInRect(&a, pt)) { g_drag = 10; SetCapture(h); return 0; } }\n'
    '        if (PtInRect(&R_afSpec, pt) || PtInRect(&R_afWf, pt)) {\n            int e = PtInRect(&R_afSpec, pt) ? afEdgeAt(x) : 0;')
rep('        else if (g_drag == 8) setSquelchFromDial(x, y);',
    '        else if (g_drag == 8) setSquelchFromDial(x, y);\n'
    '        else if (g_drag == 9) { int rfH = R_bot.top - 22; double r = g_swap ? (double)(rfH - y + 10) / rfH : (double)(y - 10) / rfH; g_rfSplit = clampf(r, 0.1, 0.9); layoutAll(); }\n'
    '        else if (g_drag == 10) { int top = std::min<int>(R_afWf.top, R_afSpec.top), bot = std::max<int>(R_afWf.bottom, R_afSpec.bottom); int avail = bot - top; double r = g_swap ? (double)(bot - y - 9) / avail : (double)(y - top - 9) / avail; g_afSplit = clampf(r, 0.1, 0.9); layoutAll(); }')
# menu Visualization : Collapse et Swap actifs
rep('AppendMenuW(vis, MF_STRING | MF_GRAYED, 914, L"Show upper Display only (Collapse)\\tShift+C"); AppendMenuW(vis, MF_STRING | MF_GRAYED, 915, L"Swap Spectrum/Waterfall position\\tS");',
    'AppendMenuW(vis, MF_STRING | (g_collapse ? MF_CHECKED : 0), 914, L"Show upper Display only (Collapse)\\tShift+C"); AppendMenuW(vis, MF_STRING | (g_swap ? MF_CHECKED : 0), 915, L"Swap Spectrum/Waterfall position\\tS");')
rep('    else if (c == 950) g_autostart = !g_autostart;', '    else if (c == 914) { g_collapse = !g_collapse; layoutAll(); } else if (c == 915) { g_swap = !g_swap; layoutAll(); }\n    else if (c == 950) g_autostart = !g_autostart;')
open(p, 'w', encoding='utf-8').write(s)

k = open(r'J:\claude\colibrinano\src\keys.inc', encoding='utf-8').read()
k = k.replace("        if (wp == 'Y') { doButton(B_LOCK); return true; }", "        if (wp == 'C') { g_collapse = !g_collapse; layoutAll(); return true; }\n        if (wp == 'Y') { doButton(B_LOCK); return true; }", 1)
k = k.replace("    if (wp == 'C') { doButton(B_LOEQ); return true; }", "    if (wp == 'C') { doButton(B_LOEQ); return true; }\n    if (wp == 'S') { g_swap = !g_swap; layoutAll(); return true; }", 1)
open(r'J:\claude\colibrinano\src\keys.inc', 'w', encoding='utf-8').write(k)
print('split ok')
