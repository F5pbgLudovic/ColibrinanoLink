// ColibrinanoLink - pilote direct de la ColibriNANO (FTDI FT232H, FIFO synchrone), sans ExtIO.
// Protocole relevé sur le trafic de la DLL ExtIO officielle (trames de 11 octets).
// SECURITE : seul un peripherique FTDI dont la description commence par "Colibri" est jamais ouvert.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <vector>
#include <string>
#include <atomic>
#include <functional>

class ColibriDevice {
public:
    // Rappel appele par le fil de lecture : n echantillons IQ (I,Q entrelaces, flottants -1..+1)
    typedef std::function<void(const float* iq, int n)> IQCallback;

    ColibriDevice();
    ~ColibriDevice();
    bool open(std::string& err);                 // ouvre la ColibriNANO (jamais un autre FTDI)
    void close();
    bool isOpen() const { return h_ != nullptr; }
    // rateCode : 1=96k 2=192k 3=384k 4=768k 5=1536k 6=1920k 7=2560k
    bool start(int rateCode, double freqHz, IQCallback cb, std::string& err);
    void stop();
    bool running() const { return running_; }
    bool setFrequency(double hz);                // pendant l'ecoute
    // ATT / preampli (releve sur ExpertSDR3) : dB de -31,5 a 0 = attenuateur par pas de 0,5 dB (ordre 04 = 2 x |dB|) ; > 0 = preampli +6 dB (registre 25 = 0xC0)
    bool setAttenuation(double dB);
    double attenuationDb() const { return att_; }
    static int rateHz(int code);
    double clockHz() const { return clock_; }
    void setClockHz(double c) { clock_ = c; }
    std::function<void(const uint8_t*, size_t)> rawCb;   // diagnostic : octets bruts (court-circuite l'analyse)
    uint64_t bytesRead() const { return bytes_; }
    uint64_t overruns() const { return resyncs_; }

private:
    bool writeFrames(const std::vector<uint8_t>& f);
    void frame(std::vector<uint8_t>& v, uint8_t cmd, uint8_t a, uint8_t b, uint8_t c, uint8_t d);
    void ctrl(std::vector<uint8_t>& v, uint8_t d3);
    void freqFrame(std::vector<uint8_t>& v, double hz);
    static DWORD WINAPI threadProc(LPVOID p);
    void readLoop();

    void* h_ = nullptr;
    HMODULE dll_ = nullptr;
    // pointeurs D2XX
    void* fn_[24] = {};
    std::atomic<bool> running_{false};
    HANDLE thr_ = nullptr;
    IQCallback cb_;
    int rateCode_ = 2; uint8_t hf_ = 0;          // bit de chemin "hautes frequences" (LO > 55 MHz, entree FI)
    uint8_t R_ = 0;
    double clock_ = 122880000.0;
    double att_ = 0.0;                           // ATT/preampli courant (dB)
    void attCodes(uint8_t& code, uint8_t& pre) const { if (att_ > 0.25) { code = 0; pre = 0xC0; } else { int c = (int)(-att_ * 2.0 + 0.5); if (c < 0) c = 0; if (c > 63) c = 63; code = (uint8_t)c; pre = 0x00; } }
    std::atomic<uint64_t> bytes_{0};
    std::atomic<uint64_t> resyncs_{0};
};
