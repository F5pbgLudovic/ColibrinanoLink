# Protocole de l'écran déporté de ColibrinanoLink (version 2)

Le serveur est le ColibrinanoLink du PC de la station, avec Options > Serveur distant activé. Le client est soit un autre ColibrinanoLink (source « ColibrinanoLink distant »), soit l'application Android PhoneColibrinanoLink.

Le code se trouve dans `src/remote.inc`.

## Transport

- Liaison TCP, port 7830 par défaut, en IPv4 ou IPv6.
- Un seul client à la fois. Un deuxième client reçoit `E` « Un autre client est déjà connecté ».
- Chaque trame a la forme `[type : 1 octet][longueur : 4 octets little-endian][données]`. Une longueur de plus de 4 000 000 octets coupe la liaison.
- Le texte est en UTF-8 et les nombres en little-endian.

## Connexion et mot de passe

1. Le serveur envoie `H` : `COLIBRINANOLINK 2 <nonce serveur, hex 32 caractères> <version>`.
2. Le client répond `U` : `<SHA-256 en hexadécimal minuscule de nonce serveur + mot de passe> <nonce client, hex 32 caractères>`.
3. Le serveur répond `O` (accepté, avec la version) ou `E` (texte), puis coupe. Un refus est suivi d'une pause d'1 s.
4. Juste après `O`, les deux côtés passent en chiffré (voir plus bas). `H`, `U`, `O` et un `E` de refus restent en clair.

Un client de version 1 (sans nonce client) est refusé : la version 2 est obligatoire (ColibrinanoLink 1.42 et PhoneColibrinanoLink 1.00).

## Chiffrement (version 2)

- Clé de session : SHA-256 de `"CLK2" + mot de passe + nonce serveur + nonce client` (32 octets, AES-256).
- Chaque trame `[type][données]` est chiffrée en AES-256-GCM et envoyée dans une trame `X` : `[X][longueur][texte chiffré de (type + données)][étiquette 16 octets]`.
- Nonce GCM de 12 octets, jamais transmis : octet de sens (`'S'` du serveur, `'C'` du client), 3 octets à 0, puis un compteur de 8 octets little-endian. Chaque côté compte les trames envoyées et reçues, à partir de 0.
- Une trame en clair, modifiée, rejouée ou perdue fait échouer l'étiquette : la liaison est coupée.
- Le mot de passe ne circule jamais : sans lui, on ne peut ni se connecter ni lire la liaison.

## Trames du serveur vers le client

| Type | Contenu |
|---|---|
| `S` | État, environ 10 fois par seconde : lignes `clé=valeur\n` (voir les clés plus bas), plus `run=0/1` (réception du serveur en marche). |
| `L` | Ligne de spectre pour la vue demandée, environ 30 fois par seconde. Contient `f32 S-mètre dBFS`, `f32 crête`, `f32 PEP`, `u16 W`, puis `W` octets avec dB = octet × 0,75 − 180 ; l'octet 0 signifie « pas de signal ». |
| `A` | Son démodulé avant le volume (0 pendant la coupure en émission), en paquets de 20 ms. Contient `u32 cadence` (22 050 ou 24 000 Hz), puis l'int16 mono. |
| `B` | Même son, compressé en IMA ADPCM (`opt audio 1` ou `2`) : voir « Son compressé ». |
| `T` | Message à afficher (texte français ; le client le traduit). |
| `E` | Erreur (texte). |

## Trames du client vers le serveur

| Type | Contenu |
|---|---|
| `C` | Commandes, une par ligne. |
| `K` | Micro pendant le PTT, en paquets d'environ 20 ms. Contient `u32 cadence`, puis l'int16 mono. Il est joué sur la sortie audio « vers le poste » du serveur. |
| `J` | Même micro, compressé en IMA ADPCM (le client l'envoie quand il a choisi un son compressé). |

## Son compressé (`B`, `J`)

IMA ADPCM 4 bits ; chaque paquet se décode seul : `u32 cadence`, `u16 nombre d'échantillons`, `i16 prédicteur`, `u8 index du pas (0 à 88)`, `u8 0`, puis 4 bits par échantillon, le premier dans les bits bas de l'octet. Tables : celles de l'IMA ADPCM standard.

| `opt audio` | Son du serveur | Débit |
|---|---|---|
| 0 | `A`, int16 à 22 050 ou 24 000 Hz | environ 400 kbit/s |
| 1 | `B`, ADPCM à 22 050 ou 24 000 Hz | environ 100 kbit/s |
| 2 | `B`, ADPCM à 11 025 ou 12 000 Hz (bande d'environ 5 kHz) | environ 50 kbit/s |

## Commandes `C`

| Commande | Effet |
|---|---|
| `set <clé> <valeur>` | Change une clé marquée « client » ci-dessous. Le serveur applique les effets : `rx` passe par `userTune` (Sync et poste compris), et `mode` change aussi le mode du poste. |
| `view <centre Hz> <largeur Hz> <pixels> <crête 0/1>` | Vue du spectre voulue. Le serveur calcule la ligne sur ses moyennes. |
| `btn <id>` | Bouton exécuté par le serveur. Seuls ceux de la liste blanche sont acceptés : LO=, RBW </>, HamRadioLink, Piloter, VFO, Sync, ATT auto, AGC auto, cadences. |
| `ptt 1` / `ptt 0` | PTT par HamRadioLink. Il est refusé (`T`) si HamRadioLink n'est pas connecté ou si « Piloter » est coupé. |
| `ping` | Envoyé toutes les 2 s, et toutes les 200 ms pendant le PTT. |
| `opt audio <0/1/2>` | Son de la session : 0 non compressé, 1 économe, 2 très économe (voir « Son compressé »). Remis à 0 à chaque connexion : le client l'envoie juste après `O`. |
| `opt fps <n>` | Images de spectre `L` par seconde (0 = toutes, environ 30). |

Numéros de boutons acceptés par `btn` : 40 inversion du spectre, 49 LO=, 55 HamRadioLink, 56 Piloter, 77 VFO A/B, 78 Sync, 89 ATT auto, 90 AGC auto, et 100 à 106 cadences IQ.

## Sécurité

- Le PTT est relâché si le serveur ne reçoit plus rien pendant 1 s, ou si la liaison est perdue.
- Le client relâche le PTT si le poste n'est pas passé en émission dans les 3 s.
- Le délai de sécurité TX du serveur (clic droit sur PTT) s'applique aussi.
- La session est fermée après 15 s sans aucune trame.

## Clés d'état

**Serveur seulement** : `lo`, `dial`, `toff`, `ifm`, `rate`, `lower`, `vfoB`, `tx`, `hrl`, `hrlOn`, `ctl`, `sync`, `s9`, `sOff`, `agcAutoDb`.

**Modifiables par le client** :

| Groupe | Clés |
|---|---|
| Fréquence et mode | `rx` (Hz), `mode` (0 LSB, 1 USB, 2 CW, 3 DIG, 4 AM, 5 SAM, 6 FM ; +100 = variante CW-R, DATA-L, etc.), `wfm` |
| Filtre et CAG | `bwlo`, `bwhi`, `agc` (0 à 3), `agcThr`, `agcAuto`, `agcSnr` |
| NR et NB | `nr`, `nrAmt`, `nrType` (0 actuel, 1 IA, 2 Wiener, 3 MMSE-LSA, 4 IA 2 depuis la 1.69), `nrLvl`, `nbRf`, `nbIf`, `nbLvl`, `nbIfLvl` |
| Notch et égaliseur | `anotch`, `dnfType`, `dnfLvl`, `notch`, `notchBw`, `afc`, `eq`, `eq0` à `eq9` |
| Réglages divers | `sq`, `att`, `attAuto`, `syncNoTx`, `syncNoMode`, `muteTx`, `step`, `lock`, `cwPitch`, `pttTo` |

Le client affiche le S-mètre avec la même formule que ColibrinanoLink, à partir de `s9` et `sOff` (voir `sMeterShown` dans `main.cpp`).

## Côté client ColibrinanoLink (source 4)

- Les changements locaux sont détectés par comparaison avec la dernière valeur connue et envoyés avec `set`.
- Une clé envoyée ignore l'état du serveur pendant 0,9 s, ce qui évite les retours en arrière pendant un glisser.
- `reglages.ini` garde les réglages locaux d'avant la connexion (`remSaveHook`).

## Essais sans matériel

Ces variables d'environnement s'utilisent avec `COLIBRI_DATA=<dossier isolé>` :

| Variable | Effet |
|---|---|
| `COLIBRI_SRVLOCAL=1` | Écoute sur ::1 seulement, donc pas de pare-feu (le client vise `localhost`). |
| `COLIBRI_FAKEIQ=1` | Signal IQ synthétique côté serveur. |
| `COLIBRI_FAKEPTT=1` | PTT accepté sans poste. Aucune commande n'est envoyée ; ne pas choisir de sortie « vers le poste ». |

## Ajouts de l'étape 2

- L'état « S » n'envoie que les clés qui ont changé, toutes les 100 ms ; l'état complet part toutes les 2 s et juste après la connexion.
- `notches=#f1,f2,…` : fréquences audio des notchs (Hz, au plus 20). Pour les changer : commande `notches f1,f2,…` (liste vide = aucun).
- Clés de tables : `lh<mode>_<0|1>` (bas/haut du filtre), `ub<mode>_<0|1>` (USER), `fp<mode>_<i>_<0|1>` (filtres rapides), `at<mode>_<niveau>_<k>` (CAG), `bg<bande>` (gain par bande). Autres clés : `avg`, `fftN`, `win`, `rate`.
