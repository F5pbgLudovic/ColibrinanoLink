# ColibrinanoLink

**FR** — Logiciel Windows de réception pour la clé **Sunsdr ColibriNANO** : pilote USB direct (FTDI D2XX, sans ExtIO), latence très faible (≈ 9 ms en audio exclusif), fonctions d'HDSDR, et mode « FI du poste » (clé branchée sur la sortie FI 69,45 MHz d'un émetteur-récepteur, suivi fréquence/mode par [HamRadioLink](https://github.com/F5pbgLudovic/HamRadioLink)).
**EN** — Windows receiver for the **Sunsdr ColibriNANO** key: direct USB driver (FTDI D2XX, no ExtIO), very low latency (≈ 9 ms with exclusive audio), HDSDR-like features, and a "radio IF" mode (key plugged on a transceiver's 69.45 MHz IF output, frequency/mode follow via HamRadioLink).

Auteur / author : F5PBG — licence MIT. Contact : f5pbg29@gmail.com

## Télécharger / Download
Dernière version : onglet **Releases** (`ColibrinanoLink-X.YY.zip` = `ColibrinanoLink.exe` + `ftd2xx.dll` + dossier `lang` + `LISEZMOI.txt`). Aucun installateur : décompresser (en gardant le dossier `lang` à côté de l'exe) et lancer. / Latest build: **Releases** tab; unzip (keep the `lang` folder next to the exe) and run.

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
| **Sources en essai** : RX888 mk2/mk3 (1.13) et RTL-SDR (1.14), voir SOURCES-RECEPTION.md | **Trial sources**: RX888 mk2/mk3 (1.13) and RTL-SDR (1.14), see SOURCES-RECEPTION.md |
| **1.16-1.17** : clic droit sur **Sync** (ignorer l'émission, duplex), **FM large (WFM)** par second clic sur FM, bouton USER réparé, **Oversampling ColibriNANO** (essai, jusqu'à 500 MHz, décoché par défaut), RX888 / RTL-SDR sans inversion | **1.16-1.17**: right-click on **Sync** (ignore transmit, duplex), **wide FM (WFM)** by clicking FM twice, USER button fixed, **ColibriNANO oversampling** (trial, up to 500 MHz, unchecked by default), RX888 / RTL-SDR no longer inverted |
| **1.19** : **CW** : clic droit sur le bouton CW = tonalité (800 Hz par défaut, filtres centrés dessus), simple clic dans les spectres = accord au Hz près, clic maintenu dans le spectre BF = bande passante | **1.19**: **CW**: right-click on the CW button = pitch (800 Hz by default, filters centred on it), single click in the spectra = tuning to the Hz, click and hold in the AF spectrum = passband |
| **1.20** : réglages par défaut des spectres, de la cascade et du RBW (FFT RF 32768 / BF 16384) | **1.20**: default spectrum, waterfall and RBW settings (FFT RF 32768 / AF 16384) |
| **1.26** : fenêtre jamais perdue hors écran (position enregistrée contrôlée, recentrage si l'écran a disparu) | **1.26**: window never lost off-screen (saved position checked, re-centered if the monitor is gone) |
| **1.33** : FM large (WFM) mémorisée : conservée à l'ouverture de Réglages, enregistrée dans les mémoires et au redémarrage | **1.33**: wide FM (WFM) remembered: kept when opening Settings, saved in memories and across restarts |
| **1.32** : RX888/WFM — le mode FM large (WFM) n'est plus quitté en ouvrant Options > Réglages | **1.32**: RX888/WFM — wide FM (WFM) is no longer dropped when opening Options > Settings |
| **1.31** : RX888 — cœur de réception ~35 % plus rapide ; option « Charge du processeur RX888… » (pleine / économique 61,44 MHz / adaptative selon un % visé) ; spectre : bascule automatique HF ↔ VHF/UHF (le spectre suit la fréquence), zoom à la molette en large bande ; mode démo (`/demo`) | **1.31**: RX888 — receiving core ~35 % faster; "RX888 CPU load…" option (full / economy 61.44 MHz / adaptive to a target %); spectrum follows the frequency between HF and VHF/UHF, wheel zoom in wide-band; demo mode (`/demo`) |
| **1.30** : RX888 — mode large bande (spectre et cascade sur toute la bande du convertisseur, 0 à 30 MHz ou 0 à 61 MHz, détail fin automatique en zoomant), cadence IQ 3,84 MHz, diagnostic détaillé ; ligne d'option visible seulement si une RX888 est branchée | **1.30**: RX888 wide-band mode (spectrum and waterfall over the whole converter band, 0-30 MHz or 0-61 MHz, automatic fine detail when zooming), 3.84 MHz IQ rate, detailed diagnostics; option line shown only when an RX888 is plugged in |
| **1.29** : filtre de canal d'ordre 12 par défaut ; pas d'accord 2,5, 5, 6,25, 8,33, 9, 12,5, 20, 25 et 50 kHz dans le menu de pas | **1.29**: channel filter order 12 by default; new tuning steps 2.5, 5, 6.25, 8.33, 9, 12.5, 20, 25 and 50 kHz in the step menu |
| **1.28** : Options > « Inverser le fonctionnement de la molette de la souris » (inverse le sens de la molette sur spectre, cascade et accord ; mémorisé) | **1.28**: Options > "Reverse mouse wheel direction" (reverses the wheel on spectrum, waterfall and tuning; remembered) |
| **1.27** : touche AGC = « AGC Auto » quand le CAG auto est actif ; un clic la remet en CAG manuel à la vitesse choisie | **1.27**: AGC button reads "AGC Auto" while auto AGC is on; a click returns to manual AGC at the chosen speed |
| **1.25** : textes du notch traduits dans les 22 langues (vérifiés dans leur cadre) | **1.25**: notch texts translated into the 22 languages (checked to fit their frames) |
| **1.24** : **Notch** refait : la bande choisie est coupée entièrement (70 dB, bords raides, sans latence ajoutée), courbe dessinée sur le spectre, largeur 10 à 1000 Hz, 20 notchs, un clic dans la bande supprime ce notch | **1.24**: **Notch** rebuilt: the chosen band is cut entirely (70 dB, steep edges, no added latency), response drawn on the spectrum, width 10 to 1000 Hz, 20 notches, a click inside the band deletes that notch |
| **1.23** : clic droit sur **Notch** = supprimer les notchs manuels ou régler la largeur de rejection (5 à 500 Hz, réglette en direct) | **1.23**: right-click on **Notch** = delete manual notches or set the rejection width (5 to 500 Hz, live slider) |
| **Diagnostic** : export d'un journal (USB, réglages, événements), liste des récepteurs SDR connus | **Diagnostic**: log export (USB, settings, events), list of known SDR receivers |

**Spectre** : clic gauche maintenu + glisser = déplace la vue (zoom requis), clic simple = accord ; bouton USER = retrouve la largeur personnalisée. / **Spectrum**: hold + drag moves the view (zoom needed), simple click tunes; USER button recalls the custom passband.

## Sources de réception / Reception sources
**FR** — Source par défaut : la **ColibriNANO**. **En essai** : la **RX888 mk2/mk3** (depuis la 1.13) et les dongles **RTL-SDR** (NooElec NESDR SMArt, RTL-SDR Blog… ; depuis la 1.14), au choix dans **Options > Réglages > Clé > Source de réception**. Ni le firmware de la RX888 (`SDDC_FX3.img`, projet MIT ExtIO_sddc) ni `rtlsdr.dll` / `libusb-1.0.dll` (RTL-SDR, 32 bits) ne sont fournis : voir **[SOURCES-RECEPTION.md](SOURCES-RECEPTION.md)** (installation, fonctionnement, dépannage, état des essais). La clé 12 bits **« MSI.SDR »** (clone RSP1) est documentée et détectée (liste USB). Les **SDRplay RSP** sont utilisables **en essai depuis la 1.22** : l'API SDRplay et son service ne sont pas fournis, ils s'installent depuis sdrplay.com et le logiciel vous guide pas à pas. La RX888 mk2 reçoit aussi la VHF/UHF (1.21). **Vous avez l'un de ces matériels et voulez aider ? Suivez [ESSAIS-AUTRES-RECEPTEURS.md](ESSAIS-AUTRES-RECEPTEURS.md) et envoyez le rapport à f5pbg29@gmail.com.**
**EN** — Default source: the **ColibriNANO**. **As a trial**: the **RX888 mk2/mk3** (since 1.13) and **RTL-SDR** dongles (NooElec NESDR SMArt, RTL-SDR Blog…; since 1.14), selectable in **Options > Settings > Key > Reception source**. Neither the RX888 firmware (`SDDC_FX3.img`, MIT ExtIO_sddc project) nor `rtlsdr.dll` / `libusb-1.0.dll` (RTL-SDR, 32-bit) are supplied: see **[SOURCES-RECEPTION.md](SOURCES-RECEPTION.md)** (setup, operation, troubleshooting, test status). The 12-bit **"MSI.SDR"** key (RSP1 clone) is documented and detected (USB list). **SDRplay RSP** receivers can be used **as a trial since 1.22**: the SDRplay API and its service are not supplied, they are installed from sdrplay.com and the program guides you step by step. The RX888 mk2 also receives VHF/UHF (1.21). **Own one of these and want to help? Follow [ESSAIS-AUTRES-RECEPTEURS.md](ESSAIS-AUTRES-RECEPTEURS.md) and send the report to f5pbg29@gmail.com.**

**Xiegu G90** (sortie « I/Q » sur l'entrée ligne du PC) : l'onglet Diagnostic propose un **essai d'entrée I/Q** en lecture seule (niveaux, ordre I/Q, réjection d'image) → [ESSAI-XIEGU-G90.md](ESSAI-XIEGU-G90.md). / **Xiegu G90** ("I/Q" output into the PC line input): the Diagnostic tab offers a read-only **I/Q input test** (levels, I/Q order, image rejection) → [ESSAI-XIEGU-G90.md](ESSAI-XIEGU-G90.md).

## Clavier / Keyboard
Aucun raccourci clavier : tout se commande à la souris. / No keyboard shortcuts: everything is done with the mouse.

## Utilisation / Use
1. Fermer HDSDR et ExpertSDR3 (la clé n'a qu'un utilisateur). / Close HDSDR and ExpertSDR3 (one user at a time).
2. Brancher la clé, puis lancer `ColibrinanoLink.exe`. Réglages dans `%APPDATA%\ColibrinanoLink` (automatique). / Plug the key in, then run the program. Settings are stored automatically.
3. Sécurité : seul un FTDI nommé « ColibriNANO » est ouvert (les autres adaptateurs, ex. CAT d'un poste, ne sont jamais touchés). / Only a FTDI named "ColibriNANO" is opened.

## Compiler / Build
Visual Studio 2022 Build Tools (x86) : `build.bat` → `bin\ColibrinanoLink.exe` (copier aussi le `ftd2xx.dll` 32 bits de FTDI et le dossier `lang` à côté). Sources : `src\` (`main.cpp` interface et logique, `diag.inc` diagnostic, `dsp.*` traitement, `colibri.*` pilote USB ColibriNANO, `rx888.*` source RX888 (CYUSB3 + convertisseur numérique), `rtl.*` source RTL-SDR (rtlsdr.dll chargée à l'exécution), `audio.*` WASAPI, `forms.*` fenêtres et traduction, `fmgr.inc`, `fkeypad.inc`). Reprise rapide : `REPRISE.md`.

## Protocole de la clé / Key protocol (résumé)
Trames de 11 octets `55 55 55 55 55 01 cmd d0 d1 d2 d3` : `01` fréquence (f·2³²/122,88 MHz), `02` contrôle (cadence, marche), `03` registres ADC (préampli `03 C0 25`), `04` atténuation (= 2×\|dB\|). Flux : paquets de 512 octets (I24/Q24, ou I16/Q16 pour les cadences ≥ 1,5 M). Détails : `REPRISE.md`, `REPRENDRE.txt`.

## Licence / License
MIT (voir `LICENSE`). `ftd2xx.dll` appartient à FTDI (licence FTDI). Fait par F5PBG — 73.
