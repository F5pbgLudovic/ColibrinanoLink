# Ajoute aux fichiers lang\xx.txt les traductions des textes RX888 / RTL-SDR (1.13 / 1.14) : keys.txt (38 textes francais, un par ligne)
# et translations.tsv (code<TAB>numero<TAB>traduction). Idempotent : une cle deja presente dans lang\xx.txt n'est pas ajoutee.
# Usage : python add_lang_new.py <dossier du projet>   (ex. J:\claude\colibrinano  ou  J:\claude\colibrinano\_ Hors github)
import io, os, sys
BS = chr(92)
here = os.path.dirname(os.path.abspath(__file__))
root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(here))
keys = [l.rstrip(chr(10)) for l in io.open(os.path.join(here, 'keys.txt'), encoding='utf-8')]
keys = [k for k in keys if k]
tr = {}
for l in io.open(os.path.join(here, 'translations.tsv'), encoding='utf-8'):
    l = l.rstrip(chr(10)).rstrip(chr(13))
    if not l: continue
    code, n, t = l.split(chr(9), 2); tr[(code, int(n))] = t
added = 0
for f in sorted(os.listdir(os.path.join(root, 'lang'))):
    if not f.endswith('.txt'): continue
    code = f[:-4]; p = os.path.join(root, 'lang', f)
    s = io.open(p, encoding='utf-8', newline='').read(); nl = chr(13) + chr(10) if chr(13) + chr(10) in s else chr(10)
    have = set(l.split(chr(9), 1)[0] for l in s.replace(chr(13) + chr(10), chr(10)).split(chr(10)) if chr(9) in l)
    out = ''
    for i, k in enumerate(keys, 1):
        t = tr.get((code, i))
        if not t or k in have: continue
        if t.count(BS + 'n') != k.count(BS + 'n') or chr(9) in t: print('IGNORE', code, i, 'retours/tab'); continue
        out += k + chr(9) + t + nl; added += 1
    if out:
        if not s.endswith(nl) and s: s += nl
        io.open(p, 'w', encoding='utf-8', newline='').write(s + out)
print('lignes ajoutees :', added)
