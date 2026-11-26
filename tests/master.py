import json, re
d = json.load(open('tests/strings_all.json', encoding='utf-8'))
keep = d['keep']
ALLOW = set('Arc-en-ciel Ambre Blanc Violet Arrêtée SDR-Device Soundcard Options Start Stop FreqMgr Volume Sync Mute Notch ANotch NB-RF NB-IF Waterfall Spectrum Zoom Speed Peak Squelch Enregistrement Affichage Réception Rapide Moyen Lent Audio Égaliseur Poste Port Clé ColibriNANO Diagnostic Mémoires Calibration Aide Help Annuler Rappeler Supprimer Fermer Début Accord Mode Ajouter Insérer Remplacer Monter Descendre Mémoriser Store Auto Close Calibration… Égaliseur… partagé'.split())
out = []
for t in keep:
    if t.startswith('\\\\') or t.startswith('COLIBRI_') or '|' in t or t.endswith('.dll') or t.endswith('.exe'): continue
    if t in ('Consolas', 'Segoe UI', 'CLOptions', 'CLForm', 'ColibrinanoLinkWnd', 'CLFreqMgr', 'CLMemList', 'CLKeypad', 'General', 'Bandes', 'Memoires', 'MemHist', 'Signal/Noise', 'S-units', 'ColibrinanoLink'): continue
    if ' ' in t or any(ord(c) > 127 for c in t) or t in ALLOW:
        if re.fullmatch(r'[%0-9a-zA-Z.:_ \-]*', t) and ' ' not in t and t not in ALLOW: continue
        out.append(t)
print(len(out))
open('tests/master_fr.json', 'w', encoding='utf-8').write(json.dumps(out, ensure_ascii=False, indent=0))
# a relire : celles avec % ou \
print([t for t in out if '%' in t][:80])
print(sum(len(t) for t in out))
