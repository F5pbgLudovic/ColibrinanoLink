// rigs.h - pilotage des postes radio (frequence, mode, emission) par differentes interfaces.
// Porte de SDRLink (C#) vers C++ pour ColibrinanoLink. Toutes les methodes d'un IRig sont appelees
// depuis UN SEUL fil (le fil de liaison du poste) : pas de verrou necessaire a l'interieur.
#pragma once
#include <string>
#include <vector>
#include <memory>

namespace rigs {

// ---- modes normalises (identiques a SDRLink) : "LSB" "USB" "CW" "CWR" "AM" "FM" "RTTY" "RTTYR" "DATAL" "DATAU" ----

struct SerialSettings {
    std::wstring port = L"COM1";
    int baud = 4800;
    int stopBits = 1;       // 1 ou 2
    bool rts = true;        // appliques APRES l'ouverture (certains postes n'acceptent le CAT qu'avec RTS actif)
    bool dtr = false;
};

// Port serie Win32 (8 bits, sans parite, sans controle de flux). Implemente dans rigcore.cpp.
class SerialIO {
public:
    SerialIO() = default; ~SerialIO() { close(); }
    SerialIO(const SerialIO&) = delete; SerialIO& operator=(const SerialIO&) = delete;
    bool open(const SerialSettings& s, std::string& err);   // ouvre, applique RTS/DTR, attend 100 ms, vide l'entree
    void close();
    bool isOpen() const { return h_ != nullptr; }
    bool write(const void* data, size_t n);                  // true si tout est ecrit
    bool write(const std::string& s) { return write(s.data(), s.size()); }
    int  read(void* buf, size_t max, int timeoutMs);         // octets lus (0 = delai ecoule sans rien)
    bool readExact(void* buf, size_t n, int timeoutMs);      // exactement n octets avant le delai TOTAL, sinon false
    std::string readUntil(char term, int timeoutMs);         // jusqu'a 'term' inclus ; "" si delai ecoule avant 'term'
    void flushIn();                                          // vide le tampon d'entree
    void setRts(bool on); void setDtr(bool on);
private:
    void* h_ = nullptr;
};

// ---- interface commune ----
class IRig {
public:
    virtual ~IRig() {}
    virtual bool open(std::string& err) = 0;                 // false + message (anglais ou francais court) si impossible
    virtual void close() = 0;
    // Lit frequence (Hz) et mode normalise du VFO commande. false si le poste ne repond pas.
    virtual bool read(long long& freqHz, std::string& mode) = 0;
    // 1 = emission, 0 = reception, -1 = inconnu (non pris en charge)
    virtual int readTx() { return -1; }
    virtual void setPtt(bool tx) { (void)tx; }
    virtual void setFreq(long long freqHz) = 0;
    virtual void setMode(const std::string& mode) = 0;       // mode normalise
    int vfo = 0;                                             // 0 = VFO A (seul VFO A est utilise dans ColibrinanoLink)
};

// ---- catalogue (rigcore.cpp) : marques / modeles de CAT direct, identique a SDRLink ----
enum class Protocol { Yaesu, Yaesu817, YaesuOld, YaesuLegacy, Yaesu767, YaesuWriteOnly, Icom, Kenwood, Elecraft };
struct RigModel {
    const char* brand; const char* name; Protocol proto;
    int freqDigits;       // Yaesu : nombre de chiffres de la commande FA (8 ou 9)
    int civ;              // Icom : adresse CI-V par defaut
    int baud, stopBits;
    bool noTx;            // etat emission non lisible par CAT (anciens Kenwood)
    bool shortFreq;       // Icom : frequence sur 4 octets (IC-735)
};
const std::vector<RigModel>& models();
std::vector<std::string> brands();                           // "Yaesu","Icom","Kenwood","Elecraft","Xiegu"
std::vector<const RigModel*> forBrand(const std::string& brand);   // tri « naturel » comme SDRLink
const RigModel* findModel(const std::string& name);          // nullptr si inconnu
int hamlibModelId(const std::string& modelName);             // 0 si inconnu

// ---- fabriques ----
// CAT direct par port COM : choisit la bonne classe d'apres model.proto (civ : adresse CI-V Icom/Xiegu). rigcore.cpp
std::unique_ptr<IRig> makeSerialRig(const RigModel& model, const SerialSettings& ss, int civ);
// rig_ascii.cpp : Yaesu "newcat" (Protocol::Yaesu), Kenwood (Protocol::Kenwood) et Elecraft (Protocol::Elecraft)
std::unique_ptr<IRig> makeAsciiRig(const RigModel& model, const SerialSettings& ss);
// rig_icom.cpp : Icom CI-V et Xiegu (Protocol::Icom)
std::unique_ptr<IRig> makeIcomRig(const SerialSettings& ss, int civAddress, bool shortFreq);
// rig_yaesu_bin.cpp : Yaesu816 817 (Yaesu817), YaesuOld, YaesuLegacy, Yaesu767, YaesuWriteOnly
std::unique_ptr<IRig> makeYaesuBinaryRig(const RigModel& model, const SerialSettings& ss);
// rig_net.cpp : liaisons reseau
std::unique_ptr<IRig> makeTciRig(const std::string& host, int port);                  // WebSocket TCI (ExpertSDR3, SunSDR...)
std::unique_ptr<IRig> makeHrdRig(const std::string& host, int port, int txDetect);    // Ham Radio Deluxe (txDetect : voir HrdRig.cs)
std::unique_ptr<IRig> makeHamlibRig(const std::string& host, int port);               // rigctld (protocole texte)
// rig_omni.cpp : OmniRig (COM, lien tardif IDispatch) ; rigNumber = 1 ou 2
std::unique_ptr<IRig> makeOmniRig(int rigNumber);

// Lance / arrete rigctld.exe (Hamlib) : rig_net.cpp
std::wstring rigctldFind(const std::wstring& configured);      // chemin de rigctld.exe ou ""
bool rigctldStart(const std::wstring& exe, const std::wstring& args, std::string& err);
void rigctldStop();

} // namespace rigs
