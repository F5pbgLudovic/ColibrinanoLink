// ColibrinanoLink - source de reception RTL-SDR (RTL2832U : NooElec NESDR SMArt, RTL-SDR Blog V3/V4, Nano 3...), ESSAI, sans garantie.
// ISOLE : ne touche ni a la ColibriNANO ni a son traitement. La bibliotheque rtlsdr.dll (osmocom, avec libusb-1.0.dll) N'EST PAS fournie :
// elle est chargee a l'execution depuis le dossier du programme ou le PATH, installee par l'utilisateur (SDR#, binaires osmocom...). Le dongle doit
// avoir le pilote WinUSB (installe par Zadig) comme pour ces logiciels. Comme l'application est en 32 bits, la DLL doit etre la version 32 bits.
// Les rappels de l'API sont declares ici a partir des signatures publiques de rtl-sdr.h (aucun code de la bibliotheque n'est repris).
// Chaine : octets I/Q 8 bits -> flottants -> retrait du continu -> FIR de decimation -> IQ aux memes codes de cadence que la ColibriNANO.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <functional>
#include <atomic>

// decimateur IQ flottant a FIR (Kaiser, bande passante 0,4 x cadence de sortie, coupee des 0,6 x)
class RtlDecim {
public:
    bool init(int D);                                  // D >= 1 ; D = 1 : passe-plat
    int process(const float* in, int nPairs, float* out);   // rend le nombre de paires IQ ecrites (<= nPairs / D + 2)
private:
    int D_ = 1, L_ = 1, nb_ = 0, pos_ = 0; std::vector<float> h_, bi_, bq_;
};

class RtlDevice {
public:
    typedef std::function<void(const float* iq, int n)> IQCallback;      // I,Q entrelaces, flottants -1..+1
    RtlDevice();
    ~RtlDevice();
    bool open(std::string& err);                                         // charge rtlsdr.dll et ouvre le premier dongle
    void close();
    bool isOpen() const { return dev_ != nullptr; }
    bool start(int rateCode, double freqHz, IQCallback cb, std::string& err);   // codes comme la ColibriNANO : 1=96k ... 7=2560k
    void stop();
    bool running() const { return running_; }
    bool setFrequency(double hz);                                        // 24 a 1766 MHz (R820T)
    bool setAttenuation(double dB);                                      // curseur Gain du logiciel -> gain du tuner : 36 dB + valeur (0 a 49,6 dB selon la table du tuner)
    uint64_t overruns() const { return lost_; }
    float takeAdcPeak() { return adcPeak_.exchange(0.f); }               // crete recente des octets I/Q (0..1) : sert a l'ATT automatique
    std::string info;                                                    // dongle, tuner, journal
    std::string model() const { return model_; }
    std::atomic<bool> removed{ false };
private:
    static DWORD WINAPI threadProc(LPVOID p);
    static void cbRead(unsigned char* buf, uint32_t len, void* ctx);
    void onData(const unsigned char* b, int len);
    void applyGain();
    void* dev_ = nullptr;
    std::atomic<bool> running_{ false };
    HANDLE thr_ = nullptr;
    IQCallback cb_;
    RtlDecim dec_; int D_ = 1, rateHz_ = 0, inRate_ = 0;
    std::string model_;
    std::atomic<uint64_t> lost_{ 0 };
    std::atomic<float> adcPeak_{ 0.f };
    double att_ = 0.0; std::vector<int> gains_;
    double dcI_ = 0, dcQ_ = 0; bool dcInit_ = false;
    std::vector<float> fbuf_, obuf_;
};
