# REPRISE RAPIDE — ColibrinanoLink (lire ceci seulement ; REPRENDRE.txt = journal historique, 30 Ko, à ne lire que pour un point précis)

## État (2026-11-26)
ColibrinanoLink 1.00 complet. GitHub : F5pbgLudovic/ColibrinanoLink (public, MIT). Livrable : `dist\ColibrinanoLink.exe` + `ftd2xx.dll` + `LISEZMOI.txt` (FR+EN) ; `README.md` bilingue ; aide intégrée (F1) FR/EN selon la langue Windows.
Prochaine version : 1.01 (changer `APP_TITLE` dans `src\main.cpp`).

## Build / test
- `cmd /c "call .\build.bat"` (MSVC x86) → `bin\ColibrinanoLink.exe` ; chercher les erreurs avec `Select-String 'erreur|error'` (sortie en français). Copier l'exe dans `dist\` + régénérer le zip (exe, ftd2xx.dll, LISEZMOI.txt).
- Sauvegarde avant gros changement : `src\main.cpp.bakNN` (ignorés par git).
- Déclencheurs d'essai (variables d'environnement) : `COLIBRI_PEAKS=fichier`, `COLIBRI_ALIGN=fichier`, `COLIBRI_OPENSETTINGS=1|2|3` (réglages / calibration / SDR-Device, ferme après 9 s).
- Python/heredoc : le shell transforme `\n` — utiliser `chr(92)` pour écrire un antislash dans un patch ; `Write` pour les scripts.

## Règles de sécurité de l'utilisateur
- JAMAIS lancer HDSDR (il le lance lui-même). Ne pas tuer son HamRadioLink. Pas de clic à l'aveugle (fenêtre visible, Sync coupé, rien envoyé au poste pour un essai). Essais sur copie isolée, TX = 0.
- Ne jamais ouvrir un FTDI autre que « Colibri* » (l'adaptateur CAT de l'IC-7000 passerait en émission).
- Calibration modifiable UNIQUEMENT dans Options > Calibration (`calibration.ini` + somme FNV, repli sur `FACTORY` dans l'exe).

## Fichiers
`src\colibri.*` pilote USB D2XX · `src\dsp.*` DSP (AGC auto, AutoNotch FFT 4096, NR/NB, égaliseur) · `src\audio.*` WASAPI · `src\main.cpp` interface GDI+, HamRadioLink, calibration, réalignement auto, ATT · `src\forms.*` fenêtres (Live/liveSel = rafraîchissement 300 ms) · `src\keys.inc` (seuls F1 F2 F5 F7 M flèches) · `src\fmgr.inc` FreqMgr · `src\fkeypad.inc` clavier de fréquence · `src\rec.h`, `src\mp3.h` REC + MP3 (Media Foundation) · `tests\` scripts d'essai, proxy ftd2xx (x86/x64).

## Protocole de la clé
Trames 11 octets `55×5 01 cmd d0 d1 d2 d3` : 01 = fréquence f·2³²/122,88 MHz ; 02 = contrôle (d0 cadence 1..7 = 96k..2,56M, d2 = 0x02 si ≥1,5M | 0x08 marche | 0x01 si LO>55 MHz, d3 impulsions 0x40/0x80) ; 03 = registre ADC (d0 valeur, d1 reg ; préampli +6 dB = `03 C0 25`, arrêt `03 00 25`) ; **04 d0 = 2×|dB|** atténuation 0..−31,5 dB. Flux : paquets de 512 o, 84 échantillons I24/Q24 (126 I16/Q16 si cadence ≥ 1,5M). ATT relevé avec un mandataire ftd2xx 64 bits sur ExpertSDR3 (`tests\proxy64.cpp`).

## Mode FI du poste (FT-2000)
Clé sur sortie FI 69,450 MHz, miroir actif, LO matériel fixe 69 450 000 Hz + décalage global (−6,8 Hz) ; décalages de mode déplacent l'axe (LSB 1520, USB −1400, CW/CW-R 60, PKT-U −1440, PKT-L 1560, AM/FM 60). HamRadioLink TCP 7809 : `get frequencies`, `set frequency-hz`, `Mode`/`Mode2` (HRL ≥ 1.22 pour le CW/CW-R correct).

## Changements du 2026-11-26 (fin)
ATT/Preamp dans SDR-Device (menu dB + Auto + valeur live) ; F8/F6/F3/F4/F11 et tous les raccourcis cachés supprimés ; boutons Full Screen/Minimize/Exit supprimés ; Options : Visualization = Swap seul, canaux In/Out, Mouse Wheel, CAT, About, Record IQ supprimés ; « RF Front-End Configuration » → « Réglages divers » (cadence IQ retirée, redondante avec SDR-Device) ; « Calibration Settings » → « Calibration » ; Misc Options = Autostart + Show Time in UTC (décoché = heure locale en bas et dans la cascade) ; fermeture pendant un REC = demande d'enregistrer le QSO.

## À vérifier par l'utilisateur
Effet du préampli +6 dB (mesure peu nette), mode ATT Auto sur signaux réels, clavier de fréquence, ligne curseur cascade, zoom clic droit, zoom AF 10 kHz, menus Options après simplification.

## Publication (méthode)
PATH : `C:\Program Files\Git\cmd`, `C:\Program Files\GitHub CLI`. Push : `git -c credential.helper= -c 'credential.helper=!gh auth git-credential' push origin main` (idem tag). Release : `gh release create vX.Y dist\ColibrinanoLink.exe dist\ColibrinanoLink-X.Y.zip --repo F5pbgLudovic/ColibrinanoLink --title "ColibrinanoLink VX.Y" --notes-file notes.md --latest`. Commit : message dans un fichier (`git commit -F`).
