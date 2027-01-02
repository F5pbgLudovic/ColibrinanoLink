# Composants tiers / Third-party components

| Composant | Utilisation | Licence | Fichiers |
|---|---|---|---|
| **RNNoise** 0.1.1 (Jean-Marc Valin, Mozilla, Xiph.Org) | DNR « IA » : reseau de neurones de reduction de bruit, porte de SDRLink (meme auteur de ColibrinanoLink) avec ses poids d origine | BSD 3 clauses (texte ci-dessous) | `src/dnr.cpp`, `src/rnn_weights.inc` |
| **RNNoise** actuel, commit 70f1d25 (Jean-Marc Valin, Amazon, Mozilla, Xiph.Org) | DNR « IA 2 » : code C et grand modele officiels, non modifies, compiles en bibliotheque par `src/rnnoise/build-rnnoise.ps1` | BSD 3 clauses (texte ci-dessous) | `src/rnnoise/rnnoise2.lib` |
| **ftd2xx.dll** (FTDI) | pilote USB D2XX de la ColibriNANO | licence FTDI | `ftd2xx.dll` |

Les reducteurs de bruit DNR (Wiener, MMSE-LSA) et les notchs DNF (d origine, adaptatif NLMS, spectral) de `src/dnr.cpp` sont portes de SDRLink (C#) par le meme auteur.
The DNR (Wiener, MMSE-LSA) and DNF (original, NLMS adaptive, spectral) algorithms in `src/dnr.cpp` are ported from SDRLink (C#) by the same author.

## Licence de RNNoise / RNNoise licence

```
Copyright (c) 2007-2017, 2024 Jean-Marc Valin
Copyright (c) 2023 Amazon
Copyright (c) 2017, Mozilla
Copyright (c) 2007-2017, Jean-Marc Valin
Copyright (c) 2005-2017, Xiph.Org Foundation
Copyright (c) 2003-2004, Mark Borgerding

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

- Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.

- Redistributions in binary form must reproduce the above copyright
notice, this list of conditions and the following disclaimer in the
documentation and/or other materials provided with the distribution.

- Neither the name of the Xiph.Org Foundation nor the names of its
contributors may be used to endorse or promote products derived from
this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION
OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## RX888 (source en essai, 1.13) / RX888 (trial source, 1.13)
Le protocole de la carte (commandes USB du firmware SDDC) a été relevé dans le projet **ExtIO_sddc** d'ik1xpv (licence MIT, https://github.com/ik1xpv/ExtIO_sddc). Le firmware `SDDC_FX3.img` de ce projet n'est **pas redistribué** avec ColibrinanoLink : il est placé par l'utilisateur ou téléchargé, avec son accord, depuis le dépôt de son auteur, puis vérifié (somme de contrôle et empreinte SHA-256) et chargé en mémoire de la carte. Le pilote Windows CYUSB3 est celui de Cypress / Infineon, installé par le logiciel de l'utilisateur (SDR Console, HDSDR).
The board protocol (SDDC firmware USB commands) was taken from ik1xpv's **ExtIO_sddc** project (MIT license). Its `SDDC_FX3.img` firmware is **not redistributed** with ColibrinanoLink: it is placed by the user or downloaded, with their consent, from its author's repository, then verified (checksum and SHA-256 fingerprint) and loaded into the board memory only.

## RTL-SDR (source en essai, 1.14) / RTL-SDR (trial source, 1.14)
ColibrinanoLink ne contient aucun code de **librtlsdr** (osmocom, GPL) et ne la redistribue pas : `rtlsdr.dll` et `libusb-1.0.dll` sont chargées à l'exécution depuis le dossier du programme, installées par l'utilisateur (binaires osmocom, SDR#...). Seules les signatures publiques de l'API (`rtl-sdr.h`) sont utilisées.
ColibrinanoLink contains no **librtlsdr** (osmocom, GPL) code and does not redistribute it: `rtlsdr.dll` and `libusb-1.0.dll` are loaded at run time from the program folder, installed by the user. Only the public API signatures (`rtl-sdr.h`) are used.
