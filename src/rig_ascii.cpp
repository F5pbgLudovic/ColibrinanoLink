// rig_ascii.cpp : protocole texte "commande;" (Yaesu newcat, Kenwood, Elecraft). Port de SerialRigs.cs (AsciiCatRig, YaesuRig, KenwoodRig).
#include "rigs.h"
#include <windows.h>
#include <cctype>

namespace rigs {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

class AsciiRig : public IRig {
public:
    bool open(std::string& err) override { return io_.open(ss_, err); }
    void close() override { io_.close(); }
protected:
    explicit AsciiRig(const SerialSettings& ss) : ss_(ss) {}
    SerialIO io_;
    SerialSettings ss_;

    void send(const std::string& cmd) { io_.write(cmd); }

    // Envoie une requete et attend la reponse commencant par prefix (messages spontanes ignores). false = pas de reponse.
    bool query(const std::string& cmd, const std::string& prefix, std::string& out) {
        io_.flushIn();
        io_.write(cmd);
        std::string sb;
        DWORD t0 = GetTickCount();
        while ((int)(GetTickCount() - t0) < 600) {
            char c;
            if (io_.read(&c, 1, 400) != 1) return false;   // delai : comme TimeoutException
            if (c == ';') {
                std::string token = trim(sb);
                sb.clear();
                if (token.compare(0, prefix.size(), prefix) == 0) { out = token.substr(prefix.size()); return true; }
                if (token == "?") return false;
            } else sb.push_back(c);
        }
        return false;
    }
    static long long parseDigits(const std::string& raw) {
        std::string s = trim(raw);
        if (s.empty() || s.size() > 18) return 0;
        long long v = 0;
        for (char c : s) { if (c < '0' || c > '9') return 0; v = v * 10 + (c - '0'); }
        return v;
    }
    static std::string pad(long long v, int n) {
        std::string s = std::to_string(v);
        if ((int)s.size() < n) s = std::string(n - s.size(), '0') + s;
        return s;
    }
};

class YaesuRig : public AsciiRig {
public:
    YaesuRig(const SerialSettings& ss, int digits) : AsciiRig(ss), digits_(digits) {}

    bool read(long long& freqHz, std::string& mode) override {
        std::string r;
        freqHz = query("FA;", "FA", r) ? parseDigits(r) : 0;
        mode.clear();
        if (freqHz <= 0) return false;
        std::string md;
        if (query("MD0;", "MD0", md) && !md.empty()) mode = codeToMode(md[0]);
        return true;
    }
    int readTx() override {
        std::string tx;
        if (!query("TX;", "TX", tx) || tx.empty()) return -1;
        return tx[0] == '0' ? 0 : 1;
    }
    void setPtt(bool tx) override { send(tx ? "TX1;" : "TX0;"); }
    void setFreq(long long f) override { send("FA" + pad(f, digits_) + ";"); }
    void setMode(const std::string& m) override {
        char c = modeToCode(m);
        if (c) send(std::string("MD0") + c + ";");
    }
private:
    int digits_;
    static std::string codeToMode(char c) {
        switch (toupper((unsigned char)c)) {
        case '1': return "LSB";
        case '2': return "USB";
        case '3': return "CW";
        case '4': case 'B': return "FM";
        case '5': case 'D': return "AM";
        case '6': return "RTTY";
        case '7': return "CWR";
        case '8': return "DATAL";
        case '9': return "RTTYR";
        case 'A': return "FM";
        case 'C': return "DATAU";
        }
        return "";
    }
    static char modeToCode(const std::string& m) {
        if (m == "LSB") return '1';
        if (m == "USB") return '2';
        if (m == "CW") return '3';
        if (m == "FM") return '4';
        if (m == "AM") return '5';
        if (m == "RTTY") return '6';
        if (m == "CWR") return '7';
        if (m == "DATAL") return '8';
        if (m == "RTTYR") return '9';
        if (m == "DATAU") return 'C';
        return 0;
    }
};

class KenwoodRig : public AsciiRig {
public:
    KenwoodRig(const SerialSettings& ss, bool elecraft, bool noTx) : AsciiRig(ss), elecraft_(elecraft), noTx_(noTx) {}

    bool read(long long& freqHz, std::string& mode) override {
        std::string r;
        freqHz = query("FA;", "FA", r) ? parseDigits(r) : 0;
        mode.clear();
        if (freqHz <= 0) return false;
        if (!mdUnsupported_) {
            std::string md;
            if (query("MD;", "MD", md) && !md.empty()) { mode = codeToMode(md.back()); return true; }
            mdUnsupported_ = true;   // anciens postes : le mode est lu dans la reponse IF
        }
        std::string s;
        if (query("IF;", "IF", s) && s.size() > 27) mode = codeToMode(s[27]);
        return true;
    }
    // Reponse IF : TX/RX au rang 26, mode au rang 27
    int readTx() override {
        if (noTx_) return -1;
        std::string s;
        if (!query("IF;", "IF", s) || s.size() <= 26) return -1;
        return s[26] == '1' ? 1 : s[26] == '0' ? 0 : -1;
    }
    void setPtt(bool tx) override { send(tx ? "TX;" : "RX;"); }
    void setFreq(long long f) override { send("FA" + pad(f, 11) + ";"); }
    void setMode(const std::string& m) override {
        char c = modeToCode(m);
        if (c) send(std::string("MD") + c + ";");
    }
private:
    bool elecraft_, noTx_, mdUnsupported_ = false;
    std::string codeToMode(char c) const {
        switch (c) {
        case '1': return "LSB";
        case '2': return "USB";
        case '3': return "CW";
        case '4': return "FM";
        case '5': return "AM";
        case '6': return elecraft_ ? "DATAU" : "RTTY";
        case '7': return "CWR";
        case '9': return elecraft_ ? "DATAL" : "RTTYR";
        }
        return "";
    }
    char modeToCode(const std::string& m) const {
        if (m == "LSB") return '1';
        if (m == "USB") return '2';
        if (m == "CW") return '3';
        if (m == "FM") return '4';
        if (m == "AM") return '5';
        if (m == "CWR") return '7';
        if (m == "RTTY") return elecraft_ ? '9' : '6';
        if (m == "RTTYR") return elecraft_ ? '6' : '9';
        if (m == "DATAU") return elecraft_ ? '6' : '2';
        if (m == "DATAL") return elecraft_ ? '9' : '1';
        return 0;
    }
};

} // namespace

std::unique_ptr<IRig> makeAsciiRig(const RigModel& model, const SerialSettings& ss) {
    if (model.proto == Protocol::Yaesu) return std::unique_ptr<IRig>(new YaesuRig(ss, model.freqDigits > 0 ? model.freqDigits : 9));
    return std::unique_ptr<IRig>(new KenwoodRig(ss, model.proto == Protocol::Elecraft, model.noTx));
}

} // namespace rigs
