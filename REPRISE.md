# REPRISE RAPIDE — ColibrinanoLink (lire ceci seulement ; REPRENDRE.txt = journal historique, ~40 Ko, à ne lire que pour un point précis)

## DEUX PROJETS EN PARALLELE (2026-11-27)
1. **Version EN LIGNE** (ce dossier, dépôt git) = **1.04 PUBLIÉE** (tag `v1.04`), sans source SDRplay. Rien de propriétaire dedans. Local NON publiée : **1.05** = indicateur permanent « SANS RÉCEPTION » (rouge, centre du spectre, quand la réception n'est pas démarrée ; rien n'est bloqué), pas vérifié visuellement. Contenu 1.04 : alerte HamRadioLink injoignable (12 s, boîte Oui/Non) + message « Clé / récepteur absent ou arrêté » dans la barre d'état, **sans bloquer** la télécommande du poste (l'utilisateur s'en sert pour la tester sans clé).
2. **Version PERSO hors GitHub** = dossier `_ Hors github\` (ignoré par git, NE JAMAIS pousser) : titre `ColibrinanoLink v100.06 2026` (sans @F5PBG), source SDRplay (Sync gardée active : fréquence et mode suivent le poste), + `pilotes\` (archive d'installation : pilotes FTDI 2.12.36.20, API SDRplay 3.15 officielle, spec PDF, `INSTALLER-LES-PILOTES.bat`). Lire `_ Hors github\REPRISE-PERSO.md`. Version perso actuelle : 100.06 (même indicateur) ; prochaine 100.07.
- Pourquoi : la licence de l'API SDRplay n'autorise pas (à confirmer) sa redistribution. 2 mails envoyés à support@sdrplay.com ; réponse attendue. Si accord : reporter `ac0d5e5` + `36ada0a` (branche locale `perso-sdrplay`) puis le correctif Sync (voir REPRISE-PERSO.md).
- Notes de release 1.05 avec marche à suivre essayeurs (SDRplay/RX888/G90) : `_ Hors github
otes-release-1.05-sdrplay.md`.
- Les deux versions évoluent séparément : une amélioration utile aux deux se fait à la main dans les deux dossiers (src\main.cpp surtout).

## État (2026-11-27)
**ColibrinanoLink 1.04** (publiée sur GitHub F5pbgLudovic/ColibrinanoLink, MIT). Livrable : `dist\ColibrinanoLink.exe` + `ftd2xx.dll` + `LISEZMOI.txt` (FR+EN) + dossier `dist\lang\` ; zip `dist\ColibrinanoLink-1.04.zip`. Version affichée : `APP_TITLE` dans `src\main.cpp`. Récepteur : **ColibriNANO seulement** ; RX888 / MSI.SDR / G90 = catalogue, diagnostic et essai d'entrée I/Q seulement.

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

## DNR / DNF de SDRLink (1.03)
- `src\dnr.h/.cpp` + `src
nn_weights.inc` : portage de `J:\claude\SDRLink\src\Dnr.cs` et `Notch.cs`. DNR : 1 IA RNNoise (≈ 20 ms mesurés), 2 Wiener (21,3 ms), 3 MMSE-LSA (21,3 ms) ; DNF : 1 d'origine (0 ms), 2 adaptatif NLMS (0 ms), 3 spectral (42,7 ms). Type 0 = réglages d'origine (ALE `nr_`, AutoNotch `an2_`) = **défaut, latence nulle**.
- Dans `dsp.cpp` (`demodSample`, `fxRun`) : types choisis par `nrType/nrLevel/dnfType/dnfLevel` (atomiques) ; création dans le fil DSP ; `fxDelayMs()` ajouté à la latence du titre. UI : clic droit sur NR / ANotch (menu type + niveau), Réglages > Réception, curseur vertical = niveau (`g_dspSel` 4 = ANotch). Persistance ini : nrType, nrLevel, dnfType, dnfLevel.
- Essais hors ligne : `tests\dnrtest.cpp` (algorithmes seuls : cohérence 1/480 échantillons, retard, réduction) et `tests
xtest.cpp` (chaîne Receiver complète). Licence : RNNoise BSD, voir `THIRD-PARTY-NOTICES.md`.

## Autres changements 1.03
- Clic gauche maintenu + glisser dans spectre/cascade = **déplace la vue** (`g_panX0/g_panC0/g_panMoved`, zoom > 1 requis, spectre fixe activé automatiquement) ; un clic simple (< 4 px) accorde au relâchement. Le poste n'est plus accordé pendant le glissement.
- Bouton **USER** des filtres rapides : en quittant une largeur personnalisée pour un filtre rapide, elle est mémorisée par mode (`g_userBw`, ini `ubw<mode>_lo/hi`) et USER la retrouve.
- Catalogue SDR : toute la famille SDRplay détectée par VID 1DF7 (`vpMatch`, pid 0xFFFF, hors 1DF7:2500 = MSI.SDR) ; libellés longs sur 2 lignes dans les fenêtres de réglages.
- Essais : `COLIBRI_FXON=1` active NR + ANotch au démarrage. Piège PowerShell : `$H` et `$h` sont la même variable (insensible à la casse) -> utiliser `$CH` pour la hauteur client.

## Idées ExpertSDR3 non faites (inventaire du 2026-11-26)
Spots sur le spectre, stations mémorisées avec import/export, RIT/XIT, enregistreur I/Q (+ lecture), filtres notch de bande multiples, filtre de crêtes audio, binaural/RX2, profils complets, base EiBi (horaires radiodiffusion). Les plus utiles pour l'utilisateur : RIT, profils, spots (palettes déjà faites).

## À vérifier par l'utilisateur (non testé en réel)
Réalignement/gain « toutes les bandes » sur le poste (non essayé), PTT en émission, Mute et carte son pour Discord, double écran, qualité des traductions (automatiques), préampli +6 dB.


## Premier rapport d'essayeur (2026-11-27, version 1.01)
Utilisateur francophone, Windows 11 (build 26200), **SDRplay RSP1B officiel 1DF7:3050 (pilote WinUSB installe)**, FTdx10 + HamRadioLink. Rapport : ftd2xx.dll introuvable (exe lance sans dll, normal sans ColibriNANO), HamRadioLink 'connected 0' alors qu'il l'etait cote HamRadioLink (verifier port 7809 / serveur IP actif). 1.03 detecte toute la famille SDRplay (VID 1DF7 hors MSi2500, pMatch 0xFFFF). Piste : support RSP1B via l'API officielle sdrplay_api (DLL proprietaire, licence a verifier) ; rien d'ecrit.


## Rappels de reprise (2026-11-27)
- Ne jamais lancer en meme temps la version en ligne et la version perso (une seule ouvre la cle).
- Etat GitHub : release 1.04 publiee ; la 1.05 (indicateur SANS RECEPTION) est poussee sur main mais NON releasee (pas de tag ni de release) : a publier quand l'utilisateur le demande.
- Sauvegarde du depot complet (avec la branche perso-sdrplay) : _ Hors github\sauvegardes\depot-git-2026-11-27.bundle.

- 1.06 / perso v100.07 (2026-11-27) : fenetre redimensionnable bien en dessous de l ancienne taille minimale (360x260) ; toute l interface (dessin, boutons, curseurs, souris, menus) est reduite proportionnellement (g_ui dans main.cpp, base 1100x690). NON publiee, NON poussee (commit local seulement).
