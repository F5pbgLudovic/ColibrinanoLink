// ColibrinanoLink - essai d'entree audio I/Q (carte son), en LECTURE SEULE : sert a diagnostiquer une sortie I/Q (ex. Xiegu G90) branchee sur l'entree ligne du PC.
// Aucun lien avec le chemin de reception de la ColibriNANO : ces fonctions ne sont appelees que depuis le diagnostic.
#pragma once
#include <string>
#include <vector>
#include <atomic>

struct InDev { std::wstring id, name; int channels = 0, rate = 0; };
std::vector<InDev> aiList();                   // entrees audio actives (capture) avec leur format de melange

struct InTest {
    bool ok = false; std::wstring err;         // err : texte technique en anglais (journal)
    int channels = 0, rate = 0; double seconds = 0; long frames = 0;
    double rmsDb[2] = { -200, -200 }, peakDb[2] = { -200, -200 }, dcDb[2] = { -200, -200 };   // dBFS, voie gauche (I) et droite (Q)
    double peakHz = 0, peakDbfs = -200, imageHz = 0, imageDbfs = -200, rejectDb = 0, noiseDb = -200, balanceDb = 0;
    bool tone = false, clipped = false, mono = false, denied = false;
};
void aiRun(const std::wstring& id, double seconds, InTest& out);   // bloquant : a lancer dans un thread
