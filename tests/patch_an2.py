p = r'J:\claude\colibrinano\src\dsp.h'
h = open(p, encoding='utf-8').read()
new = open(r'J:\claude\colibrinano\tests\autonotch_new.txt', encoding='utf-8').read()
# fond voisin : decalages 8..30 cases (compatible avec k0 = 200 Hz)
new = new.replace('std::max(20, (int)(200.0 / bin))', 'std::max(34, (int)(200.0 / bin))')
new = new.replace('(cs[k - 9] - cs[k - 50] + cs[k + 51] - cs[k + 10]) / 82.0', '(cs[k - 7] - cs[k - 30] + cs[k + 31] - cs[k + 8]) / 46.0')
a = h.index('// ---------- notch automatique (annulation de battements)')
b = h.index('// ---------- filtre adaptatif de ligne (ALE, NLMS)')
h = h[:a] + new + '\n' + h[b:]
open(p, 'w', encoding='utf-8').write(h)
print('ok')
