# ColibrinanoLink

**FR** — Logiciel Windows de réception pour la clé **Sunsdr ColibriNANO** : pilote USB direct (FTDI D2XX, sans ExtIO), latence très faible (≈ 9 ms en audio exclusif), fonctions d'HDSDR, et mode « FI du poste » (clé branchée sur la sortie FI 69,45 MHz d'un émetteur-récepteur, suivi fréquence/mode par [HamRadioLink](https://github.com/F5pbgLudovic/HamRadioLink)).
**EN** — Windows receiver for the **Sunsdr ColibriNANO** key: direct USB driver (FTDI D2XX, no ExtIO), very low latency (≈ 9 ms with exclusive audio), HDSDR-like features, and a "radio IF" mode (key plugged on a transceiver's 69.45 MHz IF output, frequency/mode follow via HamRadioLink).

Auteur / author : F5PBG — licence MIT. Contact : f5pbg29@gmail.com

## Télécharger / Download
Dernière version : onglet **Releases** (`ColibrinanoLink-1.06.zip` = `ColibrinanoLink.exe` + `ftd2xx.dll` + dossier `lang` + `LISEZMOI.txt`). Aucun installateur : décompresser (en gardant le dossier `lang` à côté de l'exe) et lancer. / Latest build: **Releases** tab; unzip (keep the `lang` folder next to the exe) and run.

## Fonctions / Features
| FR | EN |
|---|---|
| Spectre + cascade RF (heures), spectre + cascade audio, S-mètre (lissage réglable), zoom linéaire, bande entière affichée au choix d'une bande, liseret rouge sur les bandes amateurs et la CB | RF spectrum + waterfall (time stamps), AF spectrum + waterfall, S-meter (adjustable smoothing), linear zoom, whole band shown when a band is chosen, red strip over amateur and CB bands |
| Modes LSB USB CW DIG AM SAM FM, **AGC par mode et par vitesse (attaque, décroissance, maintien)**, **4 filtres rapides par mode**, NR, NB RF/IF, AFC, notch, AutoNotch, squelch | Modes LSB USB CW DIG AM SAM FM, **AGC per mode and speed (attack, decay, hang)**, **4 quick filters per mode**, NR, NB RF/IF, AFC, notch, AutoNotch, squelch |
| **8 palettes de cascade, 6 styles de spectre**, fenêtres FFT (11), égaliseur 10 bandes, FreqMgr (bandes comme HDSDR), clavier de fréquence + Mem | **8 waterfall palettes, 6 spectrum styles**, FFT windows (11), 10-band equalizer, FreqMgr (HDSDR-style bands), frequency keypad + Mem |
| **NR et ANotch : tous les types de SDRLink** (IA RNNoise, Wiener, MMSE-LSA ; d'origine, adaptatif NLMS, spectral), classés par délai ajouté, avec le type « actuel » à latence nulle conservé | **NR and ANotch: every SDRLink type** (AI RNNoise, Wiener, MMSE-LSA; original, NLMS adaptive, spectral), sorted by added delay, current zero-delay type kept |
| **Réglages à onglets** (Options > Réglages) | **Tabbed settings** (Options > Reglages) |
| **Gain / préampli de la clé** (+6 à −31,5 dB, curseur + molette, Auto), **squelch SQ**, **onglet Couleurs** (39 couleurs, palette de 64 ou RVB), marge audio adaptative | **Key gain / preamp** (+6 to −31.5 dB, slider + wheel, Auto), **SQ squelch**, **Colors tab** (39 colors, 64-color palette or RGB), adaptive audio margin |
| **Gain de réception par bande** + **réglage automatique** (l'opérateur règle la boîte de couplage avant chaque bande, le programme n'émet jamais) | **Gain per band** + **automatic setting** (the operator adjusts the antenna tuner before each band, the program never transmits) |
| REC audio → MP3 (pause, stop, dossier au clic droit) ; fermeture pendant un REC : demande d'enregistrer le QSO | Audio REC → MP3 (pause, stop, folder on right-click); closing during a REC asks to save the QSO |
| **SDR-Device** : cadence IQ 96 k–2,56 M, **ATT/Preamp −31,5 à +6 dB** (mode **Auto**) | **SDR-Device**: IQ rate 96 k–2.56 M, **ATT/Preamp −31.5…+6 dB** (**Auto** mode) |
| Mode FI radio : VFO A/B, mode par VFO, Sync, PTT rouge avec délai de sécurité, Mute PTT, « Latence mini » | Radio-IF mode: VFO A/B, per-VFO mode, Sync, red PTT with safety timeout, Mute PTT, "Latence mini" |
| **Options > Calibration** : FI, décalages, miroir, horloge, S9 ; **réalignement automatique** sur les porteuses de radiodiffusion (grille 5 kHz) | **Options > Calibration**: IF, offsets, mirror, clock, S9; **automatic realignment** on broadcast carriers (5 kHz grid) |
| **23 langues** comme SDRLink (Options > Langue) | **23 languages** like SDRLink (Options > Langue) |
| **Diagnostic** : export d'un journal (USB, réglages, événements), liste des récepteurs SDR connus | **Diagnostic**: log export (USB, settings, events), list of known SDR receivers |

**Spectre** : clic gauche maintenu + glisser = déplace la vue (zoom requis), clic simple = accord ; bouton USER = retrouve la largeur personnalisée. / **Spectrum**: hold + drag moves the view (zoom needed), simple click tunes; USER button recalls the custom passband.

## Autres récepteurs (RX888, MSI.SDR…) / Other receivers
La ColibriNANO est la source par défaut. Le **RX888 mk2/mk3** est pris en charge **en essai** depuis la 1.13 (Options > Réglages > Clé > Source de réception ; firmware SDDC_FX3.img du projet ExtIO_sddc, MIT, non fourni : à placer à côté du programme ou téléchargé avec votre accord). La clé 12 bits **« MSI.SDR »** (clone RSP1, AliExpress) est documentée et détectée (liste USB, sans rien ouvrir) pour préparer un pilote ; les **SDRplay** (RSP1B…) sont aussi détectés. **Vous avez l'un de ces matériels et voulez aider ? Suivez [ESSAIS-AUTRES-RECEPTEURS.md](ESSAIS-AUTRES-RECEPTEURS.md) et envoyez le rapport à f5pbg29@gmail.com.**
The ColibriNANO is the default source. The **RX888 mk2/mk3** is supported **as a trial** since 1.13 (Options > Settings > Key > Reception source; SDDC_FX3.img firmware from the ExtIO_sddc project, MIT, not supplied: put it next to the program or let it be downloaded with your consent). The 12-bit **"MSI.SDR"** key (RSP1 clone) is documented and detected (USB list, nothing is opened) to prepare a driver. **Own one and want to help? Follow [ESSAIS-AUTRES-RECEPTEURS.md](ESSAIS-AUTRES-RECEPTEURS.md) and send the report to f5pbg29@gmail.com.**

**Xiegu G90** (sortie « I/Q » sur l'entrée ligne du PC) : l'onglet Diagnostic propose un **essai d'entrée I/Q** en lecture seule (niveaux, ordre I/Q, réjection d'image) → [ESSAI-XIEGU-G90.md](ESSAI-XIEGU-G90.md). / **Xiegu G90** ("I/Q" output into the PC line input): the Diagnostic tab offers a read-only **I/Q input test** (levels, I/Q order, image rejection) → [ESSAI-XIEGU-G90.md](ESSAI-XIEGU-G90.md).

## Clavier / Keyboard
Aucun raccourci clavier : tout se commande à la souris. / No keyboard shortcuts: everything is done with the mouse.

## Utilisation / Use
1. Fermer HDSDR et ExpertSDR3 (la clé n'a qu'un utilisateur). / Close HDSDR and ExpertSDR3 (one user at a time).
2. Brancher la clé, puis lancer `ColibrinanoLink.exe`. Réglages dans `%APPDATA%\ColibrinanoLink` (automatique). / Plug the key in, then run the program. Settings are stored automatically.
3. Sécurité : seul un FTDI nommé « ColibriNANO » est ouvert (les autres adaptateurs, ex. CAT d'un poste, ne sont jamais touchés). / Only a FTDI named "ColibriNANO" is opened.

## Compiler / Build
Visual Studio 2022 Build Tools (x86) : `build.bat` → `bin\ColibrinanoLink.exe` (copier aussi le `ftd2xx.dll` 32 bits de FTDI et le dossier `lang` à côté). Sources : `src\` (`main.cpp` interface et logique, `diag.inc` diagnostic, `dsp.*` traitement, `colibri.*` pilote USB, `audio.*` WASAPI, `forms.*` fenêtres et traduction, `fmgr.inc`, `fkeypad.inc`). Reprise rapide : `REPRISE.md`.

## Protocole de la clé / Key protocol (résumé)
Trames de 11 octets `55 55 55 55 55 01 cmd d0 d1 d2 d3` : `01` fréquence (f·2³²/122,88 MHz), `02` contrôle (cadence, marche), `03` registres ADC (préampli `03 C0 25`), `04` atténuation (= 2×\|dB\|). Flux : paquets de 512 octets (I24/Q24, ou I16/Q16 pour les cadences ≥ 1,5 M). Détails : `REPRISE.md`, `REPRENDRE.txt`.

## Licence / License
MIT (voir `LICENSE`). `ftd2xx.dll` appartient à FTDI (licence FTDI). Fait par F5PBG — 73.
