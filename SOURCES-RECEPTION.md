# Sources de réception / Reception sources

**FR** — ColibrinanoLink reçoit par défaut avec la **ColibriNANO**. Depuis la 1.13 il sait aussi utiliser, **en essai**, une **RX888 mk2/mk3** et, depuis la 1.14, un dongle **RTL-SDR**. Ce document explique comment les installer, ce qu'ils font et ce qu'ils ne font pas.
**EN** — ColibrinanoLink receives with the **ColibriNANO** by default. Since 1.13 it can also use, **as a trial**, an **RX888 mk2/mk3** and, since 1.14, an **RTL-SDR** dongle. This document explains how to set them up, what they do and what they do not.

Choix de la source / Choosing the source : **Options > Réglages > Clé > « Source de réception »** (aussi dans **SDR-Device**). Le changement redémarre la réception. / Changing it restarts reception. La ColibriNANO reste la source par défaut et son chemin de réception n'est pas modifié. / The ColibriNANO stays the default and its reception path is unchanged.

**Une seule application à la fois** utilise un récepteur : fermez SDR Console, HDSDR, SDR# ou ExpertSDR3 avant de démarrer. / **Only one application at a time** can use a receiver: close SDR Console, HDSDR, SDR# or ExpertSDR3 first.

| | ColibriNANO | RX888 mk2 / mk3 (1.13) | RTL-SDR (1.14) |
|---|---|---|---|
| Statut / Status | source par défaut, validée / default, validated | **essai** / trial | **essai** / trial |
| Couverture / Coverage | mode FI du poste (69,45 MHz) ou direct | 0 – 30 MHz (horloge 61,44 MHz) ; jusqu'à ~60 MHz avec 122,88 MHz | 24 – 1766 MHz (R820T) |
| Mode FI / IF mode | oui / yes | non (accord direct) / no (direct tuning) | non (accord direct) / no (direct tuning) |
| Cadences IQ / IQ rates | 96 k à 2,56 M | identiques / same | identiques / same |
| Gain | ATT / préampli de la clé / key ATT / preamp | atténuateur de la carte 0 à −31,5 dB (+ VGA) / board attenuator | gain du tuner = 36 dB + curseur / tuner gain = 36 dB + slider |
| Pilote Windows / Windows driver | FTDI D2XX (`ftd2xx.dll`) | Cypress **CYUSB3** | **WinUSB** (Zadig) |
| Fichier externe / External file | `ftd2xx.dll` (fournie / supplied) | `SDDC_FX3.img` (non fourni / not supplied) | `rtlsdr.dll` + `libusb-1.0.dll` 32 bits (non fournis / not supplied) |
| Résolution / Resolution | 16 bits | 16 bits | 8 bits |

Pour toutes les sources non-ColibriNANO : pas de mode FI ; l'accord suit la **Sync** (HamRadioLink / interface du poste) ; l'ATT « Auto » suit la crête du convertisseur ; les textes des fenêtres de choix de source ne sont qu'en français (les autres langues retombent sur le français). / For every non-ColibriNANO source: no IF mode; tuning follows **Sync**; "Auto" ATT follows the converter peak; the source-selection texts are French only.

---

## RX888 mk2 / mk3 (essai / trial)

### FR
**Ce qu'il faut**
- Une RX888 mk2 ou mk3 sur un port **USB 3** (bleu).
- Le pilote Windows Cypress **CYUSB3**, celui que SDR Console ou HDSDR (ExtIO_sddc) installent. Sans firmware, la carte apparaît dans le Gestionnaire de périphériques comme « Cypress FX3 USB BootLoader Device » (USB **04B4:00F3**) ; c'est normal : ColibrinanoLink charge le firmware lui-même.
- Le firmware **`SDDC_FX3.img`** (146 268 octets) du projet MIT *ExtIO_sddc* d'ik1xpv. Il n'est **pas fourni** : placez-le à côté de `ColibrinanoLink.exe` ou dans `Documents\ColibrinanoLink`. S'il manque, le logiciel propose de le **télécharger** (HTTPS, dépôt public de son auteur) ; le fichier est vérifié (somme de contrôle et empreinte SHA-256) avant d'être enregistré dans `Documents\ColibrinanoLink`.

**Fonctionnement**
- À chaque démarrage, si la carte est en 04B4:00F3, le firmware est **envoyé dans la mémoire vive de la carte** (rien n'est écrit dedans : débrancher / rebrancher l'USB la remet à son état initial). Elle réapparaît en **04B4:00F1** en moins d'une seconde.
- Le convertisseur (LTC2208, 16 bits réels) tourne à **61,44 MHz** : mélange numérique, décimation puis IQ aux mêmes cadences que la ColibriNANO (96 k … 2,56 M). Une horloge de **122,88 MHz** est au choix (couvre aussi les 50 MHz, charge du processeur doublée ; débit USB ≈ 245 Mo/s).
- Charge du processeur mesurée : environ 37 % d'un cœur à 61,44 MHz.
- **ATT** : le curseur Gain (−31,5 à 0 dB) commande l'atténuateur de la carte, pas de 0,5 dB ; au-dessus de 0 dB, le gain du VGA est relevé. L'**Auto** utilise la crête du convertisseur (large bande).
- Le programme n'active ni la polarisation d'antenne (bias-T) ni l'entrée VHF.

**Dépannage**
- « RX888 introuvable » : carte non branchée, câble / port USB 2, ou pilote CYUSB3 absent (installez SDR Console ou HDSDR avec ExtIO_sddc).
- « ouverture impossible » : un autre logiciel utilise la carte.
- « firmware SDDC_FX3.img introuvable » : acceptez le téléchargement ou copiez le fichier.
- La carte revient à 04B4:00F3 après un débranchement : normal, le firmware est rechargé au démarrage suivant.
- Le journal (Options > Réglages > Diagnostic > Exporter) contient le modèle, la version du firmware et le débit mesuré.

**État des essais** : chargement du firmware, commandes et flux de données validés sur une RX888 mk2 par le programme d'essai (63,79 Mech/s pour 64 attendus, aucune erreur) ; chaîne de réception validée avec des signaux synthétiques (fréquence, sens I/Q, amplitude ±1 dB, rejet de l'image). **Reste à valider avec une antenne** : sens du spectre, niveau, horloge 61,44 MHz sur la carte, horloge 122,88 MHz.

### EN
**You need**
- An RX888 mk2 or mk3 on a **USB 3** (blue) port.
- The Cypress **CYUSB3** Windows driver, the one SDR Console or HDSDR (ExtIO_sddc) install. Without firmware the board shows up in Device Manager as "Cypress FX3 USB BootLoader Device" (USB **04B4:00F3**); that is normal: ColibrinanoLink loads the firmware itself.
- The **`SDDC_FX3.img`** firmware (146,268 bytes) from ik1xpv's MIT *ExtIO_sddc* project. It is **not supplied**: put it next to `ColibrinanoLink.exe` or in `Documents\ColibrinanoLink`. If missing, the software offers to **download** it (HTTPS, its author's public repository); the file is checked (checksum and SHA-256 fingerprint) before being saved to `Documents\ColibrinanoLink`.

**How it works**
- At each start, if the board is at 04B4:00F3, the firmware is **sent to the board's RAM** (nothing is written inside: unplug / replug the USB to return to the initial state). It reappears as **04B4:00F1** in under a second.
- The converter (LTC2208, real 16-bit) runs at **61.44 MHz**: digital mixing, decimation, then IQ at the same rates as the ColibriNANO (96 k … 2.56 M). A **122.88 MHz** clock is optional (also covers 50 MHz, twice the CPU load; USB rate ≈ 245 MB/s).
- Measured CPU load: about 37% of one core at 61.44 MHz.
- **ATT**: the Gain slider (−31.5 to 0 dB) drives the board attenuator in 0.5 dB steps; above 0 dB the VGA gain is raised. **Auto** uses the (wideband) converter peak.
- The program enables neither the antenna bias-T nor the VHF input.

**Troubleshooting**
- "RX888 introuvable": board not plugged, USB 2 cable / port, or CYUSB3 driver missing (install SDR Console or HDSDR with ExtIO_sddc).
- "ouverture impossible": another program is using the board.
- "firmware SDDC_FX3.img introuvable": accept the download or copy the file.
- The board returns to 04B4:00F3 after being unplugged: normal, the firmware is reloaded at the next start.
- The log (Options > Settings > Diagnostic > Export) holds the model, firmware version and measured throughput.

**Test status**: firmware loading, commands and data stream validated on an RX888 mk2 by the test program (63.79 Msps for 64 expected, no error); receive chain validated with synthetic signals (frequency, I/Q sense, amplitude ±1 dB, image rejection). **Still to validate with an antenna**: spectrum direction, level, the 61.44 MHz clock on the board, the 122.88 MHz clock.

---

## RTL-SDR (essai / trial)

### FR
**Matériel concerné** : dongles à puce RTL2832U (USB **0BDA:2838** ou 0BDA:2832) : NooElec NESDR SMArt, RTL-SDR Blog V3/V4, NESDR Nano… Le tuner R820T/R820T2 couvre **24 à 1766 MHz** : VHF, UHF, bande aviation, FM, 2 m, 70 cm. **Pas d'ondes courtes** (en dessous de 24 MHz) : le mode « direct sampling » n'est pas géré.

**Ce qu'il faut**
- Le pilote **WinUSB** du dongle, installé avec **Zadig** (comme pour SDR#) : le dongle apparaît alors comme « Bulk-In, Interface (Interface 0) » ou « RTL2838UHIDIR » avec le service WinUSB.
- **`rtlsdr.dll`** (nommée **`librtlsdr.dll`** dans les binaires osmocom, les deux noms sont acceptés) en version **32 bits** (ColibrinanoLink est une application 32 bits) et **`libusb-1.0.dll`** (32 bits), des binaires osmocom « rtl-sdr » (zip « rtl-sdr-32bit-… » ; avec ses dépendances `libgcc_s_sjlj-1.dll` et `libwinpthread-1.dll`), à placer **à côté de `ColibrinanoLink.exe`**. Ils ne sont **pas fournis** (licence GPL de la bibliothèque) : ColibrinanoLink ne contient aucun de leurs codes et les charge au démarrage. Si `rtlsdr.dll` manque, le logiciel propose d'ouvrir la page des binaires (https://ftp.osmocom.org/binaries/windows/rtl-sdr/) ; rien n'est téléchargé automatiquement.

**Fonctionnement**
- Accord **direct** (pas de mode FI) : la fréquence centrale suit la **Sync** (HamRadioLink ou interface du poste) ou le clic dans la cascade. La limite de fréquence passe à 1766 MHz pour cette source seulement.
- Le dongle tourne à 1,536 MS/s (cadences 96 k à 1,536 M), 1,92 MS/s ou 2,56 MS/s selon la cadence choisie ; un filtre numérique ramène à la cadence demandée. Le courant continu (raie au centre) est retiré en logiciel.
- **Gain** : le curseur Gain règle le gain manuel du tuner : 36 dB + valeur du curseur (de −31,5 à +6 → de 4,5 à 42 dB environ, valeur la plus proche de la table du tuner). **Auto** suit la crête des octets I/Q.
- 8 bits : dynamique limitée (environ 45 dB utiles). Un fort signal voisin peut produire des produits d'intermodulation ; réduisez le gain.

**Dépannage**
- « rtlsdr.dll introuvable » : copier les deux DLL 32 bits à côté de l'exe (une DLL 64 bits ne se charge pas).
- « RTL-SDR introuvable » : dongle débranché, ou pilote WinUSB absent (Zadig).
- « ouverture impossible » : un autre logiciel (SDR#, rtl_tcp...) tient le dongle.
- Fréquence inférieure à 24 MHz : ramenée à 24 MHz.

**État des essais** : chaîne (chargement de la DLL, cadences, fréquence et sens des raies, gain, arrêt) validée avec une **fausse rtlsdr.dll** (tests\fake_rtl). **Jamais essayée avec un vrai dongle** : retours bienvenus à f5pbg29@gmail.com (joindre le diagnostic).

### EN
**Hardware** : RTL2832U dongles (USB **0BDA:2838** or 0BDA:2832): NooElec NESDR SMArt, RTL-SDR Blog V3/V4, NESDR Nano… The R820T/R820T2 tuner covers **24 to 1766 MHz**: VHF, UHF, airband, FM, 2 m, 70 cm. **No shortwave** (below 24 MHz): "direct sampling" is not handled.

**You need**
- The dongle's **WinUSB** driver, installed with **Zadig** (as for SDR#).
- **`rtlsdr.dll`** (named **`librtlsdr.dll`** in the osmocom binaries, both names are accepted) in its **32-bit** version (ColibrinanoLink is a 32-bit application) and **`libusb-1.0.dll`** (32-bit), from the osmocom "rtl-sdr" binaries ("rtl-sdr-32bit-…" zip; with its dependencies `libgcc_s_sjlj-1.dll` and `libwinpthread-1.dll`), placed **next to `ColibrinanoLink.exe`**. They are **not supplied** (the library is GPL): ColibrinanoLink contains none of their code and loads them at start. If `rtlsdr.dll` is missing the software offers to open the binaries page (https://ftp.osmocom.org/binaries/windows/rtl-sdr/); nothing is downloaded automatically.

**How it works**
- **Direct** tuning (no IF mode): the centre frequency follows **Sync** (HamRadioLink or radio interface) or a click in the waterfall. The frequency limit is raised to 1766 MHz for this source only.
- The dongle runs at 1.536 MS/s (rates 96 k to 1.536 M), 1.92 MS/s or 2.56 MS/s depending on the chosen rate; a digital filter brings it down to the requested rate. The DC spike at the centre is removed in software.
- **Gain**: the Gain slider sets the tuner's manual gain: 36 dB + slider value (−31.5 to +6 → about 4.5 to 42 dB, nearest value of the tuner table). **Auto** follows the I/Q byte peak.
- 8 bits: limited dynamic range (about 45 dB usable). A strong neighbouring signal can cause intermodulation; lower the gain.

**Troubleshooting**
- "rtlsdr.dll introuvable": copy both 32-bit DLLs next to the exe (a 64-bit DLL cannot be loaded).
- "RTL-SDR introuvable": dongle unplugged, or WinUSB driver missing (Zadig).
- "ouverture impossible": another program (SDR#, rtl_tcp...) holds the dongle.
- Frequency below 24 MHz: clamped to 24 MHz.

**Test status**: the chain (DLL loading, rates, line frequency and sense, gain, stop) was validated with a **fake rtlsdr.dll** (tests\fake_rtl). **Never tried with a real dongle**: feedback welcome at f5pbg29@gmail.com (attach the diagnostic).

---


## SDRplay RSP (essai / trial, 1.22)

### FR
**Ce qu'il faut**
- Un SDRplay **RSP1, RSP1A, RSP1B, RSP2, RSPduo ou RSPdx**, branché en USB (câble direct, sans hub).
- Le pilote officiel **« SDRplay API »** (version **3.14 ou 3.15**) de SDRplay, qui installe aussi le **service** `sdrplay_api` et fait **accepter la licence de SDRplay** : https://sdrplay.com/download/hardware-api-windows/ . ColibrinanoLink **ne fournit ni l'API ni le service** : SDRplay l'exige (un seul service, installé par leur installateur).
- Choisir **Options > Réglages > Clé > Source de réception > SDRplay**, puis **Start**.

**Aide intégrée** : si l'API manque, est trop ancienne, si le service ne répond pas ou si aucun RSP n'est libre, le logiciel l'explique et propose d'ouvrir la page officielle. Après le clic sur « Download », il surveille le dossier **Téléchargements** (10 minutes), retrouve l'installateur SDRplay, **vérifie sa signature numérique**, puis propose de le lancer : c'est l'installateur de SDRplay qui affiche la licence.

**Fonctionnement** : pas de mode FI ; l'accord suit la **Sync** ; gain par la **CAG de l'API** (5 Hz) ou LNA + réduction de gain FI (Réglages) ; case « échanger USB et LSB » si le sens est inversé ; compteur « trous audio » dans le titre (les RSP livrent leurs paquets par rafales).

**État** : essai, non validé sur tous les modèles. Retours bienvenus : **f5pbg29@gmail.com** (Options > Réglages > Diagnostic > Exporter le journal).

### EN
**What you need**
- An SDRplay **RSP1, RSP1A, RSP1B, RSP2, RSPduo or RSPdx** on USB (direct cable, no hub).
- The official **"SDRplay API"** driver (version **3.14 or 3.15**) from SDRplay, which also installs the `sdrplay_api` **service** and makes you **accept SDRplay's licence**: https://sdrplay.com/download/hardware-api-windows/ . ColibrinanoLink **supplies neither the API nor the service**: SDRplay requires it (a single service, installed by their installer).
- Select **Options > Settings > Key > Reception source > SDRplay**, then **Start**.

**Built-in help**: if the API is missing, too old, if the service does not answer or no RSP is free, the program explains it and offers to open the official page. After you click "Download", it watches your **Downloads** folder (10 minutes), finds the SDRplay installer, **checks its digital signature**, then offers to launch it: SDRplay's own installer shows the licence.

**Operation**: no IF mode; tuning follows **Sync**; gain from the **API AGC** (5 Hz) or LNA + IF gain reduction (Settings); "swap USB and LSB" box if the sideband is reversed; "audio holes" counter in the title (RSPs deliver packets in bursts).

**Status**: trial, not validated on every model. Reports welcome: **f5pbg29@gmail.com** (Options > Settings > Diagnostic > Export the log).
---

## KiwiSDR (1.45, 1.46, essai / trial)

### FR
- Le KiwiSDR (1 ou 2) est un récepteur autonome qui se branche par son **câble Ethernet sur la box** (ou un switch), **pas en USB** : ColibrinanoLink le reçoit par le réseau, sans autre matériel sur le PC.
- **SDR-Device > Source de réception > KiwiSDR**. Chez vous : la **loupe** à droite de « Adresse du KiwiSDR » cherche les KiwiSDR du réseau local (nom, modèle, auditeurs) ; un clic place l'adresse (par exemple `192.168.1.50`, port 8073 par défaut). Ailleurs : le bouton **« Liste publique des KiwiSDR »** ouvre kiwisdr.com (adresse du type `nom.proxy.kiwisdr.com`). Mot de passe seulement si le KiwiSDR en demande un.
- Sur **votre** KiwiSDR, les applications (connexions hors navigateur) doivent être autorisées dans sa page d'administration ; sinon ColibrinanoLink l'indique et ne réessaie pas.
- Modèles : **KiwiSDR 1** et **KiwiSDR 2** (BeagleBone Green, AI ou AI-64), 0 à 30 MHz, 4 ou 8 canaux en IQ 12 kHz, ou mode « 3 canaux larges » (rx3, IQ 20,25 kHz). Le modèle et la couverture sont lus sur la page d'état du KiwiSDR (« Détection automatique »).
- Pas de matériel sur le PC, pas de mode FI. Le son et le spectre (environ 10 kHz autour de l'accord) arrivent avec environ 0,3 s de retard ; le KiwiSDR se recentre tout seul quand on accorde plus loin. Le S-mètre est calé en continu sur celui du KiwiSDR.
- Gain : le curseur ATT règle le gain manuel du KiwiSDR pour ce seul auditeur. L'atténuateur matériel du KiwiSDR, commun à tous les auditeurs, n'est jamais touché.
- Un KiwiSDR public est partagé : ne pas l'occuper inutilement. Liaison coupée ou KiwiSDR complet : nouvel essai toutes les 15 s.
- Un KiwiSDR public dont le propriétaire réserve l'accès à son interface web est signalé ; en choisir un autre.
- Diagnostic : variable d'environnement `COLIBRI_KIWILOG=<fichier>` = journal de la liaison (messages du KiwiSDR, réserve, pertes, niveau).

### EN
- The KiwiSDR (1 or 2) is a stand-alone receiver connected by its **Ethernet cable to the router** (or a switch), **not by USB**: ColibrinanoLink receives it over the network, with no other hardware on the PC.
- **SDR-Device > Receive source > KiwiSDR**. At home: the **magnifier** right of "KiwiSDR address" searches the local network for KiwiSDRs (name, model, listeners); one click fills in the address (for example `192.168.1.50`, port 8073 by default). Elsewhere: the **"Public list of KiwiSDRs"** button opens kiwisdr.com (address like `name.proxy.kiwisdr.com`). Password only if the KiwiSDR asks for one.
- On **your** KiwiSDR, applications (non-browser connections) must be allowed in its admin page; otherwise ColibrinanoLink says so and does not retry.
- Models: **KiwiSDR 1** and **KiwiSDR 2** (BeagleBone Green, AI or AI-64), 0 to 30 MHz, 4 or 8 channels at IQ 12 kHz, or "3 wide channels" mode (rx3, IQ 20.25 kHz). Model and coverage are read from the KiwiSDR status page ("Automatic detection").
- No hardware on the PC, no IF mode. Sound and spectrum (about 10 kHz around the tuning) arrive about 0.3 s late; the KiwiSDR recenters by itself when you tune further away. The S-meter is continuously matched to the KiwiSDR's.
- Gain: the ATT slider sets the KiwiSDR manual gain for this listener only. The KiwiSDR hardware attenuator, shared by all listeners, is never touched.
- A public KiwiSDR is shared: do not occupy it needlessly. Connection lost or KiwiSDR full: new attempt every 15 s.
- A public KiwiSDR whose owner keeps it for its web interface is reported; choose another one.
- Diagnostic: environment variable `COLIBRI_KIWILOG=<file>` = connection log (KiwiSDR messages, reserve, losses, level).

---

## Rapport d'essai / Test report
Options > Réglages > Diagnostic > **Exporter le journal** → fichier dans `Documents\ColibrinanoLink`, à envoyer à **f5pbg29@gmail.com** avec : la source choisie, la station écoutée (fréquence, mode), ce qui est normal ou non (son, niveau, spectre à l'endroit ou inversé, effet du gain). / Export the log, send it with the chosen source, the station listened to, and what is normal or not.
