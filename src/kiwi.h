// ColibrinanoLink - source de reception KiwiSDR par le reseau (KiwiSDR 1, KiwiSDR 2, cartes BeagleBone Green / AI / AI-64), ESSAI.
// Client ecrit pour ColibrinanoLink a partir du protocole public du KiwiSDR (WebSocket, port 8073 par defaut) : aucun code du KiwiSDR n'est repris.
// Chaine : trames « SND » en mode IQ (16 bits, environ 12 kHz) -> file anti-gigue (~0,3 s) -> reechantillonnage vers 96 kHz -> IQ comme la ColibriNANO.
// La frequence centrale du KiwiSDR suit l'oscillateur local du logiciel ; le niveau en dBm envoye par le KiwiSDR sert au S-metre.
#pragma once
#include <winsock2.h>
#include <windows.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <mutex>
#include <thread>

struct KiwiModel { const wchar_t* name; double maxHz; bool rfAttn; };
extern const KiwiModel KIWI_MODELS[];      // 0 = detection automatique
extern const int KIWI_MODEL_COUNT;

class KiwiDevice {
public:
    typedef std::function<void(const float* iq, int n)> IQCallback;   // I,Q entrelaces, flottants -1..+1, 96 kHz
    std::string host = "", pass; int port = 8073; int model = 0; std::string ident = "ColibrinanoLink";
    ~KiwiDevice() { for (int i = 0; i < 200 && busy_; i++) Sleep(50); stop(); }
    bool open(std::string& err);                 // lit la page /status (nom, modele, utilisateurs, gamme) ; refuse si complet ou hors service
    void close() { stop(); }
    bool start(int rateCode, double freqHz, IQCallback cb, std::string& err);
    void stop();
    bool running() const { return run_; }
    void restartAsync();                         // apres une coupure : reconnexion sans bloquer la fenetre
    bool restarting() const { return busy_; }
    bool setFrequency(double hz);
    void setAttenuation(double dB);              // curseur Gain du logiciel : gain manuel de ce canal du KiwiSDR (son attenuateur, commun a tous, n'est jamais touche)
    uint64_t overruns() const { return lost_; }
    double maxHz() const { return bandMax_; }
    bool hasRfAttn() const;
    std::atomic<int> hwModel{ 0 }; std::atomic<bool> hwAttn{ false };   // annonces du KiwiSDR a la connexion (model=1 ou 2, has_attn=1)
    std::string info, hw, name, lastMsg; int users = -1, usersMax = -1;
    std::atomic<float> rssi{ -127.f };           // dBm (S-metre du KiwiSDR)
    std::atomic<bool> removed{ false };          // liaison perdue
    std::atomic<bool> noRetry{ false };          // refus du proprietaire (applications non admises) : pas de nouvel essai automatique
    std::atomic<double> inRate{ 12000.0 };
    std::atomic<int> fillMs{ 0 };
    std::string logPath;                         // diagnostic (COLIBRI_KIWILOG) : une ligne par seconde (cadence, reserve, niveau, pertes)
    double dbmOffset() const { double k = kOff_.load(); return k > -900 ? k : 6.4 - mg_; }   // niveau local (dBFS) -> dBm : recale en continu sur le S-metre du KiwiSDR (son etalonnage), sinon valeur type
    int cutHz() const { return (int)(0.45 * inRate.load()); }
    static bool parseAddr(const std::string& in, std::string& h, int& p);   // « hote », « hote:port » ou « http://hote:port/ »
private:
    bool connectTcp(SOCKET& s, std::string& err, int timeoutMs);
    bool wsOpen(const std::string& path, std::string& err);
    void sendText(const std::string& t);
    void netLoop();
    void pacerLoop();
    void onMessage(const uint8_t* d, size_t n);
    void sendSetup();
    void logLine(const std::string& s);
    void resampInit(double rIn);
    SOCKET s_ = INVALID_SOCKET; std::mutex sendMx_;
    std::thread net_, pacer_; std::atomic<bool> run_{ false }, setupDone_{ false }, busy_{ false }, gotMsg_{ false };
    IQCallback cb_;
    std::atomic<double> freqKHz_{ 14074.0 }; double gainDb_ = 0; std::atomic<int> mg_{ 30 }; std::atomic<double> kOff_{ -999.0 }; double bandMax_ = 30e6;
    std::atomic<uint64_t> lost_{ 0 };
    // file anti-gigue (entrees IQ a la cadence du KiwiSDR)
    std::mutex fifoMx_; std::vector<float> fifo_; size_t rd_ = 0;
    // reechantillonneur fractionnaire (sinus cardinal fenetre, table de phases)
    static const int NT = 32, NP = 256; std::vector<float> tab_; double rIn_ = 0;
};
