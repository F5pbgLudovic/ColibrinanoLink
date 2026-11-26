# REPRISE RAPIDE — ColibrinanoLink (lire ceci seulement ; REPRENDRE.txt = journal historique, ~40 Ko, à ne lire que pour un point précis)

## État (2026-11-26)
**ColibrinanoLink 1.02** (publiée sur GitHub F5pbgLudovic/ColibrinanoLink, MIT). Livrable : `dist\ColibrinanoLink.exe` + `ftd2xx.dll` + `LISEZMOI.txt` (FR+EN) + dossier `dist\lang\` (22 fichiers) ; zip `dist\ColibrinanoLink-1.02.zip`. Prochaine version : 1.03 (changer `APP_TITLE` dans `src\main.cpp`).
Récepteur actif : **ColibriNANO seulement**. RX888 / clé « MSI.SDR » (clone RSP1, AliExpress) = **NON implémentés** (catalogue + diagnostic seulement, voir ci-dessous).

## Build / test / publication
- Build : `cmd /c "call .\build.bat"` (MSVC x86) → `bin\ColibrinanoLink.exe` ; erreurs : `Select-String 'erreur|error|LNK'`. Copier l'exe dans `dist\`, copier `lang\` dans `dist\lang\`, régénérer le zip (exe, ftd2xx.dll, LISEZMOI.txt, lang).
- Fermer d'abord ColibrinanoLink s'il tourne (droit permanent de l'utilisateur ; `CloseMainWindow`, `Stop-Process` seulement si une fenêtre modale bloque).
- **Essais : toujours** `COLIBRI_DATA=<dossier isolé>` (sinon l'exe lit/écrit les VRAIS réglages et suit le poste) + dans `<dossier>\ColibrinanoLink\reglages.ini` : `[General]` `lang=xx` `hrlOn=0` `hrlCtl=0`. Jamais d'ordre au poste pour un essai.
- Déclencheurs d'essai (variables d'environnement) : `COLIBRI_OPENSETTINGS=1|2|3|4` (réglages / calibration / SDR-Device / catalogue SDR, ferme après 9 s), `COLIBRI_GAINQ=1` (mesure du gain de la bande), `COLIBRI_DIAG=1` (exporte le diagnostic), `COLIBRI_PEAKS`, `COLIBRI_ALIGN`.
- Outils : `tests\pwpid.ps1 -procId N -out f.png` (capture PrintWindow d'une fenêtre), `tests\tabs.ps1` (onglets des réglages), `tests\optshot.ps1`, `tests\formshot.ps1`, `tests\mclick.ps1` (clic souris réel sur une fenêtre au premier plan). Scripts Python/heredoc : le shell transforme `\n` → créer le script avec l'outil Write, ou `chr(92)`.
- Publication : PATH `C:\Program Files\Git\cmd`, `C:\Program Files\GitHub CLI`. `git add -A`, message dans un fichier (`git commit -F`, ligne Co-Authored-By), `git -c credential.helper= -c 'credential.helper=!gh auth git-credential' push origin main` (idem tag), `gh release create vX.Y dist\ColibrinanoLink.exe dist\ColibrinanoLink-X.Y.zip --repo F5pbgLudovic/ColibrinanoLink --title "ColibrinanoLink VX.Y" --notes-file release-notes.md --latest`. Publier seulement sur demande.

## Règles de sécurité de l'utilisateur
- JAMAIS lancer HDSDR. Ne pas tuer son HamRadioLink. Pas de clic à l'aveugle (fenêtre visible, Sync coupé, rien envoyé au poste). Ne jamais ouvrir un FTDI autre que « Colibri* » (l'adaptateur CAT de l'IC-7000 passerait en émission). La calibration ne se modifie que dans Options > Calibration (somme FNV, repli sur `FACTORY`).
- Priorité : latence minimale (≈ 3,3 ms audio exclusif, ≈ 11–15 ms total) : ne rien ajouter dans le chemin de réception (`dsp.cpp`, `colibri.cpp`, `audio.cpp`) sans mesurer. « Si moindre risque, ne rien faire. »

## Fichiers
`src\main.cpp` interface GDI+, HamRadioLink, réglages, réalignement, gain par bande, langue · `src\forms.*` fenêtres de réglages (onglets `FormField::Tab`, `change`, `formTop`), traduction (`trw`, `langLoad`, macros CreateWindowExW/AppendMenuW/MessageBoxW) · `src\diag.inc` journal d'événements, liste USB (SetupAPI, rien n'est ouvert), catalogue `SDR_REFS`, `exportDiag` · `src\dsp.*` DSP (AGC par mode/vitesse `agcTab`, `rxGainDb`) · `src\colibri.*` pilote D2XX · `src\audio.*` WASAPI · `src\fmgr.inc`, `fkeypad.inc`, `keys.inc` (inutilisé) · `lang\xx.txt` traductions · `tests\` outils.

## Fonctions 1.01 (depuis 1.00) — 1.02 = + essai d'entrée I/Q (voir plus bas)
Réglages à onglets (Options > Réglages : Affichage, Réception, Audio, Poste, Clé, Gain par bande, Diagnostic, Mémoires) · AGC et 4 filtres rapides par mode (boutons sous le S-mètre + USER) · 8 palettes de cascade, 6 styles de spectre · gain de réception par bande (160 m–6 m + autres) avec réglage automatique (bande actuelle ; toutes les bandes : l'opérateur règle la boîte de couplage avant chaque mesure, le programme n'émet jamais) · bande entière affichée au choix d'une bande · liseret rouge bandes amateurs/CB · clic gauche maintenu = vue figée · spectre fixe · lissage S-mètre · PTT rouge avec délai de sécurité · Mute libère la carte son · 23 langues · diagnostic exportable.

## Langues (23, comme SDRLink)
Clé = texte français exact (littéral C++), valeur = traduction ; fichiers `lang\xx.txt` (`clé<TAB>traduction`, `\n` = saut de ligne, `\\` = antislash) à côté de l'exe ; français = rien à charger. Crochets : `W()`, `txt()`, `drawBtn`, macros dans `forms.h`. Langue de Windows au 1er lancement, sinon anglais ; choix dans Options > Langue (`g_langCode`, ini `[General] lang`).
Sources : `tests\master_final.txt` (lignes `N|français`), traductions brutes `tests\raw\xx.txt` + `xx.delta.txt` (lignes `N|traduction`), conversion/validation `python tests\convert_lang.py` (écrit `lang\xx.txt`). Pour ajouter un texte : l'ajouter à `master_final.txt` (nouveau N), faire traduire dans `tests\raw\xx.delta.txt`, relancer le convertisseur, copier `lang\` dans `dist\lang\`. Textes composés par concaténation : envelopper chaque morceau dans `trw(L"...")`.

## Diagnostic et autres récepteurs
- Options > Réglages > Diagnostic : « Exporter le journal » écrit `Documents\ColibrinanoLink\diagnostic-AAAAMMJJ-HHMMSS.txt` (version, Windows, USB présents avec VID:PID, réglages, événements) ; rapport à renvoyer à **f5pbg29@gmail.com**. Procédure complète pour l'essayeur : `ESSAIS-AUTRES-RECEPTEURS.md`.
- Recherches 2026-11-26 : RX888 mk2/mk3 = Cypress FX3 USB3, VID:PID 04B4:00F3 (boot) → 04B4:00F1 (firmware chargé à chaque démarrage depuis le PC), LTC2208 16 bits jusqu'à 135 MS/s, bulk IN 0x81, int16 réel ; commandes vendeur 0xAA STARTFX3, 0xAB STOPFX3, 0xAC TESTFX3, 0xAD GPIOFX3, 0xAE/0xAF I2C, 0xB2 STARTADC (Hz uint32), 0xB6 SETARGFX3 (wIndex 10 DAT31_ATT 0–63, 11 AD8370_VGA) ; firmware MIT (github.com/ringof/rx888-firmware, github.com/ik1xpv/ExtIO_sddc). Clé AliExpress « 12 bits 4 ports » = très probablement clone MSI.SDR : Mirics MSi001+MSi2500, USB 1DF7:2500, libmirisdr (GPL). Chargement du firmware RX888 et gains de la carte **non vérifiés**.
- Suite prévue seulement après réception d'un diagnostic du collègue : pilote séparé (jamais dans le chemin ColibriNANO), décimation plus lourde, tests à deux.

## Xiegu G90 / entrée I/Q par carte son (1.02)
- Le G90 a une prise « I/Q signal output » (jack stéréo 3,5 mm, face arrière entre COMM et ACC) pour carte son / logiciel PC (manuels ManualsLib) ; niveau, bande exacte (48 kHz d'échantillonnage / ±24 kHz affichés dans le manuel), canal I/Q **non documentés**.
- Fait en 1.02 : **essai d'entrée I/Q en lecture seule** (`srcincap.cpp/.h` : liste des entrées WASAPI, capture partagée 4 s dans un thread, FFT de I+jQ : niveaux, continu, raie dominante, réjection d'image, côté de la raie ; `runInputTest`/`aiReport`/`aiLog` dans `src\diag.inc` ; onglet Réglages > Diagnostic ; entrées audio aussi listées dans l'export). Doc essayeur : `ESSAI-XIEGU-G90.md`. Test machine : `COLIBRI_DIAG=1 COLIBRI_AITEST=1` (ATTENTION : capture la 1re entrée audio de l'utilisateur, 2 s, rien n'est enregistré).
- **PAS fait** : la vraie source « Carte son I/Q » dans SDR-Device (capture continue → anneau `g_iq`, cases échanger/inverser I/Q, correction DC, option correction gain/phase, accord via HamRadioLink). À écrire seulement après retour d'un rapport (mail f5pbg29@gmail.com) montrant un signal stéréo exploitable ; la ColibriNANO doit rester source par défaut et son chemin inchangé.

## Idées ExpertSDR3 non faites (inventaire du 2026-11-26)
Spots sur le spectre, stations mémorisées avec import/export, RIT/XIT, enregistreur I/Q (+ lecture), filtres notch de bande multiples, filtre de crêtes audio, binaural/RX2, profils complets, base EiBi (horaires radiodiffusion). Les plus utiles pour l'utilisateur : RIT, profils, spots (palettes déjà faites).

## À vérifier par l'utilisateur (non testé en réel)
Réalignement/gain « toutes les bandes » sur le poste (non essayé), PTT en émission, Mute et carte son pour Discord, double écran, qualité des traductions (automatiques), préampli +6 dB.
