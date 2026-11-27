# REPRISE RAPIDE — ColibrinanoLink (lire ceci seulement ; REPRENDRE.txt = journal historique, ~40 Ko, à ne lire que pour un point précis)

## ETAT ET DEUX PROJETS (2026-11-27)
1. **EN LIGNE** (ce dossier, git, MIT) = **1.06 PUBLIÉE** (tag `v1.06`, exe + zip `dist\ColibrinanoLink-1.06.zip`), sans source SDRplay. Contenu cumulé : alerte HamRadioLink injoignable (12 s, Oui/Non), message « Clé / récepteur absent ou arrêté » SANS bloquer la télécommande du poste, indicateur rouge « SANS RÉCEPTION » au centre du spectre, **fenêtre réductible jusqu'à 360x260** (interface mise à l'échelle : `g_ui`, `ctsC()`, StretchBlt dans `paint()`, souris recalée au début de `WndProc`, base virtuelle 1100x690 dans WM_SIZE). Aide intégrée et LISEZMOI FR+EN à jour. Récepteur : **ColibriNANO seulement** ; RX888 / MSI.SDR / G90 / SDRplay = catalogue, diagnostic, essais. Prochaine : 1.07.
- **1.07 LOCALE (commit local, NON publiée)** : onglet « Mise à jour » dans Options > Réglages (après « Mémoires ») = bouton « Rechercher et installer la mise à jour » + coche « Mettre à jour automatiquement au démarrage » (`g_autoUpd`, ini `autoUpd`). Code : bloc « mise a jour depuis GitHub » avant `openSettings()` dans `src\main.cpp` (`updLatestTag`, `updInstall`, `updManual`, `updAutoProc`, message `WM_APP+41`). Principe : PowerShell cache télécharge `releases/latest` (API) puis `ColibrinanoLink-X.YY.zip` (barre de progression = taille du fichier) ; un script .ps1 temporaire attend la fermeture, copie l'exe en `ColibrinanoLink-prev.exe` (un seul gardé), `Expand-Archive -Force`, relance, se supprime. Jamais pendant TX / enregistrement. WinINet/urlmon abandonnés (trop lents ici). Testé en réel sur copie isolée (version factice 1.05 -> 1.06 : OK, 2 s). Onglet pas vérifié visuellement. **Pour publier** : tag v1.07, `release-notes.md` déjà prêt, zip `dist\ColibrinanoLink-1.07.zip` prêt. Pas dans la version perso (voulu).
- À FAIRE demandé par l'utilisateur (fichier « A faire sur claude après mise à jour.txt ») : étalonnage du S-mètre décalé par rapport à un récepteur quand la clé est sur une FI : une mesure permettra d'ajouter un offset sur le S-mètre.
2. **PERSO hors GitHub** = `_ Hors github\` (git-ignoré, NE JAMAIS pousser) : `ColibrinanoLink v100.07 2026`, source SDRplay (Sync active), `pilotes\` (archive d'installation FTDI + API SDRplay 3.15). Lire `_ Hors github\REPRISE-PERSO.md` seulement. Prochaine : 100.08.
- SDRplay : licence de redistribution de l'API à confirmer ; 2 mails ENVOYÉS à support@sdrplay.com (2026-11-27), réponse attendue. Accord → `git cherry-pick ac0d5e5 36ada0a` (branche locale `perso-sdrplay`) + correctif Sync (voir REPRISE-PERSO.md). Refus → rien à faire (la version en ligne n'a pas SDRplay). Notes essayeurs : `_ Hors github\notes-release-1.05-sdrplay.md`.
- Les deux versions évoluent séparément : une amélioration utile aux deux se reporte à la main (`src\main.cpp`).
- Ne jamais lancer les deux versions en même temps (une seule ouvre la clé).
- Sauvegarde dépôt complet : `_ Hors github\sauvegardes\depot-git-2026-11-27.bundle`.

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

- (2026-11-27, ne pas changer le numero : l utilisateur garde 1.06 / v100.07) echelle de l interface basee sur la taille de l ecran + redimensionnement a proportions verrouillees (WM_SIZING, ratio de l ecran). Local seulement : la release GitHub v1.06 contient la version precedente. Fermetures spontanees signalees : non reproduites.

- 2026-11-27 (soir) ETALONNAGE S-METRE : Options > Calibration, section « Etalonnage du S-metre » (S du poste 0-9 + dB au-dessus de S9, bouton Etalonner maintenant = offset calcule ; applique a la validation ; Live affiche l offset ; Reinit = 0). Variable g_sOff (dB), ajoutee a sMeterSmoothed() dans l affichage seulement (cadran + texte), sauvee dans calibration.ini (sOff). Fait dans les 2 versions (en ligne : dans la 1.07 locale non publiee ; perso : v100.08). Pas vu a l ecran (necessite clics), a tester avec un signal stable.
