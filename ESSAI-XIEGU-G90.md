# Essai de la sortie I/Q du Xiegu G90 / Testing the Xiegu G90 I/Q output

**Contact (envoi du rapport / where to send the report) : f5pbg29@gmail.com**

Version du logiciel : **1.02 ou plus récente / program version 1.02 or newer.**

---

## FR — Pourquoi cet essai
Le **Xiegu G90** a, à l'arrière, une prise **« I/Q signal output »** (jack stéréo 3,5 mm) prévue d'après le manuel pour une carte son ou un logiciel PC (bande de base). Le manuel ne donne ni le niveau, ni la bande exacte, ni quel canal est I ou Q. Cet essai **mesure ce qui arrive sur l'entrée ligne du PC** afin de savoir si le signal est exploitable par ColibrinanoLink, et dans quel ordre sont I et Q. **Rien n'est envoyé au poste ni modifié : c'est une simple lecture de l'entrée audio, pendant 4 secondes.** ColibrinanoLink ne reçoit pas encore par la carte son : c'est l'étape préparatoire.

## Matériel nécessaire
- Un câble audio **jack 3,5 mm stéréo ↔ jack 3,5 mm stéréo** (pas de câble mono, pas de câble micro).
- Une **entrée ligne stéréo** du PC (prise bleue « Line In ») ou une **carte son USB stéréo**. L'entrée **micro mono ne convient pas** (une seule voie : I et Q ne peuvent pas être lus).

## Marche à suivre
1. Télécharger **`ColibrinanoLink-1.03.zip`** sur <https://github.com/F5pbgLudovic/ColibrinanoLink/releases/latest>, le décompresser **en gardant le dossier `lang` à côté de l'exe**.
2. Relier la prise **I/Q** du G90 (à l'arrière, entre COMM et ACC) à l'entrée ligne du PC.
3. Windows : *Paramètres > Système > Son > Entrée* (ou panneau « Enregistrement » classique) : sélectionner cette entrée, **niveau vers 60–80 %**, format **stéréo 48 000 Hz** si le choix existe. Si Windows refuse l'accès, activer *Paramètres > Confidentialité > Microphone > « Autoriser les applications de bureau »*.
4. Allumer le G90 sur **une bande avec un signal stable**. Idéal : une **porteuse de radiodiffusion** ou un signal CW, en **mode AM ou CW**, réglé de façon que la porteuse soit environ **1 kHz AU-DESSUS de la fréquence affichée par le poste**. Noter : fréquence affichée, mode, fréquence réelle de la porteuse.
5. Lancer `ColibrinanoLink.exe` (le message « ColibriNANO non trouvée » est normal si vous n'avez pas cette clé).
6. **Options > Réglages > onglet Diagnostic > « Entrée audio I/Q »** : choisir l'entrée où est branché le G90 dans **« Entrée à essayer »**, puis cliquer **« Essai d'entrée I/Q (4 s, lecture seule)… »**.
7. Lire le compte rendu affiché : format, niveaux des voies gauche (I) et droite (Q), saturation éventuelle, **raie dominante (en Hz, positive ou négative)** et **réjection d'image (en dB)**.
8. Répéter si utile : une fois avec la porteuse **au-dessus** de la fréquence du poste, une fois **en dessous** (réglage de fréquence du G90 ±1 kHz), et une fois **sans signal**. Noter à chaque fois ce que le programme affiche.
9. **Options > Réglages > Diagnostic > « Exporter le journal de diagnostic… »** : un fichier `diagnostic-AAAAMMJJ-HHMMSS.txt` est créé dans **Documents\ColibrinanoLink** (il contient toutes les mesures des essais).
10. **Envoyer le fichier par e-mail à f5pbg29@gmail.com**, avec les notes de l'étape 4 et 8 (fréquence affichée, mode, position de la porteuse, résultat de chaque essai).

## Lecture du résultat
- **Niveau** des deux voies voisin et **crête < −3 dBFS** : bon réglage. Saturation (crête ≈ 0 dBFS) : baisser le niveau d'entrée de Windows. Niveau très bas (< −60 dBFS) : monter le niveau ou vérifier la prise.
- Une seule voie lue ou voie droite à −240 dBFS : l'entrée est **mono** ou le câble n'est pas stéréo.
- **Raie dominante positive** pour une porteuse au-dessus de la fréquence du poste : ordre I/Q normal. **Négative** : I et Q sont probablement inversés (il faudra la case « échanger I/Q »).
- **Réjection d'image** : > 30 dB très bon, 15–30 dB correct (une correction automatique est possible), < 10 dB mauvais (gain ou phase déséquilibrés).

## Ce qui sera fait ensuite
Si le signal est exploitable, une **source « Carte son I/Q »** sera ajoutée à SDR-Device (la ColibriNANO restant la source par défaut, sans changement de sa réception), puis une version d'essai vous sera proposée.

---

## EN — Why this test
The **Xiegu G90** has a rear **"I/Q signal output"** (3.5 mm stereo jack) intended, according to its manual, for a sound card or PC software (baseband). The manual does not give the level, the exact bandwidth, or which channel is I or Q. This test **measures what arrives on the PC line input** to see whether the signal is usable by ColibrinanoLink and in which order I and Q are. **Nothing is sent to the radio or changed: it is a plain read of the audio input for 4 seconds.** ColibrinanoLink does not receive through the sound card yet: this is the preparatory step.

## What you need
- A **3.5 mm stereo ↔ 3.5 mm stereo** audio cable (not a mono or microphone cable).
- A **stereo line input** on the PC (blue "Line In" jack) or a **stereo USB sound card**. A **mono microphone input is not suitable** (one channel only).

## Steps
1. Download **`ColibrinanoLink-1.03.zip`** from <https://github.com/F5pbgLudovic/ColibrinanoLink/releases/latest> and unzip it **keeping the `lang` folder next to the exe**.
2. Connect the G90 **I/Q** jack (rear panel, between COMM and ACC) to the PC line input.
3. Windows: *Settings > System > Sound > Input* (or the classic Recording panel): select that input, **level about 60–80 %**, **stereo 48,000 Hz** format if offered. If Windows refuses access, enable *Settings > Privacy > Microphone > "Let desktop apps access your microphone"*.
4. Tune the G90 to **a band with a stable signal**. Ideal: a **broadcast carrier** or a CW signal, in **AM or CW mode**, set so that the carrier is about **1 kHz ABOVE the frequency shown by the radio**. Note: displayed frequency, mode, real carrier frequency.
5. Run `ColibrinanoLink.exe` (a "ColibriNANO not found" message is normal if you do not own that key).
6. **Options > Reglages > Diagnostic tab > "I/Q audio input"**: choose the input where the G90 is connected in **"Input to test"**, then click **"I/Q input test (4 s, read-only)…"**.
7. Read the report: format, left (I) and right (Q) channel levels, possible clipping, **dominant tone (in Hz, positive or negative)** and **image rejection (in dB)**.
8. Repeat if useful: once with the carrier **above** the radio frequency, once **below** (shift the G90 frequency by ±1 kHz), and once **with no signal**. Note what the program shows each time.
9. **Options > Reglages > Diagnostic > "Export the diagnostic log…"**: a file `diagnostic-YYYYMMDD-HHMMSS.txt` is created in **Documents\ColibrinanoLink** (it holds all the test measurements).
10. **Email the file to f5pbg29@gmail.com** with the notes from steps 4 and 8 (displayed frequency, mode, carrier position, result of each test).

## Reading the result
- Both channels at similar level and **peak < −3 dBFS**: good setting. Clipping (peak ≈ 0 dBFS): lower the Windows input level. Very low level (< −60 dBFS): raise the level or check the jack.
- Only one channel read, or right channel at −240 dBFS: the input is **mono** or the cable is not stereo.
- **Positive dominant tone** for a carrier above the radio frequency: normal I/Q order. **Negative**: I and Q are probably swapped (a "swap I/Q" option will be needed).
- **Image rejection**: > 30 dB very good, 15–30 dB fair (automatic correction possible), < 10 dB poor (gain or phase imbalance).

## What happens next
If the signal is usable, a **"Sound card I/Q" source** will be added to SDR-Device (the ColibriNANO stays the default source, its reception unchanged), then a test version will be offered.
