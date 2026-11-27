// rig_omni.cpp - pilotage via OmniRig (serveur COM d'Alex VE3NEA), liaison tardive IDispatch :
// aucune bibliotheque de types requise. Port de SDRLink OmniRigRig.cs.
// L'objet OmniRig est cree une seule fois par connexion : le relacher puis le recreer en boucle peut fermer et
// relancer OmniRig, qui rouvre alors sa fenetre de reglages. Les erreurs de lecture ne provoquent donc pas
// de reconnexion : le poste est simplement vu « hors ligne ».
#include "rigs.h"
#include <windows.h>
#include <oleauto.h>
#include <string>
#include <cmath>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace rigs {
namespace {

const int PM_FREQ = 0x2, PM_FREQA = 0x4, PM_FREQB = 0x8, PM_RX = 0x200000, PM_TX = 0x400000;
const int PM_CW_U = 0x800000, PM_CW_L = 0x1000000, PM_SSB_U = 0x2000000, PM_SSB_L = 0x4000000,
          PM_DIG_U = 0x8000000, PM_DIG_L = 0x10000000, PM_AM = 0x20000000, PM_FM = 0x40000000;
const int ST_ONLINE = 4;

// ---- aides IDispatch ----
HRESULT invoke(IDispatch* d, const wchar_t* name, WORD flags, VARIANT* args, int nArgs, VARIANT* result)
{
    if (!d) return E_POINTER;
    DISPID id;
    LPOLESTR n = const_cast<LPOLESTR>(name);
    HRESULT hr = d->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id);
    if (FAILED(hr)) return hr;
    DISPPARAMS dp = {};
    DISPID putId = DISPID_PROPERTYPUT;
    dp.rgvarg = args;
    dp.cArgs = nArgs;
    if (flags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF)) { dp.cNamedArgs = 1; dp.rgdispidNamedArgs = &putId; }
    EXCEPINFO ei = {};
    UINT argErr = 0;
    hr = d->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, flags, &dp, result, &ei, &argErr);
    if (FAILED(hr)) { SysFreeString(ei.bstrSource); SysFreeString(ei.bstrDescription); SysFreeString(ei.bstrHelpFile); }
    return hr;
}

// Lecture d'une propriete convertie en VT_R8 (couvre Long et Int64 des proprietes OmniRig).
bool getNum(IDispatch* d, const wchar_t* name, double& out)
{
    VARIANT v; VariantInit(&v);
    if (FAILED(invoke(d, name, DISPATCH_PROPERTYGET, nullptr, 0, &v))) return false;
    VARIANT r; VariantInit(&r);
    HRESULT hr = VariantChangeType(&r, &v, 0, VT_R8);
    VariantClear(&v);
    if (FAILED(hr)) return false;
    out = r.dblVal;
    return true;
}

bool getObj(IDispatch* d, const wchar_t* name, IDispatch*& out)
{
    out = nullptr;
    VARIANT v; VariantInit(&v);
    if (FAILED(invoke(d, name, DISPATCH_PROPERTYGET, nullptr, 0, &v))) return false;
    if ((v.vt == VT_DISPATCH || v.vt == VT_UNKNOWN) && v.pdispVal) {
        if (v.vt == VT_DISPATCH) { out = v.pdispVal; v.pdispVal = nullptr; }
        else v.punkVal->QueryInterface(IID_IDispatch, reinterpret_cast<void**>(&out));
    }
    VariantClear(&v);
    return out != nullptr;
}

std::string getStr(IDispatch* d, const wchar_t* name)
{
    VARIANT v; VariantInit(&v);
    std::string s;
    if (SUCCEEDED(invoke(d, name, DISPATCH_PROPERTYGET, nullptr, 0, &v))) {
        VARIANT r; VariantInit(&r);
        if (SUCCEEDED(VariantChangeType(&r, &v, 0, VT_BSTR)) && r.bstrVal) {
            int n = WideCharToMultiByte(CP_UTF8, 0, r.bstrVal, -1, nullptr, 0, nullptr, nullptr);
            if (n > 1) { s.resize(n - 1); WideCharToMultiByte(CP_UTF8, 0, r.bstrVal, -1, &s[0], n, nullptr, nullptr); }
        }
        VariantClear(&r);
    }
    VariantClear(&v);
    return s;
}

bool putInt(IDispatch* d, const wchar_t* name, int value)
{
    VARIANT a; VariantInit(&a);
    a.vt = VT_I4; a.lVal = value;
    return SUCCEEDED(invoke(d, name, DISPATCH_PROPERTYPUT, &a, 1, nullptr));
}

const char* fromOmni(int m)
{
    switch (m) {
        case PM_SSB_L: return "LSB";
        case PM_SSB_U: return "USB";
        case PM_CW_U:  return "CW";
        case PM_CW_L:  return "CWR";
        case PM_DIG_L: return "DATAL";
        case PM_DIG_U: return "DATAU";
        case PM_AM:    return "AM";
        case PM_FM:    return "FM";
    }
    return nullptr;
}

int toOmni(const std::string& m)
{
    if (m == "LSB") return PM_SSB_L;
    if (m == "USB") return PM_SSB_U;
    if (m == "CW") return PM_CW_U;
    if (m == "CWR") return PM_CW_L;
    if (m == "DATAL" || m == "RTTY") return PM_DIG_L;
    if (m == "DATAU" || m == "RTTYR") return PM_DIG_U;
    if (m == "AM") return PM_AM;
    if (m == "FM") return PM_FM;
    return 0;
}

class OmniRig : public IRig {
public:
    explicit OmniRig(int n) : rigNumber_(n == 2 ? 2 : 1) {}
    ~OmniRig() override { close(); }

    bool open(std::string& err) override
    {
        close();
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        comInit_ = (hr == S_OK || hr == S_FALSE);   // RPC_E_CHANGED_MODE : fil deja initialise autrement, on s'en sert quand meme
        CLSID clsid;
        if (FAILED(CLSIDFromProgID(L"OmniRig.OmniRigX", &clsid))) {
            err = "OmniRig n'est pas installe (OmniRig.OmniRigX introuvable).";
            close(); return false;
        }
        hr = CoCreateInstance(clsid, nullptr, CLSCTX_LOCAL_SERVER | CLSCTX_INPROC_SERVER, IID_IDispatch,
                              reinterpret_cast<void**>(&omni_));
        if (FAILED(hr) || !omni_) {
            err = "Impossible de lancer OmniRig (verifiez qu'il est bien installe).";
            close(); return false;
        }
        if (!getObj(omni_, rigNumber_ == 2 ? L"Rig2" : L"Rig1", rig_)) {
            err = "OmniRig : acces au poste Rig" + std::to_string(rigNumber_) + " impossible.";
            close(); return false;
        }
        return true;
    }

    void close() override
    {
        if (rig_) { rig_->Release(); rig_ = nullptr; }
        if (omni_) { omni_->Release(); omni_ = nullptr; }
        if (comInit_) { CoUninitialize(); comInit_ = false; }
    }

    bool read(long long& freqHz, std::string& mode) override
    {
        freqHz = 0; mode.clear();
        if (!rig_) return false;
        double d;
        if (!getNum(rig_, L"Status", d)) return false;
        if (static_cast<int>(d) != ST_ONLINE) { lastStatus_ = getStr(rig_, L"StatusStr"); return false; }
        lastStatus_ = "en ligne";
        if (!getNum(rig_, L"Freq", d)) return false;
        freqHz = static_cast<long long>(std::llround(d));
        if (freqHz <= 0) {
            if (!getNum(rig_, L"FreqA", d)) return false;
            freqHz = static_cast<long long>(std::llround(d));
        }
        if (!getNum(rig_, L"Mode", d)) return false;
        const char* m = fromOmni(static_cast<int>(d));
        if (m) mode = m;
        return freqHz > 0;
    }

    int readTx() override
    {
        double d;
        if (!rig_ || !getNum(rig_, L"Tx", d)) return -1;
        int tx = static_cast<int>(d);
        return tx == PM_TX ? 1 : tx == PM_RX ? 0 : -1;
    }

    void setPtt(bool tx) override
    {
        if (rig_) putInt(rig_, L"Tx", tx ? PM_TX : PM_RX);
    }

    void setFreq(long long freqHz) override
    {
        if (!rig_) return;
        int f = static_cast<int>(freqHz);
        if (writeable(PM_FREQ)) putInt(rig_, L"Freq", f);
        else if (writeable(PM_FREQA)) putInt(rig_, L"FreqA", f);
        else {
            VARIANT a; VariantInit(&a); a.vt = VT_I4; a.lVal = f;
            invoke(rig_, L"SetSimplexMode", DISPATCH_METHOD, &a, 1, nullptr);
        }
    }

    void setMode(const std::string& mode) override
    {
        int m = toOmni(mode);
        if (m == 0 || !rig_) return;
        putInt(rig_, L"Mode", m);
    }

private:
    bool writeable(int param)
    {
        VARIANT a; VariantInit(&a); a.vt = VT_I4; a.lVal = param;
        VARIANT v; VariantInit(&v);
        if (FAILED(invoke(rig_, L"IsParamWriteable", DISPATCH_METHOD, &a, 1, &v))) return false;
        VARIANT r; VariantInit(&r);
        bool ok = SUCCEEDED(VariantChangeType(&r, &v, 0, VT_BOOL)) && r.boolVal != VARIANT_FALSE;
        VariantClear(&v);
        return ok;
    }

    int rigNumber_;
    IDispatch* omni_ = nullptr;
    IDispatch* rig_ = nullptr;
    bool comInit_ = false;
    std::string lastStatus_;
};

} // namespace

std::unique_ptr<IRig> makeOmniRig(int rigNumber) { return std::unique_ptr<IRig>(new OmniRig(rigNumber)); }

} // namespace rigs
