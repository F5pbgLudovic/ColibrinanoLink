p = r'J:\claude\colibrinano\src\main.cpp'
s = open(p, encoding='utf-8').read()
a = s.index('    case WM_KEYDOWN:')
b = s.index('    case WM_DESTROY:')
s = s[:a] + '    case WM_KEYDOWN: case WM_SYSKEYDOWN: if (onKey(wp)) return 0; if (m == WM_SYSKEYDOWN) break; return 0;\n' + s[b:]
w = s.index('static LRESULT CALLBACK WndProc')
s = s[:w] + '#include "keys.inc"\n' + s[w:]
s = s.replace('case WM_DESTROY: KillTimer(h, 1); saveSettings();', 'case WM_DESTROY: KillTimer(h, 1); if (!g_noSave) saveSettings();')
open(p, 'w', encoding='utf-8').write(s)
print('ok')
