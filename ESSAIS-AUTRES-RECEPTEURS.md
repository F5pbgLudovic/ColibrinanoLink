# Essais d'autres récepteurs SDR / Testing other SDR receivers

**Contact (envoi du rapport / where to send the report) : f5pbg29@gmail.com**

---

**Xiegu G90 ? Voir / see [ESSAI-XIEGU-G90.md](ESSAI-XIEGU-G90.md).**

---

## FR — Marche à suivre pour l'essayeur

ColibrinanoLink reçoit avec la **ColibriNANO** (Sunsdr) et, **en essai**, avec la **RX888 mk2/mk3** (1.13) et les dongles **RTL-SDR** (1.14) : voir [SOURCES-RECEPTION.md](SOURCES-RECEPTION.md). Les autres récepteurs (clé 12 bits « MSI.SDR » clone du RSP1, SDRplay, Airspy, HackRF) sont **documentés mais pas encore pris en charge**. Cet essai sert à vérifier comment Windows voit votre matériel, afin de préparer un pilote. **Rien n'est ouvert, démarré ni modifié sur votre récepteur.**

### Avant de commencer
- Fermer les autres logiciels SDR (SDR#, HDSDR, ExpertSDR, SDR Console…) pour qu'ils ne gardent pas le récepteur ouvert.
- Pour le **RX888** : le brancher sur un port **USB 3** (bleu) de préférence. Si vous avez déjà utilisé la carte avec un autre logiciel, notez lequel et si elle fonctionnait.
- Aucun poste radio, aucune antenne ni HamRadioLink n'est nécessaire pour cet essai.

### Étapes
1. Télécharger la dernière version : <https://github.com/F5pbgLudovic/ColibrinanoLink/releases/latest> → le fichier **`ColibrinanoLink-1.03.zip`** (ou plus récent).
2. Décompresser le zip **dans un dossier à vous** en gardant ensemble : `ColibrinanoLink.exe`, `ftd2xx.dll`, le dossier **`lang`** et `LISEZMOI.txt`.
3. **Brancher le récepteur AVANT de lancer le logiciel** (la liste USB est lue à la demande, pas en continu).
4. Lancer `ColibrinanoLink.exe`. Un message « ColibriNANO non trouvée » est normal si vous n'avez pas cette clé.
5. Choisir la langue si besoin : **Options > Langue**.
6. Ouvrir **Options > Réglages**, onglet **Diagnostic**.
7. Cliquer **« Récepteurs SDR connus et état de prise en charge… »** : chaque récepteur indique « ✔ Détecté sur ce PC » ou « Non détecté sur ce PC ». Noter le résultat. (Cette liste est aussi dans la fenêtre **SDR-Device**.)
8. Cliquer **« Matériel USB détecté sur ce PC… »** : la liste des appareils USB présents (VID:PID et nom).
9. Cliquer **« Exporter le journal de diagnostic… »**. Le fichier `diagnostic-AAAAMMJJ-HHMMSS.txt` est créé dans **Documents\ColibrinanoLink** et l'Explorateur l'affiche.
10. Envoyer ce fichier **par e-mail à f5pbg29@gmail.com** avec le compte rendu ci-dessous.

### Compte rendu à joindre (quelques lignes)
- Modèle exact du récepteur et d'où il vient (boutique, lien).
- Port USB utilisé (USB 2 ou 3) et câble.
- Windows (le fichier le contient déjà) ; autre logiciel SDR déjà utilisé avec cette carte, et s'il fonctionnait.
- Ce que le logiciel a affiché aux étapes 7 et 8 (détecté ou non).
- Si Windows a demandé d'installer un pilote, ou si l'appareil apparaît « Périphérique inconnu » dans le Gestionnaire de périphériques.

### Ce que contient le fichier de diagnostic
Version du logiciel, version de Windows, nombre de processeurs et mémoire, état de la réception ColibriNANO, **liste des périphériques USB présents** (VID:PID, nom, fabricant, pilote), sorties audio, réglages du logiciel et derniers événements. Pas de mot de passe ni de donnée personnelle ; relisez-le avant l'envoi si vous le souhaitez (fichier texte).

### Ce qui se passe ensuite
D'après votre rapport, un pilote séparé du récepteur sera préparé (sans toucher à la réception de la ColibriNANO) et une version d'essai vous sera proposée.

### Repères pour les deux matériels visés
- **RX888 mk2/mk3** : USB 3 Cypress FX3. Sans firmware il apparaît en **04B4:00F3**, avec firmware chargé en **04B4:00F1**. Le firmware se recharge à chaque mise sous tension depuis le PC.
- **Clé « 12 bits, 10 kHz–1 GHz, 4 sorties » (AliExpress)** : très probablement un clone « MSI.SDR » du SDRplay RSP1 (puces Mirics MSi001 + MSi2500), identifiant **1DF7:2500**. Si rien n'apparaît dans la liste USB, la clé n'est pas reconnue par Windows (câble, port, clé défectueuse).

---

## EN — Procedure for the tester

ColibrinanoLink receives with the **ColibriNANO** (Sunsdr) and, **as a trial**, with the **RX888 mk2/mk3** (1.13) and **RTL-SDR** dongles (1.14): see [SOURCES-RECEPTION.md](SOURCES-RECEPTION.md). Other receivers (the 12-bit "MSI.SDR" RSP1 clone, SDRplay, Airspy, HackRF) are **documented but not supported yet**. This test checks how Windows sees your hardware so a driver can be prepared. **Nothing is opened, started or changed on your receiver.**

### Before you start
- Close other SDR programs (SDR#, HDSDR, ExpertSDR, SDR Console…) so they do not hold the receiver open.
- **RX888**: plug it into a **USB 3** (blue) port if possible. If you already used it with another program, note which one and whether it worked.
- No radio, antenna or HamRadioLink is needed.

### Steps
1. Download the latest release: <https://github.com/F5pbgLudovic/ColibrinanoLink/releases/latest> → **`ColibrinanoLink-1.03.zip`** (or newer).
2. Unzip it **into your own folder**, keeping together `ColibrinanoLink.exe`, `ftd2xx.dll`, the **`lang`** folder and `LISEZMOI.txt`.
3. **Plug the receiver in BEFORE starting the program** (the USB list is read on demand, not continuously).
4. Run `ColibrinanoLink.exe`. A "ColibriNANO not found" message is normal if you do not own that key.
5. Choose your language if needed: **Options > Language** (menu item "Langue").
6. Open **Options > Reglages** (Settings), tab **Diagnostic**.
7. Click **"Known SDR receivers and support status…"**: each receiver shows "✔ Detected on this PC" or "Not detected on this PC". Note the result. (This list is also in the **SDR-Device** window.)
8. Click **"USB hardware detected on this PC…"**: the list of USB devices (VID:PID and name).
9. Click **"Export the diagnostic log…"**. The file `diagnostic-YYYYMMDD-HHMMSS.txt` is created in **Documents\ColibrinanoLink** and Explorer shows it.
10. **Email this file to f5pbg29@gmail.com** with the short report below.

### Short report to attach
- Exact receiver model and where it was bought (shop, link).
- USB port used (USB 2 or 3) and cable.
- Windows (already in the file); any other SDR program already used with this device, and whether it worked.
- What the program showed at steps 7 and 8 (detected or not).
- Whether Windows asked to install a driver, or the device shows as "Unknown device" in Device Manager.

### What the diagnostic file contains
Program version, Windows version, CPU count and memory, ColibriNANO reception state, the **list of USB devices present** (VID:PID, name, manufacturer, driver), audio outputs, program settings and the latest events. No password or personal data; it is a text file you can read before sending.

### What happens next
From your report, a separate driver for the receiver will be prepared (without touching ColibriNANO reception) and a test version will be offered to you.

### Hints for the two targeted devices
- **RX888 mk2/mk3**: Cypress FX3 USB 3. Without firmware it shows up as **04B4:00F3**, with firmware loaded as **04B4:00F1**. The firmware is reloaded from the PC at every power-up.
- **"12-bit, 10 kHz–1 GHz, 4 outputs" key (AliExpress)**: most likely an "MSI.SDR" clone of the SDRplay RSP1 (Mirics MSi001 + MSi2500 chips), ID **1DF7:2500**. If nothing appears in the USB list, Windows does not recognise the key (cable, port, faulty device).
