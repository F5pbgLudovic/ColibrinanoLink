import re, io, os, sys, json
BS = chr(92)
root = r'J:\claude\colibrinano'
src = [l.rstrip('\n') for l in io.open(os.path.join(root, 'tests', 'master_final.txt'), encoding='utf-8')]
keys = {}
for l in src:
    n, t = l.split('|', 1); keys[int(n)] = t            # texte francais, echappe (\n = antislash n)
spec = re.compile('%[-+ 0#]*[0-9*]*(?:[.][0-9*]+)?(?:ll|l|h|hs|ls|z)?[diouxXfFeEgGcsS%]')
rawdir = os.path.join(root, 'tests', 'raw'); os.makedirs(rawdir, exist_ok=True)
codes = sys.argv[1:] or [f[:-4] for f in os.listdir(os.path.join(root, 'lang')) if f.endswith('.txt')]
for code in codes:
    p = os.path.join(root, 'lang', code + '.txt'); rp = os.path.join(rawdir, code + '.txt')
    if os.path.exists(p):
        head = io.open(p, encoding='utf-8').read(40)
        if re.match(r'[0-9]+[|]', head):
            raw_txt = io.open(p, encoding='utf-8').read()
            io.open(rp, 'w', encoding='utf-8', newline=chr(10)).write(raw_txt)
    if not os.path.exists(rp): print(code, 'absent'); continue
    use = rp
    tr = {}
    extra = ''
    for suf in ('.delta.txt', '.delta2.txt', '.delta3.txt', '.delta4.txt', '.delta5.txt'):
        dl = os.path.join(rawdir, code + suf)
        if os.path.exists(dl): extra += chr(10) + io.open(dl, encoding='utf-8').read()
    for l in (io.open(use, encoding='utf-8').read() + chr(10) + extra).split(chr(10)):
        if '|' not in l: continue
        n, t = l.split('|', 1)
        if n.strip().isdigit(): tr[int(n)] = t
    out = []; bad = []
    for n, k in keys.items():
        t = tr.get(n)
        if t is None: bad.append((n, 'absente')); continue
        # espaces de debut/fin : ceux de la source font foi
        lead = len(k) - len(k.lstrip(' ')); trail = len(k) - len(k.rstrip(' '))
        t = ' ' * lead + t.strip(' ') + ' ' * trail
        if sorted(spec.findall(t)) != sorted(spec.findall(k)): bad.append((n, 'marqueurs')); continue
        if t.count(BS + 'n') != k.count(BS + 'n'): bad.append((n, 'retours')); continue
        if t == k: continue                      # identique : inutile
        out.append(k + '\t' + t)
    io.open(os.path.join(root, 'lang', code + '.txt'), 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')
    if use == p: os.replace(p, p) if False else io.open(rp, 'w', encoding='utf-8', newline='\n').write(io.open(use, encoding='utf-8').read()) if False else None
    print(code, len(out), 'lignes ; rejets', len(bad), bad[:8])
