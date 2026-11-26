import re, json
BS = chr(92)
files = ['src/main.cpp', 'src/forms.cpp', 'src/fmgr.inc', 'src/fkeypad.inc', 'src/diag.inc']
rx = re.compile('L"((?:[^"' + BS + BS + ']|' + BS + BS + '.)*)"')
found = {}
for f in files:
    s = open(f, encoding='utf-8').read()
    for m in rx.finditer(s):
        t = m.group(1)
        ln = s.count('\n', 0, m.start()) + 1
        found.setdefault(t, []).append((f, ln))
keep = []
for t, loc in found.items():
    if not re.search('[A-Za-z' + chr(0xC0) + '-' + chr(0xFF) + ']', t): continue
    if re.fullmatch('[A-Za-z0-9_]+', t) and not re.search('[A-Z][a-z]{3,}', t): continue
    keep.append(t)
print(len(found), len(keep))
json.dump({'keep': keep, 'loc': {k: found[k][0] for k in keep}}, open('tests/strings_all.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
sh = [t for t in keep if ' ' not in t and len(t) < 32]
print(len(sh))
print(' | '.join(sh))
