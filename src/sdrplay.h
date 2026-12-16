// ColibrinanoLink - source de reception SDRplay (RSP1B, RSP1A, RSPdx...) : ESSAI, sans garantie, non teste sur materiel par l'auteur.
// ISOLE : ne touche ni a la ColibriNANO ni au traitement. La DLL sdrplay_api.dll N'EST PAS fournie : elle est chargee a l'execution depuis l'installation
// officielle de l'API SDRplay faite par l'utilisateur. Les declarations de structures viennent de la specification publique de l'API (v3.14 / 3.15).
// Pour retirer cette fonction : supprimer src\sdrplay.* et les appels devOpen / devStart ... de main.cpp (commit precedent : 51c346c).
#pragma once
#include <windows.h>
#include <string>
#include <functional>
#include <atomic>

class SdrplayDevice {
public:
    typedef std::function<void(const float* iq, int n)> IQCallback;      // I,Q entrelaces, flottants -1..+1
    ~SdrplayDevice() { close(); }
    bool open(std::string& err);                                         // charge l'API, choisit le premier RSP libre
    bool start(int rateCode, double freqHz, IQCallback cb, std::string& err);   // codes comme la ColibriNANO : 1=96k 2=192k 3=384k 4=768k 5=1536k 6=1920k 7=2560k
    void stop();
    void close();
    bool isOpen() const { return open_; }
    bool running() const { return running_; }
    bool setFrequency(double hz);
    static bool apiAvailable(std::string& err);                          // l'API officielle est-elle installee ? (sans ouvrir le service ni le materiel)
    bool setGain(bool agc, int lnaState, int gainReductionDb);           // CAG de l'API ou LNA + reduction de gain FI
    uint64_t resets() const { return resets_; }
    std::string model() const { return model_; }
    std::string lastInfo;                                                // version de l'API, modele, numero de serie, journal des appels
    // reglages lus par start()
    bool agc = true; int lnaState = 0; int gainReductionDb = 40;
    std::atomic<bool> removed{ false };
    std::atomic<int> overloads{ 0 };                                     // surcharges signalees par l'API (acquittees aussitot, non affichees ; v1.49)
    void ackOverload();                                                  // acquittement demande par l'API apres chaque evenement de surcharge
    static int lnaMax(const std::string& model, double hz);              // dernier etat du LNA (gain RF le plus bas) selon le modele et la bande
    // usage interne par les rappels de l'API
    IQCallback cb_; std::atomic<uint64_t> resets_{ 0 }; std::atomic<bool> running_{ false };
private:
    bool open_ = false; std::string model_; void* h_ = nullptr; void* dev_ = nullptr; void* params_ = nullptr; bool apiOpen_ = false; bool selected_ = false;
};
