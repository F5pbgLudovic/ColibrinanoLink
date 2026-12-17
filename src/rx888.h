// ColibrinanoLink - source de reception RX888 mk2 / mk3 (Cypress FX3, convertisseur LTC2208 16 bits), ESSAI.
// ISOLE : ne touche ni a la ColibriNANO ni a son traitement. Pilote Windows CYUSB3 (Cypress), celui que SDR Console / HDSDR installent deja.
// Le firmware SDDC_FX3.img (projet MIT ExtIO_sddc d'ik1xpv) n'est PAS fourni avec le logiciel : il est lu a cote de l'exe (ou dans le dossier de donnees)
// et, si absent, telecharge (avec l'accord de l'utilisateur) depuis le depot public de son auteur. Il est charge seulement en memoire de la carte
// (debrancher / rebrancher l'USB = retour a l'etat initial). Valide sur une RX888 mk2 par le programme de test tools\rx888test.
// Chaine de reception : ADC reel 61,44 MHz (ou 122,88 MHz) -> melange numerique (NCO) -> CIC ordre 4 / 8 (ou 16) -> FIR en virgule flottante -> IQ a la cadence
// choisie (memes codes de cadence que la ColibriNANO : 96k, 192k, 384k, 768k, 1536k, 1920k, 2560k).
#pragma once
#include <windows.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <memory>

// Convertisseur numerique de frequence : entier 16 bits reels -> IQ flottants (-1..+1, pleine echelle d'un signal = 1)
class Rx888Ddc {
public:
    Rx888Ddc(); ~Rx888Ddc();
    bool init(double adcClk, int rateHz);          // adcClk = 61,44e6 ou 122,88e6 ; rateHz = cadence IQ de sortie (adcClk / 8 / entier ou adcClk / 16 / entier)
    void setFrequency(double hz);                  // frequence centrale (Hz, 0 a adcClk/2)
    // traite n echantillons (n quelconque) ; rend le nombre de paires IQ ecrites dans out (taille >= n / 16 + 64 paires) ; peak = crete des echantillons (0..1)
    int process(const int16_t* x, int n, float* out, float* peak);
    int outRate() const { return rate_; }
    double adcClk() const { return clk_; }
private:
    double clk_ = 0; int rate_ = 0, R1_ = 8, D2_ = 1, L_ = 1, cnt_ = 0;
    std::atomic<uint32_t> inc_{ 0 }; uint32_t phase_ = 0;
    uint32_t i1_[2] = {}, i2_[2] = {}, i3_[2] = {}, i4_[2] = {};     // integrateurs I (0) et Q (1)
    uint32_t z_[2][4] = {};                                           // retards des peignes
    int32_t dc_ = 0; double dcAcc_ = 0; float scale_ = 1.f;
    std::vector<float> h_;                                            // FIR passe-bas (coefficients)
    std::vector<float> bi_, bq_; int nb_ = 0, pos_ = 0;               // tampons d'entree du FIR
    std::vector<int16_t> cos_, sin_;
    std::atomic<double> fHz_{ 0.0 };
    bool reconf(int P);
    int cic(const int16_t* y, int ny, uint32_t inc, float* out);
};

class Rx888Device {
public:
    typedef std::function<void(const float* iq, int n)> IQCallback;      // I,Q entrelaces, flottants -1..+1
    Rx888Device();
    ~Rx888Device();
    bool open(std::string& err);                                         // 1.53 : 2 essais ; firmware deja en place mais muet (PC redemarre sans couper le courant USB) : remise a zero de la carte puis rechargement
    bool openOnce(std::string& err);                                         // trouve la carte (04B4:00F3 : charge le firmware ; 04B4:00F1 : deja charge)
    void close();
    bool isOpen() const { return h_ != INVALID_HANDLE_VALUE; }
    bool start(int rateCode, double freqHz, IQCallback cb, std::string& err);   // codes comme la ColibriNANO : 1=96k ... 7=2560k
    void stop();
    bool running() const { return running_; }
    bool setFrequency(double hz);
    bool setAttenuation(double dB);                                      // -31,5 a 0 : attenuateur 0,5 dB ; > 0 : meme attenuateur a 0 + gain du VGA releve
    uint64_t overruns() const { return resyncs_; }
    float takeAdcPeak() { return adcPeak_.exchange(0.f); }               // crete recente de l'ADC (0..1) : sert a l'ATT automatique
    std::string info;                                                    // modele, version du firmware, debit mesure, journal
    std::string model() const { return model_; }
    // VHF/UHF (ESSAI) : tuner R828D de la RX888 mk2 (entree VHF), pilote par le firmware SDDC comme dans ExtIO_sddc ; le CAN voit la FI a 4,57 MHz (spectre inverse)
    bool vhfCapable() const { return model_ == "RX888 mk2" && vhfAllowed; }
    bool inVhf() const { return vhf_; }
    std::string vhfLog;                                                  // journal des commandes du tuner (rapport automatique)
    int vhfRfIdx() const { return vhfRf_; }
    int vhfVgaIdx() const { return vhfVga_; }
    static constexpr double vhfIfHz = 4570000.0;
    static bool vhfAllowed;                                              // vrai par defaut ; faux = retour au comportement HF seulement
    // reglages (avant open / start)
    static double adcClk;                                                // 61,44e6 par defaut (122,88e6 possible)
    static std::vector<std::wstring> fwDirs;                             // dossiers (avec antislash final) ou chercher SDDC_FX3.img (le premier sert a l'ecriture apres telechargement)
    static std::wstring findFirmware();                                  // chemin de SDDC_FX3.img, vide si absent
    static bool downloadFirmware(std::string& err);                      // telecharge (HTTPS, depot public d'ik1xpv) et verifie (somme de controle + empreinte connue) ; ecrit dans fwDirs[0]
    std::atomic<bool> removed{ false };
    // MODE LARGE BANDE : les echantillons bruts du convertisseur (reels, 16 bits) sont gardes dans un tampon circulaire ; l'affichage (spectre / cascade) en tire un instantane
    // et calcule lui-meme la FFT, sans toucher au chemin du son (DDC). Aucune charge si le mode est coupe.
    void enableWide(bool on);                                            // allouer / liberer le tampon (a appeler avant start ou pendant la reception)
    bool wideEnabled() const { return wide_; }
    bool snapshotAdc(int16_t* dst, int n);                               // les n derniers echantillons (n <= 1 048 576) ; faux si pas assez ou ecrasement pendant la copie
    static bool present();                                               // une RX888 est branchee en USB (04B4:00F3 ou 04B4:00F1), sans l'ouvrir
    // mesures pour le diagnostic
    double measuredMsps() const;                                         // debit reel du convertisseur depuis le demarrage (Mech/s)
    double takeLoadPct();                                                // charge du DDC sur la periode ecoulee depuis le dernier appel (%) ; 0 si trop tot
    double ddcLoadPct() const;                                           // temps de calcul du DDC / temps reel (%), 100 = limite
    double ddcMaxBlockMs() const { return procMaxUs_.load() / 1000.0; }  // pire bloc (un bloc USB dure 1,07 ms a 61,44 MHz)
    uint64_t blocks() const { return blocks_.load(); }
    uint64_t totalSamples() const { return samples_.load(); }
    uint64_t snapOk() const { return snapOk_.load(); }
    uint64_t snapFail() const { return snapFail_.load(); }
    DWORD lastUsbError() const { return lastErr_.load(); }
    int readerErrors() const { return (int)errCount_.load(); }
private:
    static DWORD WINAPI threadProc(LPVOID p);
    void readLoop();
    bool ctl(UCHAR bmReq, UCHAR req, USHORT val, USHORT idx, void* data, USHORT len, DWORD timeoutMs, DWORD* got = nullptr, DWORD* errOut = nullptr);
    void applyGain();
    bool enterVhf(); void leaveVhf(); void logV(const char* fmt, ...);
    bool vhf_ = false; int vhfRf_ = 0, vhfVga_ = 0;
    HANDLE h_ = INVALID_HANDLE_VALUE;
    std::atomic<bool> running_{ false };
    HANDLE thr_ = nullptr;
    IQCallback cb_;
    Rx888Ddc ddc_;
    std::string model_;
    std::atomic<uint64_t> resyncs_{ 0 };
    std::atomic<float> adcPeak_{ 0.f };
    double att_ = 0.0; int rateHz_ = 0;
    std::atomic<bool> wide_{ false }; std::vector<int16_t> ring_; std::atomic<uint64_t> ringW_{ 0 };
    std::atomic<uint64_t> blocks_{ 0 }, samples_{ 0 }, procUs_{ 0 }, procMaxUs_{ 0 }, snapOk_{ 0 }, snapFail_{ 0 }, errCount_{ 0 };
    std::atomic<DWORD> lastErr_{ 0 }; DWORD startTick_ = 0; uint64_t lastUs_ = 0; DWORD lastTick_ = 0;
};
