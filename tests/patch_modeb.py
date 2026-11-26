p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()

def rep(a, b):
    global s
    assert a in s, a[:90]
    s = s.replace(a, b, 1)

# etat : mode du VFO B (lu / ecrit par HamRadioLink : « Mode2 »)
rep('static std::mutex g_hrlMu; static std::string g_radioMode, g_setModeReq;', 'static std::mutex g_hrlMu; static std::string g_radioMode, g_setModeReq, g_radioModeB, g_setModeBReq; static std::atomic<bool> g_hrlNoMode2{false};')

# thread : ecriture du mode du VFO B, puis lecture
rep('            std::string sm; { std::lock_guard<std::mutex> l(g_hrlMu); sm = g_setModeReq; g_setModeReq.clear(); }',
    '            std::string smb; { std::lock_guard<std::mutex> l(g_hrlMu); smb = g_setModeBReq; g_setModeBReq.clear(); }\n'
    '            if (!smb.empty()) { if (!hrlAsk(s, "set dropdown Mode2 " + smb, rep)) break; if (rep == "ERROR") g_hrlNoMode2 = true; g_holdUntil = GetTickCount() + 700; }\n'
    '            std::string sm; { std::lock_guard<std::mutex> l(g_hrlMu); sm = g_setModeReq; g_setModeReq.clear(); }')
rep('if ((tick++ % 5) == 0) { if (!hrlAsk(s, "get dropdown-text Mode", rep)) break;',
    'if ((tick % 5) == 2 && !g_hrlNoMode2.load()) { if (!hrlAsk(s, "get dropdown-text Mode2", rep)) break; if (rep == "ERROR") g_hrlNoMode2 = true; else { size_t c = rep.find(\':\'); std::lock_guard<std::mutex> l(g_hrlMu); g_radioModeB = (c == std::string::npos) ? rep : rep.substr(c + 1); } }\n'
    '            if ((tick++ % 5) == 0) { if (!hrlAsk(s, "get dropdown-text Mode", rep)) break;')

# suivi du mode : celui du VFO choisi
rep('    std::string md; { std::lock_guard<std::mutex> l(g_hrlMu); md = g_radioMode; }\n    if (md != g_lastRadioMode)',
    '    std::string md; { std::lock_guard<std::mutex> l(g_hrlMu); md = g_radioMode; if (g_vfoB && !g_radioModeB.empty()) md = g_radioModeB; }   // VFO B : mode du VFO B si HamRadioLink le fournit\n    if (md != g_lastRadioMode)')

# envoi du mode : au VFO choisi
rep('static const char* radioModeName(int m)',
    'static void radioSetMode(int m);\nstatic const char* radioModeName(int m)')
rep('// ---- listes deroulantes comme HDSDR ----',
    'static void radioSetMode(int m) {   // mode du VFO choisi (A : « Mode », B : « Mode2 » ; Sync et Piloter requis)\n'
    '    if (!(g_sync && g_hrlCtl && g_hrlConn)) return;\n'
    '    if (g_vfoB) { if (g_hrlNoMode2.load()) { g_status = L"Mode du VFO B : HamRadioLink doit être mis à jour (commande Mode2)"; return; } std::lock_guard<std::mutex> l(g_hrlMu); g_setModeBReq = radioModeName(m); }\n'
    '    else { std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(m); }\n}\n'
    '// ---- listes deroulantes comme HDSDR ----')
rep('    if (g_sync && g_hrlCtl && g_hrlConn) { std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(bd.mode); }', '    radioSetMode(bd.mode);')
rep('userTune(m.f); if (g_sync && g_hrlCtl && g_hrlConn) { std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(m.mode); } },', 'userTune(m.f); radioSetMode(m.mode); },')
rep('layoutAll(); if (g_sync && g_hrlCtl && g_hrlConn) { std::lock_guard<std::mutex> l(g_hrlMu); g_setModeReq = radioModeName(id - B_MODE); } }', 'layoutAll(); radioSetMode(id - B_MODE); }')
# bascule de VFO : reprendre le mode du VFO choisi
rep('g_vfoB = !g_vfoB; long long fa = g_radioHz,', 'g_vfoB = !g_vfoB; g_lastRadioMode.clear(); long long fa = g_radioHz,')
open(p, 'w', encoding='utf-8').write(s)
print('modeb ok')
