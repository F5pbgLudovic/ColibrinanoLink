// rig_icom.cpp : Icom CI-V / Xiegu. Port de IcomRig (SerialRigs.cs).
#include "rigs.h"
#include <windows.h>

namespace rigs {
namespace {

typedef std::vector<unsigned char> Bytes;

class IcomRig : public IRig {
public:
    IcomRig(const SerialSettings& ss, int addr, int freqBytes) : ss_(ss), addr_((unsigned char)addr), freqBytes_(freqBytes) {}

    bool open(std::string& err) override { return io_.open(ss_, err); }
    void close() override { io_.close(); }

    bool read(long long& freqHz, std::string& mode) override {
        freqHz = 0; mode.clear();
        Bytes f;
        if (!transact({ 0x03 }, 0x03, f) || f.size() < 4) return false;
        freqHz = fromBcd(f, 0, f.size() < 5 ? (int)f.size() : 5);
        Bytes m;
        if (transact({ 0x04 }, 0x04, m) && m.size() >= 1) mode = codeToMode(m[0]);
        return freqHz > 0;
    }
    // 1C 00 : reponse 1C 00 00 ou 1C 00 01
    int readTx() override {
        Bytes d;
        if (!transact({ 0x1C, 0x00 }, 0x1C, d) || d.size() < 2 || d[0] != 0x00) return -1;
        return d[1] == 0x01 ? 1 : 0;
    }
    void setPtt(bool tx) override { Bytes d; transact({ 0x1C, 0x00, (unsigned char)(tx ? 0x01 : 0x00) }, 0xFB, d); }
    void setFreq(long long f) override {
        Bytes cmd(1 + freqBytes_, 0); cmd[0] = 0x05;
        for (int i = 0; i < freqBytes_; i++) {
            int lo = (int)(f % 10); f /= 10;
            int hi = (int)(f % 10); f /= 10;
            cmd[1 + i] = (unsigned char)((hi << 4) | lo);
        }
        Bytes d; transact(cmd, 0xFB, d);
    }
    void setMode(const std::string& m) override {
        int code = modeToCode(m);
        if (code >= 0) { Bytes d; transact({ 0x06, (unsigned char)code }, 0xFB, d); }
    }
private:
    SerialIO io_;
    SerialSettings ss_;
    unsigned char addr_;
    int freqBytes_;
    Bytes buffer_;
    static const unsigned char Controller = 0xE0;

    // Envoie une commande ; renvoie les donnees de la reponse dont la commande vaut expect (0xFB = OK). Ignore l'echo et le transceive.
    bool transact(const Bytes& payload, unsigned char expect, Bytes& out) {
        io_.flushIn();
        buffer_.clear();
        Bytes frame = { 0xFE, 0xFE, addr_, Controller };
        frame.insert(frame.end(), payload.begin(), payload.end());
        frame.push_back(0xFD);
        io_.write(frame.data(), frame.size());

        DWORD t0 = GetTickCount();
        while ((int)(GetTickCount() - t0) < 500) {
            unsigned char b;
            if (io_.read(&b, 1, 400) != 1) return false;
            buffer_.push_back(b);
            if (b != 0xFD) continue;
            Bytes msg;
            if (!extractFrame(msg)) continue;
            // msg = dest, src, cmd, donnees...
            if (msg.size() < 3 || msg[1] != addr_) continue;   // echo de notre propre trame
            if (msg[0] != Controller) continue;
            if (msg[2] == 0xFA) return false;                  // NG
            if (msg[2] != expect) continue;
            out.assign(msg.begin() + 3, msg.end());
            return true;
        }
        return false;
    }
    bool extractFrame(Bytes& msg) {
        int start = -1;
        for (int i = (int)buffer_.size() - 2; i >= 0; i--)
            if (buffer_[i] == 0xFE && i + 1 < (int)buffer_.size() && buffer_[i + 1] == 0xFE) { start = i; break; }
        if (start < 0) { buffer_.clear(); return false; }
        int body = start + 2;
        while (body < (int)buffer_.size() && buffer_[body] == 0xFE) body++;
        int len = (int)buffer_.size() - 1 - body;
        msg.clear();
        if (len > 0) msg.assign(buffer_.begin() + body, buffer_.begin() + body + len);
        buffer_.clear();
        return true;
    }
    static long long fromBcd(const Bytes& d, int offset, int count) {
        long long v = 0, mul = 1;
        for (int i = 0; i < count; i++) {
            unsigned char b = d[offset + i];
            v += (b & 0x0F) * mul; mul *= 10;
            v += ((b >> 4) & 0x0F) * mul; mul *= 10;
        }
        return v;
    }
    static std::string codeToMode(unsigned char c) {
        switch (c) {
        case 0x00: return "LSB";
        case 0x01: return "USB";
        case 0x02: return "AM";
        case 0x03: return "CW";
        case 0x04: return "RTTY";
        case 0x05: case 0x06: return "FM";
        case 0x07: return "CWR";
        case 0x08: return "RTTYR";
        case 0x17: return "FM";
        }
        return "";
    }
    static int modeToCode(const std::string& m) {
        if (m == "LSB" || m == "DATAL") return 0x00;
        if (m == "USB" || m == "DATAU") return 0x01;
        if (m == "AM") return 0x02;
        if (m == "CW") return 0x03;
        if (m == "RTTY") return 0x04;
        if (m == "FM") return 0x05;
        if (m == "CWR") return 0x07;
        if (m == "RTTYR") return 0x08;
        return -1;
    }
};

} // namespace

std::unique_ptr<IRig> makeIcomRig(const SerialSettings& ss, int civAddress, bool shortFreq) {
    return std::unique_ptr<IRig>(new IcomRig(ss, civAddress, shortFreq ? 4 : 5));
}

} // namespace rigs
