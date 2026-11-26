import json, re, io
BS = chr(92)
raw = json.load(open('tests/master_fr.json', encoding='utf-8'))

def decode(t):
    out = []; i = 0
    while i < len(t):
        c = t[i]
        if c == BS and i + 1 < len(t):
            n = t[i + 1]
            if n == 'n': out.append('\n'); i += 2; continue
            if n == 'r': out.append('\r'); i += 2; continue
            if n == BS: out.append(BS); i += 2; continue
            if n == '"': out.append('"'); i += 2; continue
            if n == "'": out.append("'"); i += 2; continue
            if n == 'x':
                j = i + 2; h = ''
                while j < len(t) and len(h) < 4 and t[j] in '0123456789abcdefABCDEF': h += t[j]; j += 1
                out.append(chr(int(h, 16))); i = j; continue
        out.append(c); i += 1
    return ''.join(out)

def esc(t):
    return t.replace(BS, BS + BS).replace('\n', BS + 'n').replace('\r', BS + 'r')

units = re.compile('%[-+ 0#]*[0-9*]*(?:[.][0-9*]+)?(?:ll|l|h|hs|ls|z)?[diouxXfFeEgGcsS%]')
drop_exact = set(['Close', 'Store', 'Auto', 'Help', 'Peak', 'S-units', 'Recording: Paused', 'Recording : AF', 'w, ccs=UTF-8', 'ColibrinanoLink 1.00 @F5PBG 2026'])
final = []
for t0 in raw:
    t = decode(t0)
    if t in drop_exact: continue
    if t.startswith('Time=') or ' - diagnostic report' in t or t.startswith('Local time') or 'CPUs' in t or t.startswith('Running ') or t.startswith('ATT %.1f') or t.startswith('HamRadioLink: enabled') or t.startswith('Status: ') or 'Window title' in t or '--- ' in t or t.startswith('Windows %lu'): continue
    if ';' in t and '(' in t and len(t) < 60: continue
    if t.lstrip().startswith('if (') or t.startswith(') =='): continue
    if t.startswith('ColibrinanoLink — low-latency'): continue       # aide anglaise deja fournie
    r = units.sub('', t); r = re.sub(r'\b(Hz|kHz|MHz|GHz|dB|dBFS|ms|MS/s|min|s|k|M|CPU|RF|AF|IF|S\d?|GB|MB)\b', '', r)
    if not re.search('[A-Za-z' + chr(0xC0) + '-' + chr(0x24F) + ']', r): continue
    if re.fullmatch(r'[0-9A-F:% ]+', t): continue
    final.append(t)
# unique
seen = set(); res = []
for t in final:
    if t not in seen: seen.add(t); res.append(t)
print(len(res), sum(len(x) for x in res))
with io.open('tests/master_final.txt', 'w', encoding='utf-8', newline='\n') as f:
    for i, t in enumerate(res, 1): f.write('%d|%s\n' % (i, esc(t)))
json.dump(res, open('tests/master_final.json', 'w', encoding='utf-8'), ensure_ascii=False)
