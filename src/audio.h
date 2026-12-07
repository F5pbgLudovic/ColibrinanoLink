// ColibrinanoLink - sortie audio WASAPI basse latence (IAudioClient3, mode partage, periode minimale)
#pragma once
#include <string>
#include <vector>
#include <atomic>
#include <windows.h>
#include "dsp.h"

class AudioOut {
public:
    ~AudioOut() { stop(); }
    // ouvre le peripherique par defaut ; renvoie le debit du mixeur dans rate
    bool start(AudioRing* ring, std::string& err, bool exclusive = false);
    void stop(); void keepAudible();   // remet en marche la session du melangeur Windows si elle a ete coupee (sourdine)
    std::wstring devId;                       // identifiant du peripherique de sortie ("" = par defaut)
    static std::vector<std::pair<std::wstring, std::wstring>> listDevices();   // (id, nom)
    int rate = 48000;
    double periodMs = 0;          // periode du moteur audio (latence de sortie ~ 1 a 2 periodes)
    int bufferFrames = 0;
    bool lowLatency = false;
    bool exclusiveMode = false;
    int dropAbove = 4000, keepFrames = 600;   // purge de la file si elle depasse dropAbove (echantillons), retour a keepFrames
    uint64_t underruns = 0, fadeEvents = 0;     // trames de comblage (file audio vide), nombre de coupures
    double cushionPeriods = 2.0;               // avance gardee dans le peripherique (en periodes)
    uint64_t evCount = 0, padSum = 0, nSum = 0;   // diagnostic : evenements, remplissage moyen, trames ecrites
private:
    static DWORD WINAPI proc(LPVOID);
    void loop();
    void* client_ = nullptr; void* render_ = nullptr; HANDLE ev_ = nullptr, thr_ = nullptr;
    std::atomic<bool> run_{false}; AudioRing* ring_ = nullptr; int channels_ = 2; bool isFloat_ = true; int bits_ = 32;
};
