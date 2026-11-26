# ColibrinanoLink

**FR** — Logiciel Windows de réception pour la clé **Sunsdr ColibriNANO** : pilote USB direct (FTDI D2XX, sans ExtIO), latence très faible (≈ 9 ms en audio exclusif), fonctions d'HDSDR, et mode « FI du poste » (clé branchée sur la sortie FI 69,45 MHz d'un émetteur-récepteur, suivi fréquence/mode par [HamRadioLink](https://github.com/F5pbgLudovic/HamRadioLink)).
**EN** — Windows receiver for the **Sunsdr ColibriNANO** key: direct USB driver (FTDI D2XX, no ExtIO), very low latency (≈ 9 ms with exclusive audio), HDSDR-like features, and a "radio IF" mode (key plugged on a transceiver's 69.45 MHz IF output, frequency/mode follow via HamRadioLink).

Auteur / author : F5PBG — licence MIT.

## Télécharger / Download
Dernière version : onglet **Releases** (`ColibrinanoLink.exe` + `ftd2xx.dll` + `LISEZMOI.txt`). Aucun installateur : décompresser et lancer. / Latest build: **Releases** tab; unzip and run.

## Fonctions / Features
| FR | EN |
|---|---|
| Spectre + cascade RF (heures), spectre + cascade audio, S-mètre, zoom linéaire | RF spectrum + waterfall (time stamps), AF spectrum + waterfall, S-meter, linear zoom |
| Modes LSB USB CW DIG AM SAM FM, AGC (clic droit : AGC auto), NR (niveau), NB RF/IF, AFC, Notch manuel, AutoNotch (8 tons), squelch | Modes LSB USB CW DIG AM SAM FM, AGC (right-click: auto AGC), NR (level), NB RF/IF, AFC, manual notch, AutoNotch (8 tones), squelch |
| Égaliseur 10 bandes, filtres par mode, FreqMgr (bandes comme HDSDR), clavier de fréquence + Mem | 10-band equalizer, per-mode filters, FreqMgr (HDSDR-style bands), frequency keypad + Mem |
| REC audio → MP3 (pause, stop, dossier au clic droit) ; fermeture pendant un REC : demande d'enregistrer le QSO | Audio REC → MP3 (pause, stop, folder on right-click); closing during a REC asks to save the QSO |
| **SDR-Device** : cadence IQ 96 k–2,56 M, **ATT/Preamp −31,5 à +6 dB** (menu déroulant, mode **Auto** avec valeur en direct) | **SDR-Device**: IQ rate 96 k–2.56 M, **ATT/Preamp −31.5…+6 dB** (drop-down, **Auto** mode with live value) |
| Mode FI radio : VFO A/B, mode par VFO, Sync, Mute PTT (son coupé pendant l'émission) | Radio-IF mode: VFO A/B, per-VFO mode, Sync, Mute PTT (audio muted while transmitting) |
| **Options > Calibration** : FI, décalage global, décalages par mode, miroir, horloge, S9 ; **réalignement automatique** sur les porteuses de radiodiffusion (grille 5 kHz) | **Options > Calibration**: IF, global offset, per-mode offsets, mirror, clock, S9; **automatic realignment** on broadcast carriers (5 kHz grid) |
| Réglages divers, Autostart, heure UTC/locale | Misc settings, Autostart, UTC/local time |

## Touches / Keys
`←` `→` accord/tune · `↑` `↓` pas/step · `F1` aide/help · `F2` marche-arrêt/start-stop · `F5` sortie audio/audio output · `F7` options · `M` muet/mute. Pas d'autre raccourci. / No other shortcut.

## Utilisation / Use
1. Fermer HDSDR et ExpertSDR3 (la clé n'a qu'un utilisateur). / Close HDSDR and ExpertSDR3 (one user at a time).
2. Lancer `ColibrinanoLink.exe`. Réglages dans `%APPDATA%\ColibrinanoLink` (automatique). / Settings are stored automatically.
3. Sécurité : seul un FTDI nommé « ColibriNANO » est ouvert (les autres adaptateurs, ex. CAT d'un poste, ne sont jamais touchés). / Only a FTDI named "ColibriNANO" is opened.

## Compiler / Build
Visual Studio 2022 Build Tools (x86) : `build.bat` → `bin\ColibrinanoLink.exe` (copier aussi le `ftd2xx.dll` 32 bits de FTDI à côté). Sources : `src\` (`main.cpp` interface et logique, `dsp.*` traitement, `colibri.*` pilote USB, `audio.*` WASAPI, `forms.*` fenêtres, `keys.inc`, `fmgr.inc`, `fkeypad.inc`).

## Protocole de la clé / Key protocol (résumé)
Trames de 11 octets `55 55 55 55 55 01 cmd d0 d1 d2 d3` : `01` fréquence (f·2³²/122,88 MHz), `02` contrôle (cadence, marche), `03` registres ADC (préampli `03 C0 25`), `04` atténuation (= 2×\|dB\|). Flux : paquets de 512 octets (I24/Q24, ou I16/Q16 pour les cadences ≥ 1,5 M). Détails : `REPRISE.md`, `REPRENDRE.txt`.

## Licence / License
MIT (voir `LICENSE`). `ftd2xx.dll` appartient à FTDI (licence FTDI). Fait par F5PBG — 73.
