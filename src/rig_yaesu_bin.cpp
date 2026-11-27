// rig_yaesu_bin.cpp - anciens Yaesu a protocole binaire (trames de 5 octets) : porte de SerialRigs.cs
// (Ft817Rig, YaesuOldRig) et YaesuLegacyRigs.cs (YaesuLegacyRig, Ft767Rig, YaesuWriteOnlyRig).
#include "rigs.h"
#include <windows.h>
#include <string>
#include <vector>
#include <cstring>
#include <algorithm>

namespace rigs {
namespace {

typedef std::vector<unsigned char> Bytes;

// Lit jusqu'a 'len' octets avant le delai total ; rend le nombre d'octets recus.
int readUpTo(SerialIO& io, unsigned char* buf, int len, int totalMs) {
    ULONGLONG deadline = GetTickCount64() + (ULONGLONG)totalMs;
    int got = 0;
    while (got < len) {
        ULONGLONG now = GetTickCount64();
        if (now >= deadline) break;
        int n = io.read(buf + got, (size_t)(len - got), (int)(deadline - now));
        if (n <= 0) break;
        got += n;
    }
    return got;
}

// Envoi octet par octet avec pause ; delayMs = 0 : trame d'un bloc.
void writeFrame(SerialIO& io, const unsigned char* cmd, int n, int delayMs) {
    if (delayMs <= 0) { io.write(cmd, (size_t)n); return; }
    for (int i = 0; i < n; i++) { io.write(cmd + i, 1); Sleep((DWORD)delayMs); }
}

long long fromBcd4(const unsigned char* d) {
    long long v = 0;
    for (int i = 0; i < 4; i++) v = v * 100 + ((d[i] >> 4) & 0x0F) * 10 + (d[i] & 0x0F);
    return v;
}

void toBcd4(long long v, unsigned char* b) {
    for (int i = 3; i >= 0; i--) {
        int lo = (int)(v % 10); v /= 10;
        int hi = (int)(v % 10); v /= 10;
        b[i] = (unsigned char)((hi << 4) | lo);
    }
}

// Frequence en BCD, unite 10 Hz, octet de poids faible en premier, commande 0Ah (YaesuOldRig.FreqCommand).
void oldFreqCommand(long long freqHz, unsigned char* cmd) {
    long long v = (freqHz + 5) / 10;
    for (int i = 0; i < 4; i++) {
        int lo = (int)(v % 10); v /= 10;
        int hi = (int)(v % 10); v /= 10;
        cmd[i] = (unsigned char)((hi << 4) | lo);
    }
    cmd[4] = 0x0A;
}

class BinBase : public IRig {
public:
    explicit BinBase(const SerialSettings& s) : ss_(s) {}
    bool open(std::string& err) override {
        if (!io_.open(ss_, err)) { if (err.empty()) err = "Port série impossible à ouvrir"; return false; }
        onOpen();
        return true;
    }
    void close() override {
        if (io_.isOpen()) onClose();
        io_.close();
    }
protected:
    virtual void onOpen() {}
    virtual void onClose() {}
    SerialSettings ss_;
    SerialIO io_;
};

// ---------------------------------------------------------------- FT-817/818/857/897/847/650
class Ft817Rig : public BinBase {
public:
    Ft817Rig(const SerialSettings& s, const std::string& model)
        : BinBase(s), ft847_(model == "FT-847" || model == "FT-650") {}
    bool read(long long& freqHz, std::string& mode) override {
        freqHz = 0; mode.clear();
        unsigned char r[5];
        if (!command(0, 0, 0, 0, 0x03, r, 5)) return false;
        freqHz = fromBcd4(r) * 10;
        mode = codeToMode(r[4]);
        return freqHz > 0;
    }
    int readTx() override {
        unsigned char r[1];
        if (!command(0, 0, 0, 0, 0xF7, r, 1)) return -1;
        return (r[0] & 0x80) == 0 ? 1 : 0;
    }
    void setPtt(bool tx) override {
        unsigned char r[1];
        if (ft847_) command(0, 0, 0, (unsigned char)(tx ? 0 : 1), (unsigned char)(tx ? 0x08 : 0x88), nullptr, 0);
        else command(0, 0, 0, 0, (unsigned char)(tx ? 0x08 : 0x88), r, 1);
    }
    void setFreq(long long freqHz) override {
        unsigned char b[4];
        toBcd4(freqHz / 10, b);
        command(b[0], b[1], b[2], b[3], 0x01, nullptr, 0);
    }
    void setMode(const std::string& mode) override {
        int code = modeToCode(mode);
        if (ft847_ && code == 0x0A) code = (mode == "DATAL" || mode == "RTTY") ? 0x00 : 0x01;
        if (code >= 0) command((unsigned char)code, 0, 0, 0, 0x07, nullptr, 0);
    }
protected:
    void onOpen() override { if (ft847_) command(0, 0, 0, 0, 0x00, nullptr, 0); }   // CAT ON
    void onClose() override { if (ft847_) command(0, 0, 0, 0, 0x80, nullptr, 0); }  // CAT OFF
private:
    bool command(unsigned char p1, unsigned char p2, unsigned char p3, unsigned char p4, unsigned char cmd,
                 unsigned char* reply, int replyLength) {
        io_.flushIn();
        unsigned char frame[5] = { p1, p2, p3, p4, cmd };
        writeFrame(io_, frame, 5, ft847_ ? 50 : 0);
        if (replyLength == 0) return true;
        return readUpTo(io_, reply, replyLength, 500) == replyLength;
    }
    static std::string codeToMode(unsigned char c) {
        switch (c & 0x7F) {
            case 0x00: return "LSB";
            case 0x01: return "USB";
            case 0x02: return "CW";
            case 0x03: return "CWR";
            case 0x04: return "AM";
            case 0x06: case 0x08: return "FM";
            case 0x0A: case 0x0C: return "DATAU";
        }
        return "";
    }
    static int modeToCode(const std::string& m) {
        if (m == "LSB") return 0x00;
        if (m == "USB") return 0x01;
        if (m == "CW") return 0x02;
        if (m == "CWR") return 0x03;
        if (m == "AM") return 0x04;
        if (m == "FM") return 0x08;
        if (m == "DATAU" || m == "DATAL" || m == "RTTY" || m == "RTTYR") return 0x0A;
        return -1;
    }
    bool ft847_;
};

// ---------------------------------------------------------------- FT-990 / FT-1000 et variantes
class YaesuOldRig : public BinBase {
public:
    YaesuOldRig(const SerialSettings& s, const std::string& model) : BinBase(s) {
        mp_ = model.find("1000MP") != std::string::npos;
        blockLength_ = model == "FT-990" ? 32 : 16;
        byteDelayMs_ = model == "FT-990" ? 50 : mp_ ? 5 : 0;
    }
    bool read(long long& freqHz, std::string& mode) override {
        freqHz = 0; mode.clear();
        unsigned char r[32];
        if (!command(2, 0x10, blockLength_, 16, r)) return false;
        bool ext = (r[8] & 0x80) != 0;
        if (mp_) freqHz = ((((long long)r[1] << 24) | ((long long)r[2] << 16) | ((long long)r[3] << 8) | r[4]) * 10) / 16;
        else freqHz = (((long long)r[1] << 16) | ((long long)r[2] << 8) | r[3]) * 10;
        mode = codeToMode(r[7] & 0x07, ext, mp_);
        return freqHz > 0;
    }
    int readTx() override {
        if (mp_) return -1;
        unsigned char r[5];
        if (!command(0, 0xFA, 5, 5, r)) return -1;
        return (r[0] & 0x80) != 0 ? 1 : 0;
    }
    void setPtt(bool tx) override { command((unsigned char)(tx ? 1 : 0), 0x0F, 0, 0, nullptr); }
    void setFreq(long long freqHz) override {
        unsigned char cmd[5];
        oldFreqCommand(freqHz, cmd);
        writeFrame(io_, cmd, 5, byteDelayMs_);
    }
    void setMode(const std::string& mode) override {
        int code = modeToCode(mode, mp_);
        if (code >= 0) command((unsigned char)code, 0x0C, 0, 0, nullptr);
    }
private:
    // Envoie [0 0 0 p1 cmd] ; attend 'length' octets, accepte des 'minimum' octets recus.
    bool command(unsigned char p1, unsigned char cmd, int length, int minimum, unsigned char* r) {
        io_.flushIn();
        unsigned char f[5] = { 0, 0, 0, p1, cmd };
        writeFrame(io_, f, 5, byteDelayMs_);
        if (length == 0) return true;
        std::memset(r, 0, (size_t)length);
        int got = readUpTo(io_, r, length, 800);
        return got >= minimum;
    }
    static std::string codeToMode(int c, bool ext, bool mp) {
        switch (c) {
            case 0: return "LSB";
            case 1: return "USB";
            case 2: return (mp && !ext) ? "CWR" : "CW";
            case 3: return "AM";
            case 4: return "FM";
            case 5: return ext ? "RTTYR" : "RTTY";
            case 6: return ext ? "FM" : "DATAL";
        }
        return "";
    }
    static int modeToCode(const std::string& m, bool mp) {
        if (m == "LSB") return 0x00;
        if (m == "USB" || m == "DATAU") return 0x01;
        if (m == "CW") return 0x02;
        if (m == "CWR") return mp ? 0x03 : 0x02;
        if (m == "AM") return 0x04;
        if (m == "FM") return 0x06;
        if (m == "RTTY") return 0x08;
        if (m == "RTTYR") return 0x09;
        if (m == "DATAL") return 0x0A;
        return -1;
    }
    bool mp_ = false;
    int blockLength_ = 16, byteDelayMs_ = 0;
};

// ---------------------------------------------------------------- FT-100, 600, 747, 757GXII, 840, 890, 900, 920
class YaesuLegacyRig : public BinBase {
public:
    YaesuLegacyRig(const SerialSettings& s, const std::string& model) : BinBase(s), model_(model) {
        static const int mc747[8]  = { 0, 1, 2, 2, 4, 6, 0, 1 };
        static const int mc757[8]  = { 0, 1, 2, 2, 4, 5, 0, 1 };
        static const int mc890[8]  = { 0, 1, 2, 2, 4, 6, 0, 1 };
        static const int mc920[8]  = { 0, 1, 2, 3, 4, 6, 8, 0x0A };
        static const int mc100[8]  = { 0, 1, 2, 3, 4, 6, 0, 5 };
        static const int mc600[8]  = { 0, 1, 3, 3, 4, -1, 0, 9 };
        const int* mc = mc890;
        if (model == "FT-747GX") {
            statusP1_ = 0; statusLength_ = 344; freqOffset_ = 1; fmt_ = BcdBigHz; modeOffset_ = 0x18;
            blockTxMask_ = 0x20; byteDelayMs_ = 5; mc = mc747;
        } else if (model == "FT-757GXII") {
            statusP1_ = 0; statusLength_ = 75; freqOffset_ = 5; fmt_ = BcdLittle10Hz; modeOffset_ = 9;
            blockTxMask_ = 0x20; byteDelayMs_ = 50; catPtt_ = false; mc = mc757;
        } else if (model == "FT-840" || model == "FT-890" || model == "FT-900") {
            statusP1_ = 2; statusLength_ = 19; freqOffset_ = 2; fmt_ = Binary3x10Hz; modeOffset_ = 7;
            flagsP1_ = 0; flagsLength_ = 5; flagsByte_ = 2; byteDelayMs_ = model == "FT-900" ? 5 : 50; mc = mc890;
        } else if (model == "FT-920") {
            statusP1_ = 2; statusLength_ = 28; freqOffset_ = 1; fmt_ = Binary4Hz; modeOffset_ = 7;
            flagsP1_ = 0; flagsLength_ = 8; flagsByte_ = 0; postDelayMs_ = 80; mc = mc920;
        } else if (model == "FT-100/100D") {
            statusP1_ = 0; statusLength_ = 32; freqOffset_ = 1; fmt_ = Binary4x125; modeOffset_ = 5;
            flagsP1_ = 1; flagsLength_ = 8; flagsByte_ = 0; postDelayMs_ = 25; mc = mc100;
        } else if (model == "FT-600") {
            statusP1_ = 2; statusLength_ = 19; freqOffset_ = 1; fmt_ = Binary3x10Hz; modeOffset_ = 6;
            byteDelayMs_ = 5; postDelayMs_ = 200; mc = mc600;
        } else {
            known_ = false;
        }
        for (int i = 0; i < 8; i++) modeCodes_[i] = mc[i];
    }
    bool open(std::string& err) override {
        if (!known_) { err = "Modèle Yaesu inconnu : " + model_; return false; }
        return BinBase::open(err);
    }
    bool read(long long& freqHz, std::string& mode) override {
        freqHz = 0; mode.clear();
        if (!block(true)) return false;
        freqHz = decodeFreq();
        mode = decodeMode(block_[(size_t)modeOffset_]);
        return freqHz > 0;
    }
    int readTx() override {
        if (blockTxMask_ != 0) {
            if (!block(false)) return -1;
            return (block_[0] & blockTxMask_) != 0 ? 1 : 0;
        }
        if (flagsP1_ < 0) return -1;
        Bytes f;
        if (!command((unsigned char)flagsP1_, 0xFA, flagsLength_, flagsLength_, f)) return -1;
        return (f[(size_t)flagsByte_] & 0x80) != 0 ? 1 : 0;
    }
    void setPtt(bool tx) override {
        if (!catPtt_) return;   // FT-757GXII : pas de commande PTT par CAT
        Bytes dummy;
        command((unsigned char)(tx ? 1 : 0), 0x0F, 0, 0, dummy);
        Sleep((DWORD)postDelayMs_);
    }
    void setFreq(long long freqHz) override {
        unsigned char cmd[5];
        oldFreqCommand(freqHz, cmd);
        writeFrame(io_, cmd, 5, byteDelayMs_);
        haveBlock_ = false;
        Sleep((DWORD)postDelayMs_);
    }
    void setMode(const std::string& mode) override {
        int code = modeCode(mode);
        if (code < 0) return;
        Bytes dummy;
        command((unsigned char)code, 0x0C, 0, 0, dummy);
        haveBlock_ = false;
        Sleep((DWORD)postDelayMs_);
    }
private:
    enum Fmt { BcdBigHz, BcdLittle10Hz, Binary3x10Hz, Binary4Hz, Binary4x125 };

    long long decodeFreq() const {
        const unsigned char* r = block_.data() + freqOffset_;
        switch (fmt_) {
            case BcdBigHz: return fromBcd4(r);
            case BcdLittle10Hz: {
                long long v = 0;
                for (int i = 3; i >= 0; i--) v = v * 100 + ((r[i] >> 4) & 0x0F) * 10 + (r[i] & 0x0F);
                return v * 10;
            }
            case Binary3x10Hz: return (((long long)r[0] << 16) | ((long long)r[1] << 8) | r[2]) * 10;
            case Binary4Hz: return ((long long)r[0] << 24) | ((long long)r[1] << 16) | ((long long)r[2] << 8) | r[3];
            default: return ((((long long)r[0] << 24) | ((long long)r[1] << 16) | ((long long)r[2] << 8) | r[3]) * 5) / 4;
        }
    }
    std::string decodeMode(unsigned char b) const {
        if (model_ == "FT-747GX") {
            switch (b & 0x1F) {
                case 0x01: return "FM"; case 0x02: return "AM"; case 0x04: return "CW";
                case 0x08: return "USB"; case 0x10: return "LSB";
            }
            return "";
        }
        if (model_ == "FT-757GXII") {
            switch (b) {
                case 0: return "LSB"; case 1: return "USB"; case 2: case 3: return "CW";
                case 4: return "AM"; case 5: return "FM";
            }
            return "";
        }
        if (model_ == "FT-920") {
            switch (b & 0x47) {
                case 0x00: return "LSB"; case 0x01: return "CWR"; case 0x02: return "AM";
                case 0x03: case 0x06: return "FM"; case 0x04: return "DATAL"; case 0x05: return "DATAU";
                case 0x40: return "USB"; case 0x41: return "CW";
            }
            return "";
        }
        if (model_ == "FT-100/100D") {
            switch (b & 0x0F) {
                case 0: return "LSB"; case 1: return "USB"; case 2: return "CW"; case 3: return "CWR";
                case 4: return "AM"; case 5: return "DATAU"; case 6: case 7: return "FM";
            }
            return "";
        }
        if (model_ == "FT-600") {
            switch (b) {
                case 0: return "LSB"; case 1: return "USB"; case 2: return "CW"; case 4: return "AM";
                case 5: return "DATAU";
            }
            return "";
        }
        switch (b & 0x07) {   // FT-840, FT-890, FT-900
            case 0: return "LSB"; case 1: return "USB"; case 2: return "CW"; case 3: return "AM"; case 4: return "FM";
        }
        return "";
    }
    int modeCode(const std::string& m) const {
        int i;
        if (m == "LSB") i = 0;
        else if (m == "USB") i = 1;
        else if (m == "CW") i = 2;
        else if (m == "CWR") i = 3;
        else if (m == "AM") i = 4;
        else if (m == "FM") i = 5;
        else if (m == "DATAL" || m == "RTTY") i = 6;
        else if (m == "DATAU" || m == "RTTYR") i = 7;
        else return -1;
        return modeCodes_[i];
    }
    // Bloc d'etat ; readTx puis read se suivent : le meme bloc sert aux deux s'il a moins de 500 ms.
    bool block(bool allowCached) {
        if (allowCached && haveBlock_ && (GetTickCount64() - blockTime_) < 500) return true;
        int needed = (freqOffset_ + 4 > modeOffset_ + 1) ? freqOffset_ + 4 : modeOffset_ + 1;
        haveBlock_ = command(statusP1_, 0x10, statusLength_, needed, block_);
        blockTime_ = GetTickCount64();
        return haveBlock_;
    }
    // Envoie [0 0 0 p1 cmd] ; attend 'length' octets, accepte des 'minimum' octets recus.
    bool command(unsigned char p1, unsigned char cmd, int length, int minimum, Bytes& r) {
        io_.flushIn();
        unsigned char f[5] = { 0, 0, 0, p1, cmd };
        writeFrame(io_, f, 5, byteDelayMs_);
        if (length == 0) return true;
        r.assign((size_t)length, 0);
        int got = readUpTo(io_, r.data(), length, 400 + length * 3);
        return got >= minimum;
    }

    std::string model_;
    bool known_ = true;
    unsigned char statusP1_ = 0;
    int statusLength_ = 0, freqOffset_ = 0, modeOffset_ = 0;
    Fmt fmt_ = BcdBigHz;
    int blockTxMask_ = 0;
    int flagsP1_ = -1, flagsLength_ = 0, flagsByte_ = 0;
    bool catPtt_ = true;
    int byteDelayMs_ = 0, postDelayMs_ = 20;
    int modeCodes_[8] = {};
    Bytes block_;
    bool haveBlock_ = false;
    ULONGLONG blockTime_ = 0;
};

// ---------------------------------------------------------------- FT-767GX
class Ft767Rig : public BinBase {
public:
    explicit Ft767Rig(const SerialSettings& s) : BinBase(s) {}
    bool read(long long& freqHz, std::string& mode) override {
        freqHz = 0; mode.clear();
        if (!status(true)) return false;
        long long v = 0;
        for (int i = 1; i <= 4; i++) v = v * 100 + ((status_[i] >> 4) & 0x0F) * 10 + (status_[i] & 0x0F);
        freqHz = v * 10;
        switch (status_[6] & 0x07) {
            case 0: mode = "LSB"; break;
            case 1: mode = "USB"; break;
            case 2: mode = "CW"; break;
            case 3: mode = "AM"; break;
            case 4: mode = "FM"; break;
            case 5: mode = "RTTY"; break;
            default: break;
        }
        return freqHz > 0;
    }
    int readTx() override {
        if (!status(false)) return -1;
        return (status_[0] & 0x01) != 0 ? 1 : 0;
    }
    void setPtt(bool) override {}   // pas de commande PTT par CAT
    void setFreq(long long freqHz) override {
        unsigned char cmd[5];
        oldFreqCommand(freqHz, cmd);
        cmd[4] = 0x08;
        inCat(cmd, 5);
    }
    void setMode(const std::string& mode) override {
        int code = modeCode(mode);
        if (code >= 0) { unsigned char c[5] = { 0, 0, 0, (unsigned char)(0x10 + code), 0x0A }; inCat(c, 8); }
    }
private:
    static int modeCode(const std::string& m) {
        if (m == "LSB" || m == "DATAL") return 0;
        if (m == "USB" || m == "DATAU") return 1;
        if (m == "CW" || m == "CWR") return 2;
        if (m == "AM") return 3;
        if (m == "FM") return 4;
        if (m == "RTTY" || m == "RTTYR") return 5;
        return -1;
    }
    void inCat(const unsigned char* cmd, int replyLength) {
        Bytes r;
        const unsigned char enter[5] = { 0, 0, 0, 0, 0x00 };
        const unsigned char leave[5] = { 0, 0, 0, 1, 0x00 };
        if (!exchange(enter, 86, r)) return;
        exchange(cmd, replyLength, r);
        exchange(leave, 86, r);
        haveStatus_ = false;
    }
    bool status(bool allowCached) {
        if (allowCached && haveStatus_ && (GetTickCount64() - statusTime_) < 500) return true;
        haveStatus_ = false;
        const unsigned char enter[5] = { 0, 0, 0, 0, 0x00 };
        const unsigned char leave[5] = { 0, 0, 0, 1, 0x00 };
        Bytes tmp;
        if (exchange(enter, 86, tmp)) haveStatus_ = exchange(leave, 86, status_);
        statusTime_ = GetTickCount64();
        return haveStatus_;
    }
    // Commande, echo, accuse, puis reponse renvoyee a l'endroit.
    bool exchange(const unsigned char* cmd, int replyLength, Bytes& out) {
        static const unsigned char ack[5] = { 0, 0, 0, 0, 0x0B };
        io_.flushIn();
        io_.write(cmd, 5);
        unsigned char echo[5];
        if (!readN(echo, 5)) return false;
        for (int i = 0; i < 5; i++) if (echo[i] != cmd[i]) return false;
        io_.write(ack, 5);
        out.assign((size_t)replyLength, 0);
        if (!readN(out.data(), replyLength)) return false;
        std::reverse(out.begin(), out.end());
        return true;
    }
    bool readN(unsigned char* b, int n) { return readUpTo(io_, b, n, 400 + n * 3) == n; }

    Bytes status_;
    bool haveStatus_ = false;
    ULONGLONG statusTime_ = 0;
};

// ---------------------------------------------------------------- FT-757GX, FT-736R (ordres seulement)
class YaesuWriteOnlyRig : public BinBase {
public:
    YaesuWriteOnlyRig(const SerialSettings& s, const std::string& model) : BinBase(s), ft736_(model == "FT-736R") {}
    bool read(long long& freqHz, std::string& mode) override { freqHz = lastFreq_; mode = lastMode_; return true; }
    int readTx() override { return -1; }
    void setPtt(bool tx) override {
        if (ft736_) { unsigned char c[5] = { 0, 0, 0, 0, (unsigned char)(tx ? 0x08 : 0x88) }; send(c); }
    }
    void setFreq(long long freqHz) override {
        unsigned char c[5];
        if (!ft736_) oldFreqCommand(freqHz, c);
        else {
            unsigned char b[4];
            toBcd4(freqHz / 10, b);
            if (freqHz > 1200000000LL) b[0] = (unsigned char)((b[0] & 0x0F) | 0xC0);
            c[0] = b[0]; c[1] = b[1]; c[2] = b[2]; c[3] = b[3]; c[4] = 0x01;
        }
        send(c);
        lastFreq_ = freqHz / 10 * 10;
    }
    void setMode(const std::string& mode) override {
        int code = modeCode(mode);
        if (code < 0) return;
        if (ft736_) { unsigned char c[5] = { (unsigned char)code, 0, 0, 0, 0x07 }; send(c); }
        else { unsigned char c[5] = { 0, 0, 0, (unsigned char)code, 0x0C }; send(c); }
        lastMode_ = mode;
    }
protected:
    void onOpen() override { if (ft736_) { unsigned char c[5] = { 0, 0, 0, 0, 0x00 }; send(c); } }   // CAT ON
    void onClose() override { if (ft736_) { unsigned char c[5] = { 0x80, 0x80, 0x80, 0x80, 0x80 }; send(c); } }   // CAT OFF
private:
    int modeCode(const std::string& m) const {
        if (m == "LSB" || m == "DATAL" || m == "RTTY") return 0;
        if (m == "USB" || m == "DATAU" || m == "RTTYR") return 1;
        if (m == "CW" || m == "CWR") return 2;
        if (m == "AM") return ft736_ ? -1 : 4;
        if (m == "FM") return ft736_ ? 8 : 5;
        return -1;
    }
    void send(const unsigned char* c) { writeFrame(io_, c, 5, ft736_ ? 30 : 50); }   // pause entre octets (Hamlib)
    bool ft736_;
    long long lastFreq_ = 0;
    std::string lastMode_;
};

} // namespace

std::unique_ptr<IRig> makeYaesuBinaryRig(const RigModel& model, const SerialSettings& ss) {
    std::string name = model.name ? model.name : "";
    switch (model.proto) {
        case Protocol::Yaesu817:        return std::unique_ptr<IRig>(new Ft817Rig(ss, name));
        case Protocol::YaesuOld:        return std::unique_ptr<IRig>(new YaesuOldRig(ss, name));
        case Protocol::YaesuLegacy:     return std::unique_ptr<IRig>(new YaesuLegacyRig(ss, name));
        case Protocol::Yaesu767:        return std::unique_ptr<IRig>(new Ft767Rig(ss));
        case Protocol::YaesuWriteOnly:  return std::unique_ptr<IRig>(new YaesuWriteOnlyRig(ss, name));
        default: break;
    }
    return nullptr;
}

} // namespace rigs
