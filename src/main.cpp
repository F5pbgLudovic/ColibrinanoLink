// ColibrinanoLink - recepteur SDR pour la ColibriNANO (Sunsdr) : pilote direct a faible latence, tous les reglages a l'ecran
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <propidl.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#include <shlobj.h>
#include <shellapi.h>
#include <wintrust.h>
#include <softpub.h>
#pragma comment(lib, "wintrust.lib")
#include <stdio.h>
#include <string>
#include <vector>
#include <functional>
#include <mutex>
#include <map>
#include <condition_variable>
#include <memory>
#include <atomic>
#include "colibri.h"
#include "rx888.h"
#include "rtl.h"
#include "sdrplay.h"
#include "kiwi.h"
#include "dsp.h"
#include "audio.h"
#include "rec.h"
#include "mp3.h"
#include <thread>
#include <chrono>
#include "forms.h"
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "shell32.lib")

#define APP_NAME  L"ColibrinanoLink"
#ifndef APP_VER
#define APP_VER   L"1.69"
#define APP_VER_A "1.69"
#endif
#define APP_TITLE L"ColibrinanoLink " APP_VER L" @F5PBG 2026"

// ================= etat global =================
static ColibriDevice g_dev;
static RtlDevice g_rtl;                          // source RTL-SDR (ESSAI) : voir rtl.h
static Rx888Device g_rx8;                        // source RX888 mk2 / mk3 (ESSAI) : voir rx888.h
static SdrplayDevice g_sp;                       // source SDRplay (ESSAI) : voir sdrplay.h ; l'API et son service viennent de l'installateur officiel SDRplay
static bool g_spAgc = true, g_spSwap = false; static int g_spLna = 0, g_spGr = 40;   // g_spSwap : echange USB/LSB (reglable)
// 1.48 : compensation des rafales SDRplay (reprise de la version perso) : le SDRplay livre ses paquets IQ par rafales de 30 a 45 ms ;
// la file audio est dimensionnee sur la plus longue rafale recente (g_spMargin % de cette rafale), et la marge monte seule si des trous audio reviennent.
static std::atomic<float> g_iqGapCur{0.f};       // plus grand silence entre deux paquets IQ (ms)
static std::atomic<uint64_t> g_iqCnt{0};         // echantillons IQ recus de la cle (debit reel mesure, titre et diagnostic)
static float g_spGapShown = 0; static double g_spMargin = 20, g_iqMeas = 0;   // rafale max affichee (ms) ; marge SDRplay en % (automatique, gardee dans reglages.ini) ; debit IQ mesure (Hz)
static int g_source = 0;                         // 0 = ColibriNANO (defaut), 1 = SDRplay, 2 = RX888, 3 = RTL-SDR
static int g_srcPrev = 0;                        // 1.44 : source a reprendre quand on decoche « Activation Client »
static bool g_spActive = false, g_ifModeSaved = false, g_syncSaved = true;
static bool g_bbOn = false, g_imdTxBase = false, g_imdSwitch = false, g_txEndReq = false;   // 1.41 : cle en bande de base pendant le Test Emission, fenetre IMD3 a reconstruire, fin de test demandee
static int g_imdTxPair = 0, g_imdTxSb = 0, g_imdTxMode = 0, g_imdTxAnal = 0, g_imdTxTrig = 0, g_imdTxDevSel = 0; static double g_imdTxF1 = 700, g_imdTxF2 = 1900, g_imdTxLvl = -9, g_imdTxMax = 60; static std::wstring g_imdTxDev;   // pendant une session RX888 : mode FI coupe en memoire, restaure ensuite
// 1.42 : ecran deporte (remote.inc) ; source 4 = ColibrinanoLink distant (client reseau, aucun materiel local)
static void remFakeStart(int rate); static void remFakeStop(); static void remSaveHook(bool begin); static void remLine(int W_); static bool remButton(int id); static bool remPtt(); static bool remClientStart(); static void remClientStop(); static void remTick(); static void remInit(); static void remShutdown(); static void remLoad(); static void remSave(); static void openRemoteServer(); static std::wstring remTitle(); static bool remSrvOn(); static void remSrvToggle();
static bool g_srvOn = false; static double g_srvPort = 7830; static std::string g_srvPass; static std::wstring g_srvMicDev;
static std::string g_cliHost = "192.168.1.10"; static double g_cliPort = 7830; static std::string g_cliPass; static std::wstring g_cliMicDev;
static int g_cliAudio = 0, g_cliFps = 0; static std::atomic<bool> g_cliOptDirty{false};   // 1.42 etape 4 : son 0 normal / 1 econome / 2 tres econome ; images/s 0 = toutes, 15, 8
static KiwiDevice g_kiwi; static std::string g_kiwiAddr, g_kiwiPass; static int g_kiwiModel = 0; static void kiwiLoad(); static void kiwiSave(); static std::wstring kiwiTitle(); static void kiwiTick(); static std::wstring kiwiTr(const std::string& m);   // 1.45 : source 5 = KiwiSDR par le reseau (kiwi.h, kiwiui.inc)
static void kiwiApply() { g_kiwi.host.clear(); g_kiwi.port = 8073; KiwiDevice::parseAddr(g_kiwiAddr, g_kiwi.host, g_kiwi.port); g_kiwi.pass = g_kiwiPass; g_kiwi.model = g_kiwiModel; { char lp[MAX_PATH] = {}; if (GetEnvironmentVariableA("COLIBRI_KIWILOG", lp, MAX_PATH)) g_kiwi.logPath = lp; } }
static bool devOpen(std::string& e) { if (g_source == 4) return true; if (g_source == 5) { kiwiApply(); return g_kiwi.open(e); } return g_source == 3 ? g_rtl.open(e) : g_source == 2 ? g_rx8.open(e) : g_source == 1 ? g_sp.open(e) : g_dev.open(e); }
static void devClose() { if (g_source == 4) return; if (g_source == 5) { g_kiwi.close(); return; } if (g_source == 3) g_rtl.close(); else if (g_source == 2) g_rx8.close(); else if (g_source == 1) g_sp.close(); else g_dev.close(); }
static void devStop() { if (g_source == 4) return; if (g_source == 5) { g_kiwi.stop(); return; } if (g_source == 3) g_rtl.stop(); else if (g_source == 2) g_rx8.stop(); else if (g_source == 1) g_sp.stop(); else g_dev.stop(); }
static bool devStart(int code, double hz, const std::function<void(const float*, int)>& cb, std::string& e) { if (g_source == 5) return g_kiwi.start(code, hz, cb, e); return g_source == 3 ? g_rtl.start(code, hz, cb, e) : g_source == 2 ? g_rx8.start(code, hz, cb, e) : g_source == 1 ? g_sp.start(code, hz, cb, e) : g_dev.start(code, hz, cb, e); }
static bool devSetFreq(double hz) { if (g_source == 4) return true; if (g_source == 5) return g_kiwi.setFrequency(hz); return g_source == 3 ? g_rtl.setFrequency(hz) : g_source == 2 ? g_rx8.setFrequency(hz) : g_source == 1 ? g_sp.setFrequency(hz) : g_dev.setFrequency(hz); }
static void devSetAtt(double db) { if (g_source == 4) return; if (g_source == 5) { g_kiwi.setAttenuation(db); return; } if (g_source == 3) g_rtl.setAttenuation(db); else if (g_source == 2) g_rx8.setAttenuation(db); else if (g_source == 0) g_dev.setAttenuation(db); }
static uint64_t devOverruns() { if (g_source == 4) return 0; if (g_source == 5) return g_kiwi.overruns(); return g_source == 3 ? g_rtl.overruns() : g_source == 2 ? g_rx8.overruns() : g_source == 1 ? (uint64_t)g_sp.resets() : g_dev.overruns(); }
static bool devRunning() { if (g_source == 4) return true; if (g_source == 5) return g_kiwi.running() && !g_kiwi.removed; return g_source == 3 ? (g_rtl.running() && !g_rtl.removed) : g_source == 2 ? (g_rx8.running() && !g_rx8.removed) : g_source == 1 ? (g_sp.running() && !g_sp.removed) : g_dev.running(); }
static void spRestore();
static void logEv(const std::wstring& m);
static Receiver g_rx;
static AudioOut g_aud;
static IqRing g_iq; static HANDLE g_dspThr = nullptr, g_dspEv = nullptr; static std::atomic<bool> g_dspRun{false};
static Recorder g_recAf, g_recIq;
static HWND g_hwnd;
static bool g_running = false;
static const double MAXF0 = 61440000.0;
static int g_rfEdge = 0, g_rfDownX = 0;   // clic RF pres d'un bord de la bande passante (g_drag 13)
static int g_afDownX = 0;   // clic dans le spectre BF en CW (g_drag 12)
static bool g_overs = false;   // option « Oversampling ColibriNANO » (essai, decochee par defaut) : accord direct jusqu'a 500 MHz (zones de Nyquist superieures), mode FI coupe en memoire pendant la session
static double maxFreq() { return g_source == 4 ? 50e9 : g_source == 5 ? g_kiwi.maxHz() : g_source == 3 ? 1766000000.0 : (g_source == 2 && g_rx8.vhfCapable()) ? 1750000000.0 : (g_source == 0 && g_overs && g_spActive) ? 500000000.0 : MAXF0; }   // RTL-SDR : jusqu'a 1766 MHz ; les autres sources gardent leur limite
#define MAXF maxFreq()

// --- reglages persistants (tous modifiables a l'ecran) ---
static int g_rateCode = 4;
static int g_rateBand = 0; static double g_rateBandLo = 0, g_rateBandHi = 0;   // 1.63 : cadence relevee pour voir toute une bande large (0 = cadence de l utilisateur) ; retour a cette cadence en quittant la bande
static double g_lo = 14090700, g_rxHz = 14090700;
static int g_step = 1000; static double g_zoom = 1; static double g_viewC = 14090700;
static float g_refDb = -45, g_rangeDb = 65; static double g_avgPct = 79.1667, g_wfRate = 25.0714; static double g_s9Db = -60, g_sOff = 0;   // g_sOff : offset du S-metre (dB) obtenu par l etalonnage (Options > Calibration)
static bool g_loLock = false, g_peakHold = false; static float g_wfLo = -130, g_wfHi = -43.3333f, g_afLo = -98.3333f, g_afHi = -30;
static bool g_agcTxFreeze = true;   // 1.53 : AGC figee pendant l emission et 1 s apres (reglage simple, fenetre AGC)
static bool g_noiseAuto = false, g_maxAuto = false; static int g_sldSpecLo = -1;   // 1.51 : reglage auto du bruit (clic droit sur le curseur gauche de Spectrum)
// ---- mode large bande RX888 : le spectre / la cascade sont calcules sur les echantillons bruts du convertisseur (0 a adcClk/2), le son passe toujours par le DDC
static bool g_demoRx8 = false;   // lancement avec /demo : les options propres a la RX888 sont affichees meme sans la carte (tutoriels, captures d'ecran)
static int g_rx8Load = 2; static double g_rx8Target = 70;   // charge RX888 : 0 pleine, 1 economique (horloge 61,44 MHz), 2 adaptative (selon la charge visee, en % du temps reel du coeur de reception)
static double g_rx8Pref = 61440000.0;     // horloge du convertisseur choisie dans Source ; Rx888Device::adcClk = horloge en service (peut etre abaissee a 61,44 MHz pour alleger le processeur)
static bool g_rx8Eco = false; static double g_rx8LoadNow = 0; static int g_rx8Over = 0, g_rx8Under = 0, g_wideSkip = 0; static DWORD g_rx8EcoT = 0, g_rx8Lock = 0;
static bool rx8EcoOk(double hz) { return hz < 28e6 || hz >= 64e6; }   // l'horloge 61,44 MHz couvre 0 - 30,72 MHz en direct ; entre 28 et 64 MHz on garde l'horloge choisie
static double rx8Want() { if (g_rx8Pref < 100e6) return g_rx8Pref; bool eco = g_rx8Load == 1 || (g_rx8Load == 2 && g_rx8Eco); return (eco && rx8EcoOk(g_rxHz)) ? 61440000.0 : g_rx8Pref; }
static bool g_rx8Wide = true;             // option Options > Mode large bande RX888 (visible seulement si une RX888 est branchee)
static bool g_specWideSrc = false;        // source du spectre de l'image en cours : vrai = echantillons bruts, faux = IQ du DDC (detail quand on zoome dans la bande du DDC)
static bool wideOn() { return g_rx8Wide && g_source == 2 && g_running && g_rx8.wideEnabled() && g_lo < Rx888Device::adcClk / 2.0; }   // spectre brut seulement en HF direct ; en VHF/UHF (tuner) le CAN voit la FI : spectre du DDC centre sur la frequence
static double viewFs() { return wideOn() ? Rx888Device::adcClk / 2.0 : (double)ColibriDevice::rateHz(g_rateCode); }   // largeur affichee a zoom 1
static double viewHome() { return wideOn() ? Rx888Device::adcClk / 4.0 : g_lo; }                                     // centre de la vue a zoom 1
static double srcFs() { return g_specWideSrc ? Rx888Device::adcClk / 2.0 : (double)ColibriDevice::rateHz(g_rateCode); }   // etendue des cases de g_sm
static double srcLo() { return g_specWideSrc ? Rx888Device::adcClk / 4.0 : g_lo; }
static int g_fftN = 32768, g_afN = 16384; static double g_afAvgPct = 36.1905, g_afRate = 16, g_afZoom = 1; static float g_afWfLo = -110, g_afWfHi = -20;
static void applyFft(); static void applyAfFft();
static double g_cwPitch = 800;   // tonalite CW (Hz) : en CW le recepteur ecoute (frequence affichee - tonalite), la porteuse tombe a la tonalite dans le spectre BF ; clic droit sur le bouton CW
static float g_lohi[M_COUNT][2] = { {300, 2700}, {300, 2700}, {600, 1000}, {300, 2700}, {0, 4500}, {0, 4500}, {0, 7500} };
static int g_agcSel = 2;
static float g_agcT[M_COUNT][3][3];                  // AGC par mode et par vitesse (rapide, moyen, lent) : attaque, decroissance, maintien (ms)
static float g_fpre[M_COUNT][4][2];
static float g_userBw[M_COUNT][2];                   // derniere largeur personnalisee (USER) de chaque mode : bord bas, bord haut (0 = aucune)                  // 4 filtres rapides par mode (bord bas, bord haut)
static const wchar_t* const BAND_GAIN_NAMES[12] = { L"160 m", L"80 m", L"60 m", L"40 m", L"30 m", L"20 m", L"17 m", L"15 m", L"12 m", L"10 m", L"6 m", L"Autres fréquences" };
static const double BAND_GAIN_LIM[11][2] = { { 1.5e6, 2.5e6 }, { 2.5e6, 4.5e6 }, { 4.5e6, 6.5e6 }, { 6.5e6, 8.5e6 }, { 8.5e6, 11e6 }, { 13e6, 15e6 }, { 15e6, 19.5e6 }, { 19.5e6, 22.5e6 }, { 22.5e6, 25.5e6 }, { 25.5e6, 30e6 }, { 40e6, 60e6 } };
static double g_bandGain[12];                        // gain de reception par bande (dB)
static std::wstring g_langCode = L"fr";                // langue de l'interface (voir diag.inc / langue)
struct LangDef { const wchar_t* code; const wchar_t* name; };
static const LangDef LANGS[24] = { { L"fr", L"Français" }, { L"fr0", L"Français (termes HDSDR)" }, { L"en", L"English" }, { L"bg", L"Български" }, { L"cs", L"Čeština" }, { L"da", L"Dansk" }, { L"de", L"Deutsch" }, { L"el", L"Ελληνικά" }, { L"es", L"Español" },
    { L"et", L"Eesti" }, { L"fi", L"Suomi" }, { L"hr", L"Hrvatski" }, { L"hu", L"Magyar" }, { L"it", L"Italiano" }, { L"lt", L"Lietuvių" }, { L"lv", L"Latviešu" }, { L"nb", L"Norsk bokmål" },
    { L"nl", L"Nederlands" }, { L"pl", L"Polski" }, { L"pt", L"Português" }, { L"ro", L"Română" }, { L"sk", L"Slovenčina" }, { L"sl", L"Slovenščina" }, { L"sv", L"Svenska" } };
static std::wstring detectLang() {      // langue de Windows si elle fait partie de la liste, sinon l'anglais
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_FRENCH: return L"fr"; case LANG_BULGARIAN: return L"bg"; case LANG_CZECH: return L"cs"; case LANG_DANISH: return L"da"; case LANG_GERMAN: return L"de"; case LANG_GREEK: return L"el";
    case LANG_SPANISH: return L"es"; case LANG_ESTONIAN: return L"et"; case LANG_FINNISH: return L"fi"; case LANG_CROATIAN: return L"hr"; case LANG_HUNGARIAN: return L"hu"; case LANG_ITALIAN: return L"it";
    case LANG_LITHUANIAN: return L"lt"; case LANG_LATVIAN: return L"lv"; case LANG_NORWEGIAN: return L"nb"; case LANG_DUTCH: return L"nl"; case LANG_POLISH: return L"pl"; case LANG_PORTUGUESE: return L"pt";
    case LANG_ROMANIAN: return L"ro"; case LANG_SLOVAK: return L"sk"; case LANG_SLOVENIAN: return L"sl"; case LANG_SWEDISH: return L"sv"; default: return L"en"; }
}
static void setLanguage(const std::wstring& code) {      // charge lang\<code>.txt a cote de l'exe ; francais si le fichier manque
    wchar_t p[MAX_PATH] = {}; GetModuleFileNameW(nullptr, p, MAX_PATH); std::wstring d = p; size_t k = d.find_last_of(L"\\/"); d = (k == std::wstring::npos ? L"." : d.substr(0, k)) + L"\\lang";
    g_langCode = code; if (!langLoad(d, code)) { wchar_t a[MAX_PATH] = {}; if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, a))) langLoad(std::wstring(a) + L"\\ColibrinanoLink\\lang", code); }
}
static int g_nrType = 0, g_nrLevel = 5, g_dnfType = 0, g_dnfLevel = 5;   // DNR / DNF : type (0 = reglages d'origine) et niveau 1 a 10 (portes de SDRLink)
enum { NR_TYPES = 5, DNF_TYPES = 4 };   // nombre de types, du plus faible au plus fort delai
static const wchar_t* const NR_TYPE_NAMES[NR_TYPES] = { L"Actuel : adaptatif (ALE) — délai ≈ 0 ms", L"IA (RNNoise) — délai ≈ 20 ms", L"Classique (Wiener) — délai ≈ 21 ms", L"Amélioré (MMSE-LSA) — délai ≈ 21 ms", L"IA 2 (RNNoise, modèle récent) — délai ≈ 30 ms" };
static const wchar_t* const DNF_TYPE_NAMES[DNF_TYPES] = { L"Actuel : automatique (FFT + coupe-bande) — délai ≈ 0 ms", L"D'origine SDRLink (coupe-bande suiveurs) — délai ≈ 0 ms", L"Adaptatif (NLMS) — délai ≈ 0 ms", L"Spectral (FFT) — délai ≈ 43 ms" };
static void applyFx() { g_rx.nrType = g_nrType; g_rx.nrLevel = g_nrLevel; g_rx.dnfType = g_dnfType; g_rx.dnfLevel = g_dnfLevel; }
static const DWORD g_appT0 = GetTickCount();           // heure de lancement (alerte HamRadioLink)
static bool g_gainAutoOn = false; static double g_gainTarget = -100;   // reglage automatique du gain par bande en cours ; niveau de bruit vise (dBFS par bin)
static int g_palSel = 0, g_specStyle = 0;            // palette de la cascade, style du spectre
static const wchar_t* const PAL_NAMES[8] = { L"Classique (bleu, vert, jaune, rouge)", L"Arc-en-ciel", L"Chaud (noir, rouge, jaune, blanc)", L"Gris (noir et blanc)", L"Phosphore vert", L"Glace (bleu et cyan)", L"Plasma (violet, orange, jaune)", L"Ambre" };
static const wchar_t* const SPEC_NAMES[6] = { L"Classique (vert, jaune, rouge)", L"Phosphore vert", L"Bleu glace", L"Ambre", L"Blanc", L"Violet" };
struct SpecSt { int line[3], top[3], bot[3]; };
static const SpecSt SPEC_ST[6] = { { { 205, 212, 205 }, { 235, 40, 20 }, { 0, 40, 140 } }, { { 150, 255, 150 }, { 0, 230, 60 }, { 0, 60, 30 } }, { { 170, 220, 255 }, { 40, 170, 255 }, { 0, 30, 110 } },
    { { 255, 220, 140 }, { 255, 170, 0 }, { 80, 30, 0 } }, { { 255, 255, 255 }, { 200, 200, 200 }, { 40, 40, 50 } }, { { 235, 190, 255 }, { 190, 80, 255 }, { 50, 10, 100 } } };
static void buildPal();
static const float LOHI_DEF[M_COUNT][2] = { {300, 2700}, {300, 2700}, {600, 1000}, {300, 2700}, {0, 4500}, {0, 4500}, {0, 7500} };   // filtres par defaut de chaque mode
static void agcDefaults(int m, float o[3][3]) {   // AGC par defaut (rapide, moyen, lent) : attaque, decroissance, maintien (ms) ; CW et numerique : plus vif
    static const float D[3][3] = { { 2, 80, 0 }, { 2, 400, 100 }, { 2, 2000, 500 } }, DC[3][3] = { { 1, 40, 0 }, { 2, 250, 60 }, { 2, 1200, 300 } };
    const float(*P)[3] = (m == M_CW || m == M_DIG) ? DC : D; for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) o[l][k] = P[l][k];
}
static void presetDefaults(int m, float o[4][2]) {   // 4 filtres rapides par defaut
    static const float SSB[4][2] = { { 10, 3000 }, { 100, 2900 }, { 200, 2600 }, { 300, 2400 } }, CWP[4][2] = { { 550, 1050 }, { 675, 925 }, { 750, 850 }, { 775, 825 } },
        DIGP[4][2] = { { 40, 3300 }, { 40, 3000 }, { 40, 2700 }, { 40, 2500 } }, AMP[4][2] = { { 0, 8000 }, { 0, 6000 }, { 0, 5000 }, { 0, 4000 } }, FMP[4][2] = { { 0, 8000 }, { 0, 7500 }, { 0, 6000 }, { 0, 5000 } };
    const float(*P)[2] = (m == M_CW) ? CWP : (m == M_DIG) ? DIGP : (m == M_AM || m == M_SAM) ? AMP : (m == M_FM) ? FMP : SSB; for (int i = 0; i < 4; i++) { o[i][0] = P[i][0]; o[i][1] = P[i][1]; }
}
static void initTables() {
    for (int m = 0; m < M_COUNT; m++) { agcDefaults(m, g_agcT[m]); presetDefaults(m, g_fpre[m]); }
}
static int g_agcModeSpd[M_COUNT] = { 3, 3, 1, 1, 3, 3, 3 };   // 1.53 : vitesse de l AGC choisie par mode (1 rapide, 2 moyen, 3 lent) ; LSB=USB, AM=SAM
static int agcPartner(int m) { return m == M_LSB ? M_USB : m == M_USB ? M_LSB : m == M_AM ? M_SAM : m == M_SAM ? M_AM : m; }
static void agcSetSel(int s) { g_agcSel = s & 3; g_rx.agcMode = g_agcSel; if (g_agcSel >= 1) { int m = g_rx.mode.load(); if (m >= 0 && m < M_COUNT) { g_agcModeSpd[m] = g_agcSel; g_agcModeSpd[agcPartner(m)] = g_agcSel; } } }   // touche AGC : la vitesse choisie est retenue pour le mode en cours
static void pushAgcTab() { memcpy(g_rx.agcTab, g_agcT, sizeof g_agcT); g_rx.agcVer++; }
static int bandGainIdx(double f) { for (int i = 0; i < 11; i++) if (f >= BAND_GAIN_LIM[i][0] && f <= BAND_GAIN_LIM[i][1]) return i; return 11; }
// echelle du S-metre en dBm : S0 = -100 ... S9 = -73 (pas irreguliers), puis S9 + n dB = -73 + n dBm
static const double S_DBM[10] = { -100, -97, -94, -91, -87, -84, -81, -78, -75, -73 };
static double dbmOfS(double s, double over) { if (s >= 9) return -73 + over; if (s <= 0) return S_DBM[0]; int i = (int)s; return S_DBM[i] + (s - i) * (S_DBM[i + 1] - S_DBM[i]); }
static double sOfDbm(double d) { if (d >= -73) return 9.0 + (d + 73.0) / 6.0; if (d <= S_DBM[0]) return 0; for (int i = 0; i < 9; i++) if (d <= S_DBM[i + 1]) return i + (d - S_DBM[i]) / (S_DBM[i + 1] - S_DBM[i]); return 9; }
static double dbmOfRaw(double raw) { return raw - g_s9Db - 73.0; }   // niveau interne (dBFS) -> dBm : le niveau "S9" etalonne correspond a -73 dBm
static void updateBandGain() { float g = g_gainAutoOn ? 0.f : (float)g_bandGain[bandGainIdx(g_rxHz)]; if (g != g_rx.rxGainDb.load()) g_rx.rxGainDb = g; }
static bool g_ifMode = true; static double g_ifHz = 69450000, g_ifGlobal = 0, g_clock = 122880000;
enum { OFF_AM, OFF_FM, OFF_LSB, OFF_USB, OFF_CWU, OFF_CWL, OFF_DIGU, OFF_DIGL, OFF_COUNT };
static double g_off[OFF_COUNT] = { 45, 45, 1520, -1415, 40, 50, 50, 50 };           // valeurs de HDSDR
static bool g_offInvert = false; static bool g_mirror = true, g_mirrorHigh = false; static double g_mirrorKHz = 0;
// ===== CALIBRATION de la cle : ces valeurs ne se modifient QUE dans la fenetre « Calibration » (Options) =====
// Valeurs d'origine de cette ColibriNANO, integrees a l'exe (bouton « Reinit ») ; les valeurs courantes sont dans calibration.ini, protege par une somme de controle.
static const struct FactoryCfg { bool ifMode; double ifHz, ifGlobal, off[OFF_COUNT]; bool offInvert, mirror, mirrorHigh; double mirrorKHz, clock, s9; }
    FACTORY = { true, 69450000.0, -6.8, { 60, 60, 1520, -1400, 60, 60, -1440, 1560 }, false, true, false, 0.0, 122880000.0, -60.0 };
static std::wstring g_calFile;
static void calFactory() { g_ifMode = FACTORY.ifMode; g_ifHz = FACTORY.ifHz; g_ifGlobal = FACTORY.ifGlobal; for (int k = 0; k < OFF_COUNT; k++) g_off[k] = FACTORY.off[k]; g_offInvert = FACTORY.offInvert; g_mirror = FACTORY.mirror; g_mirrorHigh = FACTORY.mirrorHigh; g_mirrorKHz = FACTORY.mirrorKHz; g_clock = FACTORY.clock; g_s9Db = FACTORY.s9; g_sOff = 0; }
static std::string calBody() {
    char b[1200]; int n = snprintf(b, sizeof b, "ifMode=%d\nifHz=%.4f\nifGlobal=%.4f\nclock=%.4f\noffInvert=%d\nmirror=%d\nmirrorHigh=%d\nmirrorKHz=%.4f\ns9Db=%.4f\nsOff=%.4f\n", (g_bbOn ? true : (g_spActive ? g_ifModeSaved : g_ifMode)) ? 1 : 0, g_ifHz, g_ifGlobal, g_clock, g_offInvert ? 1 : 0, g_mirror ? 1 : 0, g_mirrorHigh ? 1 : 0, g_mirrorKHz, g_s9Db, g_sOff);
    for (int k = 0; k < OFF_COUNT; k++) n += snprintf(b + n, sizeof b - n, "off%d=%.4f\n", k, g_off[k]);
    return std::string(b, n);
}
static unsigned calHash(const std::string& t) { unsigned h = 2166136261u; for (unsigned char c : t) { h ^= c; h *= 16777619u; } h ^= 0x5A17C0DEu; return h; }
static void saveCalibration() { if (g_calFile.empty()) return; std::string body = calBody(); char c[40]; snprintf(c, sizeof c, "chk=%08x\n", calHash(body)); FILE* f = _wfopen(g_calFile.c_str(), L"wb"); if (f) { fwrite(body.data(), 1, body.size(), f); fwrite(c, 1, strlen(c), f); fclose(f); } }
static void loadCalibration() {   // fichier absent, modifie a la main ou abime : valeurs d'origine
    FILE* f = g_calFile.empty() ? nullptr : _wfopen(g_calFile.c_str(), L"rb"); std::string all; if (f) { char buf[2048]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) all.append(buf, n); fclose(f); }
    size_t ck = all.rfind("chk="); bool ok = false; double v[32]; std::string keys[32]; int nk = 0;
    if (ck != std::string::npos && ck > 0) { std::string body = all.substr(0, ck); unsigned want = (unsigned)strtoul(all.c_str() + ck + 4, nullptr, 16); ok = (calHash(body) == want);
        if (ok) { size_t q = 0; while (q < body.size() && nk < 32) { size_t e = body.find('\n', q); if (e == std::string::npos) break; std::string ln = body.substr(q, e - q); q = e + 1; size_t eq = ln.find('='); if (eq == std::string::npos) continue; keys[nk] = ln.substr(0, eq); v[nk] = atof(ln.c_str() + eq + 1); nk++; } } }
    calFactory();
    if (ok) { auto get = [&](const char* k, double d) { for (int i = 0; i < nk; i++) if (keys[i] == k) return v[i]; return d; };
        g_ifMode = get("ifMode", 1) != 0; g_ifHz = get("ifHz", g_ifHz); g_ifGlobal = get("ifGlobal", g_ifGlobal); g_clock = get("clock", g_clock); g_offInvert = get("offInvert", 0) != 0; g_mirror = get("mirror", 1) != 0; g_mirrorHigh = get("mirrorHigh", 0) != 0; g_mirrorKHz = get("mirrorKHz", 0); g_s9Db = get("s9Db", g_s9Db); g_sOff = get("sOff", 0);
        for (int k = 0; k < OFF_COUNT; k++) g_off[k] = get((std::string("off") + std::to_string(k)).c_str(), g_off[k]); }
    else saveCalibration();
}
static bool g_hrlOn = true, g_hrlCtl = true; static std::string g_hrlHost = "127.0.0.1"; static double g_hrlPort = 7809;
static bool g_audioExcl = false; static std::wstring g_audioDev;
static std::vector<MemItem> g_mems;
static std::vector<KeypadMem> g_memHist; static int g_autoMin = 0; static double g_memLastF = 0; static ULONGLONG g_memSince = 0; static bool g_memAutoDone = false;
static double g_attDb = 0.0; static bool g_attAuto = false; static std::atomic<float> g_adcPk{0.f};   // ATT / preampli de la cle ; crete recente du signal IQ (0..1)
static int spLnaMax() { return SdrplayDevice::lnaMax(g_sp.model(), g_lo); }   // v1.49 : avec le SDRplay, le curseur Gain de la fenetre regle le gain RF (etat du LNA, 0 = gain maximal)
static void spSetLna(int n) { n = std::max(0, std::min(spLnaMax(), n)); if (n == g_spLna) return; int old = g_spLna; g_spLna = n;
    if (g_running && g_sp.running() && !g_sp.setGain(g_spAgc, g_spLna, g_spGr)) { g_spLna = old; g_sp.setGain(g_spAgc, g_spLna, g_spGr); } g_adcPk = 0.f; }
static void spAutoTick() {   // Auto : a chaque surcharge (evenement de l'API, ou crete du flux pres de la pleine echelle) le gain RF baisse d'un cran ; rien n'est affiche, il ne remonte pas seul
    static int seen = 0; static DWORD tLast = 0; int ov = g_sp.overloads.load(); bool hit = ov != seen; seen = ov;
    if (!g_attAuto || !g_running || !g_sp.running()) return;
    if (!hit && g_adcPk.load() < 0.89f) return; DWORD now = GetTickCount(); if (now - tLast < 300) return; tLast = now; spSetLna(g_spLna + 1); }
static bool g_tuneLock = false;   // Maj+T : verrouille TOUTES les commandes d'accord
static bool g_sync = true;   // Sync : reception = emetteur (frequence, mode) ; coupe = libre, rien n'est envoye au poste
static bool g_syncNoTx = false, g_syncNoMode = false;   // clic droit sur Sync : ignorer l'emission (relais, split, satellite) ; ne pas suivre le mode du poste
static bool g_inSet = false;   // reglages ouverts en WFM : les largeurs de FM etroite sont deja echangees en memoire
static bool g_wfm = false;      // FM large (radiodiffusion) : second clic sur FM ; les largeurs de FM sont echangees avec celles du WFM (en memoire seulement)
static float g_wfmBakL[2] = { 0, 90000 }, g_wfmBakP[4][2] = { { 0, 115000 }, { 0, 90000 }, { 0, 75000 }, { 0, 60000 } };
static void wfmSwap() { for (int k = 0; k < 2; k++) std::swap(g_lohi[M_FM][k], g_wfmBakL[k]); for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) std::swap(g_fpre[M_FM][i][k], g_wfmBakP[i][k]); }
static void wfmSet(bool on) { if (on == g_wfm) return; wfmSwap(); g_wfm = on; g_rx.wfm = on; if (g_rx.mode.load() == M_FM) { g_rx.bwLo = g_lohi[M_FM][0]; g_rx.bwHi = g_lohi[M_FM][1]; } }
static float bwMax() { return g_wfm && g_rx.mode.load() == M_FM ? 120000.f : 15000.f; }
static double g_sHold = 0.3, g_sDecay = 1.0;   // S-metre : temps de retenue du maximum (s) et constante de retombee (s)
static int g_winType = 8;   // fenetre FFT du spectre (0..10)
static bool g_specFixed = false;   // spectre fixe : la frequence se deplace dans le spectre sans commander le poste (sinon : frequence fixe au centre, le poste suit)
static std::atomic<int> g_fps{21};   // 1.64 : cadence d affichage (images/s), Reglages > Affichage
static const int FPS_V[] = { 5, 8, 10, 12, 15, 18, 21 };
static bool g_utc = true;   // heure affichee : UTC (coche) ou locale
static bool g_autoUpd = false; static bool g_updPending = false;
// ---- pilotage direct du poste (autres interfaces que HamRadioLink) : voir rigconn.inc ----
static int g_rigIf = 0;   // 0 = HamRadioLink (reglages habituels), 1 = Port COM (CAT direct), 2 = OmniRig, 3 = TCI, 4 = Ham Radio Deluxe, 5 = Hamlib (rigctld)
static std::string g_rigBrand = "Yaesu", g_rigModel = "FT-2000", g_rigCiv = "70", g_tciHost = "127.0.0.1", g_hrdHost = "127.0.0.1", g_hamHost = "127.0.0.1", g_rigctldPath;
static std::wstring g_rigPort = L"COM1";
static double g_rigBaud = 4800, g_rigStop = 2, g_tciPort = 40001, g_hrdPort = 7809, g_hamPort = 4532, g_omniNum = 1;
static bool g_rigRts = true, g_rigDtr = false, g_rigAuto = false, g_hamLaunch = false; static int g_hrdTx = 0;
static std::atomic<bool> g_rigWant{false}, g_hrlBusy{false};   // mise a jour : coche automatique ; mise a jour lancee
struct UCol { const wchar_t* name; COLORREF def, cur; UCol(const wchar_t* n, COLORREF d) : name(n), def(d), cur(d) {} };
static UCol g_ucol[] = {   // couleurs de l interface modifiables (Options > Reglages > Couleurs) : chaque couleur d origine est remplacee partout ou elle est utilisee
    { L"Fond (noir, ombres des textes)", RGB(0, 0, 0) }, { L"Texte et graduations (blanc)", RGB(255, 255, 255) }, { L"Fond des spectres", RGB(0, 0, 14) }, { L"Grille des spectres", RGB(60, 28, 40) },
    { L"Jaune (bande passante, repères)", RGB(255, 235, 0) }, { L"Jaune de survol (VFO A)", RGB(255, 235, 60) }, { L"Curseur de syntonisation (rouge)", RGB(255, 60, 60) }, { L"Rouge vif (graduations, REC)", RGB(255, 30, 30) },
    { L"Orange (valeurs, dBm)", RGB(255, 175, 0) }, { L"Orange clair (échelle audio)", RGB(255, 170, 0) }, { L"Vert (heure, spectre audio)", RGB(0, 255, 0) }, { L"Chiffres de la fréquence", RGB(185, 198, 235) }, { L"Fond des chiffres de la fréquence", RGB(40, 50, 80) },
    { L"Bouton : fond", RGB(28, 54, 132) }, { L"Bouton : bord", RGB(64, 96, 186) }, { L"Bouton : texte", RGB(190, 205, 248) }, { L"Bouton : survol", RGB(42, 74, 166) },
    { L"Bouton actif : fond (vert)", RGB(0, 170, 70) }, { L"Bouton actif : bord", RGB(90, 235, 130) }, { L"Bouton actif : survol", RGB(0, 190, 80) },
    { L"Boutons de gauche : fond", RGB(0, 62, 62) }, { L"Boutons de gauche : bord", RGB(0, 110, 110) }, { L"Boutons de gauche : texte", RGB(240, 230, 185) }, { L"Boutons de gauche : survol", RGB(0, 88, 88) },
    { L"Start / SDR-Device actif : fond", RGB(0, 205, 0) }, { L"Start / SDR-Device actif : bord", RGB(60, 255, 60) },
    { L"Boutons de mode : fond", RGB(66, 76, 100) }, { L"Boutons de mode actifs : fond", RGB(92, 105, 134) }, { L"Boutons de mode : texte", RGB(238, 238, 244) },
    { L"Carrés RMS / SQ : fond", RGB(28, 46, 120) }, { L"Carrés RMS / SQ : bord", RGB(60, 90, 180) }, { L"Carrés RMS / SQ : texte", RGB(235, 235, 255) },
    { L"Cadran : arc vert", RGB(40, 205, 70) }, { L"Cadran : arc rouge", RGB(235, 40, 40) }, { L"Cadran : aiguille de squelch", RGB(140, 220, 255) },
    { L"Curseurs : piste", RGB(225, 228, 235) }, { L"Curseurs : bouton", RGB(150, 215, 255) }, { L"Listes déroulantes : fond", RGB(8, 8, 10) }, { L"Listes déroulantes : bord", RGB(120, 120, 128) } };
#define UCOL_N ((int)(sizeof g_ucol / sizeof g_ucol[0]))
static bool g_ucolOn = false;
static void ucolUpdate() { g_ucolOn = false; for (auto& u : g_ucol) if (u.def != u.cur) g_ucolOn = true; }
static COLORREF UM(COLORREF c) { if (!g_ucolOn) return c; c &= 0xFFFFFF; for (auto& u : g_ucol) if (u.def == c) return u.cur; return c; }   // couleur d origine -> couleur choisie
static float g_sqSaved = -95.f;   // dernier niveau de squelch (dBFS) : retrouve en cliquant SQ
static bool g_ess = false; static RECT g_essNorm = {};
static bool g_fullOn = false; static WINDOWPLACEMENT g_fullWpl = { sizeof(WINDOWPLACEMENT) }; static bool g_essWasFull = false, g_essWasZoomed = false;   // plein ecran (bouton Full) ; etat d avant l affichage essentiel
static RECT g_normRect = {};   // 1.64 : derniere position/taille de la fenetre normale (ni agrandie, ni plein ecran, ni essentielle, ni reduite), en coordonnees ecran
static void trackNorm(HWND h) { RECT r; if (h && !IsIconic(h) && !IsZoomed(h) && !g_fullOn && !g_ess && GetWindowRect(h, &r) && r.left > -30000 && r.right - r.left >= 360 && r.bottom - r.top >= 260) g_normRect = r; }
static void fitOnScreen(int& x, int& y, int& w, int& h) {   // 1.64 : meme ecran qu a la fermeture ; s il n existe plus : ecran principal, fenetre centree
    RECT sr = { x, y, x + w, y + h }; HMONITOR hm = MonitorFromRect(&sr, MONITOR_DEFAULTTONULL); bool gone = !hm; if (gone) { POINT o = { 0, 0 }; hm = MonitorFromPoint(o, MONITOR_DEFAULTTOPRIMARY); }
    MONITORINFO mi = { sizeof mi }; if (!GetMonitorInfoW(hm, &mi)) return; const RECT& wa = mi.rcWork;
    w = std::min(w, (int)(wa.right - wa.left)); h = std::min(h, (int)(wa.bottom - wa.top));
    if (gone) { x = (wa.left + wa.right - w) / 2; y = (wa.top + wa.bottom - h) / 2; return; }
    x = std::max((int)wa.left, std::min(x, (int)wa.right - w)); y = std::max((int)wa.top, std::min(y, (int)wa.bottom - h)); }   // 1.42 : affichage essentiel = fenetre reduite au bloc de commandes (S-metre, frequence, modes, filtres, volume, PTT)
static bool g_keepProp = true;   // fenetre : true = tout est mis a l echelle en gardant les proportions ; false = taille fixe, l affichage est masque quand la fenetre est trop petite
static double g_rfSplit = 0.79, g_afSplit = 0.26; static bool g_swap = false, g_collapse = false, g_wfUp = false, g_wheelRev = false;   // g_wfUp : la cascade defile vers le haut (nouvelles lignes en bas)
static std::vector<double> g_notches;   // notchs manuels (Hz audio), 20 au maximum
static void pushNotches() { int n = (int)std::min<size_t>(20, g_notches.size()); for (int i = 0; i < n; i++) g_rx.notchF[i] = (float)g_notches[i]; g_rx.notchN = n; }
static double g_nbLevel = 6, g_nrAmount = 0.5, g_notchHz = 1000, g_filterOrder = 12;
static bool g_eqOn = false; static double g_eq[10] = { 0 };

// --- etat de travail ---
static bool g_muteOnTx = true; static std::atomic<bool> g_txOn{false};
static std::atomic<int> g_pttReq{-1};                       // demande d emission (1) / reception (0) pour le fil HamRadioLink, -1 = rien
static double g_pttTimeout = 180; static bool g_pttByBtn = false; static DWORD g_pttT0 = 0;   // delai de securite (s, 0 = aucun), emission lancee par ce bouton
static std::atomic<bool> g_hrlConn{false}, g_hrlRun{true}; static std::atomic<long long> g_radioHz{0}, g_setFreqReq{0};
static std::mutex g_hrlMu; static std::string g_radioMode, g_setModeReq, g_radioModeB, g_setModeBReq; static std::atomic<bool> g_hrlNoMode2{false}; static std::vector<std::string> g_modeList; static HANDLE g_hrlThr = nullptr;
static std::atomic<long long> g_radioHzB{0}, g_setFreqBReq{0}; static long long g_lastRadioB = 0; static bool g_vfoB = false; static bool g_modeAlt[2] = { false, false };   // VFO B du poste ; variante du mode (CW-R, PKT-L, FM-N...) par VFO
static long long g_lastRadio = 0; static std::string g_lastRadioMode; static bool g_radioLower = false;
static uint64_t g_lostBase = 0; static bool g_baseSet = false; static DWORD g_runStart = 0;
static std::wstring g_ini, g_docDir, g_recDir;
static int g_panX0 = 0; static double g_panC0 = 0; static bool g_panMoved = false;   // glisser = deplacer le spectre
static int g_drag = 0, g_dragSld = -1, g_dragX = 0; static float g_dragShift0 = 0; static int g_hoverBtn = -1;
static bool g_recAfOn = false, g_recIqOn = false;

// ================= disposition =================
static RECT R_wf, R_scale, R_spec, R_bot, R_freq, R_loRow, R_dial, R_meter, R_afWf, R_afScale, R_afSpec, R_status;
static int g_mx = -1, g_my = -1; static bool g_meterDb = false; static bool g_sPep = false;   // g_sPep : aiguille du S-metre en PEP (cretes, rapide) au lieu de RMS (moyenne)
struct Btn { RECT r; std::wstring t; int id; int style = 0; };
struct Drop { RECT r; std::function<std::wstring()> text; std::function<void(int, int)> open; };
struct Label { int x, y; std::wstring t; bool strip = false; int mode = 0; int col = 0; };
struct Sld { RECT r; std::wstring label; int style = 0; double mn, mx; std::function<double()> get; std::function<void(double)> set; std::function<std::wstring(double)> fmt; std::function<bool()> vis; };
static int g_dspSel = 0;   // fonction reglee par le curseur vertical : 1 NR, 2 NB RF, 3 NB IF (0 = aucune)
static double nbToS(double k) { return std::max(0.0, std::min(1.0, 1.0 - (k - 2.0) / 18.0)); } static double sToNb(double sv) { return 2.0 + (1.0 - sv) * 18.0; }
static std::vector<Btn> g_btns; static std::vector<Sld> g_slds; static std::vector<Drop> g_drops; static std::vector<Label> g_labels;
enum { B_START = 1, B_MODE = 10, B_AGC = 30, B_INV = 40, B_NOTCH, B_NB, B_NBIF, B_NR, B_ANOTCH, B_AFC, B_MUTE, B_LOCK, B_LOEQ, B_ZOOMP, B_ZOOMM, B_PEAK, B_AUTO, B_IF, B_HRL, B_CTL,
       B_SET, B_FILT, B_EQ, B_MEM, B_RECAF, B_RECIQ, B_STEPM, B_STEPP, B_HELP, B_SPL, B_SPR, B_AFSPL, B_AFSPR, B_SDRDEV, B_SOUND, B_OPT, B_FULL, B_MINI, B_EXIT, B_AGCCYC, B_VFO, B_SYNC, B_MUTEPTT, B_LATMIN, B_PTT, B_PAUSE, B_STOPREC, B_PLAY, B_RW, B_FF, B_LOOP, B_RECDIR, B_ATTAUTO, B_AGCAUTO, B_IMD3, B_VOLAUTO, B_RATE = 100, B_BAND = 130, B_FPRE = 600 };

// Frequency Manager : bandes (Name;Tune;Mode;Start;Stop;Step), valeurs par defaut = celles d'HDSDR (region ITU 1, relevees dans HDSDR.exe)
static std::vector<MgrBand> g_bands;
static void bandTrack();   // 1.60 : memorise la derniere frequence et le dernier mode de la bande en cours
static int modeFromName(const std::string& n) { if (n == "AM") return M_AM; if (n == "FM") return M_FM; if (n == "LSB") return M_LSB; if (n == "USB") return M_USB; if (n == "CW") return M_CW; if (n == "ECSS" || n == "SAM") return M_SAM; return M_DIG; }
static void defaultBands() {
    static const char* csv =
"2200m;136750;CW;135700;137800;100\n"
"LW;216000;AM;153000;279000;9000\n"
"630m;475000;CW;472000;479000;100\n"
"MW;945000;AM;522000;1611000;9000\n"
"160m;1840000;LSB;1810000;2000000;500\n"
"120m;2400000;AM;2300000;2498000;5000\n"
"90m;3300000;AM;3200000;3400000;5000\n"
"80m;3650000;LSB;3500000;3800000;500\n"
"75m;3980000;AM;3950000;4000000;5000\n"
"60m;4905000;AM;4750000;5060000;5000\n"
"60m;5360000;USB;5351500;5366500;500\n"
"49m;6070000;AM;5900000;6200000;5000\n"
"41m;7275000;AM;7200000;7450000;5000\n"
"40m;7103000;LSB;7000000;7200000;500\n"
"31m;9650000;AM;9400000;9900000;5000\n"
"30m;10120000;CW;10100000;10150000;100\n"
"25m;11650000;AM;11600000;12100000;5000\n"
"22m;13710000;AM;13570000;13870000;5000\n"
"20m;14200000;USB;14000000;14350000;500\n"
"19m;15400000;AM;15100000;15800000;5000\n"
"17m;18118000;USB;18068000;18168000;500\n"
"16m;17540000;AM;17480000;17900000;5000\n"
"15m;18960000;AM;18900000;19020000;5000\n"
"15m;21200000;USB;21000000;21450000;500\n"
"13m;21465000;AM;21450000;21850000;5000\n"
"12m;24920000;USB;24890000;24990000;500\n"
"11m;27555000;USB;27415000;27995000;500\n"   // 1.62 : 11 m 27,415 a 27,995 MHz (trait jaune)
"10m;28500000;USB;28000000;29700000;500\n"
"6m;50100000;USB;50000000;52000000;500\n"
"4m;70300000;FM;70000000;70500000;500\n"
"FM;101200000;FM;87500000;108000000;100000\n"
"Air;133500000;AM;117975000;137000000;8333\n"
"2m;145000000;FM;144000000;146000000;12500\n"
"70cm;439000000;FM;430000000;440000000;12500\n"
"23cm;1250000000;FM;1240000000;1300000000;12500\n"
"13cm;2400000000;FM;2300000000;2450000000;25000\n"
"9cm;3400000000;FM;3300000000;3475000000;25000\n"
"5cm;5750000000;FM;5650000000;5850000000;25000\n"
"3cm;10489800000;USB;10000000000;10500000000;500\n"
"12mm;24125000000;FM;24000000000;24250000000;25000\n"
"6mm;47100000000;FM;47000000000;47200000000;25000\n"
"4mm;76000000000;FM;75500000000;81500000000;25000\n";
    g_bands.clear(); std::string t = csv; size_t p0 = 0;
    while (p0 < t.size()) { size_t e = t.find('\n', p0); if (e == std::string::npos) e = t.size(); std::string ln = t.substr(p0, e - p0); p0 = e + 1; if (ln.empty()) continue;
        std::vector<std::string> f; size_t q = 0; while (true) { size_t c = ln.find(';', q); f.push_back(ln.substr(q, c == std::string::npos ? std::string::npos : c - q)); if (c == std::string::npos) break; q = c + 1; }
        if (f.size() < 6) continue; MgrBand m; m.name = std::wstring(f[0].begin(), f[0].end()); m.tune = atof(f[1].c_str()); m.mode = modeFromName(f[2]); m.start = atof(f[3].c_str()); m.stop = atof(f[4].c_str()); m.step = atoi(f[5].c_str()); g_bands.push_back(m); }
}
static const int RATE_CODES[] = { 1, 2, 3, 4, 5, 6, 7 };
static const wchar_t* RATE_NAMES[] = { L"96k", L"192k", L"384k", L"768k", L"1,5M", L"1,9M", L"2,5M", L"3,8M" };   // 3,8M : RX888 seulement
static const wchar_t* MODE_W[M_COUNT] = { L"LSB", L"USB", L"CW", L"DIG", L"AM", L"SAM", L"FM" };

static std::wstring W(const wchar_t* fmt, ...) { wchar_t b[1536]; std::wstring f = trw(fmt); va_list a; va_start(a, fmt); vswprintf(b, 1536, f.c_str(), a); va_end(a); return b; }
static std::wstring fmtFreq(double f) { long long h = (long long)llround(f); return W(L"%lld.%03lld.%03lld", h / 1000000, (h / 1000) % 1000, h % 1000); }
static double clampf(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }
static std::wstring widen(const std::string& s) { if (s.empty()) return L""; int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0); std::wstring o(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &o[0], n); return o; }
static std::string narrow(const std::wstring& s) { if (s.empty()) return ""; int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr); std::string o(n, 0); WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &o[0], n, nullptr, nullptr); return o; }

// ================= logique : FI, miroir, accord =================
static double cwShift() { return g_rx.mode.load() == M_CW ? g_cwPitch : 0.0; }
static double effOff() {
    switch (g_rx.mode.load()) {
    case M_LSB: return g_off[OFF_LSB]; case M_USB: return g_off[OFF_USB];
    case M_CW: return g_radioLower ? g_off[OFF_CWL] : g_off[OFF_CWU];
    case M_DIG: return g_radioLower ? g_off[OFF_DIGL] : g_off[OFF_DIGU];
    case M_FM: return g_off[OFF_FM]; default: return g_off[OFF_AM]; }
}
static int effOffIdx() {
    switch (g_rx.mode.load()) {
    case M_LSB: return OFF_LSB; case M_USB: return OFF_USB; case M_CW: return g_radioLower ? OFF_CWL : OFF_CWU; case M_DIG: return g_radioLower ? OFF_DIGL : OFF_DIGU; case M_FM: return OFF_FM; default: return OFF_AM; }
}
static double g_dial = 14090700, g_tuneOff = 0;      // frequence du poste ; ecart d'accord par rapport au poste
static double ifAxisOff() { return g_offInvert ? -effOff() : effOff(); }       // decalage de l'axe d'affichage (comme HDSDR : centre = poste - decalage)
static double hwLo() { return g_ifMode ? g_ifHz + g_ifGlobal : g_lo; }
static void shiftSpecBins(double dBins);   // decale les spectres moyennes quand le poste change de frequence (spectre fixe)
static void passband(double& f1, double& f2);
static bool pbOutOfView(double span) {   // 1.50 : le spectre zoome ne se recadre que quand la bande passante (zone d'emission) sort du cadre, plus a 40 % du centre (bords de bande)
    double f1, f2; passband(f1, f2); if (f1 > f2) std::swap(f1, f2); return f1 < g_viewC - span / 2 || f2 > g_viewC + span / 2; }
static void ifRecenter() {
    if (!g_ifMode) return; bool fix = g_specFixed || g_drag == 1; double oldLo = g_lo; g_lo = g_dial - ifAxisOff(); if (fix && g_lo != oldLo) shiftSpecBins((g_lo - oldLo) / ColibriDevice::rateHz(g_rateCode) * g_fftN); g_rxHz = g_dial + g_tuneOff; g_rx.offsetHz = g_rxHz - g_lo - cwShift();
    if (fix) { double span = ColibriDevice::rateHz(g_rateCode) / g_zoom; if (pbOutOfView(span)) g_viewC = g_rxHz; }   // spectre fixe : la fenetre ne bouge que si la frequence en sort
    else g_viewC = (g_zoom == 1) ? viewHome() : g_rxHz;
}
static void updateMirror() {
    if (g_source == 4) { g_rx.invert = false; return; }   // 1.42 : client distant : le serveur demodule
    g_rx.sbSwap = (g_source == 1 && g_spSwap);   /* SDRplay : echange USB/LSB reglable (Options > Source) */ if (g_source == 1) { g_rx.invert = false; return; }
    if (g_source == 2 || g_source == 3) { g_rx.invert = g_source == 2 && g_rx8.inVhf(); return; }   // RX888 en VHF : le tuner (injection haute) inverse le spectre de la FI   // RX888 / RTL-SDR : I/Q deja dans le bon sens (le miroir par defaut est l'etalonnage de la ColibriNANO en FI) ; rapport RX888 : 7.126 LSB retrouve en 7.123 USB
    if (g_bbOn) { g_rx.invert = false; return; }   // 1.41 : cle en bande de base (directement sur le signal RF) : le miroir de la FI du poste n existe pas
    bool inv = g_mirror || (g_mirrorHigh && g_rxHz >= g_mirrorKHz * 1000.0);
    if (g_source == 0 && g_overs && g_spActive) { int z = (int)floor(g_rxHz / (g_clock / 2.0)); if (z & 1) inv = !inv; }   // oversampling : les zones de Nyquist paires (61,44 a 122,88 MHz, ...) inversent le spectre
    g_rx.invert = inv;
}
static void applyMode(int m) {
    if (g_wfm && m != M_FM) wfmSet(false);
    { static int lastM = -1; if (m != lastM && g_agcSel != 0 && m >= 0 && m < M_COUNT) { g_agcSel = g_agcModeSpd[m]; g_rx.agcMode = g_agcSel; } lastM = m; }   // 1.53 : l AGC prend la vitesse choisie pour ce mode (sauf AGC arretee)
    g_rx.mode = m; g_rx.bwLo = g_lohi[m][0]; g_rx.bwHi = g_lohi[m][1];
    ifRecenter(); g_rx.offsetHz = g_rxHz - g_lo - cwShift();
}
static bool g_lastWide = false;
static void wideSync();
static void setLo(double f) {
    g_lo = clampf(f, 10000, MAXF);
    if (g_running && !g_ifMode) { devSetFreq(g_lo); if (g_source == 2) updateMirror(); }
    g_rx.offsetHz = g_rxHz - g_lo - cwShift();
    wideSync(); if (g_zoom == 1) g_viewC = viewHome();
}
static void setRx(double f) {
    if (g_ifMode) {
        g_rxHz = clampf(f, 10000, MAXF); double fs0 = ColibriDevice::rateHz(g_rateCode);
        if (!g_loLock && fabs(g_rxHz - g_lo) > 0.40 * fs0) { g_dial = g_rxHz - g_tuneOff; g_tuneOff = 0; g_dial = g_rxHz; ifRecenter(); }
        else { g_tuneOff = g_rxHz - g_dial; g_rx.offsetHz = g_rxHz - g_lo - cwShift(); }
        if (g_zoom > 1) { double span = viewFs() / g_zoom; if (pbOutOfView(span)) g_viewC = g_rxHz; }
        updateMirror(); return;
    }
    g_rxHz = clampf(f, 10000, MAXF);
    double fs = ColibriDevice::rateHz(g_rateCode);
    if (!g_loLock && fabs(g_rxHz - g_lo) > (g_source == 5 ? 2000.0 : 0.40 * fs)) setLo(g_rxHz);   // KiwiSDR : bande IQ etroite, le KiwiSDR se recentre des 2 kHz d ecart
    g_rx.offsetHz = g_rxHz - g_lo - cwShift();
    if (g_zoom > 1) { double span = viewFs() / g_zoom; if (pbOutOfView(span)) g_viewC = g_rxHz; }
    updateMirror();
}
static std::wstring g_status;
static const int STEPS[] = { 1, 10, 100, 1000, 2500, 5000, 6250, 8333, 9000, 10000, 12500, 20000, 25000, 50000, 100000, 1000000 };   // 8333 = 8,33 kHz aviation : grille exacte de 25000/3 Hz
static double stepHz() { return g_step == 8333 ? 25000.0 / 3.0 : (double)g_step; }
static double stepFreq(double f, int dir) { double st = stepHz(); return dir > 0 ? (floor(f / st + 1e-9) + 1.0) * st : (ceil(f / st - 1e-9) - 1.0) * st; }   // pas suivant sur la grille du pas
static double snapStep(double f) { double st = stepHz(); return floor(f / st + 0.5) * st; }
static double clickFreq(double f) {   // accord par clic : en CW au Hz pres ; autres modes : au pas, comme avant
    if (g_rx.mode.load() == M_CW) return floor(f + 0.5);
    return snapStep(f);
}
static void userTune(double f) {
    f = clampf(f, 10000, MAXF);
    if (g_tuneLock) { g_status = L"Accord verrouillé (Maj+T pour déverrouiller)"; return; }
    if (!g_running && g_hrlOn && g_hrlConn && g_hrlCtl) g_status = L"Clé / récepteur absent ou arrêté (pas de réception) : la télécommande du poste reste active";   // simple information : la commande du poste n'est PAS bloquee
    if (!g_sync) {      // Sync coupe : accord libre dans la bande visible, aucune commande envoyee au poste
        double fs0 = ColibriDevice::rateHz(g_rateCode); if (g_ifMode) f = clampf(f, g_lo - 0.36 * fs0, g_lo + 0.36 * fs0);
        setRx(f); return;
    }
    if (g_vfoB && g_hrlOn && g_hrlConn) {      // VFO B : l'accord est celui du VFO B du poste (axe ancre sur le VFO A)
        if (!g_hrlCtl) { g_status = L"Accord verrouillé sur le poste : activer « Piloter » pour accorder le poste depuis ici"; return; }
        if (g_ifMode) { double fs0 = ColibriDevice::rateHz(g_rateCode); f = clampf(f, g_dial - 0.36 * fs0, g_dial + 0.36 * fs0); g_tuneOff = f - g_dial; ifRecenter(); updateMirror(); } else setRx(f);
        g_setFreqBReq = (long long)llround(f); return;
    }
    if (g_ifMode && g_hrlOn && g_hrlConn) {          // la reception reste calee sur celle du poste
        if (!g_hrlCtl) { g_status = L"Accord verrouillé sur le poste : activer « Piloter » pour accorder le poste depuis ici"; return; }
        g_dial = f; g_tuneOff = 0; ifRecenter(); updateMirror();
        g_setFreqReq = (long long)llround(f); return;
    }
    setRx(f);
    if (g_sync && g_hrlCtl && g_hrlConn) g_setFreqReq = (long long)llround(f);
}
static bool g_dragMoved = false; static int g_dragY = 0; static double g_zoom0 = 1;
static void ifShiftSet(float v) { g_rx.ifShift = (float)clampf(v, -6000, 6000); }

// ================= enregistrement des reglages (automatique, aucune edition) =================
#include "defaults.inc"
static void ensureDirs() {
    wchar_t p[MAX_PATH] = {};
    bool okA = false, iso = false; { wchar_t te[MAX_PATH] = {}; if (GetEnvironmentVariableW(L"COLIBRI_DATA", te, MAX_PATH)) { wcscpy_s(p, te); okA = iso = true; } else okA = SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, p)); }   // COLIBRI_DATA : dossier de reglages de remplacement (essais)
    if (okA) { std::wstring d = std::wstring(p) + L"\\ColibrinanoLink"; CreateDirectoryW(d.c_str(), nullptr); g_ini = d + L"\\reglages.ini"; g_calFile = d + L"\\calibration.ini"; }
    if (!g_ini.empty() && GetFileAttributesW(g_ini.c_str()) == INVALID_FILE_ATTRIBUTES) { FILE* f = _wfopen(g_ini.c_str(), L"wb"); if (f) { fputs(DEFAULT_INI, f); fclose(f); } }   // 1.62 : premiere installation : configuration par defaut (defaults.inc)
    if (iso) { g_docDir = std::wstring(p) + L"\\Documents"; CreateDirectoryW(g_docDir.c_str(), nullptr); }   // 1.67 : un essai n ecrit plus rien dans les Documents de l utilisateur
    else if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, p))) { g_docDir = std::wstring(p) + L"\\ColibrinanoLink"; CreateDirectoryW(g_docDir.c_str(), nullptr); }
}
static void saveSettings() {
    remSaveHook(true);   // 1.42 : client distant : l ini garde les reglages locaux d avant la connexion
    const wchar_t* S = L"General";
    auto wi = [&](const wchar_t* k, long long v) { WritePrivateProfileStringW(S, k, W(L"%lld", v).c_str(), g_ini.c_str()); };
    auto wd = [&](const wchar_t* k, double v) { WritePrivateProfileStringW(S, k, W(L"%.4f", v).c_str(), g_ini.c_str()); };
    auto ws = [&](const wchar_t* k, const std::wstring& v) { WritePrivateProfileStringW(S, k, v.c_str(), g_ini.c_str()); };
    wd(L"rxHz", g_rxHz); wd(L"loHz", g_lo); wi(L"mode", g_rx.mode.load()); wi(L"wfm", g_wfm ? 1 : 0); wi(L"rate", g_rateBand ? g_rateBand : g_rateCode); wi(L"step", g_step); wd(L"zoom", g_zoom); wi(L"sync", g_sync ? 1 : 0); wi(L"autoUpd", g_autoUpd ? 1 : 0); wi(L"rigIf", g_rigIf); ws(L"rigBrand", widen(g_rigBrand)); ws(L"rigModel", widen(g_rigModel)); ws(L"rigPort", g_rigPort); wd(L"rigBaud", g_rigBaud); wd(L"rigStop", g_rigStop); wi(L"rigRts", g_rigRts ? 1 : 0); wi(L"rigDtr", g_rigDtr ? 1 : 0); ws(L"rigCiv", widen(g_rigCiv)); wi(L"rigAuto", g_rigAuto ? 1 : 0); ws(L"tciHost", widen(g_tciHost)); wd(L"tciPort", g_tciPort); ws(L"hrdHost", widen(g_hrdHost)); wd(L"hrdPort", g_hrdPort); wi(L"hrdTx", g_hrdTx); ws(L"hamHost", widen(g_hamHost)); wd(L"hamPort", g_hamPort); wi(L"hamLaunch", g_hamLaunch ? 1 : 0); ws(L"rigctldPath", widen(g_rigctldPath)); wd(L"omniNum", g_omniNum); wd(L"rfSplit", g_rfSplit); wd(L"afSplit", g_afSplit); wi(L"swap", g_swap); wi(L"keepProp", g_keepProp); wd(L"sHold", g_sHold); wd(L"sDecay", g_sDecay); wi(L"specFixed", g_specFixed ? 1 : 0); wi(L"fftWin", g_winType); wi(L"wfUp", g_wfUp ? 1 : 0); wi(L"rx8wide", g_rx8Wide ? 1 : 0); wi(L"rx8load", g_rx8Load); wd(L"rx8target", g_rx8Target); wi(L"wheelRev", g_wheelRev ? 1 : 0); wi(L"utc", g_utc ? 1 : 0); wi(L"fps", g_fps.load());
    wi(L"agc", g_agcSel); wd(L"vol", g_rx.volume.load()); wd(L"agcThr", g_rx.agcThreshDb.load()); wi(L"volAuto", g_rx.volAuto.load() ? 1 : 0); wi(L"volGate", g_rx.volGate.load() ? 1 : 0); wd(L"volGateDb", g_rx.volGateDb.load()); wd(L"volAutoTgt", g_rx.volAutoTgt.load()); wd(L"volAutoMax", g_rx.volAutoMax.load()); wd(L"volAutoSpeed", g_rx.volAutoReact.load()); wi(L"volAutoSnr", g_rx.volAutoSnr.load() ? 1 : 0); wi(L"agcAuto", g_rx.agcAuto.load() ? 1 : 0); wd(L"agcSnr", g_rx.agcSnrDb.load()); wd(L"squelch", g_rx.squelchDb.load()); wd(L"sqSaved", g_sqSaved); for (int i = 0; i < UCOL_N; i++) wi(W(L"col%d", i).c_str(), (long long)g_ucol[i].cur); wd(L"ifShift", g_rx.ifShift.load());
    wd(L"wfLo", g_wfLo); wd(L"wfHi", g_wfHi); wd(L"afLo", g_afLo); wd(L"afHi", g_afHi); wi(L"meterDb", g_meterDb); wi(L"fftN", g_fftN); wi(L"afN", g_afN); wd(L"afAvg", g_afAvgPct); wd(L"afRate", g_afRate); wd(L"afSpan", 10000.0 / g_afZoom); wd(L"afWfLo", g_afWfLo); wd(L"afWfHi", g_afWfHi); wd(L"ref", g_refDb); wd(L"range", g_rangeDb); wd(L"avg", g_avgPct); wd(L"wfRate", g_wfRate); wd(L"s9", g_s9Db); wi(L"loLock", g_loLock); wi(L"peak", g_peakHold); wi(L"agcTxFreeze", g_agcTxFreeze ? 1 : 0); wd(L"agcAutoSmooth", g_rx.agcAutoSmooth.load()); for (int m = 0; m < M_COUNT; m++) wi(W(L"agcMS%d", m).c_str(), g_agcModeSpd[m]); wi(L"noiseAuto", g_noiseAuto); wi(L"maxAuto", g_maxAuto);
    wi(L"muteOnTx", g_muteOnTx); wi(L"oversamp", g_overs ? 1 : 0); wd(L"cwPitch", g_cwPitch); wi(L"syncNoTx", g_syncNoTx); wi(L"syncNoMode", g_syncNoMode); wd(L"attDb", g_attDb); wd(L"pttTimeout", g_pttTimeout); wi(L"attAuto", g_attAuto ? 1 : 0); wi(L"source", g_source); wi(L"srcPrev", g_srcPrev); wi(L"spAgc", g_spAgc ? 1 : 0); wi(L"spLna", g_spLna); wi(L"spGr", g_spGr); wi(L"spSwap", g_spSwap ? 1 : 0); wd(L"spMargin", g_spMargin); wi(L"rx888Hi", g_rx8Pref > 100e6 ? 1 : 0);
    wi(L"hrlOn", g_hrlOn); wi(L"hrlCtl", g_hrlCtl); ws(L"hrlHost", widen(g_hrlHost)); wd(L"hrlPort", g_hrlPort);
    wi(L"audioExcl", g_audioExcl); ws(L"audioDev", g_audioDev); wi(L"imdTxAnal", g_imdTxAnal); wi(L"imdTxPair", g_imdTxPair); wi(L"imdTxSb", g_imdTxSb); wi(L"imdTxTrig", g_imdTxTrig); wi(L"imdTxBase", g_imdTxBase ? 1 : 0); wd(L"imdTxF1", g_imdTxF1); wd(L"imdTxF2", g_imdTxF2); wd(L"imdTxLvl", g_imdTxLvl); wd(L"imdTxMax", g_imdTxMax); ws(L"imdTxDev", g_imdTxDev);
    wd(L"nbLevel", g_nbLevel); wd(L"nrAmount", g_nrAmount); wd(L"notchHz", g_notchHz); wd(L"notchBw", (double)g_rx.notchBw.load()); wd(L"order", g_filterOrder);
    wi(L"nbRf", g_rx.nbRfOn.load()); wi(L"nbIf", g_rx.nbIfOn.load()); wi(L"nr", g_rx.nrOn.load()); wi(L"anotch", g_rx.anotchOn.load()); wi(L"afc", g_rx.afcOn.load()); wi(L"notch", g_rx.notchOn.load());
    wi(L"eqOn", g_eqOn); for (int k = 0; k < 10; k++) wd(W(L"eq%d", k).c_str(), g_eq[k]);
    if (g_wfm && !g_inSet) wfmSwap();
    for (int m = 0; m < M_COUNT; m++) { wd(W(L"lo%d", m).c_str(), g_lohi[m][0]); wd(W(L"hi%d", m).c_str(), g_lohi[m][1]); }
    for (int m = 0; m < M_COUNT; m++) { for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) wd(W(L"agcT%d_%d_%d", m, l, k).c_str(), g_agcT[m][l][k]); for (int i = 0; i < 4; i++) { wd(W(L"fp%d_%d_lo", m, i).c_str(), g_fpre[m][i][0]); wd(W(L"fp%d_%d_hi", m, i).c_str(), g_fpre[m][i][1]); } }
    for (int i = 0; i < 12; i++) wd(W(L"bgain%d", i).c_str(), g_bandGain[i]);
    if (g_wfm && !g_inSet) wfmSwap();   // les largeurs ecrites sont celles de FM, pas celles du WFM
    for (int m = 0; m < M_COUNT; m++) { wd(W(L"ubw%d_lo", m).c_str(), g_userBw[m][0]); wd(W(L"ubw%d_hi", m).c_str(), g_userBw[m][1]); }
    wi(L"nrType", g_nrType); wi(L"nrLevel", g_nrLevel); wi(L"dnfType", g_dnfType); wi(L"dnfLevel", g_dnfLevel); wi(L"palette", g_palSel); wi(L"specStyle", g_specStyle); wd(L"gainTarget", g_gainTarget);
    { RECT er = {}; wi(L"ess", g_ess ? 1 : 0); if (g_ess && GetWindowRect(g_hwnd, &er) && !IsIconic(g_hwnd) && er.left > -30000) { wi(L"essX", er.left); wi(L"essY", er.top); } }   // 1.42 : affichage essentiel
    trackNorm(g_hwnd); { const RECT& r = g_normRect; if (r.right - r.left >= 360) { wi(L"winX", r.left); wi(L"winY", r.top); wi(L"winW", r.right - r.left); wi(L"winH", r.bottom - r.top); } }   // 1.64 : position normale suivie en continu
    { bool zm, fu; WINDOWPLACEMENT wp = { sizeof wp }; GetWindowPlacement(g_hwnd, &wp);
      if (g_ess) { zm = g_essWasZoomed; fu = g_essWasFull; } else if (g_fullOn) { zm = g_fullWpl.showCmd == SW_SHOWMAXIMIZED; fu = true; } else { fu = false; zm = IsIconic(g_hwnd) ? (wp.flags & WPF_RESTORETOMAXIMIZED) != 0 : IsZoomed(g_hwnd) != FALSE; }
      wi(L"zoomed", zm ? 1 : 0); wi(L"fullScr", fu ? 1 : 0); }
    WritePrivateProfileStringW(L"General", L"recDir", g_recDir.c_str(), g_ini.c_str()); WritePrivateProfileStringW(L"General", L"lang", g_langCode.c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"MemHist", nullptr, nullptr, g_ini.c_str());
    for (size_t i = 0; i < g_memHist.size(); i++) WritePrivateProfileStringW(L"MemHist", W(L"m%zu", i).c_str(), W(L"%.0f|%d|%lld", g_memHist[i].hz, g_memHist[i].mode, g_memHist[i].t).c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"General", L"memAuto", W(L"%d", g_autoMin).c_str(), g_ini.c_str());
    bandTrack(); WritePrivateProfileStringW(L"General", L"bandsV", L"1", g_ini.c_str());
    WritePrivateProfileStringW(L"Bandes", nullptr, nullptr, g_ini.c_str());
    for (size_t i = 0; i < g_bands.size(); i++) WritePrivateProfileStringW(L"Bandes", W(L"b%zu", i).c_str(), W(L"%s|%.0f|%.0f|%.0f|%d|%d|%.0f|%d", g_bands[i].name.c_str(), g_bands[i].tune, g_bands[i].start, g_bands[i].stop, g_bands[i].mode, g_bands[i].step, g_bands[i].last, g_bands[i].lastMode).c_str(), g_ini.c_str());
    WritePrivateProfileStringW(L"Memoires", nullptr, nullptr, g_ini.c_str());
    for (size_t i = 0; i < g_mems.size(); i++) WritePrivateProfileStringW(L"Memoires", W(L"m%zu", i).c_str(), W(L"%.0f|%d|%s", g_mems[i].f, g_mems[i].mode + (g_mems[i].wfm ? 100 : 0), g_mems[i].name.c_str()).c_str(), g_ini.c_str());
    remSave(); kiwiSave(); remSaveHook(false);
}
static void loadSettings() {
    const wchar_t* S = L"General";
    auto rd = [&](const wchar_t* k, double d) { wchar_t b[128]; GetPrivateProfileStringW(S, k, L"", b, 128, g_ini.c_str()); if (!b[0]) return d; return wcstod(b, nullptr); };
    auto ri = [&](const wchar_t* k, long long d) { return (long long)llround(rd(k, (double)d)); };
    auto rs = [&](const wchar_t* k, const std::wstring& d) { wchar_t b[512]; GetPrivateProfileStringW(S, k, d.c_str(), b, 512, g_ini.c_str()); return std::wstring(b); };
    g_rxHz = rd(L"rxHz", g_rxHz); g_lo = rd(L"loHz", g_lo); g_rateCode = (int)ri(L"rate", 4); g_step = (int)ri(L"step", 1000); g_sync = ri(L"sync", 1) != 0; g_autoUpd = ri(L"autoUpd", 0) != 0; g_zoom = rd(L"zoom", 1); if (g_zoom < 1 || g_zoom > 512) g_zoom = 1; g_rfSplit = rd(L"rfSplit", 0.79); g_afSplit = rd(L"afSplit", 0.26); g_swap = ri(L"swap", 0) != 0; g_keepProp = ri(L"keepProp", 1) != 0; g_sHold = clampf(rd(L"sHold", 0.3), 0, 5); g_sDecay = clampf(rd(L"sDecay", 1.0), 0.05, 10); g_specFixed = ri(L"specFixed", 0) != 0; g_winType = (int)ri(L"fftWin", 8); if (g_winType < 0 || g_winType > 10) g_winType = 1; g_wfUp = ri(L"wfUp", 0) != 0; g_rx8Wide = ri(L"rx8wide", 1) != 0; g_rx8Load = (int)ri(L"rx8load", 2); if (g_rx8Load < 0 || g_rx8Load > 2) g_rx8Load = 2; g_rx8Target = clampf(rd(L"rx8target", 70), 30, 95); g_wheelRev = ri(L"wheelRev", 0) != 0; g_utc = ri(L"utc", 1) != 0; { int fv = (int)ri(L"fps", 21); g_fps = (fv >= 1 && fv <= 21) ? fv : 21; } if (g_rfSplit < 0.1 || g_rfSplit > 0.9) g_rfSplit = 0.79; if (g_afSplit < 0.1 || g_afSplit > 0.9) g_afSplit = 0.26;
    g_agcSel = (int)ri(L"agc", 2); g_rx.agcMode = g_agcSel; g_rx.volume = (float)rd(L"vol", 0.7); g_rx.volAuto = ri(L"volAuto", 0) != 0; g_rx.volGate = ri(L"volGate", 1) != 0; g_rx.volGateDb = (float)clampf(rd(L"volGateDb", 6), 3, 30); g_rx.volAutoTgt = (float)clampf(rd(L"volAutoTgt", -14), -40, -3); g_rx.volAutoMax = (float)clampf(rd(L"volAutoMax", 30), 0, 40); g_rx.volAutoReact = (float)clampf(rd(L"volAutoSpeed", 30), 1, 100); g_rx.volAutoSnr = ri(L"volAutoSnr", 1) != 0; g_rx.agcThreshDb = (float)rd(L"agcThr", -105); g_rx.agcAuto = ri(L"agcAuto", 0) != 0; g_rx.agcSnrDb = (float)rd(L"agcSnr", 28); g_rx.squelchDb = (float)rd(L"squelch", -200); g_sqSaved = (float)clampf(rd(L"sqSaved", -95), -140, -20); for (int i = 0; i < UCOL_N; i++) { long long v = ri(W(L"col%d", i).c_str(), -1); g_ucol[i].cur = (v >= 0 && v <= 0xFFFFFF) ? (COLORREF)v : g_ucol[i].def; } ucolUpdate(); g_rx.ifShift = 0.f;   // le decalage de FI ne se conserve plus d un lancement a l autre (il decalait la reception par rapport au poste)
    g_wfLo = (float)rd(L"wfLo", -130); g_agcTxFreeze = ri(L"agcTxFreeze", 1) != 0; g_rx.agcAutoSmooth = (float)clampf(rd(L"agcAutoSmooth", 2), 0.2, 15); for (int m = 0; m < M_COUNT; m++) { int v = (int)ri(W(L"agcMS%d", m).c_str(), g_agcModeSpd[m]); if (v >= 1 && v <= 3) g_agcModeSpd[m] = v; } g_noiseAuto = ri(L"noiseAuto", 0) != 0; g_maxAuto = ri(L"maxAuto", 0) != 0; g_wfHi = (float)rd(L"wfHi", -43.3333); g_afLo = (float)rd(L"afLo", -98.3333); g_afHi = (float)rd(L"afHi", -30); g_meterDb = ri(L"meterDb", 0) != 0; g_fftN = (int)ri(L"fftN", 32768); g_afN = (int)ri(L"afN", 16384); g_afAvgPct = rd(L"afAvg", 36.1905); g_afRate = rd(L"afRate", 16); { double sp = rd(L"afSpan", 6000.0); g_afZoom = (sp >= 750.0 && sp <= 10000.0) ? 10000.0 / sp : 10000.0 / 6000.0; } g_afWfLo = (float)rd(L"afWfLo", -110); g_afWfHi = (float)rd(L"afWfHi", -20); if (g_fftN < 1024 || g_fftN > 65536) g_fftN = 32768; if (g_afN < 512 || g_afN > 16384) g_afN = 4096; g_refDb = (float)rd(L"ref", -45); g_rangeDb = (float)rd(L"range", 65); g_avgPct = rd(L"avg", 79.1667); g_wfRate = rd(L"wfRate", 25.0714); g_s9Db = rd(L"s9", -60); g_loLock = ri(L"loLock", 0) != 0; g_peakHold = false;   /* maintien des cretes retire : le S-metre se regle par RMS / PEP */
    g_overs = ri(L"oversamp", 0) != 0; g_cwPitch = clampf(rd(L"cwPitch", 800), 200, 2000); g_syncNoTx = ri(L"syncNoTx", 0) != 0; g_syncNoMode = ri(L"syncNoMode", 0) != 0; g_muteOnTx = ri(L"muteOnTx", 1) != 0; g_pttTimeout = rd(L"pttTimeout", 180); if (g_pttTimeout < 0 || g_pttTimeout > 3600) g_pttTimeout = 180; g_attDb = rd(L"attDb", 0.0); if (g_attDb < -31.5 || g_attDb > 6.0) g_attDb = 0.0; g_attAuto = ri(L"attAuto", 0) != 0; { long long sv = ri(L"source", 0); g_source = (sv >= 1 && sv <= 5) ? (int)sv : 0; long long pv = ri(L"srcPrev", 0); g_srcPrev = (pv >= 1 && pv <= 5 && pv != 4) ? (int)pv : 0; g_spAgc = ri(L"spAgc", 1) != 0; g_spSwap = ri(L"spSwap", 0) != 0; g_spMargin = clampf(rd(L"spMargin", 20), 0, 250); g_spLna = (int)clampf((double)ri(L"spLna", 0), 0, 9); g_spGr = (int)clampf((double)ri(L"spGr", 40), 20, 59); } g_rx8Pref = Rx888Device::adcClk = ri(L"rx888Hi", 0) ? 122880000.0 : 61440000.0;
    remLoad(); kiwiLoad();
    g_hrlOn = ri(L"hrlOn", 1) != 0; g_hrlCtl = ri(L"hrlCtl", 1) != 0; g_hrlHost = narrow(rs(L"hrlHost", L"127.0.0.1")); g_hrlPort = rd(L"hrlPort", 7809);
    g_rigIf = (int)clampf((double)ri(L"rigIf", 0), 0, 5); g_rigBrand = narrow(rs(L"rigBrand", L"Yaesu")); g_rigModel = narrow(rs(L"rigModel", L"FT-2000")); g_rigPort = rs(L"rigPort", L"COM1"); g_rigBaud = rd(L"rigBaud", 4800); g_rigStop = rd(L"rigStop", 2); g_rigRts = ri(L"rigRts", 1) != 0; g_rigDtr = ri(L"rigDtr", 0) != 0; g_rigCiv = narrow(rs(L"rigCiv", L"70")); g_rigAuto = ri(L"rigAuto", 0) != 0;
    g_tciHost = narrow(rs(L"tciHost", L"127.0.0.1")); g_tciPort = rd(L"tciPort", 40001); g_hrdHost = narrow(rs(L"hrdHost", L"127.0.0.1")); g_hrdPort = rd(L"hrdPort", 7809); g_hrdTx = (int)ri(L"hrdTx", 0); g_hamHost = narrow(rs(L"hamHost", L"127.0.0.1")); g_hamPort = rd(L"hamPort", 4532); g_hamLaunch = ri(L"hamLaunch", 0) != 0; g_rigctldPath = narrow(rs(L"rigctldPath", L"")); g_omniNum = rd(L"omniNum", 1);
    g_audioExcl = ri(L"audioExcl", 0) != 0; g_audioDev = rs(L"audioDev", L""); g_imdTxAnal = ri(L"imdTxAnal", 0) == 1 ? 1 : 0; g_imdTxPair = (int)ri(L"imdTxPair", 0); g_imdTxSb = (int)ri(L"imdTxSb", 0); if (g_imdTxSb < 0 || g_imdTxSb > 2) g_imdTxSb = 0; g_imdTxTrig = ri(L"imdTxTrig", 0) == 1 ? 1 : 0; g_imdTxBase = ri(L"imdTxBase", 0) != 0; g_imdTxF1 = clampf(rd(L"imdTxF1", 700), 50, 4000); g_imdTxF2 = clampf(rd(L"imdTxF2", 1900), 250, 5000); g_imdTxLvl = clampf(rd(L"imdTxLvl", -9), -40, -6); g_imdTxMax = clampf(rd(L"imdTxMax", 60), 10, 180); g_imdTxDev = rs(L"imdTxDev", L"");
    g_nbLevel = rd(L"nbLevel", 6); g_nrAmount = rd(L"nrAmount", 0.5); g_notchHz = rd(L"notchHz", 1000); g_rx.notchBw = (float)clampf(rd(L"notchBw", 50), 10, 1000); g_filterOrder = rd(L"order", 12);
    g_rx.nbRfOn = ri(L"nbRf", 0) != 0; g_rx.nbIfOn = ri(L"nbIf", 0) != 0; g_rx.nrOn = ri(L"nr", 0) != 0; g_rx.anotchOn = ri(L"anotch", 0) != 0; g_rx.afcOn = ri(L"afc", 0) != 0; g_rx.notchOn = ri(L"notch", 0) != 0;
    g_eqOn = ri(L"eqOn", 0) != 0; for (int k = 0; k < 10; k++) g_eq[k] = rd(W(L"eq%d", k).c_str(), 0);
    for (int m = 0; m < M_COUNT; m++) { g_lohi[m][0] = (float)rd(W(L"lo%d", m).c_str(), g_lohi[m][0]); g_lohi[m][1] = (float)rd(W(L"hi%d", m).c_str(), g_lohi[m][1]); }
    for (int m = 0; m < M_COUNT; m++) { for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) g_agcT[m][l][k] = (float)rd(W(L"agcT%d_%d_%d", m, l, k).c_str(), g_agcT[m][l][k]); for (int i = 0; i < 4; i++) { g_fpre[m][i][0] = (float)rd(W(L"fp%d_%d_lo", m, i).c_str(), g_fpre[m][i][0]); g_fpre[m][i][1] = (float)rd(W(L"fp%d_%d_hi", m, i).c_str(), g_fpre[m][i][1]); } }   // 1.40 : anciens filtres SSB 2,6 k / 2,4 k (200-2800, 300-2700) -> 2,4 k / 2,1 k ; un reglage personnalise n est pas touche
    for (int m = 0; m < M_COUNT; m++) if (m != M_CW && m != M_DIG && m != M_AM && m != M_SAM && m != M_FM) { if (g_fpre[m][2][0] == 200 && g_fpre[m][2][1] == 2800) g_fpre[m][2][1] = 2600; if (g_fpre[m][3][0] == 300 && g_fpre[m][3][1] == 2700) g_fpre[m][3][1] = 2400; }
    for (int i = 0; i < 12; i++) g_bandGain[i] = clampf(rd(W(L"bgain%d", i).c_str(), 0), -30, 30);
    for (int m = 0; m < M_COUNT; m++) { g_userBw[m][0] = (float)rd(W(L"ubw%d_lo", m).c_str(), 0); g_userBw[m][1] = (float)rd(W(L"ubw%d_hi", m).c_str(), 0); }
    g_palSel = (int)ri(L"palette", 0); if (g_palSel < 0 || g_palSel > 7) g_palSel = 0; g_specStyle = (int)ri(L"specStyle", 0); if (g_specStyle < 0 || g_specStyle > 5) g_specStyle = 0;
    g_gainTarget = clampf(rd(L"gainTarget", -100), -130, -40); g_nrType = (int)clampf((double)ri(L"nrType", 0), 0, NR_TYPES - 1); g_nrLevel = (int)clampf((double)ri(L"nrLevel", 5), 1, 10); g_dnfType = (int)clampf((double)ri(L"dnfType", 0), 0, DNF_TYPES - 1); g_dnfLevel = (int)clampf((double)ri(L"dnfLevel", 5), 1, 10); applyFx(); pushAgcTab(); buildPal();
    { wchar_t lb[16] = {}; GetPrivateProfileStringW(L"General", L"lang", L"", lb, 16, g_ini.c_str()); bool okL = false; for (auto& l : LANGS) if (lb[0] && !wcscmp(lb, l.code)) okL = true; setLanguage(okL ? std::wstring(lb) : detectLang()); }
    { wchar_t rd_[MAX_PATH] = {}; GetPrivateProfileStringW(L"General", L"recDir", L"", rd_, MAX_PATH, g_ini.c_str()); g_recDir = rd_[0] ? rd_ : g_docDir; }
    g_autoMin = (int)GetPrivateProfileIntW(L"General", L"memAuto", 0, g_ini.c_str()); g_memHist.clear();
    for (int i = 0; i < 20; i++) { wchar_t b[128]; GetPrivateProfileStringW(L"MemHist", W(L"m%d", i).c_str(), L"", b, 128, g_ini.c_str()); if (!b[0]) break; KeypadMem e; wchar_t* e1 = nullptr; e.hz = wcstod(b, &e1); if (e1 && *e1 == L'|') { e.mode = (int)wcstol(e1 + 1, &e1, 10); if (e1 && *e1 == L'|') e.t = _wcstoi64(e1 + 1, nullptr, 10); } if (e.hz > 0) { if (e.mode < 0 || e.mode >= M_COUNT) e.mode = M_USB; g_memHist.push_back(e); } }
    g_bands.clear();
    for (int i = 0; i < 400; i++) { wchar_t b[256]; GetPrivateProfileStringW(L"Bandes", W(L"b%d", i).c_str(), L"", b, 256, g_ini.c_str()); if (!b[0]) break;
        std::wstring t = b; std::vector<std::wstring> f; size_t q = 0; while (true) { size_t c = t.find(L'|', q); f.push_back(t.substr(q, c == std::wstring::npos ? std::wstring::npos : c - q)); if (c == std::wstring::npos) break; q = c + 1; }
        if (f.size() >= 6) { MgrBand m; m.name = f[0]; m.tune = wcstod(f[1].c_str(), nullptr); m.start = wcstod(f[2].c_str(), nullptr); m.stop = wcstod(f[3].c_str(), nullptr); m.mode = (int)wcstol(f[4].c_str(), nullptr, 10); m.step = (int)wcstol(f[5].c_str(), nullptr, 10); if (m.mode < 0 || m.mode >= M_COUNT) m.mode = M_USB;
            if (f.size() >= 8) { m.last = wcstod(f[6].c_str(), nullptr); m.lastMode = (int)wcstol(f[7].c_str(), nullptr, 10); if (m.lastMode < -1 || m.lastMode >= M_COUNT) m.lastMode = -1; }
            g_bands.push_back(m); } }
    if (g_bands.empty()) defaultBands();
    else if (ri(L"bandsV", 0) < 1) {   // 1.60 : nouvelles frequences d arrivee par defaut, seulement pour les bandes que l utilisateur n a pas modifiees
        struct Mg { const wchar_t* n; double s, e, oldT, newT; };
        static const Mg mg[] = { { L"160m", 1810000, 2000000, 1905000, 1840000 }, { L"60m", 5351500, 5366500, 5354000, 5360000 }, { L"40m", 7000000, 7200000, 7070000, 7103000 }, { L"30m", 10100000, 10150000, 10125000, 10120000 },
                                 { L"15m", 21000000, 21450000, 21225000, 21200000 }, { L"12m", 24890000, 24990000, 24940000, 24920000 }, { L"6m", 50000000, 52000000, 50500000, 50100000 }, { L"2m", 144000000, 146000000, 145600000, 145000000 } };
        for (auto& b : g_bands) { for (auto& m : mg) if (b.name == m.n && b.start == m.s && b.stop == m.e && b.tune == m.oldT) b.tune = m.newT;
            if (b.name == L"11m" && b.start == 25670000 && b.stop == 26100000 && b.tune == 25850000) { b.tune = 27555000; b.mode = M_USB; b.start = 27415000; b.stop = 27995000; b.step = 500; } }   // 1.62 : ancienne entree 11 m d origine (25,67-26,1) -> nouvelle valeur par defaut
        g_bands.erase(std::remove_if(g_bands.begin(), g_bands.end(), [](const MgrBand& b) { return b.name == L"CB" && b.start == 26565000 && b.stop == 27405000 && b.tune == 26965000; }), g_bands.end());
    }
    g_mems.clear();
    for (int i = 0; i < 500; i++) { wchar_t b[256]; GetPrivateProfileStringW(L"Memoires", W(L"m%d", i).c_str(), L"", b, 256, g_ini.c_str()); if (!b[0]) break;
        MemItem it; wchar_t* e1 = nullptr; it.f = wcstod(b, &e1); if (e1 && *e1 == L'|') { it.mode = (int)wcstol(e1 + 1, &e1, 10); if (it.mode >= 100) { it.mode -= 100; it.wfm = true; } if (it.mode < 0 || it.mode >= M_COUNT) it.mode = 1; if (e1 && *e1 == L'|') it.name = e1 + 1; } g_mems.push_back(it); }
    int md = (int)ri(L"mode", M_USB); if (md < 0 || md >= M_COUNT) md = M_USB;
    g_rx.mode = md; g_rx.bwLo = g_lohi[md][0]; g_rx.bwHi = g_lohi[md][1];
    if (md == M_FM && ri(L"wfm", 0) == 1) wfmSet(true);   // FM large memorisee
    if (g_rateCode < 1 || g_rateCode > (g_source == 2 ? 8 : 7)) g_rateCode = 2;
    g_rx.nbLevel = (float)g_nbLevel; g_rx.nrAmount = (float)g_nrAmount; g_rx.notchHz = (float)g_notchHz; g_rx.filterOrder = (int)g_filterOrder;
    g_rx.eqOn = g_eqOn; for (int k = 0; k < 10; k++) g_rx.eqDb[k] = (float)g_eq[k];
    g_dial = g_rxHz; g_tuneOff = 0; ifRecenter();
    g_rx.offsetHz = g_rxHz - g_lo - cwShift(); g_viewC = (g_zoom == 1) ? viewHome() : g_rxHz; updateMirror();
}

// ================= demarrage / arret =================
// 1.64 : mode mesure (variable COLIBRI_PERF=1) : temps passe par etape, ecrit toutes les 5 s dans perf.txt a cote des reglages
static double perfNow() { static LARGE_INTEGER f = {}; if (!f.QuadPart) QueryPerformanceFrequency(&f); LARGE_INTEGER c; QueryPerformanceCounter(&c); return (double)c.QuadPart * 1000.0 / f.QuadPart; }
static double g_perfMs[8] = {}; static long long g_perfRows[3] = {}; static double g_perfP[10] = {}; static double g_perfPt = 0; static void perfMark(int i) { double t = perfNow(); if (i >= 0) g_perfP[i] += t - g_perfPt; g_perfPt = t; } static std::atomic<long long> g_perfDspUs{0};
static DWORD WINAPI dspProc(LPVOID) {
    std::vector<float> tmp(8192);
    while (g_dspRun) {
        WaitForSingleObject(g_dspEv, 20);
        int a;
        while ((a = g_iq.avail()) >= 2) { int n = std::min(a & ~1, (int)tmp.size()); g_iq.pop(tmp.data(), n); double pt = perfNow(); g_rx.process(tmp.data(), n / 2); g_perfDspUs += (long long)((perfNow() - pt) * 1000.0); }
    }
    return 0;
}
static void stopRecordings();
static void stopAll() {
    stopRecordings(); remClientStop(); remFakeStop();
    devStop(); g_dspRun = false; if (g_dspThr) { SetEvent(g_dspEv); WaitForSingleObject(g_dspThr, 2000); CloseHandle(g_dspThr); g_dspThr = nullptr; }
    devClose(); g_aud.stop(); g_running = false; g_lastWide = false; g_specWideSrc = false; g_viewC = (g_zoom == 1) ? g_lo : g_rxHz; g_status = L"Arrêtée"; spRestore();
}
static void spRestore() { if (g_spActive) { g_spActive = false; g_ifMode = g_ifModeSaved; ifRecenter(); updateMirror(); } }
static void rx888Prep() {   // dossiers ou chercher SDDC_FX3.img : Documents\ColibrinanoLink (ecriture du telechargement) puis dossier du programme
    Rx888Device::fwDirs.clear(); if (!g_docDir.empty()) Rx888Device::fwDirs.push_back(g_docDir + L"\\");
    wchar_t b[MAX_PATH] = {}; GetModuleFileNameW(nullptr, b, MAX_PATH); std::wstring e = b; size_t k = e.find_last_of(L"\\/"); if (k != std::wstring::npos) Rx888Device::fwDirs.push_back(e.substr(0, k + 1));
}
static bool fileSigned(const std::wstring& path) {   // signature Authenticode valide (chaine de confiance Windows) ; ne dit pas qui a signe, le nom est a lire dans la fenetre de l'installateur
    WINTRUST_FILE_INFO fi = {}; fi.cbStruct = sizeof fi; fi.pcwszFilePath = path.c_str();
    WINTRUST_DATA wd = {}; wd.cbStruct = sizeof wd; wd.dwUIChoice = WTD_UI_NONE; wd.fdwRevocationChecks = WTD_REVOKE_NONE; wd.dwUnionChoice = WTD_CHOICE_FILE; wd.pFile = &fi; wd.dwStateAction = WTD_STATEACTION_VERIFY;
    GUID g = WINTRUST_ACTION_GENERIC_VERIFY_V2; LONG r = WinVerifyTrust(nullptr, &g, &wd); wd.dwStateAction = WTD_STATEACTION_CLOSE; WinVerifyTrust(nullptr, &g, &wd); return r == 0;
}
static void spHelp(const std::string& err) {   // SDRplay : l'API et son service viennent de l'installateur officiel (licence acceptee par l'utilisateur) ; rien n'est copie ni installe par ce logiciel
    static bool asked = false; if (asked) return;
    const wchar_t* m = nullptr;
    if (err.find("introuvable") != std::string::npos) m = L"L'API SDRplay n'est pas installée sur ce PC.\n\nElle n'est pas fournie avec ColibrinanoLink : il faut installer le pilote officiel « SDRplay API » (version 3.14 ou 3.15), qui installe aussi son service et vous fait accepter la licence de SDRplay.\n\nÉtapes : 1) ouvrir la page de téléchargement ci-dessous, 2) télécharger et installer « SDRplay API / Hardware Driver » (Windows), 3) brancher le RSP, 4) relancer la réception ici.\n\nOuvrir la page officielle (sdrplay.com) ?";
    else if (err.find("non prise en charge") != std::string::npos) m = L"La version de l'API SDRplay installée sur ce PC n'est pas prise en charge : il faut la 3.14 ou la 3.15.\n\nInstallez le pilote officiel « SDRplay API » (son installateur met à jour proprement le service de SDRplay), puis relancez la réception.\n\nOuvrir la page officielle (sdrplay.com) ?";
    else if (err.find("sdrplay_api_Open") != std::string::npos) m = L"Le service SDRplay ne répond pas.\n\nVérifiez que le pilote officiel « SDRplay API » est bien installé (c'est lui qui installe le service) ; un redémarrage du PC après l'installation est parfois nécessaire. Fermez aussi les autres logiciels qui utilisent le RSP (SDRuno, SDR Console…), qui peuvent bloquer le service.\n\nOuvrir la page officielle (sdrplay.com) ?";
    else if (err.find("aucun SDRplay") != std::string::npos) { asked = true; MessageBoxW(g_hwnd, trw(L"Aucun SDRplay libre n'a été trouvé.\n\nVérifiez que le RSP est branché (câble USB direct, sans hub), qu'aucun autre logiciel (SDRuno, SDR Console…) ne l'utilise, et que le pilote officiel « SDRplay API » est installé.").c_str(), L"SDRplay", MB_OK | MB_ICONINFORMATION); return; }
    if (!m) return; asked = true;
    if (MessageBoxW(g_hwnd, trw(m).c_str(), L"SDRplay", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    ShellExecuteW(nullptr, L"open", L"https://sdrplay.com/download/hardware-api-windows/", nullptr, nullptr, SW_SHOWNORMAL);   // page officielle de l'API pour Windows
    MessageBoxW(g_hwnd, trw(L"La page officielle s'ouvre dans votre navigateur.\n\n1) Cliquez sur « Download » (Windows, version 3.15) et attendez la fin du téléchargement : ColibrinanoLink le détecte tout seul (pendant 10 minutes) et vous propose alors de lancer l'installateur.\n2) Dans l'installateur de SDRplay : acceptez la licence, laissez-le installer le pilote et le service, puis redémarrez le PC si on vous le demande.\n3) Branchez le RSP et relancez la réception.").c_str(), L"SDRplay", MB_OK | MB_ICONINFORMATION);
    static std::atomic<bool> watching{false}; if (watching.exchange(true)) return;
    std::thread([] {   // surveille le dossier Téléchargements : installateur SDRplay (.exe dont le nom contient SDRplay et API) apparu apres l'ouverture de la page et completement ecrit
        FILETIME now; GetSystemTimeAsFileTime(&now); ULARGE_INTEGER u; u.LowPart = now.dwLowDateTime; u.HighPart = now.dwHighDateTime; u.QuadPart -= 120ULL * 10000000ULL; FILETIME since = { u.LowPart, u.HighPart };
        wchar_t up[MAX_PATH] = {}; GetEnvironmentVariableW(L"USERPROFILE", up, MAX_PATH); std::wstring dir = std::wstring(up) + L"\\Downloads\\", found; ULONGLONG lastSize = 0;
        for (int i = 0; i < 300 && found.empty(); i++) {   // 300 x 2 s = 10 minutes
            Sleep(2000); std::wstring best; FILETIME bt = since; ULONGLONG sz = 0;
            WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"*.exe").c_str(), &fd);
            if (h != INVALID_HANDLE_VALUE) { do { std::wstring n = fd.cFileName, uu = n; for (auto& c : uu) c = towupper(c); if (uu.find(L"SDRPLAY") != std::wstring::npos && uu.find(L"API") != std::wstring::npos && CompareFileTime(&fd.ftLastWriteTime, &bt) > 0) { bt = fd.ftLastWriteTime; best = n; sz = ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; } } while (FindNextFileW(h, &fd)); FindClose(h); }
            if (best.empty() || sz == 0) { lastSize = 0; continue; }
            HANDLE f = CreateFileW((dir + best).c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);   // verrou exclusif : echoue tant que le navigateur ecrit
            if (f == INVALID_HANDLE_VALUE) { lastSize = 0; continue; } CloseHandle(f);
            if (sz == lastSize) found = best; else lastSize = sz;   // taille stable sur 2 passes
        }
        watching = false;
        if (found.empty()) { MessageBoxW(nullptr, trw(L"Je n'ai pas vu arriver l'installateur SDRplay dans le dossier Téléchargements.\n\nQuand il est téléchargé, double-cliquez sur le fichier « SDRplay_RSP_API… .exe » : l'installateur officiel affiche la licence à accepter.").c_str(), L"SDRplay", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST); return; }
        if (!fileSigned(dir + found)) { MessageBoxW(nullptr, (trw(L"Le fichier trouvé n'a PAS de signature numérique valide, je ne le lance pas :\n") + dir + found + trw(L"\n\nRetéléchargez l'installateur depuis la page officielle de SDRplay (sdrplay.com).")).c_str(), L"SDRplay", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST); return; }
        if (MessageBoxW(nullptr, (trw(L"Installateur trouvé (signature numérique valide) :\n") + dir + found + trw(L"\n\nLe lancer maintenant ? L'installateur officiel de SDRplay s'ouvre (Windows peut demander l'autorisation administrateur) : c'est lui qui affiche la licence à accepter.")).c_str(), L"SDRplay", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) == IDYES) ShellExecuteW(nullptr, L"open", (dir + found).c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
    }).detach();
}
static void rtlHelp(const std::string& err) {   // bibliotheque absente : expliquer et proposer la page des binaires osmocom (rien n'est telecharge par le logiciel)
    if (err.find("rtlsdr.dll") == std::string::npos) return;
    if (MessageBoxW(g_hwnd, L"La source RTL-SDR a besoin de la bibliothèque rtlsdr.dll (version 32 bits, avec libusb-1.0.dll), qui n'est pas fournie avec ColibrinanoLink.\n\nCopiez ces deux fichiers à côté de ColibrinanoLink.exe (binaires osmocom « rtl-sdr », dossier x32). Le dongle doit avoir le pilote WinUSB (Zadig), comme pour SDR#.\n\nOuvrir la page des binaires osmocom dans le navigateur ?", L"RTL-SDR", MB_YESNO | MB_ICONQUESTION) == IDYES) ShellExecuteW(nullptr, L"open", L"https://ftp.osmocom.org/binaries/windows/rtl-sdr/", nullptr, nullptr, SW_SHOWNORMAL);
}
static bool rx888FwAsk(const std::string& err) {   // firmware absent : proposer le telechargement (depot public de son auteur, verifie par empreinte) ; true si telecharge
    if (err.find("SDDC_FX3.img") == std::string::npos) return false;
    if (MessageBoxW(g_hwnd, L"La carte RX888 attend son firmware (fichier SDDC_FX3.img), qui n'est pas fourni avec ColibrinanoLink.\n\nLe télécharger maintenant depuis le dépôt public de son auteur (github.com/ik1xpv/ExtIO_sddc, licence MIT) ?\nIl sera enregistré dans le dossier Documents\\ColibrinanoLink, vérifié, puis chargé seulement en mémoire de la carte (rien n'est écrit dedans).\n\nSinon, copiez vous-même SDDC_FX3.img à côté du programme.", L"RX888", MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    std::string e2; if (!Rx888Device::downloadFirmware(e2)) { MessageBoxW(g_hwnd, trMsg(widen(e2)).c_str(), L"RX888", MB_OK | MB_ICONWARNING); return false; }
    return true;
}
static bool g_fwRetry = false;
static bool rx888UsbRecover(const std::string& err);   // 1.55 : RX888 en echec USB au demarrage du PC (peripherique inconnu 0000:0002) : redemarrage du peripherique
static bool g_audReleased = false;   // sortie audio liberee pendant Mute (mode exclusif)
static void audioSyncMute();
static bool startAll();
static void rx8Tick() {   // une fois par seconde : mesure la charge du coeur de reception RX888 et, en mode adaptatif, allege ou rend de la performance
    if (g_source != 2 || !g_running) return; DWORD now = GetTickCount(); static DWORD lastApply = 0;
    double load = g_rx8.takeLoadPct(); if (load <= 0) return; g_rx8LoadNow = g_rx8LoadNow <= 0 ? load : g_rx8LoadNow * 0.6 + load * 0.4;
    if (g_rx8Load == 2) {
        double T = g_rx8Target;
        if (g_rx8LoadNow > T) { g_rx8Over++; g_rx8Under = 0; } else if (g_rx8LoadNow < T * 0.8) { g_rx8Under++; g_rx8Over = 0; } else g_rx8Over = g_rx8Under = 0;
        if (g_rx8Over >= 6) { g_rx8Over = 0;
            if (g_rx8Pref > 100e6 && !g_rx8Eco && rx8EcoOk(g_rxHz) && (int)(now - g_rx8Lock) >= 0) { g_rx8Eco = true; g_rx8EcoT = now; logEv(W(L"RX888 adaptive load: %.0f %% > target %.0f %% -> ADC clock lowered to 61.44 MHz", g_rx8LoadNow, T)); }
            else if (g_wideSkip < 3) { g_wideSkip++; logEv(W(L"RX888 adaptive load: %.0f %% > target %.0f %% -> wide spectrum refreshed 1 frame out of %d", g_rx8LoadNow, T, 1 + g_wideSkip)); } }
        if (g_rx8Under >= 10) { g_rx8Under = 0;
            if (g_wideSkip > 0) g_wideSkip--;
            else if (g_rx8Eco && g_rx8Pref > 100e6 && now - g_rx8EcoT > 120000 && g_rx8LoadNow * 2.0 < T * 0.85) { g_rx8Eco = false; g_rx8Lock = now + 600000; logEv(W(L"RX888 adaptive load: %.0f %% well under target %.0f %% -> back to the chosen ADC clock", g_rx8LoadNow, T)); } }
    } else g_wideSkip = 0;
    if (rx8Want() != Rx888Device::adcClk && now - lastApply > 5000) { lastApply = now; g_rx8LoadNow = 0; startAll(); }
}
static bool startAll() {
    std::string err; g_audReleased = false;
    stopAll(); if (g_source == 4) return remClientStart();   // 1.42 : client distant : pas de materiel, le son et le spectre viennent du serveur
    if (g_source == 2) Rx888Device::adcClk = rx8Want();
    if (g_source == 1) { g_ifModeSaved = g_ifMode; g_syncSaved = g_sync; g_ifMode = false; g_spActive = true; g_lastRadio = 0; g_lastRadioMode.clear(); g_sp.agc = g_spAgc; g_sp.lnaState = g_spLna; g_sp.gainReductionDb = g_spGr; }
    if (g_source == 5) g_rateCode = 1;   // KiwiSDR : IQ du KiwiSDR (~12 kHz) remis a 96 kHz
    if (g_source == 2 || g_source == 3 || g_source == 5 || (g_source == 0 && g_overs)) { g_ifModeSaved = g_ifMode; g_syncSaved = g_sync; g_ifMode = false; g_spActive = true; g_lastRadio = 0; g_lastRadioMode.clear(); rx888Prep(); }
    static bool fakeIq = false; { wchar_t fk[4] = {}; fakeIq = GetEnvironmentVariableW(L"COLIBRI_FAKEIQ", fk, 4) > 0 || (g_demoRx8 && g_source == 1); }   /* /demo : SDRplay simule (signal synthetique) pour voir ses reglages sans la cle */   // essais du mode distant : signal synthetique, aucun materiel
    if (!fakeIq && !devOpen(err)) { if (g_source == 1) logEv(L"SDRplay : " + widen(g_sp.lastInfo) + L" | " + widen(err)); if (g_source == 1) spHelp(err); if (g_source == 2) logEv(L"RX888 : " + widen(g_rx8.info) + L" | " + widen(err)); if (g_source == 3) logEv(L"RTL-SDR : " + widen(g_rtl.info) + L" | " + widen(err)); spRestore(); if (g_source == 3) rtlHelp(err); if (g_source == 2 && !g_fwRetry && (rx888FwAsk(err) || rx888UsbRecover(err))) { g_fwRetry = true; bool okR = startAll(); g_fwRetry = false; return okR; } g_status = g_source == 5 ? L"KiwiSDR : " + kiwiTr(err) : trw(L"Erreur clé : ") + trMsg(widen(err)); return false; }
    if (g_source == 1) logEv(L"SDRplay : " + widen(g_sp.lastInfo));
    if (g_source == 2) logEv(L"RX888 : " + widen(g_rx8.info));
    if (g_source == 3) logEv(L"RTL-SDR : " + widen(g_rtl.info));
    if (g_source == 5) logEv(L"KiwiSDR : " + widen(g_kiwi.info));
    if (g_source == 0) g_dev.setClockHz(g_clock);
    g_aud.devId = g_audioDev;
    if (!g_aud.start(&g_rx.audio, err, g_audioExcl)) { devClose(); spRestore(); g_status = trw(L"Erreur audio : ") + trMsg(widen(err)); return false; }
    g_rx.audioRate = g_aud.rate; g_rx.audio.clear();
    int framesPer = (int)(g_aud.periodMs * g_aud.rate / 1000.0 + 0.5);
    g_aud.cushionPeriods = g_aud.exclusiveMode ? 1.0 : 1.5;
    g_rx.audioFillTarget = framesPer / 2 + 70; g_aud.keepFrames = framesPer + 120; g_aud.dropAbove = framesPer * 3 + 300;
    g_rx.setInputRate(ColibriDevice::rateHz(g_rateCode));
    g_rx.offsetHz = g_rxHz - g_lo - cwShift(); updateMirror();
    if (!g_dspEv) g_dspEv = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    g_iq.clear(); g_iqCnt = 0; g_iqGapCur = 0.f; g_dspRun = true; g_dspThr = CreateThread(nullptr, 0, dspProc, nullptr, 0, nullptr); SetThreadPriority(g_dspThr, THREAD_PRIORITY_HIGHEST);
    devSetAtt(g_attDb);
    if (g_source == 2) g_rx8.enableWide(g_rx8Wide);
    if (fakeIq) remFakeStart(ColibriDevice::rateHz(g_rateCode));
    else if (!devStart(g_rateCode, hwLo(), [](const float* iq, int n) { float pk = 0.f; for (int i = 0; i < n * 2; i++) { float a = fabsf(iq[i]); if (a > pk) pk = a; } if (g_source == 2) pk = g_rx8.takeAdcPeak(); else if (g_source == 3) pk = g_rtl.takeAdcPeak(); float cur = g_adcPk.load(); cur = std::max(cur * 0.985f, pk); g_adcPk.store(cur); { static LARGE_INTEGER q0, qf; LARGE_INTEGER q; QueryPerformanceCounter(&q); if (!qf.QuadPart) QueryPerformanceFrequency(&qf); if (g_iqCnt.load() == 0) q0.QuadPart = 0; if (q0.QuadPart) { float gms = (float)((double)(q.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart); if (gms > 200.f) gms = 200.f; if (gms > g_iqGapCur.load()) g_iqGapCur = gms; } q0 = q; } g_iqCnt += (uint64_t)n; g_iq.push(iq, n * 2); SetEvent(g_dspEv); }, err)) {
        g_dspRun = false; g_aud.stop(); devClose(); spRestore(); g_status = g_source == 5 ? L"KiwiSDR : " + kiwiTr(err) : trw(L"Erreur démarrage : ") + trMsg(widen(err)); return false; }
    if (g_source == 2) updateMirror();
    if (g_source == 5) { g_zoom = 8; g_viewC = g_lo; }   // KiwiSDR : le spectre montre la bande IQ recue (environ 10 kHz)
    g_running = true; g_lastWide = wideOn(); if (g_lastWide) { g_zoom = 1; g_viewC = viewHome(); g_specWideSrc = false; logEv(W(L"RX888 wide-band mode ON (ADC clock %.0f Hz, view 0 - %.0f Hz, FFT %d bins)", Rx888Device::adcClk, Rx888Device::adcClk / 2.0, g_fftN)); } g_status = L"En marche"; g_runStart = GetTickCount(); g_baseSet = false; g_lostBase = 0;
    audioSyncMute();
    return true;
}
static void audioSyncMute() {   // Mute + mode exclusif : la carte son est rendue aux autres logiciels (Discord...), reprise au demute
    if (!g_running || !g_audioExcl) { g_audReleased = false; return; }
    bool m = g_rx.mute.load();
    if (m && !g_audReleased) { g_aud.stop(); g_audReleased = true; }
    else if (!m && g_audReleased) {
        std::string err; g_aud.devId = g_audioDev;
        if (g_aud.start(&g_rx.audio, err, g_audioExcl)) {
            g_rx.audioRate = g_aud.rate; g_rx.audio.clear(); int framesPer = (int)(g_aud.periodMs * g_aud.rate / 1000.0 + 0.5);
            g_aud.cushionPeriods = g_aud.exclusiveMode ? 1.0 : 1.5; g_rx.audioFillTarget = framesPer / 2 + 70; g_aud.keepFrames = framesPer + 120; g_aud.dropAbove = framesPer * 3 + 300;
            g_audReleased = false;
        } else g_status = trw(L"Audio : reprise impossible (") + trMsg(widen(err)) + L")";
    }
}

static void audioOnlyRestart() {   // « Latence mini » : seule la sortie audio est relancee (la carte RX888 / RTL-SDR garde son flux : plus de blocage de plusieurs secondes)
    std::string err; g_aud.stop(); g_aud.devId = g_audioDev;
    if (g_aud.start(&g_rx.audio, err, g_audioExcl)) {
        g_rx.audioRate = g_aud.rate; g_rx.audio.clear(); int framesPer = (int)(g_aud.periodMs * g_aud.rate / 1000.0 + 0.5);
        g_aud.cushionPeriods = g_aud.exclusiveMode ? 1.0 : 1.5; g_rx.audioFillTarget = framesPer / 2 + 70; g_aud.keepFrames = framesPer + 120; g_aud.dropAbove = framesPer * 3 + 300;
        g_audReleased = false;
    } else { g_status = trw(L"Erreur audio : ") + trMsg(widen(err)); g_audReleased = true; }
}

// ================= client HamRadioLink (protocole texte HRD, port 7809) =================
// Lecture de la frequence et du mode du poste ; ecriture seulement si "Piloter" est actif. Jamais d'emission.
static DWORD g_holdUntil = 0;
static bool hrlAsk(SOCKET s, const std::string& cmd, std::string& rep) {
    std::string c = cmd + "\r"; if (send(s, c.c_str(), (int)c.size(), 0) <= 0) return false;
    rep.clear(); char b[256]; DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < 900) {
        int n = recv(s, b, sizeof b, 0);
        if (n > 0) { rep.append(b, n); if (rep.find_first_of("\r\n") != std::string::npos) break; }
        else if (n == 0) return false; else { int e = WSAGetLastError(); if (e != WSAETIMEDOUT) return false; }
    }
    size_t e = rep.find_first_of("\r\n"); if (e != std::string::npos) rep.resize(e);
    return !rep.empty();
}
static DWORD WINAPI hrlProc(LPVOID) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    while (g_hrlRun) {
        if (g_rigWant || g_source == 4) { Sleep(150); continue; }   // client distant : le poste est pilote par le serveur ; une autre interface (CAT, OmniRig, TCI...) pilote le poste
        if (!g_hrlOn) { g_hrlConn = false; g_txOn = false; Sleep(200); continue; }
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_port = htons((u_short)g_hrlPort); inet_pton(AF_INET, g_hrlHost.c_str(), &a.sin_addr);
        DWORD to = 500; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&to, sizeof to); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char*)&to, sizeof to);
        BOOL nd = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&nd, sizeof nd);
        if (connect(s, (sockaddr*)&a, sizeof a) != 0) { closesocket(s); g_hrlConn = false; for (int i = 0; i < 100 && g_hrlRun && g_hrlOn; i++) Sleep(100); continue; }   // 1.44 : nouvel essai toutes les 10 s, sans message
        g_hrlConn = true; g_hrlBusy = true; int tick = 0; std::string rep; g_hrlNoMode2 = false;
        if (hrlAsk(s, "get dropdown-list Mode", rep) && rep != "ERROR") { std::vector<std::string> v; size_t q = 0; while (true) { size_t c = rep.find(',', q); v.push_back(rep.substr(q, c == std::string::npos ? std::string::npos : c - q)); if (c == std::string::npos) break; q = c + 1; } std::lock_guard<std::mutex> l(g_hrlMu); g_modeList = v; }
        while (g_hrlRun && g_hrlOn && !g_rigWant && g_source != 4) {
            long long sb = g_setFreqBReq.exchange(0);
            if (sb > 0) { char b[96]; sprintf_s(b, "set frequencies-hz %lld %lld", (long long)g_radioHz.load(), sb); if (!hrlAsk(s, b, rep)) break; g_holdUntil = GetTickCount() + 700; }
            long long sf = g_setFreqReq.exchange(0);
            if (sf > 0) { char b[64]; sprintf_s(b, "set frequency-hz %lld", sf); if (!hrlAsk(s, b, rep)) break; g_holdUntil = GetTickCount() + 700; }
            { int pr = g_pttReq.exchange(-1); if (pr >= 0) { if (!hrlAsk(s, pr ? "set button-select TX 1" : "set button-select TX 0", rep)) break; } }
            std::string smb; { std::lock_guard<std::mutex> l(g_hrlMu); smb = g_setModeBReq; g_setModeBReq.clear(); }
            if (!smb.empty()) { if (!hrlAsk(s, "set dropdown Mode2 " + smb, rep)) break; if (rep == "ERROR") g_hrlNoMode2 = true; g_holdUntil = GetTickCount() + 700; }
            std::string sm; { std::lock_guard<std::mutex> l(g_hrlMu); sm = g_setModeReq; g_setModeReq.clear(); }
            if (!sm.empty()) { if (!hrlAsk(s, "set dropdown Mode " + sm, rep)) break; g_holdUntil = GetTickCount() + 700; }
            if (!hrlAsk(s, "get frequencies", rep)) break;
            if (rep == "ERROR") { if (!hrlAsk(s, "get frequency", rep)) break; }
            { size_t d = rep.find('-', 1); long long fa = _atoi64(rep.c_str()), fb = (d == std::string::npos) ? fa : _atoi64(rep.c_str() + d + 1);
              if (fa >= 10000 && (long)(GetTickCount() - g_holdUntil) > 0) { g_radioHz = fa; if (fb >= 10000) g_radioHzB = fb; } }
            if (hrlAsk(s, "get button-select TX", rep)) g_txOn = (rep == "1"); else break;
            if ((tick % 5) == 2 && !g_hrlNoMode2.load()) { if (!hrlAsk(s, "get dropdown-text Mode2", rep)) break; if (rep == "ERROR") g_hrlNoMode2 = true; else { size_t c = rep.find(':'); std::lock_guard<std::mutex> l(g_hrlMu); g_radioModeB = (c == std::string::npos) ? rep : rep.substr(c + 1); } }
            if ((tick % 100) == 7) g_hrlNoMode2 = false;     // reessaie Mode2 de temps en temps (HamRadioLink mis a jour entre-temps)
            if ((tick++ % 5) == 0) { if (!hrlAsk(s, "get dropdown-text Mode", rep)) break; size_t c = rep.find(':'); std::lock_guard<std::mutex> l(g_hrlMu); g_radioMode = (c == std::string::npos) ? rep : rep.substr(c + 1); }
            { bool okf = true; for (int q = 0; q < 4 && okf && g_hrlRun && g_hrlOn; q++) {   // la frequence du poste est relue plus souvent : le spectre fixe se recale plus vite apres un accord
                  Sleep(12); if (!hrlAsk(s, "get frequencies", rep)) { okf = false; break; }
                  if (rep != "ERROR") { size_t d = rep.find('-', 1); long long fa = _atoi64(rep.c_str()), fb = (d == std::string::npos) ? fa : _atoi64(rep.c_str() + d + 1); if (fa >= 10000 && (long)(GetTickCount() - g_holdUntil) > 0) { g_radioHz = fa; if (fb >= 10000) g_radioHzB = fb; } } }
              if (!okf) break; }
        }
        closesocket(s); g_hrlConn = false; g_txOn = false; g_hrlBusy = false; Sleep(500);
    }
    return 0;
}
#include "rigconn.inc"
// renvoie le mode interne et le drapeau "bande laterale basse" d'apres le libelle du poste
static int mapMode(std::string s, bool& lower) {
    for (auto& ch : s) ch = (char)toupper((unsigned char)ch);
    lower = false; if (s.empty()) return -1;
    bool low = s.find("LSB") != std::string::npos || s.find("-L") != std::string::npos || (s.size() >= 2 && s.compare(s.size() - 2, 2, "_L") == 0);
    if (s.find("FM") != std::string::npos) return M_FM;
    if (s.rfind("AM", 0) == 0) return M_AM;
    if (s.find("CW") != std::string::npos) { lower = low || s.find("-R") != std::string::npos; return M_CW; }
    if (s.find("RTTY") != std::string::npos || s.find("PKT") != std::string::npos || s.find("DATA") != std::string::npos || s.find("DIG") != std::string::npos || s.find("FSK") != std::string::npos || s.find("PSK") != std::string::npos) { lower = low; return M_DIG; }
    if (s.find("LSB") != std::string::npos) { lower = true; return M_LSB; }
    if (s.find("USB") != std::string::npos) return M_USB;
    return -1;
}
static void layoutAll();
static double g_ui = 1.0;   // echelle d affichage (<1 quand la fenetre est plus petite que la taille de base : tout est reduit proportionnellement)
static void ctsC(HWND hw, POINT* pp) { pp->x = (LONG)(pp->x * g_ui + 0.5); pp->y = (LONG)(pp->y * g_ui + 0.5); ClientToScreen(hw, pp); }
static void applyRadioState() {
    g_rx.txMute = g_muteOnTx && g_hrlConn && g_txOn;
    { static DWORD tRx = 0; bool tx = g_hrlConn && g_txOn.load(); if (tx) tRx = GetTickCount(); g_rx.agcHold = g_agcTxFreeze && (tx || (tRx && GetTickCount() - tRx < 1000)); }   // 1.52 : CAG auto figee pendant l emission et 1 s apres
    if (!g_hrlConn || g_drag == 1) return;
    if (g_syncNoTx) { static DWORD tEnd = 0; static bool was = false; if (g_txOn.load()) { was = true; tEnd = GetTickCount(); return; } if (was && GetTickCount() - tEnd < 1500) return; was = false; }   // relais / split / satellite : ni frequence ni mode du poste pendant l'emission (+ 1,5 s)
    long long fa = g_radioHz, fb = g_radioHzB; if (fb < 10000) fb = fa;
    if (fa > 0 && (fa != g_lastRadio || fb != g_lastRadioB)) {
        g_lastRadio = fa; g_lastRadioB = fb;
        double want = g_vfoB ? (double)fb : (double)fa, fs0 = ColibriDevice::rateHz(g_rateCode);   // frequence d'accord suivie : VFO A ou VFO B du poste
        if (!g_sync) {   // Sync coupe : l'axe suit le poste (pour rester juste) mais l'accord reste ou il est
            if (g_ifMode) { double keep = g_rxHz; g_dial = (double)fa; g_tuneOff = keep - g_dial; if (fabs(g_dial + g_tuneOff - (g_dial - ifAxisOff())) > 0.40 * fs0) g_tuneOff = 0; ifRecenter(); updateMirror(); }
        }
        else if (g_ifMode) { g_dial = (double)fa; g_tuneOff = clampf(want - fa, -0.36 * fs0, 0.36 * fs0); ifRecenter(); updateMirror(); }   // l'axe est ancre sur le VFO A (sortie FI du poste)
        else { setLo(want); setRx(want); }
    }
    std::string md; { std::lock_guard<std::mutex> l(g_hrlMu); md = g_radioMode; if (g_vfoB && !g_radioModeB.empty()) md = g_radioModeB; }   // VFO B : mode du VFO B si HamRadioLink le fournit
    if (md != g_lastRadioMode) { g_lastRadioMode = md; if (!g_sync || g_syncNoMode) return; bool lower; int k = mapMode(md, lower); if (k >= 0) { g_radioLower = lower; { std::string u = md; for (auto& ch : u) ch = (char)toupper((unsigned char)ch); g_modeAlt[g_vfoB ? 1 : 0] = u.find("-R") != std::string::npos || u.find("-L") != std::string::npos || u.find("FM-N") != std::string::npos || u.find("AM-N") != std::string::npos || (k == M_DIG && u.find("LSB") != std::string::npos); } if (k != g_rx.mode.load()) { applyMode(k); layoutAll(); } else ifRecenter(); } }
}
static void radioSetMode(int m, bool alt = false);
static std::string radioModeName(int m, bool alt = false) {   // nom de mode accepte par le poste (FT-2000 : CW, CW-R, PKT-U, PKT-L ; FTdx10 : CW-U, CW-L, DATA-U, DATA-L)
    static const char* cand[M_COUNT][8] = { { "LSB", "" }, { "USB", "" }, { "CW", "CW-U", "CW-USB", "" }, { "PKT-U", "DATA-U", "DATA-USB", "USB-D", "RTTY-USB", "USB", "" }, { "AM", "" }, { "AM", "" }, { "FM", "" } };
    static const char* altc[M_COUNT][8] = { { "LSB", "" }, { "USB", "" }, { "CW-R", "CW-L", "CW-LSB", "CWR", "" }, { "PKT-L", "DATA-L", "DATA-LSB", "LSB-D", "RTTY-LSB", "LSB", "" }, { "AM-N", "AM", "" }, { "AM-N", "AM", "" }, { "FM-N", "FM", "" } };
    const char* const* c = alt ? altc[m] : cand[m];
    std::vector<std::string> lst; { std::lock_guard<std::mutex> l(g_hrlMu); lst = g_modeList; }
    for (int i = 0; i < 8 && c[i][0]; i++) for (auto& n : lst) { std::string a2 = n, b2 = c[i]; for (auto& ch : a2) ch = (char)toupper((unsigned char)ch); if (a2 == b2) return n; }
    return c[0];
}


static void radioSetMode(int m, bool alt) {   // mode du VFO choisi (A : « Mode », B : « Mode2 » ; Sync et Piloter requis)
    if (g_source == 4 || !(g_sync && g_hrlCtl && g_hrlConn)) return;   // client distant : le serveur commande le poste
    std::string nm = radioModeName(m, alt);
    std::lock_guard<std::mutex> l(g_hrlMu); if (g_vfoB) g_setModeBReq = nm; else g_setModeReq = nm;
}
// ---- listes deroulantes comme HDSDR ----
static double volOutNowDb() { double in = g_rx.volInDb.load(); if (in <= -150.0) return -999.0; return in + (g_rx.volAuto.load() ? (double)g_rx.volAutoDb.load() : 20.0 * log10(std::max(1e-6, (double)g_rx.volume.load() * g_rx.volume.load() * 4.0))); }   // 1.61 : niveau d ecoute actuel (dBFS), -999 = pas encore mesure
static void volAutoOn() { double o = volOutNowDb(); if (o > -900.0) g_rx.volAutoTgt = (float)clampf(std::floor(o * 10.0 + 0.5) / 10.0, -40, -3); g_rx.volAuto = true; }   // 1.61 : en passant en Auto, le niveau d ecoute du moment devient la cible (pas de changement de volume)
static double volShown() { if (!g_rx.volAuto.load()) return (double)g_rx.volume.load(); return clampf(sqrt(pow(10.0, g_rx.volAutoDb.load() / 20.0) / 4.0), 0.0, 1.0); }   // 1.61 : volume v -> gain v*v*4
static int bandIdxOf(double f) {   // bande la plus etroite qui contient f (-1 : aucune)
    int best = -1; double bw = 1e18; for (size_t i = 0; i < g_bands.size(); i++) if (f >= g_bands[i].start && f <= g_bands[i].stop && g_bands[i].stop - g_bands[i].start < bw) { bw = g_bands[i].stop - g_bands[i].start; best = (int)i; }
    return best;
}
static std::wstring bandName(double f) { int i = bandIdxOf(f); return i >= 0 ? g_bands[i].name : L""; }
static void bandTrack() { int i = bandIdxOf(g_rxHz); if (i >= 0) { g_bands[i].last = g_rxHz; g_bands[i].lastMode = g_rx.mode.load(); } }
static std::wstring stepName() { if (g_step >= 1000 && g_step % 1000) { wchar_t b[32]; int k = g_step / 1000, c = (int)floor((g_step % 1000) / 10.0 + 0.5); if (c % 10) swprintf(b, 32, L"%d,%02d kHz", k, c); else swprintf(b, 32, L"%d,%d kHz", k, c / 10); return b; } if (g_step >= 1000000) return W(L"%d MHz", g_step / 1000000); if (g_step >= 1000) return W(L"%d kHz", g_step / 1000); return W(L"%d Hz", g_step); }
static void setBand(const MgrBand& bd, bool keep = false) {   // keep : deja dans la bande, la frequence et le mode ne changent pas, seul le spectre est recale
    if (!keep) { applyMode(bd.mode); layoutAll(); if (bd.step >= 1) g_step = bd.step;
    radioSetMode(bd.mode); }
    bool wBase = g_rx8Wide && g_source == 2 && g_running && g_rx8.wideEnabled();
    double fs = (wBase && bd.tune < Rx888Device::adcClk / 2.0) ? Rx888Device::adcClk / 2.0 : (double)ColibriDevice::rateHz(g_rateCode), bw = bd.stop - bd.start, mid = 0.5 * (bd.start + bd.stop);
    if (bw > 1000 && bw < fs && !g_ifMode && !g_loLock && g_source != 5) setLo(mid);      // sans poste : la cle se centre sur la bande
    if (!keep) userTune(bd.tune);
    wideSync(); fs = viewFs();
    if (bw > 1000 && g_source != 5) {      // le spectre affiche la bande entiere (ou le plus large possible si la cle ne la couvre pas)
        g_specFixed = true;
        double mg = (bd.name == L"11m" ? 5000.0 : 3000.0);   // 1.50 : 3 kHz de marge de chaque cote de la bande (40 m : 6,997 a 7,203 MHz) ; 1.63 : 11 m = 5 kHz (27,410 a 28,000 MHz)
        if (!wideOn() && (g_source == 0 || g_source == 1 || g_source == 3)) {   // 1.63 : cadence relevee si la bande + marges ne tient pas dans l affichage (mode FI : le centre reste sur le poste)
            double need = (g_ifMode || g_loLock) ? 2.0 * std::max(g_lo - (bd.start - mg), (bd.stop + mg) - g_lo) : bw + 2 * mg;
            int base = g_rateBand ? g_rateBand : g_rateCode, tgt = base;
            while (tgt < 7 && ColibriDevice::rateHz(tgt) < need) tgt++;
            g_rateBand = (tgt != base) ? base : 0; g_rateBandLo = bd.start; g_rateBandHi = bd.stop;
            if (tgt != g_rateCode) { g_rateCode = tgt; if (g_running) { double rx0 = g_rxHz, lo0 = g_lo; startAll(); if (!g_ifMode && g_rxHz != rx0) { if (!g_loLock) setLo(lo0); setRx(rx0); } } if (!g_ifMode && !g_loLock && g_source != 5) setLo(mid); logEv(W(L"Bande %s : cadence %d kHz", bd.name.c_str(), ColibriDevice::rateHz(tgt) / 1000)); }
            fs = viewFs();
        }
        double bwv = bw + 2 * mg;
        if (bwv >= fs) { g_zoom = 1; g_viewC = viewHome(); }
        else { g_zoom = clampf(fs / bwv, 1.0, 512.0); double span = fs / g_zoom, lim = std::max(0.0, 0.5 * (fs - span)); g_viewC = clampf(mid, viewHome() - lim, viewHome() + lim); }
        g_status = W(L"Spectre : bande %s (%.3f à %.3f MHz)", bd.name.c_str(), bd.start / 1e6, bd.stop / 1e6);
    }
}
static void setBandIdx(int i) {   // 1.60 : deja sur la bande = spectre recale seulement ; sinon derniere frequence et dernier mode utilises sur la bande (frequence par defaut sinon)
    if (i < 0 || i >= (int)g_bands.size()) return;
    if (g_rxHz >= g_bands[i].start && g_rxHz <= g_bands[i].stop) { setBand(g_bands[i], true); return; }
    bandTrack(); MgrBand d = g_bands[i];
    if (d.last > 0 && d.last >= d.start && d.last <= d.stop) { d.tune = d.last; if (d.lastMode >= 0 && d.lastMode < M_COUNT) d.mode = d.lastMode; }
    setBand(d);
}
// Menu ouvert vers le haut, juste au-dessus de la touche r (en dessous seulement si la place manque)
static int popupUp(HMENU mn, HWND h, const RECT& r) { POINT a = { r.left, r.top }, b = { r.right, r.bottom }; ctsC(h, &a); ctsC(h, &b); TPMPARAMS t = { sizeof t, { a.x, a.y, b.x, b.y } }; int c = (int)TrackPopupMenuEx(mn, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_VERTICAL, a.x, a.y, h, &t); DestroyMenu(mn); return c; }
static int popupAt(HMENU mn, int px, int py) { int c = (int)TrackPopupMenu(mn, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, px, py, 0, g_hwnd, nullptr); DestroyMenu(mn); return c; }
static void menuBands(int px, int py) { HMENU mn = CreatePopupMenu(); for (int i = 0; i < (int)g_bands.size(); i++) AppendMenuW(mn, MF_STRING | ((i % 28 == 27) ? MF_MENUBARBREAK : 0), 1000 + i, g_bands[i].name.c_str()); int c = popupAt(mn, px, py); if (c >= 1000) setBandIdx(c - 1000); }
static void menuStep(int px, int py) {
    HMENU mn = CreatePopupMenu(); const int n = (int)(sizeof(STEPS) / sizeof(STEPS[0])); int keep = g_step; std::vector<std::wstring> nm(n); for (int i = 0; i < n; i++) { g_step = STEPS[i]; nm[i] = stepName(); } g_step = keep;
    for (int i = 0; i < n; i++) AppendMenuW(mn, MF_STRING | (STEPS[i] == g_step ? MF_CHECKED : 0), 1000 + i, nm[i].c_str()); int c = popupAt(mn, px, py); if (c >= 1000) g_step = STEPS[c - 1000]; }
static void menuFft(int px, int py, bool af) {
    static const int RF[] = { 256, 1024, 4096, 16384, 32768, 65536, 131072, 262144 }, AF[] = { 256, 1024, 2048, 4096, 8192, 16384, 32768 }; const int* v = af ? AF : RF; int n = af ? 7 : 8; int cur = af ? g_afN : g_fftN;
    HMENU mn = CreatePopupMenu(); for (int i = 0; i < n; i++) { double rbw = af ? (double)g_aud.rate / v[i] : (double)ColibriDevice::rateHz(g_rateCode) / v[i]; AppendMenuW(mn, MF_STRING | (v[i] == cur ? MF_CHECKED : 0), 1000 + i, W(L"%d points — RBW %.1f Hz", v[i], rbw).c_str()); }
    int c = popupAt(mn, px, py); if (c >= 1000) { if (af) { g_afN = v[c - 1000]; applyAfFft(); } else { g_fftN = v[c - 1000]; applyFft(); } }
}
static void menuAgc(int px, int py) { static const wchar_t* nm[] = { L"AGC arrêt", L"AGC rapide", L"AGC moyen", L"AGC lent" };
    HMENU mn = CreatePopupMenu(); for (int i = 0; i < 4; i++) AppendMenuW(mn, MF_STRING | (i == g_agcSel ? MF_CHECKED : 0), 1000 + i, nm[i]); int c = popupAt(mn, px, py); if (c >= 1000) { agcSetSel(c - 1000); } }

// ================= spectres et cascades =================

static Fft g_fft(g_fftN), g_afft(g_afN);
static std::vector<float> g_sm(g_fftN, -140.f), g_win(g_fftN), g_awin(g_afN), g_asm(g_afN / 2, -140.f);
static float g_winSum = 1, g_awinSum = 1;
static double g_enbw = 1.5, g_aenbw = 1.5;   // type de fenetre FFT, largeur de bruit equivalente (en cases)
static const wchar_t* const WIN_NAMES[11] = { L"Rectangulaire (aucune fenêtre) — lobes −13 dB", L"Hann (défaut) — lobes −31 dB", L"Hamming — lobes −43 dB", L"Blackman — lobes −58 dB", L"Nuttall (4 termes) — lobes −93 dB",
    L"Blackman-Harris (4 termes) — lobes −92 dB", L"Blackman-Nuttall — lobes −98 dB", L"Kaiser β = 9 — lobes −80 dB", L"Kaiser β = 14 — lobes −120 dB (très haute précision)", L"Flat-top — niveau exact des raies", L"Gauss — sans rebonds, raies larges" };
static double besselI0(double x) { double s = 1, t = 1; for (int k = 1; k < 60; k++) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; if (t < 1e-14 * s) break; } return s; }
static void makeWindow(std::vector<float>& w, int N, double& sum, double& enbw) {
    static const double C[11][5] = { { 1, 0, 0, 0, 0 }, { 0.5, 0.5, 0, 0, 0 }, { 0.54, 0.46, 0, 0, 0 }, { 0.42, 0.5, 0.08, 0, 0 }, { 0.355768, 0.487396, 0.144232, 0.012604, 0 },
        { 0.35875, 0.48829, 0.14128, 0.01168, 0 }, { 0.3635819, 0.4891775, 0.1365995, 0.0106411, 0 }, { 0 }, { 0 }, { 0.21557895, 0.41663158, 0.277263158, 0.083578947, 0.006947368 }, { 0 } };
    int t = (g_winType < 0 || g_winType > 10) ? 1 : g_winType; w.assign(N, 1.f); double s1 = 0, s2 = 0; double den = (N > 1) ? (double)(N - 1) : 1.0;
    for (int i = 0; i < N; i++) { double v;
        if (t == 7 || t == 8) { double b = (t == 7) ? 9.0 : 14.0, r = 2.0 * i / den - 1.0; v = besselI0(b * sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(b); }
        else if (t == 10) { double r = (i - den / 2.0) / (0.4 * den / 2.0); v = exp(-0.5 * r * r); }
        else { v = 0; for (int k = 0; k < 5; k++) v += ((k & 1) ? -1.0 : 1.0) * C[t][k] * cos(2.0 * PI * k * i / den); }
        w[i] = (float)v; s1 += v; s2 += v * v; }
    sum = s1; enbw = s1 != 0 ? N * s2 / (s1 * s1) : 1.0;
}
static std::vector<uint32_t> g_wf, g_afwf, g_specBuf, g_grad;       // cascades RF et AF (BGRA), spectre en DIB
static int wfShow(int sec) { if (g_utc || sec < 0) return sec; SYSTEMTIME u, l; GetSystemTime(&u); GetLocalTime(&l); int d = (l.wHour * 3600 + l.wMinute * 60 + l.wSecond) - (u.wHour * 3600 + u.wMinute * 60 + u.wSecond); return ((sec + d) % 86400 + 86400) % 86400; }   // heure affichee (UTC ou locale) d une ligne memorisee en UTC
static std::vector<int> g_wfStamp;                                 // seconde du jour de chaque ligne de la cascade RF
static int g_wfW = 0, g_wfH = 0, g_afW = 0, g_afH = 0;
static uint32_t g_pal[256];
static std::vector<float> g_peak(g_fftN, -200.f);
static std::vector<float> g_line, g_afLine; static DWORD g_lastRow = 0, g_lastAfRow = 0;
static std::vector<std::complex<float>> g_buf(g_fftN), g_abuf(g_afN); static std::vector<float> g_asnap(g_afN);

static void buildPal() {      // palette de la cascade (selection g_palSel)
    struct St { double p; int r, g, b; };
    static const std::vector<St> P[8] = {
        { {0.00, 0, 0, 40}, {0.20, 0, 8, 120}, {0.40, 10, 60, 200}, {0.55, 0, 170, 220}, {0.68, 20, 205, 70}, {0.80, 245, 200, 0}, {0.92, 235, 50, 0}, {1.0, 255, 255, 255} },
        { {0.00, 0, 0, 64}, {0.20, 0, 0, 255}, {0.40, 0, 255, 255}, {0.60, 0, 255, 0}, {0.80, 255, 255, 0}, {1.0, 255, 0, 0} },
        { {0.00, 0, 0, 0}, {0.35, 160, 0, 0}, {0.70, 255, 170, 0}, {1.0, 255, 255, 255} },
        { {0.00, 0, 0, 0}, {1.0, 255, 255, 255} },
        { {0.00, 0, 10, 0}, {0.50, 0, 140, 20}, {1.0, 190, 255, 190} },
        { {0.00, 0, 0, 30}, {0.40, 0, 60, 150}, {0.75, 0, 200, 230}, {1.0, 255, 255, 255} },
        { {0.00, 13, 8, 135}, {0.30, 126, 3, 168}, {0.60, 204, 71, 120}, {0.85, 248, 149, 64}, {1.0, 240, 249, 33} },
        { {0.00, 10, 4, 0}, {0.50, 170, 80, 0}, {1.0, 255, 220, 120} } };
    const std::vector<St>& S = P[(g_palSel >= 0 && g_palSel < 8) ? g_palSel : 0];
    for (int i = 0; i < 256; i++) {
        double t = i / 255.0; size_t k = 0; while (k + 2 < S.size() && t > S[k + 1].p) k++;
        double u = (t - S[k].p) / (S[k + 1].p - S[k].p); if (u < 0) u = 0; if (u > 1) u = 1;
        double r = S[k].r + u * (S[k + 1].r - S[k].r), g = S[k].g + u * (S[k + 1].g - S[k].g), b = S[k].b + u * (S[k + 1].b - S[k].b);
        g_pal[i] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }
}
static void buildPalette() {
    buildPal();
    { double sm, en; makeWindow(g_win, g_fftN, sm, en); g_winSum = (float)sm; g_enbw = en; makeWindow(g_awin, g_afN, sm, en); g_awinSum = (float)sm; g_aenbw = en; }
    for (int i = 0; i < g_fftN; i++) g_peak[i] = -200;
}
static double afSpan() { return 10000.0 / g_afZoom; }   // zoom 1 = 10 kHz affiches ; jusqu'a 750 Hz (zoom 13,3)
static void applyFft() {
    g_fft.init(g_fftN); { double sm, en; makeWindow(g_win, g_fftN, sm, en); g_winSum = (float)sm; g_enbw = en; }
    g_sm.assign(g_fftN, -140.f); g_peak.assign(g_fftN, -200.f); g_buf.assign(g_fftN, std::complex<float>(0, 0));
}
static void applyAfFft() {
    g_afft.init(g_afN); { double sm, en; makeWindow(g_awin, g_afN, sm, en); g_awinSum = (float)sm; g_aenbw = en; }
    g_asm.assign(g_afN / 2, -140.f); g_abuf.assign(g_afN, std::complex<float>(0, 0)); g_asnap.assign(g_afN, 0.f);
}
static int g_smoothFrames = 0;   // images pendant lesquelles l affichage est lisse dans le temps apres un accord
static int g_avgBoost = 0;   // images pendant lesquelles la moyenne est remplacee (apres un accord : evite que de vieilles mesures mal placees restent)
static void wideSync() {   // l'affichage change de mode (HF direct <-> VHF/UHF) : vue entiere, moyennes remises a zero
    bool w = wideOn(); if (w == g_lastWide) return; g_lastWide = w; g_zoom = 1; g_specWideSrc = false; g_viewC = viewHome(); g_avgBoost = 4; g_smoothFrames = 10; std::fill(g_peak.begin(), g_peak.end(), -200.f);
}
static void shiftSpecBins(double dBins) {   // le contenu a la frequence f passe de la case b a la case b - d : on decale la moyenne et le maintien des cretes pour que le spectre reste en place
    g_avgBoost = 4; g_smoothFrames = 22; int d = (int)llround(dBins); if (d == 0 || g_sm.empty() || g_peak.size() != g_sm.size()) return; int n = (int)g_sm.size(); if (abs(d) >= n) { std::fill(g_sm.begin(), g_sm.end(), -140.f); std::fill(g_peak.begin(), g_peak.end(), -200.f); return; }
    std::vector<float> a(n), b(n);
    for (int i = 0; i < n; i++) { int j = i + d; if (j >= 0 && j < n) { a[i] = g_sm[j]; b[i] = g_peak[j]; } else { a[i] = -140.f; b[i] = -200.f; } }
    g_sm.swap(a); g_peak.swap(b);
}
static double binOf(double f) { double fs = srcFs(); return ((f - srcLo()) / fs + 0.5) * g_fftN; }
static double xToFreq(int x) { double fs = viewFs(); double span = fs / g_zoom; int W_ = R_spec.right - R_spec.left; return g_viewC - span / 2 + (double)(x - R_spec.left) / W_ * span; }
static int freqToX(double f) { double fs = viewFs(); double span = fs / g_zoom; int W_ = R_spec.right - R_spec.left; return R_spec.left + (int)((f - (g_viewC - span / 2)) / span * W_); }

static void pushRow(std::vector<uint32_t>& img, int W_, int H_, const float* line, float ref, float range) {
    if (H_ < 1) return;
    uint32_t* nr = &img[0];
    if (g_wfUp) { if (H_ > 1) memmove(&img[0], &img[W_], sizeof(uint32_t) * (size_t)W_ * (H_ - 1)); nr = &img[(size_t)W_ * (H_ - 1)]; }
    else if (H_ > 1) memmove(&img[W_], &img[0], sizeof(uint32_t) * (size_t)W_ * (H_ - 1));
    for (int x = 0; x < W_; x++) { double t = (line[x] - (ref - range)) / range; nr[x] = g_pal[(int)clampf(t * 255, 0, 255)]; }
}

static void dumpPeaks(const wchar_t* path) {
    FILE* f = _wfopen(path, L"w"); if (!f) return;
    double fs = ColibriDevice::rateHz(g_rateCode); int N = g_fftN;
    fprintf(f, "g_lo=%.1f g_dial=%.1f g_rxHz=%.1f radioA=%lld radioB=%lld mode=%d fs=%.0f N=%d ifShift=%.1f mirror=%d ifAxisOff=%.1f\n", g_lo, g_dial, g_rxHz, (long long)g_radioHz.load(), (long long)g_radioHzB.load(), g_rx.mode.load(), fs, N, g_rx.ifShift.load(), g_rx.invert ? 1 : 0, ifAxisOff());
    for (int k = 50; k < N / 2 * 2 - 50; k++) {
        float v = g_sm[k]; if (!(v >= g_sm[k - 1] && v > g_sm[k + 1] && v >= g_sm[k - 2] && v > g_sm[k + 2])) continue;
        double fr = g_lo + ((double)k / N - 0.5) * fs; if (fabs(fr - g_lo) > 0.42 * fs) continue;
        std::vector<float> nb; for (int d = 6; d <= 30; d++) { nb.push_back(g_sm[k - d]); nb.push_back(g_sm[k + d]); } std::sort(nb.begin(), nb.end()); float med = nb[nb.size() / 2];
        if (v - med < 18.f) continue;
        double a = g_sm[k - 1], b = v, c = g_sm[k + 1], den = a - 2 * b + c, dl = fabs(den) > 1e-9 ? 0.5 * (a - c) / den : 0.0; fr = g_lo + (((double)k + dl) / N - 0.5) * fs;
        fprintf(f, "%.1f %.1f %.1f\n", fr, v, v - med);
    }
    fclose(f);
}
// ---- Mesure de l IMD3 sur le spectre recu (bouton IMD3) : spectre instantane accumule pendant 8 a 50 s ----
struct ImdTest {
    bool active = false; DWORD t0 = 0, lastEval = 0; int type = 0, N0 = 0, b0 = 0, b1 = 0, i0 = 0, i1 = 0, i2 = 0, i3 = 0; double f1 = 0, f2 = 0, lo0 = 0, fs0 = 0, att0 = 0; float adcMax = 0.f;
    std::vector<double> sum; std::vector<float> ps, pl, pu; std::vector<double> hist; std::wstring status, result; int phase = 0, calTry = 0; DWORD tPh = 0; double attPrev = 0, prog = 0, stab = 0, conf = 0, bestConf = -1, bestT = 0; std::wstring bestTxt, gainNote; bool attAutoPrev = false, agcAutoPrev = false, saved = false;
};
static ImdTest g_imd; static std::vector<float> g_inst;
static int g_imdType = 0; static double g_imdKhz1 = 0, g_imdKhz2 = 0;
static double imdFreqOfBin(const ImdTest& T, int k) { return T.lo0 + ((double)k / T.N0 - 0.5) * T.fs0; }
static int imdBinOf(const ImdTest& T, double f) { return (int)floor((f - T.lo0) / T.fs0 * T.N0 + T.N0 / 2.0); }
// Calcul du resultat a partir de ce qui est accumule. Renvoie false tant que rien de fiable n est disponible (txt = explication).
static bool imdCompute(const ImdTest& T, double& imdOut, std::wstring& txt, double* conf = nullptr) {
    const double bw = T.fs0 / T.N0; size_t F = T.ps.size(); txt.clear(); if (F < 30) return false;
    int nb = T.b1 - T.b0 + 1; std::vector<double> avg(nb); for (int k = 0; k < nb; k++) avg[k] = T.sum[k] / (double)F;
    std::vector<double> srt(avg); std::nth_element(srt.begin(), srt.begin() + srt.size() / 5, srt.end()); double flo = srt[srt.size() / 5];   // plancher : 20e centile du spectre moyen
    double adcDb = 20.0 * log10((double)T.adcMax + 1e-9);
    std::wstring warn; if (adcDb > -3.0) warn = W(L"ATTENTION : convertisseur proche de la saturation (%.1f dBFS), ajoutez de l'atténuation (Gain).", adcDb);
    if (T.type == 1) {   // ---- deux tons : pics etroits aux frequences exactes ; les voisins hors tolerance sont ignores
        int tl = (int)ceil(std::max(3.0 * bw, 100.0) / bw);
        auto pk = [&](double f, double& pw, double& fl, double& fpk) -> bool {
            int c = imdBinOf(T, f), lo = std::max(T.b0 + 4, c - tl), hi = std::min(T.b1 - 4, c + tl); if (lo > hi) return false;
            int best = lo; for (int k = lo; k <= hi; k++) if (avg[k - T.b0] > avg[best - T.b0]) best = k;
            pw = 0; for (int k = best - 4; k <= best + 4; k++) pw += avg[k - T.b0];
            std::vector<double> nz; for (int d = 12; d <= 60; d++) { int a = best - d, b = best + d; if (a >= T.b0) nz.push_back(avg[a - T.b0]); if (b <= T.b1) nz.push_back(avg[b - T.b0]); }
            if (nz.empty()) return false; std::nth_element(nz.begin(), nz.begin() + nz.size() / 2, nz.end()); fl = nz[nz.size() / 2] * 9.0; fpk = imdFreqOfBin(T, best); return true; };
        // 1.41 : recalage. Les tons sont cherches dans +/- 3 kHz autour des frequences donnees, a l ecartement attendu (decalage de frequence, bande laterale inversee, erreur d horloge) ; on retient la paire la plus forte.
        double f1u = T.f1, f2u = T.f2; std::wstring moved;
        { double d = T.f2 - T.f1; int dBin = (int)floor(d / bw + 0.5), tolB = std::max(2, (int)ceil(40.0 / bw));
          int lo = std::max(T.b0 + 8, imdBinOf(T, T.f1 - 3000.0)), hi = std::min(T.b1 - 8 - dBin - tolB, imdBinOf(T, T.f1 + 3000.0));
          auto pw5 = [&](int k) { double s = 0; for (int j = k - 2; j <= k + 2; j++) s += avg[j - T.b0]; return s; };
          double bestS = -1; int bestK = -1, bestU = -1;
          for (int k = lo; k <= hi; k++) { double s1 = pw5(k), s2 = 0; int bu = k + dBin; for (int j = k + dBin - tolB; j <= k + dBin + tolB; j++) { double s = pw5(j); if (s > s2) { s2 = s; bu = j; } } double sc = std::min(s1, s2); if (sc > bestS) { bestS = sc; bestK = k; bestU = bu; } }
          if (bestK >= 0 && bestS > 300.0 * flo) {
              int kl = bestK; for (int j = bestK - 2; j <= bestK + 2; j++) if (avg[j - T.b0] > avg[kl - T.b0]) kl = j; int ku = bestU; for (int j = bestU - 2; j <= bestU + 2; j++) if (avg[j - T.b0] > avg[ku - T.b0]) ku = j;
              double a = imdFreqOfBin(T, kl), b = imdFreqOfBin(T, ku); if (fabs(a - T.f1) > std::max(3.0 * bw, 100.0) || fabs(b - T.f2) > std::max(3.0 * bw, 100.0)) { f1u = a; f2u = b; moved = W(L"Tons trouvés à %.3f et %.3f kHz (attendus : %.3f et %.3f kHz) : mesure recalée sur les tons vus.", a / 1000.0, b / 1000.0, T.f1 / 1000.0, T.f2 / 1000.0); } } }
        double p1, n1, g1, p2, n2, g2, pa, na, ga, pb, nb2, gb; double fa = 2 * f1u - f2u, fb = 2 * f2u - f1u;
        if (!pk(f1u, p1, n1, g1) || !pk(f2u, p2, n2, g2) || !pk(fa, pa, na, ga) || !pk(fb, pb, nb2, gb)) { txt = W(L"Zone hors de la bande reçue."); return false; }
        if (p1 < 100.0 * n1 || p2 < 100.0 * n2) { int kb = T.b0 + 4; for (int k = T.b0 + 4; k <= T.b1 - 4; k++) if (avg[k - T.b0] > avg[kb - T.b0]) kb = k; txt = W(L"Les deux tons ne sont pas trouvés aux fréquences données (niveau trop faible). Pic le plus fort vu à %.3f kHz.", imdFreqOfBin(T, kb) / 1000.0); return false; }
        double tone = 0.5 * (p1 + p2); if (conf) *conf = 1.0;
        auto side = [&](double pw, double fl, std::wstring& s) -> double { if (pw > 4.0 * fl) { double v = 10.0 * log10(tone / (pw - fl)); s = W(L"-%.1f dB", v); return v; } double v = 10.0 * log10(tone / (2.0 * fl)); s = W(L"mieux que -%.1f dB", v); return v; };
        std::wstring sa, sb; double va = side(pa, na, sa), vb = side(pb, nb2, sb); imdOut = std::min(va, vb); if (conf) *conf = (pa > 4.0 * na && pb > 4.0 * nb2) ? 1.0 : 0.5;
        txt = W(L"Tons : %.1f et %.1f dB (pleine échelle)", 10.0 * log10(p1), 10.0 * log10(p2)) + L"\r\n" + W(L"IM3 bas (%.3f kHz) : %ls    IM3 haut (%.3f kHz) : %ls", fa / 1000.0, sa.c_str(), fb / 1000.0, sb.c_str()) + L"\r\n" + W(L"IMD3 = -%.1f dB (pire côté)", imdOut) + L"\r\n";
        if (fabs(10.0 * log10(p1 / p2)) > 3.0) txt += W(L"Tons déséquilibrés de plus de 3 dB.") + L"\r\n";
        txt += W(L"Pics voisins hors de ± %.0f Hz ignorés.", std::max(3.0 * bw, 100.0)); if (!moved.empty()) txt += L"\r\n" + moved; if (!warn.empty()) txt += L"\r\n" + warn; return true;
    }
    // ---- signal a bande : l IM3 est proportionnel a la puissance du signal au cube, les voisins n en dependent pas : ajustement P_im = N + k * P_sig^3
    std::vector<double> so(T.ps.begin(), T.ps.end()); size_t q = std::min(F - 1, (size_t)((double)F * 0.98)); std::nth_element(so.begin(), so.begin() + q, so.end()); double ppep = so[q]; if (ppep <= 0) return false;
    if (ppep / std::max(1, T.i2 - T.i1) < 30.0 * flo) { txt = W(L"Signal trop faible ou absent (moins de 15 dB au-dessus du plancher)."); return false; }
    struct Fit { double k = 0, r2 = 0, r2lin = 0, naive = 0, vx = 0; };
    auto fit = [&](const std::vector<float>& y) -> Fit {
        Fit r; double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0, sl = 0, sll = 0, sly = 0, st = 0, sn = 0; int nt = 0;
        for (size_t t = 0; t < F; t++) { double u = T.ps[t] / ppep, v = y[t] / ppep, x = u * u * u; sx += x; sy += v; sxx += x * x; sxy += x * v; syy += v * v; sl += u; sll += u * u; sly += u * v; if (u >= 0.5) { st += u; sn += v; nt++; } }
        double n = (double)F, mx = sx / n, my = sy / n, vx = sxx / n - mx * mx, vy = syy / n - my * my, cv = sxy / n - mx * my, ml = sl / n, vl = sll / n - ml * ml, cl = sly / n - ml * my;
        r.vx = vx; if (vx > 1e-12) r.k = cv / vx; if (vx > 1e-12 && vy > 1e-18) r.r2 = cv * cv / (vx * vy); if (vl > 1e-12 && vy > 1e-18) r.r2lin = cl * cl / (vl * vy);
        r.naive = (nt > 0 && sn > 0) ? 10.0 * log10(st / sn) : 0.0; return r; };
    Fit fl2 = fit(T.pl), fu = fit(T.pu);
    auto res = [&](const Fit& f, std::wstring& s) -> double {
        if (f.vx < 0.003) { s = W(L"-%.1f dB (signal trop constant, voisins non séparés)", f.naive); return f.naive; }
        if (f.k <= 1e-9 || f.r2 < 0.03) { s = W(L"mieux que -%.1f dB", f.naive); return f.naive; }
        double v = -10.0 * log10(f.k); s = W(L"-%.1f dB", v); return v; };
    std::wstring sl2, su; double vl = res(fl2, sl2), vu = res(fu, su); imdOut = std::min(vl, vu); if (conf) { const Fit& fq = vl <= vu ? fl2 : fu; *conf = fq.vx < 0.003 ? 0.0 : fq.r2; }
    txt = W(L"Signal crête : %.1f dB (pleine échelle)", 10.0 * log10(ppep)) + L"\r\n" + W(L"IM3 bas : %ls    IM3 haut : %ls", sl2.c_str(), su.c_str()) + L"\r\n" + W(L"IMD3 = -%.1f dB (pire côté)", imdOut) + L"\r\n"
        + W(L"Brut, voisins inclus : -%.1f / -%.1f dB", fl2.naive, fu.naive);
    { const Fit& fr = vl <= vu ? fl2 : fu; std::wstring cl = fr.vx < 0.003 ? trw(L"non évaluable (signal trop constant)") : fr.r2 >= 0.7 ? trw(L"bonne") : fr.r2 >= 0.3 ? trw(L"moyenne") : fr.r2 >= 0.03 ? trw(L"faible") : trw(L"non mesurable précisément"); txt += L"\r\n" + W(L"Confiance : %.2f / %.2f (%ls)", fl2.r2, fu.r2, cl.c_str()); }
    if ((fl2.r2lin > fl2.r2 + 0.15 && fl2.r2lin > 0.3) || (fu.r2lin > fu.r2 + 0.15 && fu.r2lin > 0.3)) txt += L"\r\n" + W(L"Élargissement plutôt linéaire (filtre, bruit de phase) : pas de l'IMD3 pur.");
    if (!warn.empty()) txt += L"\r\n" + warn; return true;
}
static void imdRestore() {   // gain et Auto du gain remis comme avant la mesure
    ImdTest& T = g_imd; if (!T.saved) return; T.saved = false; g_attAuto = T.attAutoPrev; g_rx.agcAuto = T.agcAutoPrev;
    if (g_attDb != T.attPrev) { g_attDb = T.attPrev; if (g_running) devSetAtt(g_attDb); g_adcPk = 0.f; } }
static void imdKeepBest(ImdTest& T, const std::wstring& tx, double cf, double el) { if (cf >= T.bestConf) { T.bestConf = cf; T.bestTxt = tx; T.bestT = el; } }   // meilleure confiance de toutes les evaluations (a egalite, la plus recente)
static void imdTxEnd();
static void imdFinish(const std::wstring& st, bool partial) {   // fin de mesure (normale, arretee ou annulee) : dernier calcul, gain d origine retabli
    ImdTest& T = g_imd; if (T.phase == 1) { if (partial) { double v = 0, cf = 0; std::wstring tx; if (imdCompute(T, v, tx, &cf)) { T.result = tx; imdKeepBest(T, tx, cf, (double)(GetTickCount() - T.t0) / 1000.0); } } if (!T.bestTxt.empty()) T.result = T.bestTxt + L"\r\n" + W(L"Meilleur résultat obtenu pendant la mesure (à %.0f s).", T.bestT); }
    T.active = false; g_txEndReq = true; imdRestore(); T.status = st + L"  " + W(L"Gain d'origine rétabli."); }
static std::wstring imdBar() { double p = std::min(1.0, std::max(0.0, g_imd.prog)); int n = 30, f = (int)(p * n + 0.5); std::wstring s = L"["; for (int i = 0; i < n; i++) s += i < f ? L'■' : L'□'; return s + W(L"] %.0f %%", p * 100.0); }
static void imdFrame() {   // appelee a chaque image du spectre pendant la mesure
    ImdTest& T = g_imd; if (!T.active) return;
    DWORD now = GetTickCount();
    if (!g_running || g_fftN != T.N0 || (int)g_inst.size() != T.N0 || fabs(srcLo() - T.lo0) > 1.0 || fabs(srcFs() - T.fs0) > 1.0) { imdFinish(W(L"Mesure annulée : réglage modifié pendant le test (fréquence, taille FFT, gain ou arrêt)."), false); return; }
    if (T.phase == 0) {   // reglage du gain : crete du convertisseur ramenee vers -12 dBFS (marge pour que l IMD3 mesure soit celle de la source, pas du recepteur)
        double pkDb = 20.0 * log10((double)g_adcPk.load() + 1e-9); T.status = W(L"Réglage du gain : %+.1f dB (crête %.1f dBFS)…", g_attDb, pkDb);
        if (now - T.tPh >= 700) {
            double nd = g_attDb;
            if (pkDb > -9.0) nd = std::max(-31.5, g_attDb - std::ceil((pkDb + 12.0) * 2.0) / 2.0); else if (pkDb < -18.0) nd = std::min(6.0, g_attDb + std::floor((-12.0 - pkDb) * 2.0) / 2.0);
            if (fabs(nd - g_attDb) >= 0.5 && ++T.calTry < 8) { g_attDb = nd; devSetAtt(nd); g_adcPk = 0.f; T.tPh = now; }
            else { T.phase = 1; T.att0 = g_attDb; T.adcMax = 0.f; T.t0 = T.lastEval = now; }
        }
        return;
    }
    if (fabs(g_attDb - T.att0) > 0.01) { imdFinish(W(L"Mesure annulée : réglage modifié pendant le test (fréquence, taille FFT, gain ou arrêt)."), false); return; }
    if (now - T.tPh >= 700 && g_attDb > -31.49) {   // convertisseur proche de la saturation : gain reduit le temps de la mesure (retabli a la fin), l accumulation repart de zero
        double pkDb = 20.0 * log10((double)g_adcPk.load() + 1e-9);
        if (pkDb > -3.0) {
            double nd = std::max(-31.5, g_attDb - std::ceil((pkDb + 12.0) * 2.0) / 2.0); g_attDb = nd; devSetAtt(nd); g_adcPk = 0.f; T.att0 = nd; T.tPh = now;
            std::fill(T.sum.begin(), T.sum.end(), 0.0); T.ps.clear(); T.pl.clear(); T.pu.clear(); T.hist.clear(); T.adcMax = 0.f; T.t0 = T.lastEval = now; T.bestConf = -1; T.bestTxt.clear(); T.conf = 0; T.stab = 0; T.result.clear();
            T.gainNote = W(L"Convertisseur proche de la saturation : gain réduit à %+.1f dB, mesure reprise.", nd); T.status = T.gainNote; return;
        }
    }
    double el = (double)(now - T.t0) / 1000.0; { double pr = 0.6 * std::min(1.0, el / (T.type == 1 ? 8.0 : 15.0)) + 0.4 * T.stab; if (T.type != 1 && T.conf < 0.3) pr = std::min(pr, 0.9); T.prog = std::min(0.99, pr); }
    double a = 0, b = 0, c = 0;
    for (int k = T.b0; k <= T.b1; k++) { double p = exp((double)g_inst[k] * 0.2302585093); T.sum[k - T.b0] += p; if (k >= T.i0 && k < T.i1) a += p; else if (k >= T.i1 && k < T.i2) b += p; else if (k >= T.i2 && k < T.i3) c += p; }
    T.pl.push_back((float)a); T.ps.push_back((float)b); T.pu.push_back((float)c); T.adcMax = std::max(T.adcMax, g_adcPk.load());
    T.status = W(L"Mesure en cours : %.0f s (s'arrête seule quand le résultat est stable et fiable ; Arrêter garde le meilleur résultat)…", el); if (!T.gainNote.empty()) T.status += L"  " + T.gainNote;
    if (now - T.lastEval >= 2000) {
        T.lastEval = now; double v = 0; std::wstring tx; double cf = 0; if (imdCompute(T, v, tx, &cf)) { T.result = tx; T.hist.push_back(v); T.conf = cf; imdKeepBest(T, tx, cf, el); } else if (!tx.empty()) T.result = tx;
        size_t H = T.hist.size(); double need = T.type == 1 ? 8.0 : 15.0, spread = 99.0;
        if (H >= 3) { double mn = 1e9, mx = -1e9; for (size_t i = H - 3; i < H; i++) { mn = std::min(mn, T.hist[i]); mx = std::max(mx, T.hist[i]); } spread = mx - mn; }
        bool confOk = T.type == 1 || T.conf >= 0.3;   // bande : la zone d IM3 doit suivre le signal, sinon on continue d accumuler
        T.stab = H >= 3 ? (spread < 0.7 ? 1.0 : std::max(0.0, 1.0 - (spread - 0.7) / 2.0)) : 0.0;
        if (el >= need && spread < 0.7 && confOk) { T.prog = 1.0; imdFinish(W(L"Mesure terminée en %.0f s (résultat stabilisé).", el), false); return; }
        if (el >= 300.0) { T.prog = 1.0; imdFinish(W(L"Mesure terminée en %.0f s (durée maximale de 5 min atteinte, résultat moins sûr).", el), false); }
    }
}
static void imdDock() {   // pendant la mesure : la fenetre descend en bas de l ecran pour laisser voir le spectre et les deux tons
    HWND t = formTop(g_hwnd); RECT r; if (!t || t == g_hwnd || !GetWindowRect(t, &r)) return; RECT wa = monWork(t); int h = r.bottom - r.top, ny = wa.bottom - h; if (ny < wa.top) ny = wa.top;
    if (ny > r.top) SetWindowPos(t, nullptr, r.left, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void imdStart() {
    ImdTest& T = g_imd; if (T.active) return; T.status.clear(); T.result.clear(); T.prog = 0; T.bestConf = -1; T.bestTxt.clear(); T.bestT = 0; T.gainNote.clear();
    double f1 = g_imdKhz1 * 1000.0, f2 = g_imdKhz2 * 1000.0; if (f1 > f2) std::swap(f1, f2);
    double Wd = f2 - f1, bw = srcFs() / g_fftN, pad = std::max(0.2 * Wd, 60.0 * bw + 300.0) + (g_imdType == 1 ? 3000.0 : 0.0); std::wstring err;   // deux tons : +3 kHz de chaque cote pour le recalage
    if (!g_running) err = W(L"Démarrez la réception (Start) avant la mesure.");
    else if (g_gainAutoOn) err = W(L"Un réglage automatique du gain est en cours : attendez sa fin.");
    else if (g_imdType == 1 ? Wd < 20.0 * bw : Wd < 8.0 * bw) err = W(L"Écart trop petit pour la résolution du spectre (%.1f Hz par case) : augmentez la taille de la FFT.", bw);
    T.type = g_imdType; T.f1 = f1; T.f2 = f2; T.lo0 = srcLo(); T.fs0 = srcFs(); T.N0 = g_fftN; T.att0 = g_attDb;
    T.i0 = imdBinOf(T, f1 - Wd); T.i1 = imdBinOf(T, f1); T.i2 = imdBinOf(T, f2); T.i3 = imdBinOf(T, f2 + Wd); T.b0 = imdBinOf(T, f1 - Wd - pad); T.b1 = imdBinOf(T, f2 + Wd + pad);
    if (err.empty() && (T.b0 < 0 || T.b1 >= g_fftN)) err = W(L"Le signal et ses zones d'IM3 doivent tenir dans la bande reçue.");
    if (!err.empty()) { T.status = err; return; }
    T.sum.assign(T.b1 - T.b0 + 1, 0.0); T.ps.clear(); T.pl.clear(); T.pu.clear(); T.hist.clear(); T.adcMax = 0.f; g_inst.assign(g_fftN, -140.f);
    T.attPrev = g_attDb; T.attAutoPrev = g_attAuto; T.agcAutoPrev = g_rx.agcAuto.load(); T.saved = true; g_attAuto = false; g_rx.agcAuto = false; T.phase = 0; T.calTry = 0; T.tPh = GetTickCount();   // Auto du gain coupe, valeurs d origine gardees pour la fin
    T.t0 = T.lastEval = GetTickCount(); T.active = true; T.status = W(L"Réglage du gain…"); imdDock();
}

struct WideStat { uint64_t frames = 0, fails = 0; double lastMs = 0, maxMs = 0, sumMs = 0; int adcMin = 0, adcMax = 0, clip = 0; double adcMean = 0, medDb = -200, peakDb = -200, peakHz = 0; float coarse[64] = {}; DWORD lastOk = 0; };
static WideStat g_wst;
static std::vector<float> g_wdb, g_wwin; static std::vector<int16_t> g_wraw; static std::vector<std::complex<float>> g_wtw; static int g_wwinN = 0, g_wwinType = -1;
static double g_wWinSum = 1, g_wEnbw = 1.5;
static bool wideCompute() {   // spectre reel du convertisseur : FFT complexe de N points sur les 2N echantillons (pairs = I, impairs = Q), puis separation des deux moities
    const int N = g_fftN, M = 2 * N; if (N < 256 || N > 262144 || (int)g_buf.size() != N) return false;
    if (g_wwinN != M || g_wwinType != g_winType) { makeWindow(g_wwin, M, g_wWinSum, g_wEnbw); g_wwinN = M; g_wwinType = g_winType; }
    if ((int)g_wtw.size() != N) { g_wtw.resize(N); for (int k = 0; k < N; k++) g_wtw[k] = std::complex<float>((float)cos(-PI * k / N), (float)sin(-PI * k / N)); }
    if ((int)g_wraw.size() != M) g_wraw.assign(M, 0);
    LARGE_INTEGER qa, qb, qf; QueryPerformanceCounter(&qa);
    if (!g_rx8.snapshotAdc(g_wraw.data(), M)) { g_wst.fails++; return false; }
    int mn = 32767, mx = -32768, clip = 0; double sum = 0;
    for (int i = 0; i < M; i++) { int v = g_wraw[i]; if (v < mn) mn = v; if (v > mx) mx = v; sum += v; if (v > 32000 || v < -32000) clip++; }
    float mean = (float)(sum / M);
    for (int i = 0; i < N; i++) g_buf[i] = std::complex<float>((g_wraw[2 * i] - mean) * g_wwin[2 * i], (g_wraw[2 * i + 1] - mean) * g_wwin[2 * i + 1]);
    g_fft.run(g_buf.data());
    g_wdb.resize(N); const float sc = (float)(4.0 / ((double)g_wWinSum * g_wWinSum * 32768.0 * 32768.0));
    for (int k = 0; k < N; k++) {
        std::complex<float> zk = g_buf[k], zn = std::conj(g_buf[(N - k) & (N - 1)]);
        std::complex<float> ev = (zk + zn) * 0.5f, od = (zk - zn) * std::complex<float>(0.f, -0.5f);
        g_wdb[k] = 10.f * log10f(std::norm(ev + g_wtw[k] * od) * sc + 1e-20f);
    }
    QueryPerformanceCounter(&qb); QueryPerformanceFrequency(&qf); double ms = (qb.QuadPart - qa.QuadPart) * 1000.0 / qf.QuadPart;
    g_wst.frames++; g_wst.lastMs = ms; g_wst.sumMs += ms; if (ms > g_wst.maxMs) g_wst.maxMs = ms; g_wst.adcMin = mn; g_wst.adcMax = mx; g_wst.clip = clip; g_wst.adcMean = mean; g_wst.lastOk = GetTickCount();
    if ((g_wst.frames & 7) == 1) {   // mesures pour le diagnostic (pas a chaque image)
        std::vector<float> t; for (int k = 64; k < N; k += 16) t.push_back(g_wdb[k]); if (!t.empty()) { std::nth_element(t.begin(), t.begin() + t.size() / 2, t.end()); g_wst.medDb = t[t.size() / 2]; }
        int bk = 64; for (int k = 64; k < N; k++) if (g_wdb[k] > g_wdb[bk]) bk = k; g_wst.peakDb = g_wdb[bk]; g_wst.peakHz = (double)bk * (Rx888Device::adcClk / 2.0) / N;
        for (int c = 0; c < 64; c++) { float m = -200.f; for (int k = c * N / 64; k < (c + 1) * N / 64; k++) m = std::max(m, g_wdb[k]); g_wst.coarse[c] = m; }
    }
    return true;
}
static void volGateTick() {   // 1.63 : signal present = puissance moyenne du spectre dans la bande passante au-dessus du bruit moyen (mediane du spectre a +-10 kHz) + seuil ; garde 1 s (pauses de la parole) ; independant de l AGC
    static DWORD lastSig = 0; if (!g_running || g_source == 4 || g_sm.empty()) { g_rx.sigNow = g_source == 4; return; }
    if (g_rx.agcHold.load() || g_txOn.load()) return;   // emission : etat fige
    double f1, f2; passband(f1, f2); if (f2 < f1) std::swap(f1, f2); double fs = srcFs(), bw = fs / g_fftN; int N = (int)g_sm.size();
    int b1 = std::max(0, (int)floor(binOf(f1))), b2 = std::min(N - 1, (int)ceil(binOf(f2))), c = (b1 + b2) / 2, nb = std::max(50, (int)(10000.0 / bw));
    if (b2 < b1) return;
    static std::vector<float> v; v.clear(); for (int k = std::max(0, c - nb); k <= std::min(N - 1, c + nb); k++) v.push_back(g_sm[k]);
    if (v.size() < 20) return; std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()); double med = v[v.size() / 2];
    double acc = 0; for (int k = b1; k <= b2; k++) acc += pow(10.0, (g_sm[k] - med) / 10.0); double exc = 10.0 * log10(acc / (b2 - b1 + 1) + 1e-20);
    g_rx.chanNfDb = (float)med; g_rx.sigExcDb = (float)exc;
    DWORD now = GetTickCount(); if (exc > g_rx.volGateDb.load()) lastSig = now;
    g_rx.sigNow = lastSig != 0 && now - lastSig < 1000;
}
static void updateSpectrum() {
    int W_ = R_spec.right - R_spec.left; if (W_ < 16) return;
    float alpha = (float)clampf(1.0 - g_avgPct / 100.0, 0.03, 1.0);
    if (!g_running) g_line.assign(W_, -200.f);
    else if (g_source == 4) remLine(W_);   // 1.42 : client distant : ligne calculee par le serveur pour cette vue
    else {
        bool wantWide = false;   // mode large bande : le spectre brut sert tant que la vue sort de la bande du DDC ; dans la bande, l'IQ du DDC donne le detail fin
        if (wideOn()) { double sp0 = viewFs() / g_zoom, band = (g_specWideSrc ? 0.45 : 0.48) * ColibriDevice::rateHz(g_rateCode); wantWide = !(g_viewC - sp0 / 2 >= g_lo - band && g_viewC + sp0 / 2 <= g_lo + band); }
        static int wfr = 0; bool skipW = g_specWideSrc && g_wideSkip > 0 && (++wfr % (1 + g_wideSkip)) != 0; bool gotWide = wantWide && (skipW || wideCompute());
        if (gotWide != g_specWideSrc) { g_specWideSrc = gotWide; g_avgBoost = 4; g_smoothFrames = 10; std::fill(g_peak.begin(), g_peak.end(), -200.f); }
        bool imdOn = g_imd.active && (int)g_inst.size() == g_fftN; if (!gotWide) { g_rx.snapshot(g_buf.data(), g_fftN); for (int i = 0; i < g_fftN; i++) g_buf[i] *= g_win[i]; g_fft.run(g_buf.data()); }
        for (int k = 0; k < g_fftN; k++) {
            float db;
            if (gotWide) db = g_wdb[k];
            else { int src = (k + g_fftN / 2) % g_fftN; float p = std::norm(g_buf[src]) / (g_winSum * g_winSum); db = 10.f * log10f(p + 1e-20f); }
            if (imdOn) g_inst[k] = db; float al = g_avgBoost > 0 ? std::max(alpha, 0.7f) : alpha; g_sm[k] = g_sm[k] * (1 - al) + db * al;
            g_peak[k] = std::max(g_peak[k] - 0.15f, g_sm[k]);
        }
        if (g_avgBoost > 0) g_avgBoost--; if (imdOn) imdFrame();
        g_line.assign(W_, -200.f);
        double fs = viewFs(), span = fs / g_zoom;
        for (int x = 0; x < W_; x++) {
            double f1 = g_viewC - span / 2 + (double)x / W_ * span, f2 = g_viewC - span / 2 + (double)(x + 1) / W_ * span;
            int b1 = (int)floor(binOf(f1)), b2 = (int)ceil(binOf(f2)); if (b2 <= b1) b2 = b1 + 1;
            float m = -200.f; for (int b = b1; b < b2; b++) if (b >= 0 && b < g_fftN) m = std::max(m, g_peakHold ? g_peak[b] : g_sm[b]);
            if (b2 - b1 <= 1) { double fb = binOf(0.5 * (f1 + f2)); int i0 = (int)floor(fb); double fr = fb - i0; if (i0 >= 0 && i0 + 1 < g_fftN) { const std::vector<float>& src = g_peakHold ? g_peak : g_sm; m = (float)(src[i0] * (1 - fr) + src[i0 + 1] * fr); } }   // zoom profond : interpolation
            g_line[x] = m;
        }
    }
    { static std::vector<float> prevLine; if (prevLine.size() != g_line.size()) prevLine = g_line;   // lissage temporel de l affichage pendant et juste apres un deplacement
      if (g_smoothFrames > 0) { float k = 0.30f + 0.5f * (1.f - g_smoothFrames / 22.f); for (size_t x = 0; x < g_line.size(); x++) g_line[x] = prevLine[x] * (1.f - k) + g_line[x] * k; g_smoothFrames--; }
      prevLine = g_line; }
    // 1.51 : reglage auto du bruit : fond de bruit (25e centile de la ligne affichee, sur toute la largeur visible) place juste au-dessus du bas du spectre
    // et sombre mais visible dans la cascade ; affichage seulement (rien dans la chaine audio, aucune latence)
    { static DWORD tN = 0; static float fl = -200.f; DWORD t = GetTickCount();
      if (!g_noiseAuto || !g_running) fl = -200.f;
      else if (t - tN >= 200) { tN = t; std::vector<float> v; v.reserve(g_line.size()); for (float d : g_line) if (d > -199.f) v.push_back(d);
        if (v.size() >= 16) { size_t q = v.size() / 4; std::nth_element(v.begin(), v.begin() + q, v.end()); float tgt = v[q];
          fl = fl < -199.f ? tgt : fl + 0.25f * (tgt - fl);
          float lo = (float)clampf(fl - 6.0, -140, -20); g_rangeDb = std::max(20.f, g_refDb - lo);
          g_wfLo = (float)clampf(fl - 6.0, -140, g_wfHi - 10.0); } } }
    // 1.51 : reglage auto Max : le haut du spectre suit le plus fort signal visible + 6 dB de marge (le signal ne depasse jamais le cadre) ;
    // crete retenue qui redescend de 2 dB/s, montee en ~0,6 s, descente douce en ~3 s ; le bas du spectre reste a sa place
    { static DWORD tM = 0; static float pk = -200.f; DWORD t = GetTickCount();
      if (!g_maxAuto || !g_running) pk = -200.f;
      else if (t - tM >= 200) { tM = t; float mx = -200.f; for (float d : g_line) mx = std::max(mx, d);
        if (mx > -199.f) { pk = std::max(mx, pk - 0.4f); float lo = g_refDb - g_rangeDb, tgt = (float)clampf(pk + 6.0, lo + 20.0, 0.0);
          float k = tgt > g_refDb ? 0.35f : 0.06f; g_refDb += k * (tgt - g_refDb); g_rangeDb = std::max(20.f, g_refDb - lo); } } }
    // cascade RF : une ligne par 1/g_wfRate seconde
    int wfH = R_wf.bottom - R_wf.top;
    if (W_ != g_wfW || wfH != g_wfH) { g_wfW = W_; g_wfH = wfH; g_wf.assign((size_t)W_ * std::max(1, wfH), 0); g_wfStamp.assign(std::max(1, wfH), -1); }
    DWORD now = GetTickCount(); int due = (int)((now - g_lastRow) * g_wfRate / 1000.0); if (due > 4) due = 4;
    if (wfH < 1) due = 0;   // 1.47 : cascade absente (affichage essentiel, fenetre basse) : sinon g_wfStamp[-1] ecrit hors du tableau = plantage aleatoire
    for (int k = 0; k < due; k++) {
        pushRow(g_wf, W_, wfH, g_line.data(), g_wfHi, std::max(10.f, g_wfHi - g_wfLo));
        SYSTEMTIME st; GetSystemTime(&st); int sec = st.wHour * 3600 + st.wMinute * 60 + st.wSecond;
        if (g_wfUp) { if (wfH > 1) memmove(&g_wfStamp[0], &g_wfStamp[1], sizeof(int) * (wfH - 1)); g_wfStamp[wfH - 1] = sec; } else { if (wfH > 1) memmove(&g_wfStamp[1], &g_wfStamp[0], sizeof(int) * (wfH - 1)); g_wfStamp[0] = sec; }
    }
    if (due) g_lastRow = now;
    // spectre audio (0 - 6 kHz)
    int aw = R_afSpec.right - R_afSpec.left; if (aw < 16) return;
    g_afLine.assign(aw, -200.f);
    if (g_running) {
        g_rx.afSnapshot(g_asnap.data(), g_afN);
        for (int i = 0; i < g_afN; i++) g_abuf[i] = std::complex<float>(g_asnap[i] * g_awin[i], 0);
        g_afft.run(g_abuf.data());
        double binHz = (double)g_aud.rate / g_afN; int nb = (int)(afSpan() / binHz);
        for (int k = 0; k < g_afN / 2; k++) { float p = std::norm(g_abuf[k]) / (g_awinSum * g_awinSum) * 4.f; float db = 10.f * log10f(p + 1e-20f); float aa = (float)clampf(1.0 - g_afAvgPct / 100.0, 0.03, 1.0); g_asm[k] = g_asm[k] * (1 - aa) + db * aa; }
        for (int x = 0; x < aw; x++) { int b1 = (int)((double)x / aw * nb), b2 = (int)((double)(x + 1) / aw * nb) + 1; float m = -200.f; for (int b = b1; b < b2 && b < g_afN / 2; b++) m = std::max(m, g_asm[b]); g_afLine[x] = m; }
    }
    int afH = R_afWf.bottom - R_afWf.top;
    if (aw != g_afW || afH != g_afH) { g_afW = aw; g_afH = afH; g_afwf.assign((size_t)aw * std::max(1, afH), 0); }
    if ((double)(now - g_lastAfRow) > 1000.0 / std::max(2.0, g_afRate)) { g_lastAfRow = now; pushRow(g_afwf, aw, afH, g_afLine.data(), g_afWfHi, std::max(10.f, g_afWfHi - g_afWfLo)); }
}

// ================= dessin =================
static HFONT fSmall, fBig, fMed, fTiny, fStamp, fDial, fFreq, fFreq9, fFreq10, fFreq11;
static void txt(HDC dc, int x, int y, const std::wstring& s0, COLORREF c, HFONT f, UINT al = TA_LEFT) { const std::wstring s = trw(s0); SelectObject(dc, f); SetTextColor(dc, UM(c)); SetTextAlign(dc, al | TA_TOP); TextOutW(dc, x, y, s.c_str(), (int)s.size()); }
static void fillR(HDC dc, const RECT& r, COLORREF c) { HBRUSH b = CreateSolidBrush(UM(c)); FillRect(dc, &r, b); DeleteObject(b); }
static void frameR(HDC dc, const RECT& r, COLORREF c) { HBRUSH b = CreateSolidBrush(UM(c)); FrameRect(dc, &r, b); DeleteObject(b); }
namespace gp = Gdiplus;
static gp::Graphics* G = nullptr;
static gp::Color GC(COLORREF c, int a = 255) { c = UM(c); return gp::Color((BYTE)a, GetRValue(c), GetGValue(c), GetBValue(c)); }
static gp::Color GCm(int a, int r, int g, int b) { COLORREF m = UM(RGB(r, g, b)); return gp::Color((BYTE)a, GetRValue(m), GetGValue(m), GetBValue(m)); }   // couleur GDI+ litterale passee par la table des couleurs
static COLORREF shade(COLORREF c, int d) { return RGB(std::max(0, std::min(255, (int)GetRValue(c) + d)), std::max(0, std::min(255, (int)GetGValue(c) + d)), std::max(0, std::min(255, (int)GetBValue(c) + d))); }
static void gRoundPath(gp::GraphicsPath& p, const gp::RectF& r, float rad) { float d = rad * 2; p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90); p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90); p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90); p.CloseFigure(); }
static void gRoundBox(const RECT& r, float rad, COLORREF top, COLORREF bot, COLORREF border, int alpha = 255) {
    if (!G) return;
    gp::RectF rf((float)r.left + 0.5f, (float)r.top + 0.5f, (float)(r.right - r.left) - 1.f, (float)(r.bottom - r.top) - 1.f); gp::GraphicsPath p; gRoundPath(p, rf, rad);
    gp::LinearGradientBrush br(gp::PointF(rf.X, rf.Y), gp::PointF(rf.X, rf.Y + rf.Height + 0.01f), GC(top, alpha), GC(bot, alpha)); G->FillPath(&br, &p);
    gp::Pen pen(GC(border, alpha), 1.f); G->DrawPath(&pen, &p); G->Flush(gp::FlushIntentionSync);
}
static void lineD(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int w = 1, int style = PS_SOLID) {
    if (G && x1 != x2 && y1 != y2) { gp::Pen pen(GC(c), (float)w); if (style == PS_DOT) pen.SetDashStyle(gp::DashStyleDot); G->DrawLine(&pen, (float)x1, (float)y1, (float)x2, (float)y2); G->Flush(gp::FlushIntentionSync); return; }
    HPEN p = CreatePen(style, w, UM(c)); HGDIOBJ o = SelectObject(dc, p); MoveToEx(dc, x1, y1, 0); LineTo(dc, x2, y2); SelectObject(dc, o); DeleteObject(p); }

static std::wstring fpLabel(int i) {
    int m = g_rx.mode.load(); if (i >= 4) return L"USER";
    double w = isSsb(m) ? g_fpre[m][i][1] - g_fpre[m][i][0] : 2.0 * g_fpre[m][i][1]; wchar_t b[32];
    if (w >= 1000) { swprintf(b, 32, L"%.1f k", w / 1000.0); for (wchar_t* q = b; *q; q++) if (*q == L'.') *q = L','; } else swprintf(b, 32, L"%d", (int)(w + 0.5));
    return b;
}
static bool btnOn(int id) {
    int m = g_rx.mode.load();
    if (id == B_START) return g_running;
    if (id >= B_MODE && id < B_MODE + M_COUNT) return m == id - B_MODE;
    if (id >= B_AGC && id < B_AGC + 4) return g_agcSel == id - B_AGC;
    if (id == B_INV) return g_mirror;
    if (id == B_NOTCH) return g_rx.notchOn.load(); if (id == B_NB) return g_rx.nbRfOn.load(); if (id == B_NBIF) return g_rx.nbIfOn.load();
    if (id == B_NR) return g_rx.nrOn.load(); if (id == B_ANOTCH) return g_rx.anotchOn.load(); if (id == B_AFC) return g_rx.afcOn.load();
    if (id == B_MUTE) return g_rx.mute.load(); if (id == B_LOCK) return g_loLock; if (id == B_PEAK) return g_peakHold;
    if (id == B_IF) return g_ifMode; if (id == B_HRL) return g_hrlOn && g_hrlConn; if (id == B_CTL) return g_hrlCtl;
    if (id == B_AGCCYC) return g_agcSel != 0;
    if (id >= B_FPRE && id < B_FPRE + 5) { int i = id - B_FPRE; if (i == 4) { for (int j = 0; j < 4; j++) if (fabsf(g_rx.bwLo.load() - g_fpre[m][j][0]) < 0.5f && fabsf(g_rx.bwHi.load() - g_fpre[m][j][1]) < 0.5f) return false; return true; } return fabsf(g_rx.bwLo.load() - g_fpre[m][i][0]) < 0.5f && fabsf(g_rx.bwHi.load() - g_fpre[m][i][1]) < 0.5f; }
    if (id == B_IMD3) return g_imd.active; if (id == B_PTT) return g_hrlConn && g_txOn; if (id == B_LATMIN) return g_audioExcl; if (id == B_SYNC) return g_sync; if (id == B_MUTEPTT) return g_muteOnTx; if (id == B_EQ) return g_eqOn; if (id == B_ATTAUTO) return g_attAuto; if (id == B_AGCAUTO) return g_rx.agcAuto.load(); if (id == B_VOLAUTO) return g_rx.volAuto.load(); if (id == B_RECAF) return g_recAfOn; if (id == B_PAUSE) return g_recAfOn && g_recAf.paused.load(); if (id == B_RECIQ) return g_recIqOn;
    if (id >= B_RATE && id < B_RATE + 7) return g_rateCode == RATE_CODES[id - B_RATE];
    return false;
}

static int txtWidth(const std::wstring& s, HFONT f) { SIZE z = {}; HDC d = GetDC(nullptr); HGDIOBJ o = SelectObject(d, f); GetTextExtentPoint32W(d, s.c_str(), (int)s.size(), &z); SelectObject(d, o); ReleaseDC(nullptr, d); return z.cx; }
static void layout(int W_, int H_) {
    g_btns.clear(); g_slds.clear(); g_drops.clear(); g_labels.clear(); g_sldSpecLo = -1;
    const int BP = g_collapse ? 0 : 372;                  // hauteur du panneau de commandes (comme HDSDR)
    int top = H_ - BP; if (top < 200 && !g_collapse) top = g_keepProp ? 200 : std::max(0, top);
    if (g_ess) top = 0;   // affichage essentiel : ni spectre ni cascade
    int rfH = std::max(0, top - 22); int wfH = (int)(rfH * g_rfSplit);
    if ((!g_keepProp || g_ess) && rfH < 50) { SetRect(&R_wf, 0, 0, W_, 0); SetRect(&R_scale, 0, 0, W_, 0); SetRect(&R_spec, 0, 0, W_, 0); }   // fenetre trop basse : spectre et cascade masques
    else if (!g_swap) { SetRect(&R_wf, 0, 0, W_, wfH); SetRect(&R_scale, 0, wfH, W_, wfH + 20); SetRect(&R_spec, 0, wfH + 20, W_, top); }
    else { int spH = rfH - wfH; SetRect(&R_spec, 0, 0, W_, spH); SetRect(&R_scale, 0, spH, W_, spH + 20); SetRect(&R_wf, 0, spH + 20, W_, top); }
    SetRect(&R_bot, 0, top, W_, H_);
    int y0 = top;
    auto add = [&](int x, int y, int w, int h, const wchar_t* t, int id, int style) { Btn b; SetRect(&b.r, x, y, x + w, y + h); b.t = t; b.id = id; b.style = style; g_btns.push_back(b); };
    auto sld = [&](int sx, int sy, int sw, int sh, const wchar_t* lab, int style, double mn, double mx, std::function<double()> g, std::function<void(double)> s, std::function<std::wstring(double)> f) {
        Sld d; SetRect(&d.r, sx, sy, sx + sw, sy + sh); d.label = lab; d.style = style; d.mn = mn; d.mx = mx; d.get = g; d.set = s; d.fmt = f; g_slds.push_back(d); };
    auto drop = [&](int x, int y, int w, int h, std::function<std::wstring()> t, std::function<void(int, int)> o) { Drop d; SetRect(&d.r, x, y, x + w, y + h); d.text = t; d.open = o; g_drops.push_back(d); };
    // ---- colonne 1 : cadran S-metre et boutons ----
    SetRect(&R_dial, 4, y0 + 4, 130, y0 + 112); SetRect(&R_meter, 6, y0 + 122, 128, y0 + 140);
    {   int by = y0 + 158; int pitch = 24;
        add(8, by, 116, 21, L"SDR-Device", B_SDRDEV, 1); by += pitch;
        add(8, by, 116, 21, L"Soundcard", B_SOUND, 1); by += pitch;
        add(8, by, 116, 21, L"Options", B_OPT, 1); by += pitch;
        add(8, by, 116, 21, L"Start", B_START, 1); by += pitch;
    }
    // ---- colonne 2 : modes, LO / Tune, curseurs, boutons DSP ----
    int cx = 138, x = cx;
    { static const struct { const wchar_t* t; int m; int w; } MB[] = { { L"AM", M_AM, 38 }, { L"SAM", M_SAM, 44 }, { L"FM", M_FM, 34 }, { L"LSB", M_LSB, 38 }, { L"USB", M_USB, 38 }, { L"CW", M_CW, 34 }, { L"DIG", M_DIG, 36 } };
      for (auto& mb : MB) { add(x, y0 + 6, mb.w, 22, mb.t, B_MODE + mb.m, 2); x += mb.w + 2; }
      add(x + 2, y0 + 6, 62, 22, L"FreqMgr", B_MEM, 6); }
    SetRect(&R_loRow, 0, 0, 0, 0); SetRect(&R_freq, cx + 62, y0 + 48, cx + 287, y0 + 86);
    
    add(cx - 2, y0 + 52, 62, 30, L"VFO A", B_VFO, 12);
    drop(cx + 290, y0 + 44, 70, 20, [] { return bandName(g_ifMode ? g_dial : g_lo); }, [](int px, int py) { menuBands(px, py); });
    drop(cx + 290, y0 + 68, 70, 20, [] { return stepName(); }, [](int px, int py) { menuStep(px, py); });
    int sw = 284;
    sld(cx, y0 + 106, sw, 16, L"Volume", 0, 0, 1, [] { return volShown(); }, [](double v) { g_rx.volume = (float)v; g_rx.volAuto = false; }, [](double) { return std::wstring(); });   // 1.61 : en volume auto, la reglette montre le gain applique
    sld(cx, y0 + 124, sw, 16, L"AGC Thresh.", 0, -130, -20, [] { return (double)(g_rx.agcAuto.load() ? g_rx.agcAutoDb.load() : g_rx.agcThreshDb.load()); }, [](double v) { g_rx.agcThreshDb = (float)v; g_rx.agcAuto = false; }, [](double) { return std::wstring(); });
    // enregistreurs
    { static const int ids[4] = { B_RECAF, B_PAUSE, B_STOPREC, B_RECDIR }; for (int i = 0; i < 4; i++) add(cx - 2 + i * 35, y0 + 158, 35, 24, L"", ids[i], 10); }
    add(cx, y0 + 236, 52, 20, L"Sync", B_SYNC, 3); add(cx + 55, y0 + 236, 88, 20, L"Mute PTT", B_MUTEPTT, 3); add(cx + 146, y0 + 236, 114, 20, L"Latence mini", B_LATMIN, 3);
    // DSP : deux rangees comme HDSDR
    static const wchar_t* d1[] = { L"NR", L"NB RF", L"NB IF", L"AFC" }; static const int d1i[] = { B_NR, B_NB, B_NBIF, B_AFC };
    static const wchar_t* d2[] = { L"Mute", L"AGC", L"Notch", L"ANotch" }; static const int d2i[] = { B_MUTE, B_AGCCYC, B_NOTCH, B_ANOTCH };
    x = cx; for (int i = 0; i < 4; i++) { add(x, y0 + 266, 64, 20, d1[i], d1i[i], 3); x += 67; }
    x = cx; for (int i = 0; i < 4; i++) { add(x, y0 + 290, 64, 20, d2[i], d2i[i], 3); x += 67; }
    add(cx + 142, y0 + 158, 24, 24, L"EQ", B_EQ, 3);
    // ATT / preampli de la cle (+6 a -31,5 dB, pas de 0,5 dB) : curseur ou molette, et bouton Auto
    sld(cx + 172, y0 + 162, 154, 16, L"Gain", 4, -31.5, 6.0, [] { return g_source == 1 ? 6.0 - 37.5 * g_spLna / spLnaMax() : g_attDb; },
        [](double v) { if (g_source == 1) { g_attAuto = false; spSetLna((int)std::lround((6.0 - v) * spLnaMax() / 37.5)); return; } v = clampf(std::floor(v * 2.0 + 0.5) / 2.0, -31.5, 6.0); g_attAuto = false; if (v != g_attDb) { g_attDb = v; devSetAtt(g_attDb); g_adcPk = 0.f; } },
        [](double v) { wchar_t b[24]; if (g_source == 1) { swprintf(b, 24, g_spLna ? L"LNA -%d" : L"LNA 0", g_spLna); return std::wstring(b); } swprintf(b, 24, L"%+.1f dB", v); for (wchar_t* q = b; *q; q++) if (*q == L'.') *q = L','; return std::wstring(b); });
    add(cx + 330, y0 + 160, 36, 20, L"Auto", B_ATTAUTO, 3);
    add(cx + 250, y0 + 100, 36, 20, L"Auto", B_VOLAUTO, 3);   // 1.61 : volume auto (niveau d ecoute constant), sur la ligne Volume
    add(cx + 250, y0 + 125, 36, 20, L"Auto", B_AGCAUTO, 3);   // CAG auto : meme bouton que celui du gain (1.61 : un peu plus bas pour laisser la place au volume auto)
    for (int i = 0; i < 5; i++) add(cx + i * 58, y0 + 210, 55, 20, L"", B_FPRE + i, 3);   // 4 filtres rapides du mode + USER
    add(cx + 290, y0 + 210, 55, 20, L"IMD3", B_IMD3, 3);   // mesure d IMD3 sur le spectre, apres USER
    add(8, y0 + 254, 116, 97, L"PTT", B_PTT, 3);   // sous Start (meme ecart de 3 px que les autres boutons), meme largeur, s arrete a la base de la ligne CPU
    for (int k = 1; k <= 4; k++) {   // une reglette horizontale par filtre actif (NR, NB-RF, NB-IF, ANotch), empilees a la place de l ancien PTT
      Sld d; SetRect(&d.r, cx + 272, y0 + 266 + 11 * (k - 1), cx + 370, y0 + 266 + 11 * (k - 1) + 10); d.style = 9; d.mn = 0; d.mx = 1;
      d.get = [k] { return k == 1 ? (g_nrType ? (g_nrLevel - 1) / 9.0 : (double)g_rx.nrAmount.load()) : k == 2 ? nbToS(g_rx.nbLevel.load()) : k == 4 ? (g_dnfLevel - 1) / 9.0 : nbToS(g_rx.nbIfLevel.load()); };
      d.set = [k](double v) { if (k == 4) { g_dnfLevel = 1 + (int)floor(v * 9 + 0.5); applyFx(); } else if (k == 1 && g_nrType) { g_nrLevel = 1 + (int)floor(v * 9 + 0.5); applyFx(); } else if (k == 1) { g_rx.nrAmount = (float)v; g_nrAmount = v; } else if (k == 2) { g_rx.nbLevel = (float)sToNb(v); g_nbLevel = sToNb(v); } else if (k == 3) g_rx.nbIfLevel = (float)sToNb(v); };
      d.fmt = [k](double) { static const wchar_t* n[] = { L"", L"NR", L"NB-RF", L"NB-IF", L"ANotch" }; return std::wstring(n[k]); };
      d.vis = [k] { return k == 1 ? g_rx.nrOn.load() : k == 2 ? g_rx.nbRfOn.load() : k == 3 ? g_rx.nbIfOn.load() : (g_rx.anotchOn.load() && g_dnfType); }; g_slds.push_back(d); }
    // ---- colonne 3 : bandeaux et spectre audio (comme HDSDR) ----
    int rx = 512, ry = y0 - 22; x = rx; int right = W_ - 6;
    // bandeau RF (comme HDSDR : Waterfall / Spectrum / fleches / RBW + liste / Avg / Zoom / Speed)
    if (g_ess) { SetRect(&R_afWf, 0, 0, 0, 0); SetRect(&R_afScale, 0, 0, 0, 0); SetRect(&R_afSpec, 0, 0, 0, 0); SetRect(&R_status, 0, H_ - 20, W_, H_); return; }   // affichage essentiel : pas de spectre audio
    int sy = y0 + 6;
    auto strip = [&](int syy, bool af) {
        int sx = rx; int right2 = W_ - 6;
        auto need = [](int w, const wchar_t* t) { return std::max(w, txtWidth(trw(t), fSmall) + 5); };   // 1.68 : mot traduit plus long : la place suit
        auto lab = [&](int w, const wchar_t* t, int col) { g_labels.push_back({ sx, syy + 1, t, true, 0, col }); sx += need(w, t); };
        const int more = need(62, L"Waterfall") + need(62, L"Spectrum") + need(34, L"Avg") + need(42, L"Zoom") + need(46, L"Speed") - (62 + 62 + 34 + 42 + 46);
        int sw0 = (int)clampf((double)(right2 - rx - 452 - more) / 7.0, 34, 92);
        auto mini = [&](int w, std::function<double()> g, std::function<void(double)> s, double mn, double mx) { (void)w; sld(sx, syy, sw0, 16, L"", 2, mn, mx, g, s, [](double) { return std::wstring(); }); sx += sw0 + 4; };
        lab(62, L"Waterfall", 0);
        if (!af) { mini(88, [] { return (double)g_wfLo; }, [](double v) { g_wfLo = (float)v; g_noiseAuto = false; }, -140, 0); mini(88, [] { return (double)g_wfHi; }, [](double v) { g_wfHi = (float)v; }, -140, 0); }
        else { mini(88, [] { return (double)g_afWfLo; }, [](double v) { g_afWfLo = (float)v; }, -140, 0); mini(88, [] { return (double)g_afWfHi; }, [](double v) { g_afWfHi = (float)v; }, -140, 0); }
        sx += 4; lab(62, L"Spectrum", 0);
        if (!af) { g_sldSpecLo = (int)g_slds.size(); mini(88, [] { return (double)(g_refDb - g_rangeDb); }, [](double v) { g_rangeDb = std::max(20.f, g_refDb - (float)v); g_noiseAuto = false; }, -140, 0); mini(88, [] { return (double)g_refDb; }, [](double v) { float lo = g_refDb - g_rangeDb; g_refDb = (float)v; g_rangeDb = std::max(20.f, g_refDb - lo); g_maxAuto = false; }, -140, 0); }
        else { mini(88, [] { return (double)g_afLo; }, [](double v) { g_afLo = (float)v; }, -140, 0); mini(88, [] { return (double)g_afHi; }, [](double v) { g_afHi = (float)v; }, -140, 0); }
        add(sx, syy, 16, 16, L"◄", af ? B_AFSPL : B_SPL, 4); add(sx + 18, syy, 16, 16, L"►", af ? B_AFSPR : B_SPR, 4); sx += 44;
        g_labels.push_back({ sx, syy + 1, L"", true, af ? 2 : 1, 1 }); sx += 92;
        drop(sx, syy - 1, 56, 18, [af] { int n = af ? g_afN : g_fftN; return W(L"%dk", std::max(1, n / 1024)); }, [af](int px, int py) { menuFft(px, py, af); }); sx += 62;
        lab(34, L"Avg", 2); if (!af) mini(86, [] { return g_avgPct; }, [](double v) { g_avgPct = v; }, 0, 95); else mini(86, [] { return g_afAvgPct; }, [](double v) { g_afAvgPct = v; }, 0, 95);
        sx += 4; lab(42, L"Zoom", 3);
        if (!af) mini(86, [] { return log(std::max(1.0, g_zoom)) / log(512.0); }, [](double v) { double nz = v < 0.002 ? 1.0 : pow(512.0, v); if (fabs(nz - g_zoom) > 1e-9) { g_zoom = nz; g_viewC = (nz <= 1.0) ? viewHome() : g_rxHz; } }, 0, 1);
        else mini(86, [] { return (g_afZoom - 1.0) / 12.333; }, [](double v) { g_afZoom = v < 0.002 ? 1.0 : 1.0 + v * 12.333; }, 0, 1);
        sx += 4; lab(46, L"Speed", 4); mini(sw0, [af] { return af ? g_afRate : g_wfRate; }, [af](double v) { if (af) g_afRate = v; else g_wfRate = v; }, 2, 40);
    };
    strip(sy, false);
    // spectre audio
    int ay = sy + 22; int aw = W_ - rx - 6; int afBottom = y0 + 336; int avail = afBottom - ay; if (avail < 90) avail = 90;
    int wfh = std::max(24, (int)(avail * g_afSplit));
    if (!g_swap) { SetRect(&R_afWf, rx, ay, rx + aw, ay + wfh); SetRect(&R_afScale, rx, ay + wfh, rx + aw, ay + wfh + 18); SetRect(&R_afSpec, rx, ay + wfh + 18, rx + aw, afBottom); }
    else { int sh2 = avail - wfh - 18; SetRect(&R_afSpec, rx, ay, rx + aw, ay + sh2); SetRect(&R_afScale, rx, ay + sh2, rx + aw, ay + sh2 + 18); SetRect(&R_afWf, rx, ay + sh2 + 18, rx + aw, afBottom); }
    // bandeau AF (en bas)
    strip(y0 + 344, true);
    SetRect(&R_status, 0, H_ - 20, W_, H_);
}
static void layoutAll() { layout(R_bot.right, R_bot.bottom); }

static void drawScale(HDC dc) {
    RECT r = R_scale; fillR(dc, r, RGB(0, 0, 0));
    double fs = viewFs(), span = fs / g_zoom; int W_ = r.right - r.left;
    double steps[] = { 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000 };
    double st = steps[12]; for (double s : steps) if (span / s < 14) { st = s; break; }
    double f0 = g_viewC - span / 2; double first = ceil(f0 / st) * st;
    SetBkMode(dc, TRANSPARENT);
    lineD(dc, r.left, r.top + 3, r.right, r.top + 3, RGB(0, 200, 0), 5);
    {   // liseret rouge : portions de bandes radioamateurs (region 1) et CB autorisee
        static const double bnd[][2] = { {135700,137800}, {472000,479000}, {1810000,2000000}, {3500000,3800000}, {5351500,5366500}, {7000000,7200000}, {10100000,10150000}, {14000000,14350000},
            {18068000,18168000}, {21000000,21450000}, {24890000,24990000}, {28000000,29700000}, {50000000,52000000}, {70000000,70500000}, {144000000,146000000}, {430000000,440000000},
            {1240000000,1300000000}, {2300000000.0,2450000000.0}, {3400000000.0,3475000000.0}, {5650000000.0,5850000000.0}, {10000000000.0,10500000000.0}, {24000000000.0,24250000000.0},
            {27415000,27995000} };   // derniere ligne : 11 m (1.62 : 27,415 a 27,995 MHz, en jaune)
        double b11[2] = { 27415000, 27995000 }; for (auto& m : g_bands) if (m.name == L"11m" && m.stop > m.start) { b11[0] = m.start; b11[1] = m.stop; break; }   // 1.62 : trait jaune du 11 m = limites du gestionnaire de frequences (FreqMgr)
        for (auto& b0 : bnd) { const double* b = (&b0 == &bnd[sizeof bnd / sizeof bnd[0] - 1]) ? b11 : b0; if (b[1] < f0 || b[0] > f0 + span) continue; int xa = (int)clampf((b[0] - f0) / span * W_, 0, W_), xb = (int)clampf((b[1] - f0) / span * W_, 0, W_); if (xb <= xa) xb = xa + 1; lineD(dc, r.left + xa, r.top + 3, r.left + xb, r.top + 3, b == b11 ? RGB(255, 255, 0) : RGB(230, 0, 0), 5); }
    }
    double mst = st / 10; for (double f = ceil(f0 / mst) * mst; f < f0 + span; f += mst) { int x = (int)((f - f0) / span * W_); lineD(dc, x, r.top + 5, x, r.top + 8, RGB(210, 210, 210)); }
    for (double f = first; f < f0 + span; f += st) {
        int x = (int)((f - f0) / span * W_); lineD(dc, x, r.top + 5, x, r.top + 12, RGB(255, 255, 255));
        std::wstring s = (st >= 1000) ? W(L"%.0f", f / 1000.0) : W(L"%.1f", f / 1000.0);
        txt(dc, x, r.top + 6, s, RGB(235, 235, 235), fTiny, TA_CENTER);
    }
    POINT l[3] = { { 1, r.top + 8 }, { 8, r.top + 3 }, { 8, r.top + 13 } }; HBRUSH rb = CreateSolidBrush(RGB(220, 0, 0)); HGDIOBJ ob = SelectObject(dc, rb); Polygon(dc, l, 3);
    POINT rr[3] = { { r.right - 2, r.top + 8 }, { r.right - 9, r.top + 3 }, { r.right - 9, r.top + 13 } }; Polygon(dc, rr, 3); SelectObject(dc, ob); DeleteObject(rb);
}

static void passband(double& f1, double& f2) {
    int md = g_rx.mode.load(); double lo = g_rx.bwLo.load(), hi = g_rx.bwHi.load(), sh = g_rx.ifShift.load();
    if (md == M_USB || md == M_CW || md == M_DIG) { double c = md == M_CW ? g_cwPitch : 0.0; f1 = g_rxHz + lo + sh - c; f2 = g_rxHz + hi + sh - c; }
    else if (md == M_LSB) { f1 = g_rxHz - hi - sh; f2 = g_rxHz - lo - sh; }
    else { f1 = g_rxHz - hi + sh; f2 = g_rxHz + hi + sh; }
}

static uint32_t* g_fb = nullptr; static int g_fbW = 0, g_fbH = 0;   // tampon de l image en cours
// 1.67 : voile de la bande passante ecrit directement dans le tampon : GDI+ etait tres lent sur une grande surface (WFM : 180 kHz). Table 0-255 calculee une fois par les memes fonctions : image identique
static bool blendFast(const RECT& r, COLORREF key, const std::function<void(HDC, const RECT&)>& slow) {
    if (!g_fb) return false; struct Lut { uint8_t v[3][256]; }; static std::map<COLORREF, Lut> cache; auto it = cache.find(key);
    if (it == cache.end()) { BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = 256; bi.bmiHeader.biHeight = -1; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        void* pv = nullptr; HDC m = CreateCompatibleDC(nullptr); HBITMAP b = CreateDIBSection(m, &bi, DIB_RGB_COLORS, &pv, nullptr, 0); if (!b) { DeleteDC(m); return false; } HGDIOBJ o = SelectObject(m, b); uint32_t* q = (uint32_t*)pv;
        for (uint32_t i = 0; i < 256; i++) q[i] = i * 0x010101u; RECT rr = { 0, 0, 256, 1 }; slow(m, rr); GdiFlush(); Lut l; for (int i = 0; i < 256; i++) for (int c = 0; c < 3; c++) l.v[c][i] = (uint8_t)(q[i] >> (8 * c));
        SelectObject(m, o); DeleteObject(b); DeleteDC(m); if (cache.size() > 32) cache.clear(); it = cache.emplace(key, l).first; }
    const Lut& l = it->second; const int x0 = std::max(0, (int)r.left), x1 = std::min(g_fbW, (int)r.right), y0 = std::max(0, (int)r.top), y1 = std::min(g_fbH, (int)r.bottom);
    if (G) G->Flush(gp::FlushIntentionSync); GdiFlush();
    for (int y = y0; y < y1; y++) { uint32_t* q = g_fb + (size_t)y * g_fbW; for (int x = x0; x < x1; x++) { const uint32_t c = q[x]; q[x] = (c & 0xFF000000u) | l.v[0][c & 255] | ((uint32_t)l.v[1][(c >> 8) & 255] << 8) | ((uint32_t)l.v[2][(c >> 16) & 255] << 16); } }
    return true;
}
static void drawWaterfall(HDC dc) {
    int W_ = R_wf.right - R_wf.left, H_ = R_wf.bottom - R_wf.top; if (W_ < 8 || H_ < 2 || g_wf.empty() || g_wfW != W_ || g_wfH != H_) { fillR(dc, R_wf, 0); return; }
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = W_; bi.bmiHeader.biHeight = -H_; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    SetDIBitsToDevice(dc, R_wf.left, R_wf.top, W_, H_, 0, 0, 0, H_, g_wf.data(), &bi, DIB_RGB_COLORS);
    SetBkMode(dc, TRANSPARENT);
    for (int y = 6; y < H_ - 8; y += 20) { int sec = g_wfStamp.size() > (size_t)y ? wfShow(g_wfStamp[y]) : -1; if (sec < 0) continue; std::wstring s = W(L"%02d:%02d:%02d", sec / 3600, (sec / 60) % 60, sec % 60);
        txt(dc, 3, R_wf.top + y + 1, s, RGB(0, 0, 0), fStamp); txt(dc, 2, R_wf.top + y, s, RGB(255, 255, 255), fStamp); }
    double f1, f2; passband(f1, f2); int xc = freqToX(g_rxHz);
    lineD(dc, xc, R_wf.top, xc, R_wf.bottom, RGB(255, 60, 60));
    int xa = std::max<int>(R_wf.left, freqToX(f1)), xb = std::min<int>(R_wf.right, std::max(freqToX(f2), freqToX(f1) + 1));
    if (xb > xa) { auto slow = [](HDC d, const RECT& q) { HDC m = CreateCompatibleDC(d); HBITMAP bm = CreateCompatibleBitmap(d, 1, 1); HGDIOBJ ob = SelectObject(m, bm); SetPixel(m, 0, 0, RGB(100, 160, 255)); BLENDFUNCTION bf = { AC_SRC_OVER, 0, 55, 0 }; AlphaBlend(d, q.left, q.top, q.right - q.left, q.bottom - q.top, m, 0, 0, 1, 1, bf); SelectObject(m, ob); DeleteObject(bm); DeleteDC(m); };
        RECT q = { xa, R_wf.top, xb, R_wf.bottom }; if (!blendFast(q, 0xFF000001, slow)) slow(dc, q); }
    if (g_mx >= R_spec.left && g_mx < R_spec.right && g_my >= R_spec.top && g_my < R_spec.bottom) {   // souris dans le spectre : meme frequence dans la cascade (frequence seule)
        lineD(dc, g_mx, R_wf.top, g_mx, R_wf.bottom, RGB(255, 60, 60)); long long hz = (long long)llround(xToFreq(g_mx)); std::wstring t1 = W(L"%lld %03lld Hz", hz / 1000, hz % 1000);
        int tx = std::min(g_mx + 8, (int)R_wf.right - 110), ty = R_wf.top + 4; txt(dc, tx + 1, ty + 1, t1, RGB(0, 0, 0), fTiny); txt(dc, tx, ty, t1, RGB(255, 235, 0), fTiny);
    }
    if (g_mx >= R_wf.left && g_mx < R_wf.right && g_my >= R_wf.top && g_my < R_wf.bottom) {          // frequence et heure sous le pointeur
        lineD(dc, g_mx, R_wf.top, g_mx, R_wf.bottom, RGB(255, 60, 60));
        double f = xToFreq(g_mx); long long hz = (long long)llround(f); int row = g_my - R_wf.top; int sec = (g_wfStamp.size() > (size_t)row) ? wfShow(g_wfStamp[row]) : -1;
        std::wstring t1 = W(L"%lld %03lld Hz", hz / 1000, hz % 1000), t2 = sec >= 0 ? W(L"%02d:%02d:%02d", sec / 3600, (sec / 60) % 60, sec % 60) : L"";
        int tx = std::min(g_mx + 8, (int)R_wf.right - 110), ty = std::max(g_my - 14, (int)R_wf.top + 2);
        txt(dc, tx + 1, ty + 1, t1, RGB(0, 0, 0), fTiny); txt(dc, tx, ty, t1, RGB(255, 235, 0), fTiny); txt(dc, tx + 1, ty + 14, t2, RGB(0, 0, 0), fTiny); txt(dc, tx, ty + 13, t2, RGB(255, 235, 0), fTiny);
    }
}

static void spectrumFill(const std::vector<float>& line, const RECT& r, double top, double range, bool withLine, int fx1 = -1, int fx2 = -1) {
    int W_ = r.right - r.left, H_ = r.bottom - r.top; if (!G || W_ < 4 || (int)line.size() < W_) return;
    std::vector<gp::PointF> pts; pts.reserve(W_ + 3); pts.push_back(gp::PointF((float)r.left, (float)r.bottom));
    for (int x = 0; x < W_; x++) { float s = line[x];
        double t = (s - (top - range)) / range; float y = (float)(r.bottom - clampf(t, 0, 1) * H_); pts.push_back(gp::PointF((float)(r.left + x), std::floor(y))); }
    pts.push_back(gp::PointF((float)r.right, (float)r.bottom));
    gp::LinearGradientBrush grad(gp::PointF(0, (float)r.top), gp::PointF(0, (float)r.bottom), gp::Color(220, 255, 70, 40), gp::Color(210, 0, 50, 150));
    gp::Color cols[5] = { gp::Color(255, 235, 40, 20), gp::Color(255, 225, 190, 10), gp::Color(255, 30, 165, 40), gp::Color(255, 0, 100, 120), gp::Color(255, 0, 40, 140) }; gp::REAL pos[5] = { 0.f, 0.22f, 0.5f, 0.78f, 1.f };
    const SpecSt& ss = SPEC_ST[(g_specStyle >= 0 && g_specStyle < 6) ? g_specStyle : 0];
    if (g_specStyle > 0) for (int i = 0; i < 5; i++) { double u = i / 4.0; cols[i] = gp::Color(255, (BYTE)(ss.top[0] + u * (ss.bot[0] - ss.top[0])), (BYTE)(ss.top[1] + u * (ss.bot[1] - ss.top[1])), (BYTE)(ss.top[2] + u * (ss.bot[2] - ss.top[2]))); }
    grad.SetInterpolationColors(cols, pos, 5);
    gp::GraphicsPath clip; clip.AddRectangle(gp::RectF((float)r.left, (float)r.top, (float)W_, (float)H_)); G->SetClip(&clip);
    G->SetSmoothingMode(gp::SmoothingModeNone);
    if (fx1 >= 0) { int a = std::max<int>(r.left, fx1), b2 = std::min<int>(r.right, fx2); gp::GraphicsPath c2; c2.AddRectangle(gp::RectF((float)a, (float)r.top, (float)std::max(0, b2 - a), (float)H_)); G->SetClip(&c2); }
    G->FillPolygon(&grad, pts.data(), (int)pts.size());
    if (fx1 >= 0) G->SetClip(&clip);
    if (withLine) { gp::Pen pen(gp::Color(255, (BYTE)ss.line[0], (BYTE)ss.line[1], (BYTE)ss.line[2]), 1.f); G->DrawLines(&pen, pts.data() + 1, (int)pts.size() - 2); }
    G->SetSmoothingMode(gp::SmoothingModeAntiAlias); G->ResetClip(); G->Flush(gp::FlushIntentionSync);
}
static void drawSpectrum(HDC dc) {
    RECT r = R_spec; int W_ = r.right - r.left, H_ = r.bottom - r.top; if (W_ < 8 || H_ < 8) return;
    fillR(dc, r, RGB(0, 0, 14)); SetBkMode(dc, TRANSPARENT);
    for (int d = 0; d <= (int)g_rangeDb; d += 10) { int y = r.top + (int)((double)d / g_rangeDb * H_); lineD(dc, r.left, y, r.right, y, RGB(60, 28, 40)); }
    spectrumFill(g_line, r, g_refDb, g_rangeDb, true);
    for (int d = 0; d <= (int)g_rangeDb; d += 10) { double db = g_refDb - d; int y = r.top + (int)((double)d / g_rangeDb * H_); txt(dc, 3, y + 1, W(L"%d", (int)db), RGB(255, 255, 255), fTiny); }
    double f1, f2; passband(f1, f2); int x1 = freqToX(f1), x2 = freqToX(f2), xc = freqToX(g_rxHz);
    int xa = std::max<int>(r.left, x1), xb = std::min<int>(r.right, std::max(x2, x1 + 1));
    if (xb > xa && G) { const gp::Color vc = GCm(70, 90, 160, 255); auto slow = [&](HDC d, const RECT& q) { gp::Graphics g(d); g.SetSmoothingMode(gp::SmoothingModeAntiAlias); g.SetPixelOffsetMode(gp::PixelOffsetModeHalf); g.SetCompositingQuality(gp::CompositingQualityHighQuality); gp::SolidBrush sb(vc); g.FillRectangle(&sb, (int)q.left, (int)q.top, (int)(q.right - q.left), (int)(q.bottom - q.top)); g.Flush(gp::FlushIntentionSync); };
        RECT q = { xa, r.top, xb, r.bottom }; const COLORREF k = RGB(vc.GetR(), vc.GetG(), vc.GetB()); if (!blendFast(q, k, slow)) slow(dc, q); }
    lineD(dc, xc, r.top, xc, r.bottom, RGB(255, 70, 70));
    float mx = -200; for (float v : g_line) mx = std::max(mx, v);
    txt(dc, r.right - 6, r.top + 3, W(L"RF %s%d dBFS", mx > -35 ? L"" : L"< ", (int)(mx > -35 ? mx : -35)), RGB(255, 170, 0), fTiny, TA_RIGHT);
    if (g_mx >= r.left && g_mx < r.right && g_my >= r.top && g_my < r.bottom && (int)g_line.size() > g_mx - r.left) {   // curseur de mesure comme HDSDR
        lineD(dc, g_mx, r.top, g_mx, r.bottom, RGB(235, 40, 40));
        double f = xToFreq(g_mx); float lv = g_line[g_mx - r.left];
        double fs = srcFs(), bw = fs / g_fftN; int nb = std::max(1, (int)(500.0 / bw)); double pw = 0; int b0 = (int)floor(binOf(f)) - nb / 2; for (int b = b0; b < b0 + nb; b++) if (b >= 0 && b < g_fftN) pw += pow(10.0, g_sm[b] / 10.0);
        long long hz = (long long)llround(f); std::wstring t1 = W(L"%lld %03lld Hz", hz / 1000, hz % 1000), t2 = W(L"%.1f dB@RBW peak | %.1f dB/500.0 Hz #", lv, 10 * log10(pw + 1e-20));
        int tx = std::min(g_mx + 6, (int)r.right - 260), ty = std::min(std::max(g_my - 10, (int)r.top + 2), (int)r.bottom - 30);
        txt(dc, tx + 1, ty + 1, t1, RGB(0, 0, 0), fTiny); txt(dc, tx, ty, t1, RGB(255, 235, 0), fTiny); txt(dc, tx + 1, ty + 14, t2, RGB(0, 0, 0), fTiny); txt(dc, tx, ty + 13, t2, RGB(255, 235, 0), fTiny);
    }
}

static void drawAF(HDC dc) {
    if (R_afSpec.right - R_afSpec.left < 8 || R_afSpec.bottom - R_afSpec.top < 16) return;   // 1.42 : zone absente (affichage essentiel) : sinon boucle sans fin sur le pas des dB
    RECT a = R_afWf; int aw = a.right - a.left, ah = a.bottom - a.top;
    if (aw > 8 && ah > 1 && g_afW == aw && g_afH == ah) { BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = aw; bi.bmiHeader.biHeight = -ah; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        SetDIBitsToDevice(dc, a.left, a.top, aw, ah, 0, 0, 0, ah, g_afwf.data(), &bi, DIB_RGB_COLORS); } else fillR(dc, a, 0);
    RECT s = R_afScale; fillR(dc, s, RGB(0, 0, 0)); SetBkMode(dc, TRANSPARENT);
    lineD(dc, s.left, s.top + 2, s.right, s.top + 2, RGB(255, 255, 255), 1);
    double sp_ = afSpan(); double stepA = sp_ > 3000 ? 500 : (sp_ > 1500 ? 250 : (sp_ > 700 ? 100 : 50));
    for (double f = 0; f <= sp_ + 0.1; f += stepA / 5) { int x = s.left + (int)(f / sp_ * (s.right - s.left - 1)); bool major = fmod(f + 0.01, stepA) < 0.5; lineD(dc, x, s.top + 2, x, s.top + (major ? 7 : 4), RGB(255, 255, 255));
        if (major && f > 0 && f < sp_ - stepA / 2) txt(dc, x, s.top + 4, W(L"%d", (int)(f + 0.5)), RGB(255, 255, 255), fTiny, TA_CENTER); }
    RECT sp = R_afSpec; int W_ = sp.right - sp.left, H_ = sp.bottom - sp.top; fillR(dc, sp, RGB(0, 0, 14));
    double range = std::max(10.0f, g_afHi - g_afLo);
    int dStep = 3; while ((double)dStep / range * H_ < 15) dStep += 3;
    for (int d = 0; d <= (int)range; d += dStep) { int y = sp.top + (int)((double)d / range * H_); lineD(dc, sp.left, y, sp.right, y, RGB(60, 28, 40)); }
    { int md0 = g_rx.mode.load(); double lo0 = isSsb(md0) ? g_rx.bwLo.load() : 0, hi0 = g_rx.bwHi.load(); int fx1 = sp.left + (int)(lo0 / afSpan() * W_), fx2 = sp.left + (int)(hi0 / afSpan() * W_); spectrumFill(g_afLine, sp, g_afHi, range, true, fx1, fx2); }
    for (int d = 0; d <= (int)range; d += dStep) { int y = sp.top + (int)((double)d / range * H_); txt(dc, sp.left + 2, y + 1, W(L"%d", (int)(g_afHi - d)), RGB(255, 255, 255), fTiny); }
    int md = g_rx.mode.load(); double lo = g_rx.bwLo.load(), hi = g_rx.bwHi.load(); if (!isSsb(md)) lo = 0;
    int x1 = sp.left + (int)(lo / afSpan() * W_), x2 = sp.left + (int)(hi / afSpan() * W_);
    lineD(dc, x1, sp.top, x1, sp.bottom, RGB(255, 80, 80)); lineD(dc, x2, sp.top, x2, sp.bottom, RGB(255, 80, 80));
    if (g_rx.notchOn.load()) { Biquad nq[8]; double nbw = g_rx.notchBw.load(); for (double nf : g_notches) { int nn = notchDesign(48000.0, nf, nbw, nq); int xa = sp.left + (int)((nf - nbw * 1.6) / afSpan() * W_), xb = sp.left + (int)((nf + nbw * 1.6) / afSpan() * W_), xs = sp.left + (int)((nf - nbw / 2) / afSpan() * W_), xe = sp.left + (int)((nf + nbw / 2) / afSpan() * W_); xa = std::max(xa, (int)sp.left); xb = std::min(xb, (int)sp.right - 1); int hh = sp.bottom - 2 - (sp.top + 2), py = 0, px = 0; for (int xx = xa; xx <= xb; xx++) { double hz = (double)(xx - sp.left) / W_ * afSpan(); double db = 20 * log10(notchMag(nq, nn, 48000.0, hz) + 1e-9); int yy = sp.top + 2 + (int)(std::min(1.0, std::max(0.0, -db / 70.0)) * hh); if (xx >= xs && xx <= xe && ((xx - xs) % 3) == 0) lineD(dc, xx, yy, xx, sp.bottom - 2, RGB(150, 20, 20)); if (xx > xa) lineD(dc, px, py, xx, yy, RGB(255, 30, 30)); px = xx; py = yy; } } }   // filtre dessine : courbe de reponse reelle, zone coupee hachuree
    float mx = -200; for (float v : g_afLine) mx = std::max(mx, v); txt(dc, sp.right - 6, sp.top + 3, W(L"AF %d dBFS", (int)mx), RGB(0, 255, 0), fTiny, TA_RIGHT);
    if (fabs(g_rx.ifShift.load()) > 0.5f) txt(dc, sp.right - 6, sp.top + 17, W(L"IF shift %+.0f Hz (clic milieu = 0)", (double)g_rx.ifShift.load()), RGB(255, 170, 0), fTiny, TA_RIGHT);
    if (g_mx >= sp.left && g_mx < sp.right && g_my >= sp.top && g_my < sp.bottom && (int)g_afLine.size() > g_mx - sp.left) {   // curseur de mesure audio
        lineD(dc, g_mx, sp.top, g_mx, sp.bottom, RGB(0, 230, 0)); double hzA = (double)(g_mx - sp.left) / W_ * afSpan(); float lv = g_afLine[g_mx - sp.left];
        std::wstring t1 = W(L"%d Hz", (int)hzA), t2 = W(L"%.1f dB", lv); int tx = std::min(g_mx + 6, (int)sp.right - 70), ty = std::min(std::max(g_my - 10, (int)sp.top + 2), (int)sp.bottom - 30);
        txt(dc, tx + 1, ty + 1, t1, RGB(0, 0, 0), fTiny); txt(dc, tx, ty, t1, RGB(255, 235, 0), fTiny); txt(dc, tx + 1, ty + 14, t2, RGB(0, 0, 0), fTiny); txt(dc, tx, ty + 13, t2, RGB(255, 235, 0), fTiny);
    }
}

// ---- chiffres de frequence : position des chiffres sans zeros non significatifs ----
static const int DOTW = 10;
// nombre de chiffres affiches : 8 jusqu'a 99 999 999 Hz, puis 9 (VHF), 10 (UHF / SHF), 11 ; au-dela de 8 chiffres les chiffres sont reduits pour tenir dans la meme largeur
static int digCount(double f) { long long h = (long long)llround(f); return h >= 10000000000LL ? 11 : h >= 1000000000LL ? 10 : h >= 100000000LL ? 9 : 8; }
static int digW(int n) { return n <= 8 ? 24 : n == 9 ? 21 : n == 10 ? 19 : 17; }
static int dotW(int n) { return n <= 8 ? DOTW : n == 9 ? 9 : 8; }
static HFONT freqFont(int n) { return n <= 8 ? fFreq : n == 9 ? fFreq9 : n == 10 ? fFreq10 : fFreq11; }
static int freqDigits(double f, const RECT& row, int* xs, wchar_t* dg, int* first, int* nOut = nullptr) {
    int n = digCount(f); long long h = (long long)llround(f); wchar_t d[16]; swprintf(d, 16, L"%0*lld", n, h);
    int fi = 0; if (nOut) *nOut = n;
    *first = fi; int x = row.left + 6; int dw = digW(n), dtw = dotW(n);
    for (int i = 0; i < n; i++) { dg[i] = d[i]; xs[i] = x; if (i >= fi) { x += dw; if (i < n - 1 && (n - 1 - i) % 3 == 0) x += dtw; } }
    return fi;
}
static void drawFreqRow(HDC dc, const RECT& row, double f, COLORREF col) {
    int xs[12]; wchar_t dg[12]; int fi, n; freqDigits(f, row, xs, dg, &fi, &n); int dw = digW(n); HFONT ff = freqFont(n);
    for (int i = fi; i < n; i++) {
        wchar_t c[2] = { dg[i], 0 };
        bool hov = g_mx >= xs[i] && g_mx < xs[i] + dw && g_my >= row.top && g_my < row.bottom;
        txt(dc, xs[i] + 1, row.top - 3, c, RGB(40, 50, 80), ff); txt(dc, xs[i], row.top - 4, c, hov ? RGB(255, 255, 255) : col, ff);
        if (hov) lineD(dc, xs[i], row.bottom - 3, xs[i] + dw - 2, row.bottom - 3, RGB(255, 235, 60), 2);
        if (i < n - 1 && (n - 1 - i) % 3 == 0) { txt(dc, xs[i] + dw - 2, row.top - 3, L".", RGB(40, 50, 80), ff); txt(dc, xs[i] + dw - 3, row.top - 4, L".", col, ff); }
    }
}
static void drawFreq(HDC dc) {
    fillR(dc, R_freq, 0);
    drawFreqRow(dc, R_freq, g_rxHz, RGB(185, 198, 235));
}

static void setSquelchFromDial(int x, int y) {   // l'aiguille de squelch suit la souris : angle > niveau en dB
    RECT r = R_dial; int cx = r.right - 10, cy = r.bottom - 8; double th = atan2((double)(cy - y), (double)(x - cx)); double fr = clampf((PI - th) / (PI / 2), 0, 1);
    double val = fr <= 0.6 ? fr / 0.6 * 9.0 : 9.0 + (fr - 0.6) / 0.4 * 10.0; double db = dbmOfS(val, (val - 9.0) * 6.0) + 73.0 + g_s9Db - g_sOff;   // inverse de l affichage : l aiguille de squelch suit la souris a la meme echelle que celle du signal
    g_rx.squelchDb = val <= 0.0 ? -200.f : (float)clampf(db, -140, -20); if (g_rx.squelchDb.load() > -199) g_sqSaved = g_rx.squelchDb.load();
}
static const double S_PRE[5][2] = { { 0.0, 0.05 }, { 0.2, 0.5 }, { 0.3, 1.0 }, { 0.6, 2.0 }, { 1.0, 4.0 } };   // retenue (s), constante de retombee (s)
static const wchar_t* const S_PRE_NAMES[5] = { L"Très rapide (retenue 0 s, retombée 0,05 s)", L"Rapide (0,2 s, 0,5 s)", L"Moyen (0,3 s, 1 s)", L"Lent (0,6 s, 2 s)", L"Très lent (1 s, 4 s)" };
static float g_sAvgDb = -140.f;   // moyenne lente (0,5 s) : sert a l etalonnage
static float sMeterSmoothed() {   // S-metre type condensateur : monte tout de suite, garde le maximum g_sHold secondes, puis retombe avec la constante g_sDecay (une mise a jour par image)
    static ULONGLONG last = 0, tHold = 0; static float cur = -140.f; ULONGLONG now = GetTickCount64(); float raw = g_rx.sMeterDb.load(); if (g_source == 5) raw += (float)(g_kiwi.dbmOffset() + 73.0 + g_s9Db - g_sOff);   /* KiwiSDR : gain fixe connu -> dBm a son antenne (sans l etalonnage de la cle) */
    if (now == last) return cur; double dt = last ? (double)(now - last) / 1000.0 : 1.0; last = now;
    if (cur < -139.f || fabsf(raw - cur) > 60.f) { cur = raw; tHold = now; g_sAvgDb = raw; return cur; }
    g_sAvgDb += (float)((raw - g_sAvgDb) * (1.0 - exp(-dt / 0.5)));
    if (raw >= cur) { cur = raw; tHold = now; }
    else if ((double)(now - tHold) / 1000.0 >= g_sHold) { double tau = g_sDecay > 0.01 ? g_sDecay : 0.01; cur = raw + (float)((cur - raw) * exp(-dt / tau)); }
    return cur;
}
static float sMeterShown() { return g_sPep ? g_rx.pepDb.load() : sMeterSmoothed(); }
static RECT sqBox() { return RECT{ R_dial.left + 2, R_dial.top + 20, R_dial.left + 24, R_dial.top + 36 }; }   // carre SQ : sous le rectangle RMS, aligne a gauche
static RECT pepBox() { return RECT{ R_dial.left + 2, R_dial.top + 2, R_dial.left + 40, R_dial.top + 18 }; }
static void drawDial(HDC dc) {
    RECT r = R_dial; fillR(dc, r, RGB(0, 0, 0));
    float s9 = (float)g_s9Db; double val = sOfDbm(dbmOfRaw(sMeterShown() + g_sOff));
    auto frac = [&](double v) { return v > 9 ? clampf(0.6 + (v - 9) * 6.0 / 60.0 * 0.4, 0, 1) : clampf(v / 9.0 * 0.6, 0, 0.6); };
    int cx = r.right - 10, cy = r.bottom - 8, rad = std::min(r.right - r.left - 20, r.bottom - r.top - 14);
    auto pt = [&](double fr, double rr) { double th = (180.0 - 90.0 * fr) * PI / 180.0; POINT p = { cx + (int)(rr * cos(th)), cy - (int)(rr * sin(th)) }; return p; };
    if (G) { gp::Pen gpn(GCm(255, 40, 205, 70), 4.f), rpn(GCm(255, 235, 40, 40), 4.f); gpn.SetStartCap(gp::LineCapRound); rpn.SetEndCap(gp::LineCapRound);
        G->DrawArc(&gpn, (float)(cx - rad), (float)(cy - rad), (float)(2 * rad), (float)(2 * rad), 180.f, 54.f); G->DrawArc(&rpn, (float)(cx - rad), (float)(cy - rad), (float)(2 * rad), (float)(2 * rad), 234.f, 36.f); G->Flush(gp::FlushIntentionSync); }
    SetBkMode(dc, TRANSPARENT);
    for (int i = 1; i <= 9; i += 2) { double fr = i / 9.0 * 0.6; POINT p1 = pt(fr, rad - 4), p2 = pt(fr, rad - 11), tp = pt(fr, rad - 21); lineD(dc, p1.x, p1.y, p2.x, p2.y, RGB(255, 255, 255)); txt(dc, tp.x, tp.y - 5, W(L"%d", i), RGB(255, 255, 255), fDial, TA_CENTER); }
    for (int i = 20; i <= 40; i += 20) { double fr = 0.6 + 0.4 * i / 60.0; POINT p1 = pt(fr, rad - 4), p2 = pt(fr, rad - 11), tp = pt(fr, i == 20 ? rad - 21 : rad - 14); lineD(dc, p1.x, p1.y, p2.x, p2.y, RGB(255, 255, 255)); txt(dc, tp.x, tp.y - 5, W(L"+%d", i), RGB(255, 255, 255), fDial, TA_CENTER); }
    if (g_rx.squelchDb.load() > -199) { double sv = sOfDbm(dbmOfRaw(g_rx.squelchDb.load() + g_sOff));   /* meme echelle que l aiguille du signal (avec l offset d etalonnage) */ POINT sq = pt(frac(sv), rad - 4); if (G) { gp::Pen sp(GCm(255, 140, 220, 255), 1.6f); G->DrawLine(&sp, (float)cx, (float)cy, (float)sq.x, (float)sq.y); gp::SolidBrush sb(GCm(255, 140, 220, 255)); G->FillEllipse(&sb, (float)sq.x - 4.f, (float)sq.y - 4.f, 8.f, 8.f); G->Flush(gp::FlushIntentionSync); } }
    POINT n = pt(frac(val), rad - 6);
    if (G) { gp::Pen sh(GCm(90, 0, 0, 0), 3.f); G->DrawLine(&sh, (float)cx + 1, (float)cy + 1, (float)n.x + 1, (float)n.y + 1); gp::Pen nd(GCm(255, 240, 245, 255), 1.8f); nd.SetEndCap(gp::LineCapRound); G->DrawLine(&nd, (float)cx, (float)cy, (float)n.x, (float)n.y);
        gp::SolidBrush pb(GCm(255, 170, 215, 255)); G->FillEllipse(&pb, (float)cx - 5.f, (float)cy - 5.f, 10.f, 10.f); G->Flush(gp::FlushIntentionSync); }
    { RECT pbR = pepBox(); gRoundBox(pbR, 0.5f, RGB(28, 46, 120), RGB(22, 38, 108), RGB(60, 90, 180)); txt(dc, (pbR.left + pbR.right) / 2, pbR.top + 1, g_sPep ? L"PEP" : L"RMS", RGB(235, 235, 255), fTiny, TA_CENTER); }
    { RECT sbR = sqBox(); bool on = g_rx.squelchDb.load() > -199; if (on) gRoundBox(sbR, 0.5f, RGB(0, 170, 70), RGB(0, 150, 62), RGB(90, 235, 130)); else gRoundBox(sbR, 0.5f, RGB(28, 46, 120), RGB(22, 38, 108), RGB(60, 90, 180)); txt(dc, (sbR.left + sbR.right) / 2, sbR.top + 1, L"SQ", on ? RGB(255, 255, 255) : RGB(160, 170, 210), fTiny, TA_CENTER); }
}
static void drawMeter(HDC dc) {
    RECT r = R_meter; fillR(dc, r, RGB(0, 0, 0)); frameR(dc, r, RGB(150, 100, 20));
    if (g_hrlConn && g_txOn) { fillR(dc, r, RGB(150, 25, 25)); txt(dc, (r.left + r.right) / 2, r.top + 2, g_muteOnTx ? L"TX — son coupé" : L"TX", RGB(255, 255, 255), fSmall, TA_CENTER); return; }
    double db = dbmOfRaw(sMeterShown() + g_sOff), val = sOfDbm(db);
    std::wstring sl = g_meterDb ? W(L"%.1f dBm", db) : (val <= 9 ? W(L"S%.0f +0 dB", std::max(0.0, val)) : W(L"S9 +%.0f dB", (val - 9) * 6.0));
    { std::wstring tt = trw(sl); SelectObject(dc, fSmall); SIZE sz = {}; GetTextExtentPoint32W(dc, tt.c_str(), (int)tt.size(), &sz);   // texte centre exactement dans le rectangle (horizontal et vertical)
      txt(dc, r.left + (r.right - r.left - sz.cx) / 2, r.top + (r.bottom - r.top - sz.cy) / 2, sl, RGB(255, 170, 0), fSmall); }
}

static bool g_recBlink = false;
static void drawTransport(HDC dc, const Btn& b, bool hot) {
    RECT r = b.r; fillR(dc, r, RGB(60, 60, 64)); if (hot) { RECT in = r; InflateRect(&in, -2, -2); fillR(dc, in, RGB(76, 80, 100)); frameR(dc, in, RGB(90, 120, 190)); }
    int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2; bool rec = g_recAfOn, ps = rec && g_recAf.paused.load(); HBRUSH ob;
    auto poly = [&](COLORREF c, POINT* p, int n) { HBRUSH br = CreateSolidBrush(UM(c)); HPEN pn = CreatePen(PS_SOLID, 1, UM(c)); HGDIOBJ o1 = SelectObject(dc, br), o2 = SelectObject(dc, pn); Polygon(dc, p, n); SelectObject(dc, o1); SelectObject(dc, o2); DeleteObject(br); DeleteObject(pn); };
    (void)ob;
    if (b.id == B_RECAF) { bool bl = ((GetTickCount() / 500) & 1) != 0; COLORREF c = UM(rec ? (ps ? RGB(128, 128, 20) : (bl ? RGB(255, 30, 30) : RGB(255, 150, 0))) : RGB(150, 20, 20)); HBRUSH br = CreateSolidBrush(c); HPEN pn = CreatePen(PS_SOLID, 1, c); HGDIOBJ o1 = SelectObject(dc, br), o2 = SelectObject(dc, pn); Ellipse(dc, cx - 6, cy - 6, cx + 7, cy + 7); SelectObject(dc, o1); SelectObject(dc, o2); DeleteObject(br); DeleteObject(pn); }
    else if (b.id == B_PAUSE) { COLORREF c = ps ? RGB(255, 40, 40) : RGB(255, 230, 0); RECT a = { cx - 6, cy - 6, cx - 2, cy + 6 }, d = { cx + 2, cy - 6, cx + 6, cy + 6 }; fillR(dc, a, c); fillR(dc, d, c); }
    else if (b.id == B_STOPREC) { RECT a = { cx - 5, cy - 5, cx + 6, cy + 6 }; fillR(dc, a, RGB(245, 245, 245)); }
    else if (b.id == B_RECDIR) { RECT tab = { cx - 9, cy - 7, cx - 1, cy - 3 }, body = { cx - 9, cy - 4, cx + 10, cy + 7 }, front = { cx - 9, cy - 1, cx + 10, cy + 7 }; fillR(dc, tab, RGB(222, 168, 40)); fillR(dc, body, RGB(240, 196, 64)); fillR(dc, front, RGB(255, 214, 92)); frameR(dc, body, RGB(150, 110, 20)); }   // dossier de l explorateur
}
// 1.64 : cache des boutons : un bouton dont la position, le texte, les couleurs, la police et le fond sont inchanges est recopie au lieu d etre redessine (image identique)
struct BtnCache { unsigned long long key = 0; std::vector<uint32_t> px; }; static std::map<int, BtnCache> g_btnCache;
static unsigned long long fnv(unsigned long long h, const void* p, size_t n) { const unsigned char* c = (const unsigned char*)p; for (size_t i = 0; i < n; i++) { h ^= c[i]; h *= 1099511628211ULL; } return h; }
static bool btnRectOk(const RECT& r) { return g_fb && r.left >= 0 && r.top >= 0 && r.right <= g_fbW && r.bottom <= g_fbH && r.right > r.left && r.bottom > r.top; }
static unsigned long long btnBgHash(const RECT& r) { unsigned long long h = 1469598103934665603ULL; for (int y = r.top; y < r.bottom; y++) { const uint32_t* p = g_fb + (size_t)y * g_fbW + r.left; for (int x = 0; x < r.right - r.left; x++) { h ^= p[x]; h *= 1099511628211ULL; } } return h; }
static HFONT narrowFont(HDC dc, HFONT f, const std::wstring& t, int want) {   // 1.68 : meme police, lettres resserrees, pour qu un mot traduit trop long (« AGC schnell ») tienne dans son bouton ; nullptr = inutile, sinon a detruire
    HGDIOBJ o = SelectObject(dc, f); SIZE s = {}; TEXTMETRICW tm = {}; LOGFONTW lf = {}; HFONT r = nullptr; GetTextMetricsW(dc, &tm); GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &s);
    if (s.cx > want && GetObjectW(f, sizeof lf, &lf)) { const int h0 = lf.lfHeight;   // d abord 1 px de moins en hauteur, lettres normales ; sinon la hauteur d origine, lettres de plus en plus etroites
        auto essai = [&](int ht, int w) { lf.lfHeight = ht; lf.lfWidth = w; HFONT n = CreateFontIndirectW(&lf); SelectObject(dc, n); if (r) DeleteObject(r); r = n; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &s); return s.cx <= want; };
        bool ok = essai(h0 + (h0 < 0 ? 1 : -1), 0); for (int w = tm.tmAveCharWidth - 1; !ok && w >= 3; w--) ok = essai(h0, w); }
    SelectObject(dc, o); return r;
}
static void drawBtn(HDC dc, const Btn& b, bool hot) {
    if (b.style == 12) { txt(dc, b.r.left, b.r.top + 6, g_vfoB ? L"VFO B" : L"VFO A", hot ? RGB(255, 235, 60) : RGB(255, 255, 255), fMed); if (hot) lineD(dc, b.r.left, b.r.bottom - 4, b.r.left + 58, b.r.bottom - 4, RGB(255, 235, 60), 1); return; }
    if (b.style == 10) { drawTransport(dc, b, hot); return; }
    bool on = btnOn(b.id); std::wstring t = b.t;
    COLORREF bg, fg, bd; int st = b.style;
    if (st == 1) { bg = RGB(0, 62, 62); bd = RGB(0, 110, 110); fg = RGB(240, 230, 185);
        if (b.id == B_START) { t = g_running ? L"Stop" : L"Start"; if (g_running) { bg = RGB(0, 205, 0); bd = RGB(60, 255, 60); fg = RGB(0, 0, 0); } }
        else if (b.id == B_SDRDEV && g_running) { bg = RGB(0, 205, 0); bd = RGB(60, 255, 60); fg = RGB(0, 0, 0); }
        if (hot && bg == RGB(0, 62, 62)) bg = RGB(0, 88, 88); }
    else if (st == 2) { bg = on ? RGB(92, 105, 134) : RGB(66, 76, 100); bd = RGB(120, 130, 155); fg = on ? RGB(255, 235, 60) : RGB(238, 238, 244); if (hot && !on) bg = RGB(82, 94, 122); }
    else if (st == 3) { bg = on ? RGB(0, 170, 70) : RGB(28, 54, 132); bd = on ? RGB(90, 235, 130) : RGB(64, 96, 186); fg = on ? RGB(255, 255, 255) : RGB(190, 205, 248); if (hot && !on) bg = RGB(42, 74, 166); if (hot && on) bg = RGB(0, 190, 80);   // actif = vert
        if (b.id >= B_FPRE && b.id < B_FPRE + 5) { t = fpLabel(b.id - B_FPRE); }
        else if (b.id == B_AGCCYC) { static const wchar_t* n[] = { L"AGC arrêt", L"AGC rapide", L"AGC moy.", L"AGC lent" }; t = n[g_agcSel & 3]; } }   // 1.53 : la touche AGC affiche toujours la vitesse (le bouton Auto est a part)
    else if (st == 5) { bg = on ? RGB(255, 140, 0) : RGB(0, 120, 60); bd = on ? RGB(190, 105, 0) : RGB(0, 150, 75); fg = RGB(255, 255, 255); if (hot && !on) bg = RGB(0, 140, 72); if (b.id == B_RECAF && g_recAfOn) { int sec = (int)(g_recAf.frames() / 48000); t = W(L"REC %d:%02d", sec / 60, sec % 60); } }
    else if (st == 6) { bg = RGB(42, 72, 134); bd = RGB(84, 124, 194); fg = RGB(155, 222, 255); if (hot) bg = RGB(58, 92, 164); if (on) { bg = RGB(30, 134, 74); fg = RGB(255, 255, 255); } }
    else { bg = on ? RGB(0, 124, 194) : RGB(38, 46, 66); bd = RGB(84, 96, 124); fg = on ? RGB(255, 255, 255) : RGB(208, 218, 238); if (hot && !on) bg = RGB(54, 66, 92); }
    if ((b.id == B_MUTE) && on) { bg = RGB(176, 32, 32); fg = RGB(255, 255, 255); }
    if (b.id == B_PTT) { bg = on ? RGB(235, 20, 20) : RGB(150, 28, 28); bd = on ? RGB(255, 120, 120) : RGB(205, 70, 70); fg = RGB(255, 255, 255); if (hot && !on) bg = RGB(180, 36, 36); if (!on && !g_sync) { bg = RGB(64, 64, 70); bd = RGB(96, 96, 104); fg = RGB(140, 140, 148); }   /* 1.44 : grise sans Sync */
        if (on) { t = L"● TX"; if (g_pttByBtn && g_pttTimeout > 0) { int rest = (int)g_pttTimeout - (int)((GetTickCount() - g_pttT0) / 1000); if (rest < 0) rest = 0; t += W(L" %d:%02d", rest / 60, rest % 60); } } }
    if (b.id == B_MODE + M_FM && g_wfm && on) t = L"WFM";
    t = trw(t);
    unsigned long long ck = 0; const bool cOk = G && btnRectOk(b.r);
    if (cOk) { struct { RECT r; COLORREF a, c, d; int st, on, ptt; HFONT f1, f2, f3; } kk; memset(&kk, 0, sizeof kk); kk.r = b.r; kk.a = UM(bg); kk.c = UM(bd); kk.d = UM(fg); kk.st = st; kk.on = on ? 1 : 0; kk.ptt = b.id == B_PTT ? 1 : 0; kk.f1 = fMed; kk.f2 = fSmall; kk.f3 = fTiny;
        ck = fnv(btnBgHash(b.r), &kk, sizeof kk); ck = fnv(ck, t.data(), t.size() * sizeof(wchar_t)); if (!ck) ck = 1;
        auto it = g_btnCache.find(b.id); const int bw = b.r.right - b.r.left;
        if (it != g_btnCache.end() && it->second.key == ck && it->second.px.size() == (size_t)bw * (b.r.bottom - b.r.top)) { G->Flush(gp::FlushIntentionSync); GdiFlush(); for (int y = b.r.top; y < b.r.bottom; y++) memcpy(g_fb + (size_t)y * g_fbW + b.r.left, it->second.px.data() + (size_t)(y - b.r.top) * bw, (size_t)bw * 4); return; } }
    struct BtnStore { const Btn& b; unsigned long long k; ~BtnStore() { if (!k || !G) return; G->Flush(gp::FlushIntentionSync); GdiFlush(); const int bw = b.r.right - b.r.left; BtnCache& c = g_btnCache[b.id]; c.key = k; c.px.resize((size_t)bw * (b.r.bottom - b.r.top)); for (int y = b.r.top; y < b.r.bottom; y++) memcpy(c.px.data() + (size_t)(y - b.r.top) * bw, g_fb + (size_t)y * g_fbW + b.r.left, (size_t)bw * 4); } } store{ b, ck };
    if (G) gRoundBox(b.r, 0.5f, shade(UM(bg), 5), shade(UM(bg), -4), bd); else { fillR(dc, b.r, bg); frameR(dc, b.r, bd); }
    HFONT use = (b.id == B_PTT) ? fMed : (st == 1 || st == 3 || st == 2 || st == 6) ? fSmall : fTiny; SIZE sz; SelectObject(dc, use); GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz);
    const int av = b.r.right - b.r.left - 6; if (sz.cx > av) { use = fTiny; SelectObject(dc, use); GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz); }
    HFONT nar = sz.cx > av ? narrowFont(dc, fTiny, t, av) : nullptr; if (nar) SelectObject(dc, nar);
    HRGN rg = CreateRectRgn(b.r.left + 2, b.r.top + 1, b.r.right - 2, b.r.bottom - 1); SelectClipRgn(dc, rg);
    SetTextColor(dc, UM(fg)); SetTextAlign(dc, TA_CENTER | TA_TOP); SetBkMode(dc, TRANSPARENT);
    TextOutW(dc, (b.r.left + b.r.right) / 2, b.r.top + (b.r.bottom - b.r.top - sz.cy) / 2, t.c_str(), (int)t.size());
    SelectClipRgn(dc, nullptr); DeleteObject(rg); if (nar) { SelectObject(dc, fSmall); DeleteObject(nar); }
    if (st == 2 && on) { gp::Pen up(GCm(255, 255, 235, 60), 2.f); if (G) { G->DrawLine(&up, (float)b.r.left + 5, (float)b.r.bottom - 3.5f, (float)b.r.right - 5, (float)b.r.bottom - 3.5f); G->Flush(gp::FlushIntentionSync); } }
}
static void drawDrop(HDC dc, const Drop& d) {
    if (G) gRoundBox(d.r, 0.5f, RGB(8, 8, 10), RGB(4, 4, 6), RGB(120, 120, 128)); else { fillR(dc, d.r, RGB(8, 8, 8)); frameR(dc, d.r, RGB(110, 110, 110)); }
    RECT cl = { d.r.left + 2, d.r.top + 1, d.r.right - 14, d.r.bottom - 1 }; HRGN rg = CreateRectRgnIndirect(&cl); SelectClipRgn(dc, rg);
    txt(dc, d.r.left + 6, d.r.top + (d.r.bottom - d.r.top - 15) / 2, d.text(), RGB(255, 175, 0), fSmall); SelectClipRgn(dc, nullptr); DeleteObject(rg);
    if (G) { float cy = (float)(d.r.top + (d.r.bottom - d.r.top) / 2); gp::PointF p[3] = { gp::PointF((float)d.r.right - 12, cy - 2.f), gp::PointF((float)d.r.right - 5, cy - 2.f), gp::PointF((float)d.r.right - 8.5f, cy + 2.5f) }; gp::SolidBrush sb(GCm(255, 215, 215, 220)); G->FillPolygon(&sb, p, 3); G->Flush(gp::FlushIntentionSync); }
}
static int sldVw4() {   // zone du chiffre du curseur Gain : largeur du texte le plus large (-30,0 dB) + 4 px (environ 1 mm) pour que la regle ne touche jamais le signe moins
    static int v = 0; if (!v) { HDC d = GetDC(nullptr); HGDIOBJ o = SelectObject(d, fTiny); int w = 0; const wchar_t* t[] = { L"-30,0 dB", L"-20,0 dB", L"-28,5 dB", L"-31,5 dB" }; for (auto q : t) { SIZE sz = {}; GetTextExtentPoint32W(d, q, (int)wcslen(q), &sz); w = std::max<int>(w, sz.cx); } SelectObject(d, o); ReleaseDC(nullptr, d); v = w + 4; }
    return v;
}
static void drawSlider(HDC dc, const Sld& s) {
    RECT r = s.r; double v = s.get(); double t = clampf((v - s.mn) / (s.mx - s.mn), 0, 1);
    auto track = [&](float x1, float x2, float y) { if (!G) { lineD(dc, (int)x1, (int)y, (int)x2, (int)y, RGB(200, 200, 200), 2); return; } gp::Pen p1(GCm(255, 225, 228, 235), 2.f), p2(GCm(255, 60, 62, 72), 1.f); p1.SetStartCap(gp::LineCapRound); p1.SetEndCap(gp::LineCapRound); G->DrawLine(&p1, x1, y, x2, y); G->DrawLine(&p2, x1, y + 1.5f, x2, y + 1.5f); };
    auto knob = [&](float kx, float cy, float w, float h) { if (!G) { RECT k = { (int)(kx - w / 2), (int)(cy - h / 2), (int)(kx + w / 2), (int)(cy + h / 2) }; fillR(dc, k, RGB(95, 100, 110)); return; } RECT k = { (int)(kx - w / 2), (int)(cy - h / 2), (int)(kx + w / 2), (int)(cy + h / 2) }; gRoundBox(k, 0.5f, RGB(110, 114, 126), RGB(84, 88, 100), RGB(225, 228, 238)); };
    if (s.style == 9) { if (s.vis && !s.vis()) return; txt(dc, r.left, r.top - 2, s.fmt(0), RGB(255, 255, 255), fTiny);
        int my = (r.top + r.bottom) / 2, x1 = r.left + 44; lineD(dc, x1 + 3, my, r.right - 3, my, RGB(200, 200, 205), 2); int kx = x1 + 5 + (int)(t * (r.right - x1 - 10)); RECT k = { kx - 4, r.top, kx + 4, r.bottom }; fillR(dc, k, RGB(120, 124, 136)); frameR(dc, k, RGB(210, 214, 225)); return; }
    if (s.style == 3) { float ty = (float)(r.top + r.bottom) / 2; track((float)r.left, (float)r.right, ty); float kx = r.left + (float)t * (r.right - r.left - 8) + 4;
        if (G) { gp::SolidBrush kb(GCm(255, 150, 215, 255)); gp::Pen kp(GCm(255, 240, 250, 255), 1.f); G->FillEllipse(&kb, kx - 4.5f, ty - 4.5f, 9.f, 9.f); G->DrawEllipse(&kp, kx - 4.5f, ty - 4.5f, 9.f, 9.f); G->Flush(gp::FlushIntentionSync); } return; }
    if (s.style == 2) { float ty = (float)(r.top + r.bottom) / 2; float tx1 = (float)r.left + 4, tx2 = (float)r.right - 4; track(tx1, tx2, ty); knob(tx1 + (float)t * (tx2 - tx1), ty, 9.f, (float)(r.bottom - r.top - 2)); return; }
    int lw = s.style == 4 ? 36 : 92, vw = s.style == 4 ? sldVw4() : 44; std::wstring lbl = (s.label == L"AGC Thresh." && g_rx.agcAuto.load()) ? std::wstring(L"AGC Auto") : s.label;
    { std::wstring lt = trw(lbl); SIZE ls = {}; SelectObject(dc, fSmall); GetTextExtentPoint32W(dc, lt.c_str(), (int)lt.size(), &ls); int room = (r.right - vw - r.left) - 24; lw = std::min(std::max(lw, (int)ls.cx + 6), std::max(lw, room)); }   // libelle traduit plus long : la glissiere commence apres le texte
    txt(dc, r.left, r.top + (s.style == 4 ? -2 : 1), lbl, RGB(255, 255, 255), fSmall);
    float tx1 = (float)(r.left + lw), tx2 = (float)(r.right - vw), ty = (float)(r.top + r.bottom) / 2;
    track(tx1, tx2, ty); knob(tx1 + (float)t * (tx2 - tx1), ty, 10.f, (float)(r.bottom - r.top - 2));
    std::wstring vt = s.fmt(v); if (!vt.empty()) txt(dc, r.right, r.top + 1, vt, RGB(255, 175, 0), fTiny, TA_RIGHT);
}

static double cpuPercent() {
    static ULONGLONG lastT = 0, lastP = 0; static double last = 0; FILETIME c, e, k, u, now; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u); GetSystemTimeAsFileTime(&now);
    auto L = [](FILETIME f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; };
    ULONGLONG t = L(now), p = L(k) + L(u);
    if (lastT && t - lastT > 10000000ULL) { SYSTEM_INFO si; GetSystemInfo(&si); last = 100.0 * (double)(p - lastP) / (double)(t - lastT) / std::max<DWORD>(1, si.dwNumberOfProcessors); lastT = t; lastP = p; }
    else if (!lastT) { lastT = t; lastP = p; }
    return last;
}

// 1.48 : debit IQ mesure (toutes sources) ; SDRplay : file audio dimensionnee sur la plus longue rafale IQ recente, marge automatique
static void spAudioSizing(int rt, std::wstring& audTxt) {
    static uint64_t c0 = 0; static DWORD t0 = 0; DWORD tn = GetTickCount(); uint64_t cn = g_iqCnt.load();
    if (!t0 || cn < c0) { t0 = tn; c0 = cn; g_iqMeas = 0; } else if (tn - t0 >= 2000) { g_iqMeas = (double)(cn - c0) * 1000.0 / (double)(tn - t0); t0 = tn; c0 = cn; }
    if (g_iqMeas > 0) audTxt += W(L", débit IQ mesuré : %.0f Hz", g_iqMeas);
    if (g_source != 1 || rt <= 0 || g_aud.rate <= 0) return;
    static DWORD tw = 0, ta = 0; static float prev = 0; static uint64_t u0 = 0;
    if (!tw) tw = tn; if (!ta) { ta = tn; u0 = g_aud.underruns; }
    if (tn - tw >= 8000) { tw = tn; prev = g_iqGapCur.load(); g_iqGapCur = 0.f; }
    // marge automatique : apres 10 s de flux, plus de 10 ms de son manquant en 2 s -> marge +15 % (max 250 %), conservee dans reglages.ini
    if (tn - ta >= 2000) { uint64_t u = g_aud.underruns; if (u < u0) u0 = u;
        if (cn > (uint64_t)rt * 10 && u - u0 > (uint64_t)(g_aud.rate / 100) && g_spMargin < 250) g_spMargin = std::min(250.0, g_spMargin + 15);
        u0 = u; ta = tn; }
    float gap = std::max(prev, g_iqGapCur.load());
    if (gap >= 4.f) { int gf = std::min(3300, (int)(gap * (float)(g_spMargin / 100.0) * g_aud.rate / 1000.0f)); int fp = (int)(g_aud.periodMs * g_aud.rate / 1000.0 + 0.5);
        g_rx.audioFillTarget = fp / 2 + 70 + gf; g_aud.keepFrames = fp + 120 + gf; g_aud.dropAbove = fp * 3 + 300 + 2 * gf; }
    g_spGapShown = gap; audTxt += W(trw(L", rafale IQ max %.0f ms, marge %.0f %%").c_str(), gap, g_spMargin);
}

static bool statusRec() { for (const wchar_t* k : { L"Enregistrement MP3 : ", L"Enregistrement IQ : ", L"Enregistrement IQ terminé : ", L"MP3 indisponible, enregistrement WAV conservé : " }) if (g_status.rfind(trw(k), 0) == 0) return true; return false; }   // 1.68 : reconnu dans toutes les langues
static std::wstring buildTitle() {
    std::wstring t = APP_TITLE;
    t += g_source == 5 ? kiwiTitle() : g_source == 4 ? remTitle() : g_source == 3 ? L"  |  " + widen(g_rtl.model()) : g_source == 2 ? L"  |  " + widen(g_rx8.model().empty() ? std::string("RX888") : g_rx8.model()) : g_source == 1 ? L"  |  SDRplay " + widen(g_sp.model()) : std::wstring(L"  |  ColibriNANO"); if (g_source != 4) t += remTitle();
    if (g_running && !(g_source == 5 && !devRunning())) {   // KiwiSDR coupe : on montre la raison (g_status) au lieu des compteurs
        double lat = 0; int rt = ColibriDevice::rateHz(g_rateCode); lat = rt ? (84.0 * std::max(2, (int)(rt * 0.002 / 84.0 + 0.5)) / rt * 1000.0) : 0; double ring = g_rx.audio.fill() * 1000.0 / std::max(1, g_aud.rate);
        std::wstring audTxt = g_audReleased ? trw(L"audio libéré (Mute)") : W(trw(L"audio %s %.1f ms, latence ≈ %.0f ms").c_str(), g_aud.exclusiveMode ? trw(L"exclusif").c_str() : trw(L"partagé").c_str(), g_aud.periodMs, lat + 3.0 + g_aud.periodMs + ring + g_rx.fxDelayMs());
        if (g_aud.underruns) audTxt += W(trw(L", trous audio : %llu (marge +%d)").c_str(), (unsigned long long)g_aud.underruns, g_rx.audio.extra.load());   // images audio manquantes (file vide) depuis le demarrage : cause de craquements
        spAudioSizing(rt, audTxt);
        t += W(L"  |  SR: %d > %d  |  LO %s Hz%s  |  %s  |  ", rt, g_aud.rate, fmtFreq(hwLo()).c_str(), g_ifMode ? trw(L" (FI)").c_str() : L"", audTxt.c_str());
        t += W(trw(L"perdus : %llu").c_str(), (unsigned long long)(devOverruns() - g_lostBase)); t += W(L"  |  %s%s", MODE_W[g_rx.mode.load()], g_rx.invert.load() ? trw(L" miroir").c_str() : L"");
    } else t += L"  |  " + trw(g_status);
    if (g_rigWant) { std::string rm; { std::lock_guard<std::mutex> l(g_hrlMu); rm = g_radioMode; } t += L"  |  " + (g_hrlConn ? W(trw(L"Poste (%s) : %lld Hz %s").c_str(), trw(RIG_IF_NAMES[g_rigIf]).c_str(), (long long)g_radioHz.load(), widen(rm).c_str()) : W(trw(L"Poste (%s) : %s").c_str(), trw(RIG_IF_NAMES[g_rigIf]).c_str(), rigGetStatus().c_str())); }
    else if (g_hrlOn && g_source != 4) { std::string rm; { std::lock_guard<std::mutex> l(g_hrlMu); rm = g_radioMode; }
        t += L"  |  " + (g_hrlConn ? W(L"HamRadioLink : %s %lld Hz %s", g_hrlCtl ? trw(L"pilotage").c_str() : trw(L"lecture").c_str(), (long long)g_radioHz.load(), widen(rm).c_str()) : W(L"HamRadioLink : %s", (GetTickCount() - g_appT0 > 12000 ? trw(L"non connecté (serveur IP activé ?)") : trw(L"connexion…")).c_str())); }
    if (!g_running && g_status.find(L"rreur") == std::wstring::npos) return t;
    if (g_running && (statusRec() || g_source == 4)) t += L"  |  " + trw(g_status);   // 1.42 : client distant : etat de la liaison et messages du serveur
    return t;
}
// ---- envoi de l image a la fenetre : reduction rapide (moyenne par surface, comme HALFTONE, en 4 fils) puis transmission des seules lignes modifiees ----
struct AxisW { std::vector<int> i0, cnt, off, w; };
static void axisBuild(AxisW& a, int sn, int dn) {
    a.i0.assign(dn, 0); a.cnt.assign(dn, 1); a.off.assign(dn, 0); a.w.clear(); double s = (double)sn / dn;
    for (int d = 0; d < dn; d++) {
        double x0 = d * s, x1 = (d + 1) * s; int i0 = std::min(sn - 1, (int)floor(x0)), i1 = std::min(sn - 1, std::max(i0, (int)ceil(x1) - 1));
        a.i0[d] = i0; a.cnt[d] = i1 - i0 + 1; a.off[d] = (int)a.w.size();
        std::vector<double> t; double sum = 0; for (int i = i0; i <= i1; i++) { double ov = std::min(x1, (double)(i + 1)) - std::max(x0, (double)i); if (ov < 0) ov = 0; t.push_back(ov); sum += ov; }
        if (sum <= 0) { for (auto& v : t) v = 1.0; sum = (double)t.size(); }
        int acc = 0; for (size_t k = 0; k < t.size(); k++) { int wi = (k + 1 == t.size()) ? 65536 - acc : (int)floor(t[k] / sum * 65536.0 + 0.5); acc += wi; a.w.push_back(wi); }
    }
}
// 1.64 : fils de reduction permanents (avant : 8 fils crees puis detruits a chaque image, plus couteux que le calcul lui-meme)
struct ScalePool {
    static const int NT = 4; std::mutex mu; std::condition_variable cv, done; std::function<void(size_t, size_t)> job; size_t n = 0; int gen = 0, left = 0; bool started = false;
    void start() { started = true; for (int t = 1; t < NT; t++) std::thread([this, t] { int seen = 0; for (;;) { std::function<void(size_t, size_t)> j; size_t nn;
        { std::unique_lock<std::mutex> l(mu); cv.wait(l, [&] { return gen != seen; }); seen = gen; j = job; nn = n; }
        j(nn * t / NT, nn * (t + 1) / NT); { std::lock_guard<std::mutex> l(mu); if (--left == 0) done.notify_one(); } } }).detach(); }
    void run(size_t count, const std::function<void(size_t, size_t)>& f) {
        if (count < 32) { f(0, count); return; } if (!started) start();
        { std::lock_guard<std::mutex> l(mu); job = f; n = count; left = NT - 1; gen++; } cv.notify_all(); f(0, count / NT);
        std::unique_lock<std::mutex> l(mu); done.wait(l, [&] { return left == 0; }); job = nullptr; }
};
static ScalePool g_scalePool;
static void scaleBox(const uint32_t* src, int sw, int sh, uint32_t* dst, int dw, int dh) {
    // seules les bandes de lignes source modifiees depuis l image precedente sont recalculees (le reste de tmp / dst est conserve : resultat identique a un calcul complet)
    static AxisW ax, ay; static int kSW = 0, kDW = 0, kSH = 0, kDH = 0; static std::vector<uint32_t> tmp, prevSrc, tmpOld; static std::vector<int> from; static int lastD = 1; static const uint32_t* lastDst = nullptr;
    bool full = false;
    if (kSW != sw || kDW != dw) { axisBuild(ax, sw, dw); kSW = sw; kDW = dw; full = true; } if (kSH != sh || kDH != dh) { axisBuild(ay, sh, dh); kSH = sh; kDH = dh; full = true; }
    if (tmp.size() != (size_t)dw * sh || prevSrc.size() != (size_t)sw * sh || lastDst != dst) full = true;
    if (full) { tmp.assign((size_t)dw * sh, 0); prevSrc.assign((size_t)sw * sh, 0); lastDst = dst; }
    const int BAND = 8; const int nb = (sh + BAND - 1) / BAND; std::vector<char> chg(nb, 1);
    if (!full) for (int b = 0; b < nb; b++) { int y0 = b * BAND, y1 = std::min(sh, y0 + BAND); chg[b] = memcmp(src + (size_t)y0 * sw, prevSrc.data() + (size_t)y0 * sw, (size_t)(y1 - y0) * sw * 4) != 0; }
    std::vector<int> rowsC; for (int b = 0; b < nb; b++) if (chg[b]) for (int r = b * BAND; r < std::min(sh, (b + 1) * BAND); r++) rowsC.push_back(r);
    if (rowsC.empty()) return;
    // 1.64 : ligne source identique a une ligne de l image precedente (cascade qui defile, ligne inchangee dans une bande modifiee) : son passage horizontal est repris tel quel
    from.assign(sh, -1);
    if (!full) { int r0 = sh, r1 = -1; const size_t RB = (size_t)sw * 4;
        for (int r : rowsC) { const uint32_t* sr = src + (size_t)r * sw; int cand[10] = { 0, lastD }; int nc = 2; for (int d = -4; d <= 4; d++) if (d && d != lastD) cand[nc++] = d;
            for (int c = 0; c < nc; c++) { int q = r + cand[c]; if (q < 0 || q >= sh) continue; if (memcmp(sr, prevSrc.data() + (size_t)q * sw, RB) == 0) { from[r] = q; if (cand[c]) lastD = cand[c]; r0 = std::min(r0, q); r1 = std::max(r1, q); break; } } }
        if (r1 >= r0) { if (tmpOld.size() != tmp.size()) tmpOld.resize(tmp.size()); memcpy(tmpOld.data() + (size_t)r0 * dw, tmp.data() + (size_t)r0 * dw, (size_t)(r1 - r0 + 1) * dw * 4); } }
    std::vector<int> pre(sh + 1, 0); { std::vector<char> rc(sh, 0); for (int r : rowsC) rc[r] = 1; for (int r = 0; r < sh; r++) pre[r + 1] = pre[r] + rc[r]; }
    std::vector<int> outRows; for (int y = 0; y < dh; y++) { int a = ay.i0[y], e = a + ay.cnt[y]; if (pre[std::min(sh, e)] - pre[a] > 0) outRows.push_back(y); }
    auto pass1 = [&](size_t i0, size_t i1) { for (size_t q = i0; q < i1; q++) { int r = rowsC[q]; const uint32_t* s = src + (size_t)r * sw; uint32_t* o = tmp.data() + (size_t)r * dw;
        if (from[r] >= 0) { if (from[r] != r) memcpy(o, tmpOld.data() + (size_t)from[r] * dw, (size_t)dw * 4); continue; }
        for (int x = 0; x < dw; x++) { const int* w = &ax.w[ax.off[x]]; const uint32_t* p = s + ax.i0[x]; int n = ax.cnt[x]; unsigned B = 0, G = 0, R = 0;
            for (int k = 0; k < n; k++) { uint32_t v = p[k]; unsigned wk = (unsigned)w[k]; B += (v & 255) * wk; G += ((v >> 8) & 255) * wk; R += ((v >> 16) & 255) * wk; }
            o[x] = ((R + 32768) >> 16 << 16) | ((G + 32768) >> 16 << 8) | ((B + 32768) >> 16); } } };
    auto pass2 = [&](size_t i0, size_t i1) { for (size_t q = i0; q < i1; q++) { int y = outRows[q]; const int* w = &ay.w[ay.off[y]]; int n = ay.cnt[y]; const uint32_t* base = tmp.data() + (size_t)ay.i0[y] * dw; uint32_t* o = dst + (size_t)y * dw;
        for (int x = 0; x < dw; x++) { unsigned B = 0, G = 0, R = 0;
            for (int k = 0; k < n; k++) { uint32_t v = base[(size_t)k * dw + x]; unsigned wk = (unsigned)w[k]; B += (v & 255) * wk; G += ((v >> 8) & 255) * wk; R += ((v >> 16) & 255) * wk; }
            o[x] = ((R + 32768) >> 16 << 16) | ((G + 32768) >> 16 << 8) | ((B + 32768) >> 16); } } };
    { double pa = perfNow(); g_scalePool.run(rowsC.size(), pass1); double pb = perfNow(); g_scalePool.run(outRows.size(), pass2); g_perfMs[6] += pb - pa; g_perfMs[7] += perfNow() - pb;
      g_perfRows[0] += (long long)rowsC.size(); for (int r : rowsC) if (from[r] >= 0) g_perfRows[1]++; g_perfRows[2] += (long long)outRows.size(); }
    for (int b = 0; b < nb; b++) if (chg[b]) { int y0 = b * BAND, y1 = std::min(sh, y0 + BAND); memcpy(prevSrc.data() + (size_t)y0 * sw, src + (size_t)y0 * sw, (size_t)(y1 - y0) * sw * 4); }
}
static bool g_blitFull = true;   // true : la prochaine image est envoyee en entier a la fenetre
static void blitFrame(HDC wdc, const uint32_t* cur, int W_, int H_) {
    // seules les lignes qui ont change depuis l image precedente sont transmises (resultat strictement identique : la copie vers la fenetre est la partie la plus lente) ;
    // image complete a la premiere image, apres un changement de taille / deplacement / affichage, et toutes les 150 images par securite
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = W_; bi.bmiHeader.biHeight = -H_; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    static std::vector<uint32_t> prevF; static int pW = 0, pH = 0, sinceFull = 0; const size_t rowN = (size_t)W_;
    bool full = g_blitFull || pW != W_ || pH != H_ || prevF.size() != rowN * (size_t)H_ || ++sinceFull >= 150;
    if (full) { SetDIBitsToDevice(wdc, 0, 0, W_, H_, 0, 0, 0, H_, cur, &bi, DIB_RGB_COLORS); prevF.assign(cur, cur + rowN * (size_t)H_); pW = W_; pH = H_; g_blitFull = false; sinceFull = 0; return; }
    const int BAND = 8; const int nb = (H_ + BAND - 1) / BAND; std::vector<char> chg(nb, 0);
    for (int b = 0; b < nb; b++) { int y0 = b * BAND, y1 = std::min(H_, y0 + BAND); chg[b] = memcmp(cur + (size_t)y0 * rowN, prevF.data() + (size_t)y0 * rowN, (size_t)(y1 - y0) * rowN * 4) != 0; }
    int b = 0;
    while (b < nb) {
        if (!chg[b]) { b++; continue; }
        int e = b, gap = 0; for (int k = b + 1; k < nb && gap <= 3; k++) { if (chg[k]) { e = k; gap = 0; } else gap++; }   // groupe : bandes changees separees de 3 bandes au plus
        int y0 = b * BAND, y1 = std::min(H_, (e + 1) * BAND); BITMAPINFO b2 = bi; b2.bmiHeader.biHeight = -(y1 - y0);
        SetDIBitsToDevice(wdc, 0, y0, W_, y1 - y0, 0, 0, 0, y1 - y0, cur + (size_t)y0 * rowN, &b2, DIB_RGB_COLORS);
        memcpy(prevF.data() + (size_t)y0 * rowN, cur + (size_t)y0 * rowN, (size_t)(y1 - y0) * rowN * 4);
        b = e + 1;
    }
}
static int g_slowMs = -1; static bool g_slowOn = false;   // 1.67 : essai COLIBRI_SLOWPAINT=ms : dessin ralenti (PC lent simule) 12 s apres le lancement, ou des l export de COLIBRI_DIAG
static void paint(HDC wdc, int RW, int RH) {
    { static DWORD t0 = GetTickCount(); if (g_slowMs < 0) { wchar_t e[8] = {}; g_slowMs = GetEnvironmentVariableW(L"COLIBRI_SLOWPAINT", e, 8) ? _wtoi(e) : 0; } if (g_slowMs > 0 && (g_slowOn || GetTickCount() - t0 > 12000)) Sleep(g_slowMs); }
    int W_ = (int)ceil(RW / g_ui), H_ = (int)ceil(RH / g_ui);
    // tampon de dessin : bitmap DIB en memoire systeme (GDI/GDI+ y sont 2 a 5 fois plus rapides que sur un bitmap compatible ecran, qui peut etre en memoire GPU)
    static HDC dc = nullptr; static HBITMAP bm = nullptr; static void* dbits = nullptr; static int bW = 0, bH = 0; static HGDIOBJ ob = nullptr;   // 1.64 : tampon garde d une image a l autre (refait seulement si la taille change)
    if (!dc || bW != W_ || bH != H_) { if (dc) { SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); } bW = W_; bH = H_;
    dc = CreateCompatibleDC(wdc); BITMAPINFO dbi = {}; dbi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); dbi.bmiHeader.biWidth = W_; dbi.bmiHeader.biHeight = -H_; dbi.bmiHeader.biPlanes = 1; dbi.bmiHeader.biBitCount = 32; dbi.bmiHeader.biCompression = BI_RGB;
    dbits = nullptr; bm = CreateDIBSection(wdc, &dbi, DIB_RGB_COLORS, &dbits, nullptr, 0); if (!bm) { bm = CreateCompatibleBitmap(wdc, W_, H_); dbits = nullptr; } ob = SelectObject(dc, bm); }
    g_fb = (uint32_t*)dbits; g_fbW = W_; g_fbH = H_;
    RECT all = { 0, 0, W_, H_ }; fillR(dc, all, RGB(0, 0, 0)); SetBkMode(dc, TRANSPARENT);
    gp::Graphics gr(dc); gr.SetSmoothingMode(gp::SmoothingModeAntiAlias); gr.SetPixelOffsetMode(gp::PixelOffsetModeHalf); gr.SetCompositingQuality(gp::CompositingQualityHighQuality); G = &gr;
    perfMark(-1); drawWaterfall(dc); perfMark(0); drawScale(dc); perfMark(1); drawSpectrum(dc); perfMark(2);
    if (!g_running) {   // indicateur permanent : pas de reception (cle / recepteur absent ou arrete), rien n'est bloque
        int cx = (R_spec.left + R_spec.right) / 2, cy = (R_spec.top + R_spec.bottom) / 2 - 18;
        txt(dc, cx + 2, cy + 2, L"SANS RÉCEPTION", RGB(0, 0, 0), fBig, TA_CENTER); txt(dc, cx, cy, L"SANS RÉCEPTION", RGB(255, 40, 40), fBig, TA_CENTER);
        txt(dc, cx + 1, cy + 41, L"Clé / récepteur absent ou arrêté (la télécommande du poste reste active)", RGB(0, 0, 0), fSmall, TA_CENTER); txt(dc, cx, cy + 40, L"Clé / récepteur absent ou arrêté (la télécommande du poste reste active)", RGB(255, 120, 120), fSmall, TA_CENTER);
    }
    fillR(dc, R_bot, RGB(0, 0, 0));
    lineD(dc, 0, R_bot.top, W_, R_bot.top, RGB(90, 90, 90));
    perfMark(3); drawDial(dc); perfMark(4); drawMeter(dc); perfMark(5); drawFreq(dc); perfMark(6);
    for (auto& l : g_labels) { if (l.mode == 1) txt(dc, l.x, l.y, W(L"RBW %.1f Hz", srcFs() / g_fftN * (g_specWideSrc ? g_wEnbw : g_enbw)), RGB(255, 255, 255), fSmall); else if (l.mode == 2) txt(dc, l.x, l.y, W(L"RBW %.1f Hz", (double)std::max(1, g_aud.rate) / g_afN * g_aenbw), RGB(255, 255, 255), fSmall);
        else if (l.strip) { static const COLORREF C[] = { RGB(255, 30, 30), RGB(255, 255, 255), RGB(255, 30, 30), RGB(255, 30, 30), RGB(130, 200, 255) }; int ci = l.col; if (ci == 0) ci = (l.t == L"Spectrum") ? 1 : 0; if (l.t == L"Spectrum") ci = 1; txt(dc, l.x, l.y, l.t, C[ci < 5 ? ci : 0], fSmall); } else txt(dc, l.x, l.y, l.t, RGB(255, 255, 255), fMed); }
    perfMark(7); for (size_t i = 0; i < g_btns.size(); i++) drawBtn(dc, g_btns[i], (int)i == g_hoverBtn);
    perfMark(8); for (auto& d : g_drops) drawDrop(dc, d);
    for (auto& s : g_slds) drawSlider(dc, s);
    drawAF(dc); perfMark(9);
    // date / heure et charge
    { SYSTEMTIME st; if (g_utc) GetSystemTime(&st); else GetLocalTime(&st); txt(dc, 138, R_bot.top + 318, W(L"%02d/%02d/%04d %02d:%02d:%02d", st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute, st.wSecond), RGB(0, 255, 0), fMed);
      txt(dc, 138, R_bot.top + 340, W(L"CPU ColibrinanoLink : %.0f %%", cpuPercent()), RGB(0, 255, 0), fTiny);
      if (g_recAfOn) {   // comme HDSDR : Time / Size / FreeSpace, puis l'etat (clignote, olive en pause)
          long long fr = g_recAf.frames(); int sec = (int)(fr / 48000); double mb = (double)fr / 48000.0 * 16000.0 / 1048576.0;
          ULARGE_INTEGER fa = {}; GetDiskFreeSpaceExW(g_recDir.c_str(), &fa, nullptr, nullptr); double gb = (double)fa.QuadPart / 1073741824.0;
          txt(dc, 140, R_bot.top + 184, W(L"Durée %02d:%02d:%02d   Taille %.2f Mo   Libre %.2f Go", sec / 3600, (sec / 60) % 60, sec % 60, mb, gb), RGB(205, 220, 255), fTiny);
      } }
    G = nullptr; g_fb = nullptr;
    if (dbits) {
        GdiFlush();
        if (g_ui < 1.0) { static std::vector<uint32_t> outBuf; outBuf.resize((size_t)RW * RH); double pt = perfNow(); scaleBox((const uint32_t*)dbits, W_, H_, outBuf.data(), RW, RH); double pt2 = perfNow(); g_perfMs[3] += pt2 - pt; blitFrame(wdc, outBuf.data(), RW, RH); g_perfMs[4] += perfNow() - pt2; }
        else { double pt = perfNow(); blitFrame(wdc, (const uint32_t*)dbits, W_, H_); g_perfMs[4] += perfNow() - pt; }
    } else if (g_ui < 1.0) { SetStretchBltMode(wdc, HALFTONE); SetBrushOrgEx(wdc, 0, 0, nullptr); StretchBlt(wdc, 0, 0, RW, RH, dc, 0, 0, W_, H_, SRCCOPY); } else BitBlt(wdc, 0, 0, W_, H_, dc, 0, 0, SRCCOPY);
}

// ================= enregistrement =================
static std::wstring recName(const wchar_t* suffix, const wchar_t* ext = L"wav") {
    SYSTEMTIME st; GetSystemTime(&st);
    CreateDirectoryW(g_recDir.c_str(), nullptr); return g_recDir + W(L"\\ColibrinanoLink_%04d%02d%02d_%02d%02d%02dZ_%dkHz_%s.%s", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, (int)llround(g_rxHz / 1000.0), suffix, ext);
}
static void stopRecordings() {
    if (g_recAfOn) { g_rx.recAf = nullptr; Sleep(30); g_recAf.close(); g_recAfOn = false; }
    if (g_recIqOn) { g_rx.recIq = nullptr; Sleep(30); g_recIq.close(); g_recIqOn = false; }
}
static std::chrono::steady_clock::time_point g_recT0;
static void toggleRecAf() {
    if (g_recAfOn) {
        g_rx.recAf = nullptr; Sleep(30); std::wstring wav = g_recAf.path(); g_recAf.close(); g_recAfOn = false;
        std::wstring mp3 = wav.substr(0, wav.size() - 3) + L"mp3"; g_status = L"Conversion en MP3…";
        HWND hw = g_hwnd;
        std::thread([wav, mp3, hw] {
            bool ok = wavToMp3(wav, mp3, 48000, 1); if (ok) DeleteFileW(wav.c_str());
            std::wstring* m = new std::wstring(ok ? trw(L"Enregistrement MP3 : ") + mp3 : trw(L"MP3 indisponible, enregistrement WAV conservé : ") + wav);
            PostMessageW(hw, WM_APP + 7, 0, (LPARAM)m);
        }).detach();
        return;
    }
    if (!g_running) { g_status = L"REC : démarrer la réception d'abord"; return; }
    if (g_recAf.open(recName(L"AF"), 1, 48000, false)) { g_recAfOn = true; g_recT0 = std::chrono::steady_clock::now(); g_rx.recAf = &g_recAf; g_status = trw(L"REC en cours (MP3 à l'arrêt) : ") + g_recAf.path(); }
}
static void toggleRecIq() {
    if (g_recIqOn) { g_rx.recIq = nullptr; Sleep(30); g_recIq.close(); g_recIqOn = false; g_status = trw(L"Enregistrement IQ terminé : ") + g_recIq.path(); return; }
    if (!g_running) return;
    if (g_recIq.open(recName(L"RF"), 2, ColibriDevice::rateHz(g_rateCode), true)) { g_recIqOn = true; g_rx.recIq = &g_recIq; g_status = trw(L"Enregistrement IQ : ") + g_recIq.path(); }
}

// ================= fenetres de reglages =================
static std::vector<std::pair<std::wstring, std::wstring>> g_devs;
// ===== realignement automatique : mesure sur les porteuses de radiodiffusion (grille de 5 kHz) =====
// Les raies etroites du spectre RF sont ramenees a leur ecart a la grille de 5 kHz ; les porteuses de radiodiffusion s'y regroupent a l'ecart de l'axe.
// Procedure complete : le poste est accorde sur une bande de radiodiffusion puis passe dans chaque mode (LSB, USB, CW, CW-R, PKT-U, PKT-L, AM, FM) ;
// le decalage de chaque mode est mesure et corrige ; frequence et mode d'origine du poste sont remis a la fin.
struct AlignMode { const wchar_t* name; int mode; bool alt; };
static const AlignMode AL_MODES[8] = { { L"LSB", M_LSB, false }, { L"USB", M_USB, false }, { L"CW", M_CW, false }, { L"CW-R", M_CW, true }, { L"DIG haut (PKT-U)", M_DIG, false }, { L"DIG bas (PKT-L)", M_DIG, true }, { L"AM", M_AM, false }, { L"FM", M_FM, false } };
static const double AL_FREQ = 7300000.0;   // milieu de la bande de radiodiffusion 41 m (7,2 a 7,45 MHz)
struct AlignSt { bool on = false, full = false; int stage = 0, meas = 0, snaps = 0, target = 0, mi = 0, tries = 0; DWORD t0 = 0, tSnap = 0; std::vector<double> res; double err1 = 0, err2 = 0, delta = 0; bool flipped = false; int carriers = 0;
    std::wstring outFile, log; double origF = 0; int origMode = 0; bool origAlt = false; } g_al;
static void alignCollect(std::vector<double>& res) {
    double fs = ColibriDevice::rateHz(g_rateCode); int N = g_fftN;
    for (int k = 50; k < N - 50; k++) {
        float v = g_sm[k]; if (!(v >= g_sm[k - 1] && v > g_sm[k + 1] && v >= g_sm[k - 2] && v > g_sm[k + 2])) continue;
        double fr = g_lo + ((double)k / N - 0.5) * fs; if (fabs(fr - g_lo) > 0.42 * fs) continue;
        std::vector<float> nb; for (int d = 6; d <= 30; d++) { nb.push_back(g_sm[k - d]); nb.push_back(g_sm[k + d]); } std::sort(nb.begin(), nb.end()); float med = nb[nb.size() / 2];
        if (v - med < 18.f) continue;
        double a = g_sm[k - 1], b = v, c = g_sm[k + 1], den = a - 2 * b + c, dl = fabs(den) > 1e-9 ? 0.5 * (a - c) / den : 0.0; fr = g_lo + (((double)k + dl) / N - 0.5) * fs;
        double r = fmod(fr, 5000.0); if (r < 0) r += 5000.0; if (r >= 2500.0) r -= 5000.0; res.push_back(r);
    }
}
static bool alignEstimate(const std::vector<double>& res, int nSnap, double& off, int& carriers) {
    if (res.size() < 8) return false; const int NB = 1000; std::vector<int> h(NB, 0);       // classes de 5 Hz sur ±2500 Hz
    for (double r : res) { int b = (int)floor((r + 2500.0) / 5.0); if (b < 0) b = 0; if (b >= NB) b = NB - 1; h[b]++; }
    int best = -1, bestC = 0; for (int b = 0; b < NB; b++) { int c = 0; for (int d = -5; d <= 5; d++) c += h[(b + d + NB) % NB]; if (c > bestC) { bestC = c; best = b; } }
    double centre = -2500.0 + best * 5.0 + 2.5; std::vector<double> in; for (double r : res) { double d = r - centre; if (d > 2500) d -= 5000; if (d < -2500) d += 5000; if (fabs(d) <= 27.5) in.push_back(d); }
    double expected = (double)res.size() * 55.0 / 5000.0; if (in.size() < (size_t)std::max(3 * nSnap, 12) || in.size() < 4.0 * expected) return false;
    std::sort(in.begin(), in.end()); off = centre + in[in.size() / 2]; if (off > 2500) off -= 5000; if (off < -2500) off += 5000; carriers = (int)llround((double)in.size() / std::max(1, nSnap)); return true;
}
static double alignApply(double err, bool forceMode) {   // corrige l'axe de |err| : petit ecart = decalage global (horloge de la cle) ; grand ecart (ou mode force) = decalage du mode en cours
    double d; if (!forceMode && fabs(err) < 150.0) { d = g_rx.invert ? -err : err; g_ifGlobal += d; g_al.target = 0; }
    else { d = g_offInvert ? -err : err; g_off[effOffIdx()] += d; g_al.target = 1; }
    ifRecenter(); updateMirror(); if (g_running) devSetFreq(hwLo()); saveCalibration(); return d;
}
static void alignFinish(const std::wstring& m0) {
    const std::wstring msg = trw(m0); g_al.on = false; g_status = msg; if (!g_al.log.empty() && g_al.log.back() != L'\n') g_al.log += L"\n"; g_al.log += msg + L"\n";
    if (!g_al.outFile.empty()) { FILE* f = _wfopen(g_al.outFile.c_str(), L"w, ccs=UTF-8"); if (f) { fputws(g_al.log.c_str(), f); fclose(f); } PostMessageW(g_hwnd, WM_CLOSE, 0, 0); }
    else MessageBoxW(g_hwnd, g_al.full ? g_al.log.c_str() : msg.c_str(), L"Réalignement automatique", MB_OK | MB_ICONINFORMATION);
}
static void attAutoSet(double nd) { if (nd == g_attDb) return; g_rx.attStepCdb.fetch_add((int)std::lround((g_attDb - nd) * 100.0)); g_attDb = nd; devSetAtt(g_attDb); }   // 1.64 : pas compense dans le DSP puis efface en ~3 s (son sans a-coup)
static void attAutoTick() { if (g_source == 1) { spAutoTick(); return; } if (g_source == 5) return;   // ATT/preampli automatique : plus d'attenuation si le convertisseur sature, moins quand le signal est faible
    static DWORD tLast = 0, tLow = 0, tVeryLow = 0; if (!g_attAuto || !g_running) { tLow = tVeryLow = 0; return; }
    DWORD now = GetTickCount(); float pk = g_adcPk.load(); double db = 20.0 * log10((double)pk + 1e-9);
    if (db > -3.0) { if (now - tLast > 120) { double nd = g_attDb > 0.25 ? 0.0 : std::max(-31.5, g_attDb - 3.0); if (nd != g_attDb) { attAutoSet(nd); g_adcPk = 0.f; } tLast = now; } tLow = tVeryLow = 0; return; }   // pres de la pleine echelle
    if (db < -22.0 && g_attDb < -0.25) { if (!tLow) tLow = now; if (now - tLow > 5000) { attAutoSet(std::min(0.0, g_attDb + 1.5)); tLow = now; } } else tLow = 0;     // signal faible : on relache l'attenuation
    if (db < -28.0 && g_attDb > -0.25 && g_attDb < 0.25) { if (!tVeryLow) tVeryLow = now; if (now - tVeryLow > 12000) { attAutoSet(6.0); tVeryLow = now; } } else if (db > -12.0 && g_attDb > 0.25) { attAutoSet(0.0); tVeryLow = 0; } else tVeryLow = 0;
}
static void alignStart(bool full, const std::wstring& out = L"") {
    g_al = AlignSt(); g_al.full = full; g_al.outFile = out;
    if (full) {
        if (!(g_hrlConn && g_hrlCtl && g_sync && !g_vfoB && !g_txOn.load() && g_running)) { g_al.on = true; alignFinish(L"Réalignement complet impossible : il commande le poste. Il faut HamRadioLink connecté, « Piloter » actif, Sync actif, le VFO A choisi, le poste en réception et la réception démarrée."); return; }
        g_al.origF = (double)g_radioHz.load(); g_al.origMode = g_rx.mode.load(); g_al.origAlt = g_modeAlt[0]; g_al.on = true; g_al.stage = 10; g_al.t0 = GetTickCount(); g_status = L"Réalignement complet : accord sur 7,300 MHz…"; userTune(AL_FREQ); return;
    }
    g_al.on = true; g_al.stage = 0; g_al.meas = 1; g_status = L"Réalignement : stabilisation…";
}
static std::string upperStr(std::string s) { for (auto& ch : s) ch = (char)toupper((unsigned char)ch); return s; }
static void alignModeDone(const std::wstring& l0) { const std::wstring line = trw(l0);   // fin du travail sur un mode : suivant, ou remise en etat
    if (!g_al.full) { alignFinish(line); return; }
    g_al.log += trw(AL_MODES[g_al.mi].name) + L" : " + line + L"\n"; g_al.mi++; g_al.flipped = false; g_al.meas = 1;
    if (g_al.mi < 8) g_al.stage = 12; else g_al.stage = 20;
}
static void alignTick() {
    if (!g_al.on) return; DWORD now = GetTickCount();
    if (!g_running) { alignFinish(L"Réalignement interrompu : la réception n'est pas démarrée."); return; }
    if (g_al.full && g_al.stage < 20 && (g_txOn.load() || !g_hrlConn)) { g_al.log += trw(L"Interrompu : émission en cours ou liaison HamRadioLink perdue.\n"); g_al.stage = 20; }
    // ---- procedure complete : accord, modes, remise en etat ----
    if (g_al.stage == 10) { if (fabs((double)g_radioHz.load() - AL_FREQ) < 1.0 || now - g_al.t0 > 7000) { g_al.mi = 0; g_al.meas = 1; g_al.stage = 12; } return; }
    if (g_al.stage == 12) {
        const AlignMode& am = AL_MODES[g_al.mi]; g_al.tries = 0; g_al.t0 = now; g_modeAlt[0] = am.alt; applyMode(am.mode); layoutAll(); radioSetMode(am.mode, am.alt);
        g_status = W(L"Réalignement complet : mode %s (%d/8)", trw(am.name).c_str(), g_al.mi + 1); g_al.stage = 13; return;
    }
    if (g_al.stage == 13) {
        const AlignMode& am = AL_MODES[g_al.mi]; std::string cur; { std::lock_guard<std::mutex> l(g_hrlMu); cur = g_radioMode; }
        if (upperStr(cur) == upperStr(radioModeName(am.mode, am.alt))) { g_al.stage = 1; g_al.t0 = now; return; }
        if (now - g_al.t0 > 3500) { if (g_al.tries < 2) { g_al.tries++; g_al.t0 = now; radioSetMode(am.mode, am.alt); } else { alignModeDone(L"mode non obtenu sur le poste (ignoré)"); } }
        return;
    }
    if (g_al.stage == 20) {   // remise en etat : mode puis frequence d'origine
        radioSetMode(g_al.origMode, g_al.origAlt); g_modeAlt[0] = g_al.origAlt; applyMode(g_al.origMode); layoutAll(); userTune(g_al.origF); g_al.t0 = now; g_al.stage = 21; g_status = L"Réalignement complet : retour au mode et à la fréquence d'origine…"; return;
    }
    if (g_al.stage == 21) {
        if (now - g_al.t0 < 3500) return;
        alignFinish(W(L"Réalignement complet terminé. Décalage global %.1f Hz ; LSB %.0f, USB %.0f, CW %.0f, CW-R %.0f, DIG haut %.0f, DIG bas %.0f, AM %.0f, FM %.0f Hz. Poste remis sur %.3f kHz.", g_ifGlobal, g_off[OFF_LSB], g_off[OFF_USB], g_off[OFF_CWU], g_off[OFF_CWL], g_off[OFF_DIGU], g_off[OFF_DIGL], g_off[OFF_AM], g_off[OFF_FM], g_al.origF / 1000.0)); return;
    }
    // ---- mesure (commune) ----
    if (g_al.stage == 0) { g_al.t0 = now; g_al.stage = 1; return; }
    if (g_al.stage == 1) { if (now - g_al.t0 > 4500) { g_al.res.clear(); g_al.snaps = 0; g_al.tSnap = now; g_al.stage = 2; } return; }
    if (g_al.stage != 2 || now - g_al.tSnap < 2000) return;
    alignCollect(g_al.res); g_al.snaps++; g_al.tSnap = now; g_status = W(L"Réalignement : mesure %d (%d/6)", g_al.meas, g_al.snaps);
    if (g_al.snaps < 6) return;
    double off = 0; int car = 0; bool ok = alignEstimate(g_al.res, 6, off, car); g_al.stage = 1; g_al.t0 = now;
    if (!ok) { alignModeDone(g_al.meas == 1 ? L"pas assez de porteuses de radiodiffusion dans la bande visible (grille de 5 kHz). Accordez le poste vers une bande de radiodiffusion (par exemple 7,3 MHz) et recommencez." : L"la mesure de contrôle n'a pas pu être faite."); return; }
    bool forceMode = g_al.full && g_al.mi > 0;
    if (g_al.meas == 1) {
        g_al.err1 = off; g_al.carriers = car;
        if (fabs(off) < 2.5) { alignModeDone(W(L"déjà aligné (écart %+.1f Hz sur %d porteuses).", off, car)); return; }
        g_al.delta = alignApply(off, forceMode); g_al.meas = 2; return;
    }
    if (g_al.meas == 2) {
        g_al.err2 = off;
        if (fabs(off) <= std::max(3.0, 0.3 * fabs(g_al.err1))) { alignModeDone(W(L"écart %+.1f Hz → %+.1f Hz (%d porteuses) ; %s = %.1f.", g_al.err1, off, car, trw(g_al.target ? L"décalage du mode" : L"décalage global").c_str(), g_al.target ? g_off[effOffIdx()] : g_ifGlobal)); return; }
        if (!g_al.flipped) { g_al.flipped = true; if (g_al.target == 0) g_ifGlobal -= 2 * g_al.delta; else g_off[effOffIdx()] -= 2 * g_al.delta; ifRecenter(); updateMirror(); if (g_running) devSetFreq(hwLo()); saveCalibration(); g_al.meas = 3; return; }
    }
    alignModeDone(W(L"écart %+.1f Hz → %+.1f Hz (%d porteuses).", g_al.err1, off, car));
}

static int g_alignWant = 0;

// ---- reglage automatique du gain par bande : on vise le meme niveau de bruit (30e centile du spectre, +-25 kHz autour du centre) sur chaque bande
static const double BAND_CENTER[11] = { 1.85e6, 3.65e6, 5.3575e6, 7.1e6, 10.125e6, 14.2e6, 18.1e6, 21.2e6, 24.94e6, 28.5e6, 50.2e6 };
static float noiseNow() {
    int i0 = std::max(0, (int)binOf(g_lo - 25000)), i1 = std::min((int)g_sm.size() - 1, (int)binOf(g_lo + 25000)); if (i1 - i0 < 8) return -140.f;
    std::vector<float> v(g_sm.begin() + i0, g_sm.begin() + i1 + 1); size_t k = v.size() * 3 / 10; std::nth_element(v.begin(), v.begin() + k, v.end()); return v[k];
}
struct GainAutoSt { bool on = false, all = false; int stage = 0, bi = 0; DWORD t0 = 0, tS = 0; std::vector<float> samp; double origF = 0; std::wstring log; bool err = false; } g_ga;
static int g_gaResume = -1; static bool g_gaSkipAsk = false; static void gainAutoStart(bool all);   // bande ou reprendre apres une interruption
static void gainAutoFinish(const std::wstring& m0) { const std::wstring msg = trw(m0);
    g_ga.on = false; g_gainAutoOn = false; g_status = msg; saveSettings();
    std::wstring t = g_ga.log.empty() ? msg : (g_ga.log + L"\n" + msg); HWND ow = formTop(g_hwnd);
    if (g_ga.err && g_gaResume >= 0 && g_gaResume < 11) {
        t += W(L"\n\nLe réglage s'est arrêté avant la bande %s.\nReprendre à cette bande ?", BAND_GAIN_NAMES[g_gaResume]);
        if (MessageBoxW(ow, t.c_str(), L"Gain par bande", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) == IDYES) { g_gaSkipAsk = true; gainAutoStart(true); }
        return;
    }
    MessageBoxW(ow, t.c_str(), L"Gain par bande", MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
}
static void gainAutoStart(bool all) {
    g_ga = GainAutoSt(); g_ga.all = all;
    if (!g_running) { MessageBoxW(formTop(g_hwnd), L"La réception n'est pas démarrée.", L"Gain par bande", MB_OK | MB_ICONWARNING); return; }
    if (g_al.on) { MessageBoxW(formTop(g_hwnd), L"Un réalignement est en cours.", L"Gain par bande", MB_OK | MB_ICONWARNING); return; }
    if (all) {
        if (!(g_ifMode && g_hrlConn && g_hrlCtl && g_sync && !g_vfoB && !g_txOn.load())) { MessageBoxW(formTop(g_hwnd), L"Le réglage de toutes les bandes commande le poste (réception seulement, jamais d'émission).\nIl faut HamRadioLink connecté, « Piloter » actif, Sync actif, le VFO A choisi et le poste en réception.", L"Gain par bande", MB_OK | MB_ICONWARNING); return; }
        int st = 0; if (g_gaResume > 0 && g_gaResume < 11) { if (g_gaSkipAsk) st = g_gaResume; else { int r = MessageBoxW(formTop(g_hwnd), W(L"Le réglage précédent s'est arrêté avant la bande %s.\n\nOui = reprendre à cette bande\nNon = recommencer depuis 160 m\nAnnuler = ne rien faire", BAND_GAIN_NAMES[g_gaResume]).c_str(), L"Gain par bande", MB_YESNOCANCEL | MB_ICONQUESTION | MB_TOPMOST); if (r == IDCANCEL) return; if (r == IDYES) st = g_gaResume; } }
        g_gaSkipAsk = false; g_gaResume = -1;
        g_ga.origF = (double)g_radioHz.load(); g_ga.bi = st; g_ga.stage = 11; g_status = L"Gain par bande : parcours des bandes…";
    } else { g_ga.bi = bandGainIdx(g_rxHz); if (MessageBoxW(formTop(g_hwnd), W(L"Bande %s : accordez d'abord l'émetteur-récepteur (boîte de couplage, antenne) sur cette bande.\n\nCliquez sur OK seulement quand l'accord est terminé ; le bruit sera alors mesuré (6 s). Le programme n'émet jamais.", BAND_GAIN_NAMES[g_ga.bi]).c_str(), L"Gain par bande", MB_OKCANCEL | MB_ICONINFORMATION | MB_TOPMOST) != IDOK) return; g_ga.stage = 3; g_ga.t0 = GetTickCount(); g_status = W(L"Gain par bande : mesure du bruit sur %s…", BAND_GAIN_NAMES[g_ga.bi]); }
    g_ga.on = true; g_gainAutoOn = true;
}
static void gainAutoTick() {
    if (!g_ga.on) return; DWORD now = GetTickCount();
    if (!g_running || (g_ga.all && g_ga.stage < 20 && g_ga.stage != 14 && (g_txOn.load() || !g_hrlConn))) { if (g_ga.all && g_running) { g_ga.log += trw(L"Interrompu : émission en cours ou liaison HamRadioLink perdue.\n"); g_ga.err = true; g_gaResume = g_ga.bi; g_ga.stage = 20; } else { g_ga.log += trw(L"Interrompu.\n"); if (g_ga.all) { g_ga.err = true; g_gaResume = g_ga.bi; } gainAutoFinish(L"Réglage du gain interrompu."); return; } }
    switch (g_ga.stage) {
    case 11: userTune(BAND_CENTER[g_ga.bi]); g_ga.t0 = now; g_ga.stage = 12; g_status = W(L"Gain par bande : %s (%d/11)…", BAND_GAIN_NAMES[g_ga.bi], g_ga.bi + 1); break;
    case 12: if ((now - g_ga.t0 > 2500 && fabs((double)g_radioHz.load() - BAND_CENTER[g_ga.bi]) < 2000) || now - g_ga.t0 > 8000) g_ga.stage = 13; break;
    case 13: {   // l'operateur regle d'abord la boite de couplage de la bande (rien n'est emis par le programme)
        g_ga.stage = 30;      // 30 = fenetre de dialogue ouverte (le timer ne fait rien pendant ce temps)
        int r = MessageBoxW(g_hwnd, W(L"Bande %s : le poste est placé sur %.3f MHz.\n\nAccordez maintenant l'émetteur-récepteur sur cette bande (boîte de couplage, antenne) AVANT de cliquer sur Oui. C'est à vous de le faire, le programme n'émet jamais.\n\nOui = mesurer le bruit de cette bande (une fois l'accord terminé)\nNon = passer cette bande\nAnnuler = arrêter et remettre le poste comme avant", BAND_GAIN_NAMES[g_ga.bi], BAND_CENTER[g_ga.bi] / 1e6).c_str(), W(L"Gain par bande : %s (%d/11)", BAND_GAIN_NAMES[g_ga.bi], g_ga.bi + 1).c_str(), MB_YESNOCANCEL | MB_ICONQUESTION | MB_TOPMOST);
        if (!g_ga.on) break;
        if (r == IDYES) { g_ga.t0 = GetTickCount(); g_ga.stage = 14; }
        else if (r == IDNO) { g_ga.log += W(L"%s : passée\n", BAND_GAIN_NAMES[g_ga.bi]); g_ga.bi++; g_ga.stage = g_ga.bi < 11 ? 11 : 20; }
        else { g_ga.log += trw(L"Arrêté par l'opérateur.\n"); g_ga.stage = 20; }
        break; }
    case 14: if (g_txOn.load()) { g_ga.t0 = now; break; }      // attend la fin de l'emission de reglage faite par l'operateur
        if (now - g_ga.t0 > 3000) { g_ga.t0 = now; g_ga.tS = now; g_ga.samp.clear(); g_ga.stage = 3; g_status = W(L"Gain par bande : mesure du bruit sur %s…", BAND_GAIN_NAMES[g_ga.bi]); } break;
    case 3:
        if (now - g_ga.t0 < 1500) break;
        if (now - g_ga.tS >= 250) { g_ga.tS = now; g_ga.samp.push_back(noiseNow()); }
        if (g_ga.samp.size() >= 16) {
            std::sort(g_ga.samp.begin(), g_ga.samp.end()); double raw = g_ga.samp[g_ga.samp.size() / 2], g = clampf(g_gainTarget - raw, -30, 30);
            g_bandGain[g_ga.bi] = std::round(g * 10) / 10; g_ga.log += W(L"%s : bruit %.1f dBFS → gain %+.1f dB\n", BAND_GAIN_NAMES[g_ga.bi], raw, g_bandGain[g_ga.bi]);
            if (!g_ga.all) { gainAutoFinish(W(L"Gain de la bande %s réglé à %+.1f dB.", BAND_GAIN_NAMES[g_ga.bi], g_bandGain[g_ga.bi])); break; }
            g_ga.samp.clear(); g_ga.bi++; g_ga.stage = g_ga.bi < 11 ? 11 : 20;
        }
        break;
    case 20: userTune(g_ga.origF); g_ga.t0 = now; g_ga.stage = 21; g_status = L"Gain par bande : retour à la fréquence d'origine…"; break;
    case 21: if (now - g_ga.t0 > 3500) { gainAutoFinish(W(L"Terminé. Poste remis sur %.3f kHz.", g_ga.origF / 1000.0)); } break;
    }
}
#include "diag.inc"
#include <cfgmgr32.h>
#pragma comment(lib, "cfgmgr32.lib")
static bool rx888RunPnp(const std::wstring& pnpArgs) {   // 1.57 / 1.58 : lance pnputil en administrateur (Windows demande l autorisation) et attend la fin ; pnpArgs = commandes separees par « & », PNP remplace par le chemin de pnputil
    // 1.56 lancait %windir%\Sysnative\cmd.exe : Sysnative n existe que pour un programme 32 bits, pas pour le service d elevation (64 bits) -> « chemin introuvable ».
    // Fichier .cmd temporaire lance par System32\cmd.exe ; il choisit lui-meme pnputil (Sysnative s il existe, sinon System32).
    // 1.58 : chaque commande sur sa ligne, sa reponse (et son code) ajoutee a un fichier lu ensuite et recopiee dans le journal de diagnostic.
    wchar_t win[MAX_PATH] = {}, tmp[MAX_PATH] = {}; GetWindowsDirectoryW(win, MAX_PATH); GetTempPathW(MAX_PATH, tmp);
    std::wstring bat = std::wstring(tmp) + L"ColibrinanoLink-usb.cmd", out = std::wstring(tmp) + L"ColibrinanoLink-usb.log", cmd = std::wstring(win) + L"\\System32\\cmd.exe";
    DeleteFileW(out.c_str());
    auto narrow = [](const std::wstring& w) { std::string s; for (wchar_t c : w) s += (c < 128) ? (char)c : '?'; return s; };
    std::string body = "@echo off\r\nset \"P=%windir%\\System32\\pnputil.exe\"\r\nif exist \"%windir%\\Sysnative\\pnputil.exe\" set \"P=%windir%\\Sysnative\\pnputil.exe\"\r\n";
    std::string o = "\"" + narrow(out) + "\"";
    for (size_t s = 0; s <= pnpArgs.size(); ) {
        size_t e = pnpArgs.find(L" & ", s); std::wstring c = pnpArgs.substr(s, e == std::wstring::npos ? std::wstring::npos : e - s);
        size_t k = c.find(L"PNP"); if (k != std::wstring::npos) {
            std::string line = narrow(c); line.replace(k, 3, "\"%P%\"");
            body += "echo ^> " + narrow(c.substr(k + 3)) + " >> " + o + "\r\n" + line + " >> " + o + " 2>&1\r\necho   code %errorlevel% >> " + o + "\r\n";
        }
        if (e == std::wstring::npos) break; s = e + 3;
    }
    HANDLE h = CreateFileW(bat.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { logEv(L"RX888 : fichier de commande USB impossible a ecrire"); return false; }
    DWORD wr = 0; WriteFile(h, body.data(), (DWORD)body.size(), &wr, nullptr); CloseHandle(h);
    std::wstring args = L"/c \"\"" + bat + L"\"\"";
    SHELLEXECUTEINFOW se = { sizeof se }; se.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI; se.hwnd = g_hwnd; se.lpVerb = L"runas"; se.lpFile = cmd.c_str(); se.lpParameters = args.c_str(); se.nShow = SW_HIDE;
    if (!ShellExecuteExW(&se) || !se.hProcess) { logEv(L"RX888 : commande USB refusee ou impossible (" + std::to_wstring(GetLastError()) + L")"); DeleteFileW(bat.c_str()); return false; }
    WaitForSingleObject(se.hProcess, 45000); DWORD ec = 0; GetExitCodeProcess(se.hProcess, &ec); CloseHandle(se.hProcess); DeleteFileW(bat.c_str());
    logEv(L"RX888 : commande USB terminee (code " + std::to_wstring(ec) + L")");
    HANDLE f = CreateFileW(out.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {   // reponse de pnputil (page de code OEM de la console) -> journal, lignes vides ignorees, 40 lignes au plus
        std::string raw(64 * 1024, '\0'); DWORD n = 0; ReadFile(f, &raw[0], (DWORD)raw.size(), &n, nullptr); CloseHandle(f); raw.resize(n);
        int wl = MultiByteToWideChar(CP_OEMCP, 0, raw.data(), (int)raw.size(), nullptr, 0); std::wstring w(wl, L'\0'); if (wl) MultiByteToWideChar(CP_OEMCP, 0, raw.data(), (int)raw.size(), &w[0], wl);
        int cnt = 0; for (size_t s = 0; s < w.size() && cnt < 40; ) { size_t e = w.find(L'\n', s); std::wstring l = w.substr(s, e == std::wstring::npos ? std::wstring::npos : e - s); while (!l.empty() && (l.back() == L'\r' || l.back() == L' ')) l.pop_back(); size_t b = l.find_first_not_of(L' '); if (b != std::wstring::npos) { logEv(L"  pnputil : " + l.substr(b)); cnt++; } if (e == std::wstring::npos) break; s = e + 1; }
        DeleteFileW(out.c_str());
    } else logEv(L"  pnputil : aucune reponse enregistree");
    return true;
}
static std::wstring usbParentId(const std::wstring& id) {   // 1.58 : identifiant du parent (ex. controleur USB PCI d un concentrateur racine), vide si introuvable
    DEVINST d = 0, p = 0; if (CM_Locate_DevNodeW(&d, (DEVINSTID_W)id.c_str(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS || CM_Get_Parent(&p, d, 0) != CR_SUCCESS) return L"";
    wchar_t b[400] = {}; return CM_Get_Device_IDW(p, b, 400, 0) == CR_SUCCESS ? std::wstring(b) : std::wstring();
}
static bool rx888WaitPresent(int ms) { for (int t = 0; t < ms && !Rx888Device::present(); t += 250) Sleep(250); return Rx888Device::present(); }
static bool rx888UsbRecover(const std::string& err) {   // 1.55 / 1.56 : au demarrage du PC la RX888 peut rater sa connexion USB ; debrancher / rebrancher la remettait en marche
    if (err.find("introuvable") == std::string::npos || Rx888Device::present()) return false;
    std::wstring bad, hubs, ctls; for (auto& u : usbEnum()) { if (u.vid == 0 && u.pid >= 1 && u.pid <= 4 && u.id.rfind(L"USB\\VID_0000", 0) == 0 && bad.empty()) bad = u.id; if (u.id.rfind(L"USB\\ROOT_HUB30\\", 0) == 0) { hubs += L" & PNP /restart-device \"" + u.id + L"\""; std::wstring c = usbParentId(u.id); if (!c.empty() && ctls.find(c) == std::wstring::npos) ctls += L" & PNP /restart-device \"" + c + L"\""; } }
    logEv(L"RX888 absente ; peripherique USB en echec : " + (bad.empty() ? std::wstring(L"aucun") : bad) + L" ; concentrateurs USB 3 : " + (hubs.empty() ? std::wstring(L"aucun") : hubs.substr(3)) + L" ; controleurs : " + (ctls.empty() ? std::wstring(L"aucun") : ctls.substr(3)));
    // etape 1 : relancer la detection USB (et retirer le peripherique en echec s il y en a un)
    if (MessageBoxW(g_hwnd, trw(L"La RX888 n'est pas visible par Windows. Au démarrage du PC, elle rate parfois sa connexion USB (débrancher et rebrancher la prise la remet en marche).\n\nColibrinanoLink peut relancer la détection USB à la place. Windows va demander l'autorisation administrateur.\n\nRelancer la détection USB maintenant ?\n\nPour éviter ce défaut : désactiver le « démarrage rapide » de Windows (Options d'alimentation) ou brancher la RX888 sur un autre port USB 3.").c_str(), L"RX888", MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    rx888RunPnp((bad.empty() ? std::wstring() : L"PNP /remove-device \"" + bad + L"\" & ") + L"PNP /scan-devices");
    if (rx888WaitPresent(6000)) { logEv(L"RX888 : revenue apres la detection USB"); return true; }
    // 1.59 : etapes 2 (concentrateur USB 3) et 3 (controleur USB) retirees : sans effet, la puce USB de la RX888 ne repart qu avec une coupure d alimentation (debranchement, ErP du BIOS, hub a interrupteur)
    logEv(L"RX888 : toujours absente apres la relance de la detection USB");
    MessageBoxW(g_hwnd, trw(L"La RX888 n'est toujours pas visible : sa puce USB reste bloquée tant que son alimentation n'est pas coupée. Débranchez et rebranchez sa prise USB, puis cliquez sur Start.\n\nPour ne plus avoir ce défaut, au choix :\n• désactiver le « démarrage rapide » de Windows (Panneau de configuration > Options d'alimentation > Choisir l'action des boutons d'alimentation) ;\n• activer l'ErP dans le BIOS (l'USB est coupé quand le PC est éteint) ;\n• brancher la RX888 sur un hub USB 3.0 alimenté avec interrupteur.\n\nPour un seul arrêt complet : arrêter le PC en tenant la touche Maj enfoncée.").c_str(), L"RX888", MB_OK | MB_ICONINFORMATION);
    return false;
}
static void formAtOptions(); static void openCalibration(); static void openDevice(); static void openSource(); static void openEq(); static void openMems(); static void openFreqMgr(); static void doButton(int id); static void applyFft(); static void applyAfFft();
// ---- mise a jour depuis GitHub (releases) : barre de progression, puis le logiciel se relance ----
#pragma comment(lib, "comctl32.lib")
static const wchar_t* UPD_REPO = L"F5pbgLudovic/ColibrinanoLink";
static int verVal(const std::string& s) { const char* p = s.c_str(); if (*p == 'v' || *p == 'V') p++; int a = atoi(p); const char* d = strchr(p, '.'); return a * 1000 + (d ? atoi(d + 1) : 0); }
static unsigned long long g_updSize = 0;   // taille du zip annoncee par GitHub (barre de progression)
static std::string updLatestTag() {   // "" si injoignable
    wchar_t tp[MAX_PATH]; GetTempPathW(MAX_PATH, tp); std::wstring jf = std::wstring(tp) + L"ColibrinanoLink-update.json"; DeleteFileW(jf.c_str());
    { std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \"$ProgressPreference='SilentlyContinue'; [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12; Invoke-WebRequest -UseBasicParsing -Uri 'https://api.github.com/repos/" + std::wstring(UPD_REPO) + L"/releases/latest' -OutFile '" + jf + L"'\"";
      STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi = {}; if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return "";
      if (WaitForSingleObject(pi.hProcess, 30000) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    std::string j; { FILE* fj = _wfopen(jf.c_str(), L"rb"); if (!fj) return ""; char bb[8192]; size_t nn; while ((nn = fread(bb, 1, sizeof bb, fj)) > 0 && j.size() < 400000) j.append(bb, nn); fclose(fj); DeleteFileW(jf.c_str()); }
    size_t i = j.find("\"tag_name\""); if (i == std::string::npos) return ""; i = j.find(':', i); if (i == std::string::npos) return ""; i = j.find('"', i); if (i == std::string::npos) return ""; size_t e = j.find('"', i + 1); if (e == std::string::npos) return "";
    std::string tg = j.substr(i + 1, e - i - 1); g_updSize = 0; size_t n = j.find("\"name\":\"ColibrinanoLink-"); if (n != std::string::npos) { size_t z = j.find("\"size\":", n); if (z != std::string::npos) g_updSize = (unsigned long long)_atoi64(j.c_str() + z + 7); }
    return tg;
}
static LRESULT CALLBACK UpdWndProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }
// telecharge puis lance le script de remplacement ; true si le logiciel doit se fermer
static bool updInstall(const std::string& tag, HWND parent) {
    static bool reg = false; if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = UpdWndProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLUpd"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_PROGRESS_CLASS }; InitCommonControlsEx(&ic); reg = true; }
    RECT pr; GetWindowRect(parent ? parent : g_hwnd, &pr); int W0 = 450, H0 = 100;
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"CLUpd", L"Mise à jour de ColibrinanoLink", WS_POPUP | WS_CAPTION, (pr.left + pr.right - W0) / 2, (pr.top + pr.bottom - H0) / 2, W0, H0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    HFONT f = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    std::wstring ver = widen(tag);
    HWND st = CreateWindowExW(0, L"STATIC", W(L"Téléchargement de la version %s…", ver.c_str()).c_str(), WS_CHILD | WS_VISIBLE, 14, 10, W0 - 40, 20, w, nullptr, nullptr, nullptr); SendMessageW(st, WM_SETFONT, (WPARAM)f, TRUE);
    HWND pb = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 14, 36, W0 - 44, 18, w, nullptr, nullptr, nullptr); SendMessageW(pb, PBM_SETRANGE32, 0, 1000);
    ShowWindow(w, SW_SHOWNOACTIVATE); UpdateWindow(w);
    auto pump = [w] { MSG ms; while (PeekMessageW(&ms, w, 0, 0, PM_REMOVE)) { TranslateMessage(&ms); DispatchMessageW(&ms); } };
    pump();
    std::wstring url = std::wstring(L"https://github.com/") + UPD_REPO + L"/releases/download/" + ver + L"/ColibrinanoLink-" + widen(tag.size() && (tag[0] == 'v' || tag[0] == 'V') ? tag.substr(1) : tag) + L".zip";
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); std::wstring zp = std::wstring(tmp) + L"ColibrinanoLink-update.zip", sp = std::wstring(tmp) + L"ColibrinanoLink-update.ps1";
    DeleteFileW(zp.c_str());   // telechargement par PowerShell (rapide et fiable), progression = taille du fichier recu
    bool good = false; { std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \"$ProgressPreference='SilentlyContinue'; [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12; Invoke-WebRequest -UseBasicParsing -Uri '" + url + L"' -OutFile '" + zp + L"'\""; STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi = {};
      if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { DWORD t0 = GetTickCount(); DWORD wr; while ((wr = WaitForSingleObject(pi.hProcess, 100)) == WAIT_TIMEOUT && GetTickCount() - t0 < 180000) { WIN32_FILE_ATTRIBUTE_DATA fa; if (g_updSize && GetFileAttributesExW(zp.c_str(), GetFileExInfoStandard, &fa)) SendMessageW(pb, PBM_SETPOS, (WPARAM)(std::min<unsigned long long>(fa.nFileSizeLow, g_updSize) * 1000 / g_updSize), 0); pump(); }
        DWORD ec = 1; GetExitCodeProcess(pi.hProcess, &ec); if (wr == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1); else good = ec == 0; CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } }
    if (good) { WIN32_FILE_ATTRIBUTE_DATA fa; good = GetFileAttributesExW(zp.c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 200000; }
    std::wstring err;
    if (good) {
        SendMessageW(pb, PBM_SETPOS, 1000, 0); SetWindowTextW(st, trw(L"Installation puis relance du logiciel…").c_str()); pump();
        wchar_t ex[MAX_PATH]; GetModuleFileNameW(nullptr, ex, MAX_PATH); std::wstring exe = ex, dir = exe.substr(0, exe.find_last_of(L"\\/")), name = exe.substr(exe.find_last_of(L"\\/") + 1);
        auto q = [](std::wstring s) { std::wstring r; for (wchar_t c : s) { if (c == L'\'') r += L'\''; r += c; } return r; };
        // le script attend la fermeture du logiciel, garde l'exe precedent (un seul : ColibrinanoLink-prev.exe), remplace les fichiers, relance, puis se nettoie
        // 1.62 : le script attend la fermeture (60 s, puis arret force), decompresse dans un dossier temporaire, copie avec 30 essais (fichier verrouille par un antivirus...), verifie l'exe, sinon remet l'ancien ; resultat dans %TEMP%\ColibrinanoLink-update.result (lu au demarrage suivant)
        std::wstring pidS = std::to_wstring(GetCurrentProcessId()), tagW = widen(tag);
        std::wstring ps = L"$env:PSModulePath=[Environment]::GetEnvironmentVariable('PSModulePath','Machine')\r\n$lg=Join-Path $env:TEMP 'ColibrinanoLink-update.log'; Start-Transcript -Path $lg -Force | Out-Null\r\n$ErrorActionPreference='SilentlyContinue'\r\n"
            L"function Get-ClHash($f) { $s=[Security.Cryptography.SHA256]::Create(); $b=[IO.File]::ReadAllBytes($f); [BitConverter]::ToString($s.ComputeHash($b)) }\r\n"
            L"Wait-Process -Id " + pidS + L" -Timeout 60\r\nif (Get-Process -Id " + pidS + L") { Write-Output 'arret force'; Stop-Process -Id " + pidS + L" -Force; Start-Sleep 2 }\r\n"
            L"$d='" + q(dir) + L"'; $e=Join-Path $d '" + q(name) + L"'; $p=Join-Path $d 'ColibrinanoLink-prev.exe'; $z='" + q(zp) + L"'\r\n"
            L"$x=Join-Path $env:TEMP 'ColibrinanoLink-update-x'; Remove-Item $x -Recurse -Force; $ok=$false; $msg=''\r\n"
            L"try { Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::ExtractToDirectory($z, $x) } catch { $msg='zip : '+$_.Exception.Message }\r\n"
            L"$ne=Join-Path $x 'ColibrinanoLink.exe'\r\n"
            L"if (Test-Path $ne) {\r\n  Copy-Item $e $p -Force; Remove-Item (Join-Path $d '*.bak'),(Join-Path $d 'ColibrinanoLink_new.exe') -Force\r\n"
            L"  for ($i=0; $i -lt 30 -and -not $ok; $i++) {\r\n    try {\r\n      Get-ChildItem -LiteralPath $x -Recurse -File | ForEach-Object { $r=$_.FullName.Substring($x.Length+1); $t=if ($r -eq 'ColibrinanoLink.exe') { $e } else { Join-Path $d $r }; New-Item -ItemType Directory -Path (Split-Path $t) -Force | Out-Null; Copy-Item -LiteralPath $_.FullName -Destination $t -Force -ErrorAction Stop }\r\n"
            L"      if ((Get-ClHash $ne) -eq (Get-ClHash $e)) { $ok=$true } else { $msg='exe non remplace' }\r\n"
            L"    } catch { $msg=$_.Exception.Message; Start-Sleep -Milliseconds 1000 }\r\n  }\r\n  if (-not $ok) { Copy-Item $p $e -Force }\r\n} elseif (-not $msg) { $msg='exe absent du zip' }\r\n"
            L"Write-Output (\"resultat : ok=$ok $msg\")\r\n[IO.File]::WriteAllText((Join-Path $env:TEMP 'ColibrinanoLink-update.result'), ('" + q(tagW) + L"' + [char]9 + $(if ($ok) { 'OK' } else { 'ECHEC' }) + [char]9 + $msg), [Text.Encoding]::UTF8)\r\n"
            L"Start-Process $e -WorkingDirectory $d\r\nStop-Transcript | Out-Null; if ($ok) { Remove-Item $lg -Force }\r\nRemove-Item $z,$x -Recurse -Force\r\nRemove-Item $MyInvocation.MyCommand.Path -Force\r\n";
        std::string u8; { int n = WideCharToMultiByte(CP_UTF8, 0, ps.c_str(), -1, nullptr, 0, nullptr, nullptr); u8.resize(n); WideCharToMultiByte(CP_UTF8, 0, ps.c_str(), -1, &u8[0], n, nullptr, nullptr); u8.resize(n - 1); }
        FILE* fs = _wfopen(sp.c_str(), L"wb"); if (fs) { fwrite("\xEF\xBB\xBF", 1, 3, fs); fwrite(u8.data(), 1, u8.size(), fs); fclose(fs); } else good = false;
        bool wr = false; { std::wstring tf = dir + L"\\ColibrinanoLink-wtest.tmp"; HANDLE th = CreateFileW(tf.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr); if (th != INVALID_HANDLE_VALUE) { wr = true; CloseHandle(th); } }   // 1.62 : dossier protege (Program Files...) -> script lance en administrateur
        if (good && !wr) { logEv(L"Mise à jour : dossier du logiciel protégé, droits administrateur demandés"); std::wstring prm = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + sp + L"\""; SHELLEXECUTEINFOW se = { sizeof se }; se.lpVerb = L"runas"; se.lpFile = L"powershell.exe"; se.lpParameters = prm.c_str(); se.nShow = SW_HIDE; se.hwnd = parent ? parent : g_hwnd; if (!ShellExecuteExW(&se)) { good = false; err = L"droits administrateur refusés"; } }
        else if (good) { std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + sp + L"\""; STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi = {};
            if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); } else good = false; }
    }
    DestroyWindow(w); DeleteObject(f);
    if (!good) MessageBoxW(parent ? parent : g_hwnd, L"La mise à jour n'a pas pu être téléchargée ou installée. Le logiciel reste inchangé.", L"Mise à jour", MB_OK | MB_ICONWARNING);
    return good;
}
static bool updManual() {   // bouton « Rechercher et installer la mise à jour »
    HWND top = formTop(g_hwnd);
    if (g_txOn.load() || g_recAfOn) { MessageBoxW(top, L"Arrêtez l'émission et l'enregistrement avant de mettre à jour.", L"Mise à jour", MB_OK | MB_ICONINFORMATION); return false; }
    HCURSOR oc = SetCursor(LoadCursor(nullptr, IDC_WAIT)); std::string tag = updLatestTag(); SetCursor(oc);
    if (tag.empty()) { MessageBoxW(top, L"Impossible de joindre GitHub (connexion Internet ?).", L"Mise à jour", MB_OK | MB_ICONWARNING); return false; }
    if (verVal(tag) <= verVal(std::string(APP_VER_A))) { MessageBoxW(top, W(L"Le logiciel est à jour (version %s).", APP_VER).c_str(), L"Mise à jour", MB_OK | MB_ICONINFORMATION); return false; }
    if (MessageBoxW(top, W(L"La version %s est disponible (vous avez la %s).\n\nInstaller maintenant ? Le logiciel va se relancer ; vos réglages sont conservés.", widen(tag).c_str(), APP_VER).c_str(), L"Mise à jour", MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    if (updInstall(tag, top)) { g_updPending = true; return true; }
    return false;
}
static std::wstring g_updRes;   // 1.62 : resultat du dernier remplacement (« v1.62<TAB>ECHEC<TAB>raison »), lu au demarrage
static void updReadResult() {
    wchar_t tp[MAX_PATH]; GetTempPathW(MAX_PATH, tp); std::wstring rf = std::wstring(tp) + L"ColibrinanoLink-update.result", lf = std::wstring(tp) + L"ColibrinanoLink-update.log";
    FILE* f = _wfopen(rf.c_str(), L"rb"); if (!f) return; std::string b; char bb[1024]; size_t n; while ((n = fread(bb, 1, sizeof bb, f)) > 0 && b.size() < 8000) b.append(bb, n); fclose(f); DeleteFileW(rf.c_str());
    if (b.size() >= 3 && (unsigned char)b[0] == 0xEF) b.erase(0, 3); g_updRes = widen(b); std::wstring v = g_updRes; for (auto& c : v) if (c == L'\t') c = L' ';
    logEv(L"Mise à jour : " + v);
    FILE* fl = _wfopen(lf.c_str(), L"rb"); if (fl) { std::string t; while ((n = fread(bb, 1, sizeof bb, fl)) > 0 && t.size() < 20000) t.append(bb, n); fclose(fl); std::wstring w; if (t.size() >= 2 && (unsigned char)t[0] == 0xFF) w.assign((const wchar_t*)(t.data() + 2), (t.size() - 2) / 2); else { if (t.size() >= 3 && (unsigned char)t[0] == 0xEF) t.erase(0, 3); w = widen(t); }
        int k = 0; size_t p = 0; while (p < w.size() && k < 40) { size_t e = w.find(L'\n', p); std::wstring l = w.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p); p = e == std::wstring::npos ? w.size() : e + 1; while (!l.empty() && (l.back() == L'\r' || l.back() == L' ')) l.pop_back(); if (!l.empty() && l[0] != L'*') { logEv(L"  " + l); k++; } } }
}
static DWORD WINAPI updAutoProc(LPVOID) {   // au demarrage : verification discrete, puis demande d'installation au fil principal
    Sleep(8000); std::string tag = updLatestTag();
    wchar_t ue[8] = {}; bool force = GetEnvironmentVariableW(L"COLIBRI_UPDTEST", ue, 8) > 0;   // essai : la derniere version publiee est traitee comme plus recente
    if (!tag.empty() && (force || verVal(tag) > verVal(std::string(APP_VER_A)))) {
        wchar_t tr[64] = {}; GetPrivateProfileStringW(L"General", L"updTry", L"", tr, 64, g_ini.c_str());   // 1.62 : cette version a deja ete essayee automatiquement et le logiciel n'a pas change -> pas de nouvel essai (plus de boucle)
        PostMessageW(g_hwnd, widen(tag) == tr ? WM_APP + 42 : WM_APP + 41, 0, (LPARAM)new std::string(tag)); }
    return 0;
}

// ================= selecteur de couleur : palette de 64 couleurs + saisie RVB =================
struct ColPick { COLORREF cur = 0, orig = 0, def = 0; HWND ed[3] = {}; bool done = false, ok = false, busy = false; COLORREF pal[64] = {}; };
static ColPick* g_cp = nullptr;
static COLORREF cpHsl(double h, double s, double l) {
    double c = (1.0 - fabs(2.0 * l - 1.0)) * s, hp = h / 60.0, x = c * (1.0 - fabs(fmod(hp, 2.0) - 1.0)), r = 0, g = 0, b = 0;
    if (hp < 1) { r = c; g = x; } else if (hp < 2) { r = x; g = c; } else if (hp < 3) { g = c; b = x; } else if (hp < 4) { g = x; b = c; } else if (hp < 5) { r = x; b = c; } else { r = c; b = x; }
    double m = l - c / 2.0; return RGB((int)((r + m) * 255 + 0.5), (int)((g + m) * 255 + 0.5), (int)((b + m) * 255 + 0.5));
}
static void cpFillPalette(COLORREF* p) {   // rangee 0 : gris ; rangees 1 a 7 : 8 teintes (rouge, orange, jaune, vert, cyan, bleu, violet, magenta) du clair au fonce
    for (int i = 0; i < 8; i++) { int v = (int)(i * 255.0 / 7.0 + 0.5); p[i] = RGB(v, v, v); }
    static const double H[8] = { 0, 30, 60, 120, 180, 220, 270, 320 }; static const double L[7] = { 0.85, 0.72, 0.60, 0.50, 0.40, 0.28, 0.16 };
    for (int r = 0; r < 7; r++) for (int c = 0; c < 8; c++) p[8 + r * 8 + c] = cpHsl(H[c], 0.9, L[r]);
}
static RECT cpCell(int i) { int x = 10 + (i % 8) * 30, y = 10 + (i / 8) * 26; return RECT{ x, y, x + 28, y + 24 }; }
static void cpToEdits(HWND h) { ColPick* c = g_cp; c->busy = true; SetWindowTextW(c->ed[0], std::to_wstring(GetRValue(c->cur)).c_str()); SetWindowTextW(c->ed[1], std::to_wstring(GetGValue(c->cur)).c_str()); SetWindowTextW(c->ed[2], std::to_wstring(GetBValue(c->cur)).c_str()); c->busy = false; InvalidateRect(h, nullptr, FALSE); }
static LRESULT CALLBACK ColPickProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    ColPick* c = g_cp; if (!c) return DefWindowProcW(h, m, wp, lp);
    HFONT gf = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    switch (m) {
    case WM_CREATE: {
        const wchar_t* nm[3] = { L"Rouge", L"Vert", L"Bleu" };
        for (int i = 0; i < 3; i++) {
            HWND st = CreateWindowExW(0, L"STATIC", nm[i], WS_CHILD | WS_VISIBLE, 262, 102 + i * 30 + 2, 52, 22, h, nullptr, GetModuleHandleW(nullptr), nullptr); SendMessageW(st, WM_SETFONT, (WPARAM)gf, TRUE);
            c->ed[i] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_CENTER, 316, 102 + i * 30, 52, 22, h, (HMENU)(INT_PTR)(101 + i), GetModuleHandleW(nullptr), nullptr);
            SendMessageW(c->ed[i], EM_LIMITTEXT, 3, 0); SendMessageW(c->ed[i], WM_SETFONT, (WPARAM)gf, TRUE); }
        HWND t = CreateWindowExW(0, L"STATIC", L"Couleur RVB (0 à 255) :", WS_CHILD | WS_VISIBLE, 262, 76, 172, 22, h, nullptr, GetModuleHandleW(nullptr), nullptr); SendMessageW(t, WM_SETFONT, (WPARAM)gf, TRUE);
        struct B { const wchar_t* t; int id; int x; int w; DWORD st; } bt[3] = { { L"OK", IDOK, 10, 80, BS_DEFPUSHBUTTON }, { L"Annuler", IDCANCEL, 100, 96, BS_PUSHBUTTON }, { L"Par défaut", 110, 202, 110, BS_PUSHBUTTON } };
        for (auto& b : bt) { HWND hb = CreateWindowExW(0, L"BUTTON", b.t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | b.st, b.x, 232, b.w, 28, h, (HMENU)(INT_PTR)b.id, GetModuleHandleW(nullptr), nullptr); SendMessageW(hb, WM_SETFONT, (WPARAM)gf, TRUE); }
        cpToEdits(h); return 0; }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        for (int i = 0; i < 64; i++) { RECT r = cpCell(i); HBRUSH b = CreateSolidBrush(c->pal[i]); FillRect(dc, &r, b); DeleteObject(b); HBRUSH fb = CreateSolidBrush(c->pal[i] == c->cur ? RGB(255, 255, 255) : RGB(90, 90, 90)); FrameRect(dc, &r, fb); if (c->pal[i] == c->cur) { InflateRect(&r, -1, -1); FrameRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); } DeleteObject(fb); }
        RECT a = { 262, 10, 315, 58 }, n = { 315, 10, 368, 58 }; HBRUSH b1 = CreateSolidBrush(c->orig), b2 = CreateSolidBrush(c->cur); FillRect(dc, &a, b1); FillRect(dc, &n, b2); DeleteObject(b1); DeleteObject(b2);
        FrameRect(dc, &a, (HBRUSH)GetStockObject(BLACK_BRUSH)); FrameRect(dc, &n, (HBRUSH)GetStockObject(BLACK_BRUSH));
        SelectObject(dc, gf); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(0, 0, 0)); for (int i = 0; i < 2; i++) { RECT tr = { i ? 318 : 262, 60, i ? 434 : 316, 74 }; DrawTextW(dc, trw(i ? L"Nouvelle" : L"Actuelle").c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS); }
        EndPaint(h, &ps); return 0; }
    case WM_LBUTTONDOWN: { POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; for (int i = 0; i < 64; i++) { RECT r = cpCell(i); if (PtInRect(&r, p)) { c->cur = c->pal[i]; cpToEdits(h); break; } } return 0; }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id >= 101 && id <= 103 && code == EN_CHANGE && !c->busy) { int v[3]; for (int i = 0; i < 3; i++) { wchar_t b[8] = {}; GetWindowTextW(c->ed[i], b, 8); v[i] = std::max(0, std::min(255, _wtoi(b))); } c->cur = RGB(v[0], v[1], v[2]); InvalidateRect(h, nullptr, FALSE); return 0; }
        if (id == IDOK) { c->ok = true; c->done = true; return 0; } if (id == IDCANCEL) { c->done = true; return 0; }
        if (id == 110) { c->cur = c->def; cpToEdits(h); return 0; }
        break; }
    case WM_CLOSE: c->done = true; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static bool pickColor(HWND parent, COLORREF& col, COLORREF def, const std::wstring& title) {
    static bool reg = false; if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = ColPickProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLColPick"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); reg = true; }
    ColPick cp; cp.cur = cp.orig = col & 0xFFFFFF; cp.def = def; cpFillPalette(cp.pal); g_cp = &cp;
    RECT cr = { 0, 0, 440, 272 }; AdjustWindowRectEx(&cr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME); int w = cr.right - cr.left, hh = cr.bottom - cr.top;
    RECT pr; GetWindowRect(parent ? parent : g_hwnd, &pr); int x = pr.left + ((pr.right - pr.left) - w) / 2, y = pr.top + ((pr.bottom - pr.top) - hh) / 2; if (x < 0) x = 0; if (y < 0) y = 0;
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"CLColPick", title.c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, hh, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!h) { g_cp = nullptr; return false; }
    if (parent) EnableWindow(parent, FALSE); ShowWindow(h, SW_SHOW); UpdateWindow(h);
    if (!g_formAuditDir.empty()) { auditWindow(h, L"Couleur"); PostMessageW(h, WM_CLOSE, 0, 0); }
    MSG ms; while (!cp.done && GetMessageW(&ms, nullptr, 0, 0) > 0) { if (!IsDialogMessageW(h, &ms)) { TranslateMessage(&ms); DispatchMessageW(&ms); } }
    if (parent) EnableWindow(parent, TRUE); DestroyWindow(h); if (parent) SetForegroundWindow(parent); g_cp = nullptr;
    if (cp.ok) { col = cp.cur; return true; } return false;
}
static void openSettingsImpl() {      // (le WFM est quitte : les largeurs de FM sont celles de la FM etroite)
    if (g_wfm) { wfmSwap(); g_inSet = true; }      // WFM garde (mode, audio) mais les largeurs de FM etroite sont editables pendant les reglages ; fenetre de reglages a onglets : Affichage, Reception, Audio, Poste, Cle, Gain par bande, Memoires
    g_devs = AudioOut::listDevices();
    std::vector<std::wstring> devNames = { L"Sortie par défaut de Windows" }; int devSel = 0;
    for (size_t i = 0; i < g_devs.size(); i++) { devNames.push_back(g_devs[i].second); if (g_devs[i].first == g_audioDev) devSel = (int)i + 1; }
    // ---- Affichage
    bool sw = g_swap, wu = g_wfUp, sf = g_specFixed, pk = g_peakHold, utc = g_utc; int win = g_winType, pal = g_palSel, sty = g_specStyle; double sHold = g_sHold, sDec = g_sDecay; bool kp = g_keepProp; const int fps0 = g_fps.load(); int fpsSel = 6; for (int i = 0; i < 7; i++) if (FPS_V[i] == fps0) fpsSel = i; const int oldPal = g_palSel, oldSty = g_specStyle;
    // ---- Reception (reglages du mode choisi)
    int em = g_rx.mode.load(), emPrev = em; int cur = em;
    double sLo = 0, sHi = 0, sPre[4][2] = {}, sAgc[3][3] = {}; double order = g_filterOrder, thr = g_rx.agcThreshDb.load(), sq = g_rx.squelchDb.load() <= -199 ? -140 : g_rx.squelchDb.load(), nh = g_notchHz, nbl = g_nbLevel, nra = g_nrAmount; int agc = g_agcSel;
    static float bkT[M_COUNT][3][3], bkP[M_COUNT][4][2], bkL[M_COUNT][2]; memcpy(bkT, g_agcT, sizeof bkT); memcpy(bkP, g_fpre, sizeof bkP); memcpy(bkL, g_lohi, sizeof bkL);
    auto loadMode = [&](int m) { sLo = g_lohi[m][0]; sHi = g_lohi[m][1]; for (int i = 0; i < 4; i++) { sPre[i][0] = g_fpre[m][i][0]; sPre[i][1] = g_fpre[m][i][1]; } for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) sAgc[l][k] = g_agcT[m][l][k]; };
    auto storeMode = [&](int m) { g_lohi[m][0] = (float)sLo; g_lohi[m][1] = (float)std::max(sHi, sLo + 20); for (int i = 0; i < 4; i++) { g_fpre[m][i][0] = (float)sPre[i][0]; g_fpre[m][i][1] = (float)std::max(sPre[i][1], sPre[i][0] + 20); } for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) g_agcT[m][l][k] = (float)sAgc[l][k]; if (agcPartner(m) != m) memcpy(g_agcT[agcPartner(m)], g_agcT[m], sizeof g_agcT[m]); };   // 1.53 : AGC USB = LSB, AM = SAM
    loadMode(em);
    // ---- Audio / poste
    bool aex = g_audioExcl, mtx = g_muteOnTx, hon = g_hrlOn, hctl = g_hrlCtl; std::string host = g_hrlHost; double port = g_hrlPort;
    // ---- Gain par bande
    double bg[12], bg0[12]; for (int i = 0; i < 12; i++) bg0[i] = bg[i] = g_bandGain[i]; double gtg = g_gainTarget;
    bool calAfter = false; int gainAuto = 0;
    int nrt = g_nrType, dnt = g_dnfType; double nrl = g_nrLevel, dnl = g_dnfLevel;
    std::vector<std::wstring> nrNames(NR_TYPE_NAMES, NR_TYPE_NAMES + NR_TYPES), dnfNames(DNF_TYPE_NAMES, DNF_TYPE_NAMES + DNF_TYPES);
    std::vector<InDev> inDevs = aiList(); std::vector<std::wstring> inNames; for (auto& x : inDevs) inNames.push_back(x.name + W(L"  (%d ch, %d Hz)", x.channels, x.rate)); if (inNames.empty()) inNames.push_back(L"Aucune entrée audio trouvée"); int inSel = 0;
    std::vector<std::wstring> modeNames(MODE_W, MODE_W + M_COUNT), palNames(PAL_NAMES, PAL_NAMES + 8), styNames(SPEC_NAMES, SPEC_NAMES + 6), winNames(WIN_NAMES, WIN_NAMES + 11);
    std::vector<FormField> F;
    F.push_back(FormField::Tab(L"Affichage"));
    F.push_back(FormField::Section(L"Spectre et cascade"));
    F.push_back(FormField::Check(L"Inverser la position spectre / cascade", &sw));
    F.push_back(FormField::Check(L"Cascade : défilement vers le haut", &wu));
    F.push_back(FormField::Check(L"Spectre fixe (la fréquence se balade dessus)", &sf));
    F.push_back(FormField::Combo(L"Fenêtre du spectre (FFT)", &win, winNames));
    { FormField f = FormField::Combo(L"Palette de la cascade", &pal, palNames); f.change = [&] { g_palSel = pal; buildPal(); std::fill(g_wf.begin(), g_wf.end(), 0u); std::fill(g_afwf.begin(), g_afwf.end(), 0u); }; F.push_back(f); }
    { FormField f = FormField::Combo(L"Style du spectre", &sty, styNames); f.change = [&] { g_specStyle = sty; }; F.push_back(f); }
    F.push_back(FormField::Num(L"S-mètre : temps de retenue du maximum", &sHold, 0, 5, L"s"));
    F.push_back(FormField::Num(L"S-mètre : constante de temps de retombée", &sDec, 0.05, 10, L"s"));
    F.push_back(FormField::Check(L"Afficher l'heure en UTC (décoché : heure locale)", &utc));
    { FormField f = FormField::Combo(L"Cadence d'affichage", &fpsSel, { L"5 images/s", L"8 images/s", L"10 images/s", L"12 images/s", L"15 images/s", L"18 images/s", L"21 images/s (par défaut)" }); f.change = [&] { g_fps = FPS_V[std::max(0, std::min(6, fpsSel))]; }; F.push_back(f); }
    F.push_back(FormField::Label(L"Moins d'images par seconde = moins de processeur. Le son, le S-mètre et les mesures ne changent pas."));
    F.push_back(FormField::Section(L"Fenêtre"));
    F.push_back(FormField::Check(L"Respect des proportions (sinon l'affichage est masqué)", &kp));
    F.push_back(FormField::Button(L"Niveau automatique du spectre (une fois)", [&] { doButton(B_AUTO); return false; })); F.back().fit = true;
    F.push_back(FormField::Tab(L"Réception"));
    { FormField f = FormField::Combo(L"Mode à régler", &em, modeNames); f.change = [&] { storeMode(emPrev); emPrev = em; loadMode(em); }; F.push_back(f); }
    { FormField f = FormField::Button(L"Réinitialiser ce mode : filtre, 4 filtres rapides, AGC (valeurs par défaut)", [&] {
        if (MessageBoxW(formTop(g_hwnd), W(trw(L"Remettre les valeurs par défaut du mode %s (bande passante, 4 filtres rapides, vitesses de l'AGC, seuil) ?").c_str(), MODE_W[em]).c_str(), trw(L"Réception").c_str(), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return false;
        sLo = LOHI_DEF[em][0]; sHi = LOHI_DEF[em][1]; order = 12; float p[4][2], a[3][3]; presetDefaults(em, p); agcDefaults(em, a);
        for (int i = 0; i < 4; i++) { sPre[i][0] = p[i][0]; sPre[i][1] = p[i][1]; } for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) sAgc[l][k] = a[l][k]; agc = 2; thr = -105; return false; }); f.red = true; F.push_back(f); }
    F.push_back(FormField::Section(L"Filtre du mode"));
    F.push_back(FormField::Num(L"Bord bas (distance à la porteuse)", &sLo, 0, 6000, L"Hz"));
    F.push_back(FormField::Num(L"Bord haut (AM, SAM, FM : demi-largeur)", &sHi, 100, 15000, L"Hz"));
    F.push_back(FormField::Num(L"Pente du filtre : ordre (4 à 16)", &order, 4, 16));
    F.push_back(FormField::Section(L"4 filtres rapides (boutons sous le S-mètre)"));
    for (int i = 0; i < 4; i++) { F.push_back(FormField::Num(W(L"Filtre %d : bord bas", i + 1), &sPre[i][0], 0, 6000, L"Hz")); F.push_back(FormField::Num(W(L"Filtre %d : bord haut", i + 1), &sPre[i][1], 20, 15000, L"Hz")); }
    F.push_back(FormField::Section(L"AGC du mode"));
    F.push_back(FormField::Combo(L"Vitesse de l'AGC", &agc, { L"Désactivé (gain fixe = seuil)", L"Rapide", L"Moyen", L"Lent" }));
    F.push_back(FormField::Num(L"Seuil / gain AGC", &thr, -130, -50, L"dBFS"));
    { static const wchar_t* LV[3] = { L"Rapide", L"Moyen", L"Lent" }; for (int l = 0; l < 3; l++) { F.push_back(FormField::Num(W(L"%s : attaque", trw(LV[l]).c_str()), &sAgc[l][0], 0.1, 500, L"ms")); F.push_back(FormField::Num(W(L"%s : décroissance", trw(LV[l]).c_str()), &sAgc[l][1], 1, 10000, L"ms")); F.push_back(FormField::Num(W(L"%s : maintien", trw(LV[l]).c_str()), &sAgc[l][2], 0, 5000, L"ms")); } }
    F.push_back(FormField::Section(L"Réduction de bruit et notch automatique (types de SDRLink)"));
    F.push_back(FormField::Combo(L"Type de réduction de bruit (NR)", &nrt, nrNames));
    F.push_back(FormField::Num(L"Niveau du NR (types 1 à 4 : 1 à 10)", &nrl, 1, 10));
    F.push_back(FormField::Combo(L"Type de notch automatique (ANotch)", &dnt, dnfNames));
    F.push_back(FormField::Num(L"Niveau de l'ANotch (types 1 à 3 : 1 à 10)", &dnl, 1, 10));
    F.push_back(FormField::Label(L"Du plus faible au plus fort délai ; le délai s'ajoute à la latence (affichée dans le titre)."));
    F.push_back(FormField::Section(L"Squelch, notch, bruit"));
    F.push_back(FormField::Num(L"Squelch (−140 = désactivé)", &sq, -140, -40, L"dBFS"));
    F.push_back(FormField::Num(L"Fréquence du notch manuel", &nh, 100, 6000, L"Hz"));
    F.push_back(FormField::Num(L"Seuil du blanker NB (× niveau moyen)", &nbl, 2, 50));
    F.push_back(FormField::Num(L"Réduction de bruit NR (0 à 1)", &nra, 0, 1));
    F.push_back(FormField::Tab(L"Audio"));
    F.push_back(FormField::Section(L"Sortie audio"));
    F.push_back(FormField::Combo(L"Sortie audio", &devSel, devNames));
    F.push_back(FormField::Check(L"Mode exclusif (latence minimale, bloque les autres sons)", &aex));
    F.push_back(FormField::Check(L"Couper le son pendant mon émission (lu via HamRadioLink)", &mtx));
    F.push_back(FormField::Section(L"Égaliseur"));
    F.push_back(FormField::Button(L"Égaliseur 10 bandes…", [&] { openEq(); return false; }));
    // ---- Poste : pilotage direct (Interface / Marque / Modèle, comme SDRLink) ----
    int rIf = g_rigIf; std::vector<std::string> brandsV = rigs::brands(); std::vector<std::wstring> brandsW, ifNamesW(RIG_IF_NAMES, RIG_IF_NAMES + 6); for (auto& b : brandsV) brandsW.push_back(widen(b));
    int rBr = 0; for (size_t i = 0; i < brandsV.size(); i++) if (brandsV[i] == g_rigBrand) rBr = (int)i;
    int rMo = 0; { auto fb = rigs::forBrand(brandsV[rBr]); for (size_t i = 0; i < fb.size(); i++) if (g_rigModel == fb[i]->name) rMo = (int)i; }
    std::vector<std::wstring> rPorts; { HKEY hk; if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_READ, &hk) == ERROR_SUCCESS) { for (DWORD i = 0;; i++) { wchar_t nm[256], vl[256]; DWORD nl = 256, vlen = sizeof vl, ty = 0; if (RegEnumValueW(hk, i, nm, &nl, nullptr, &ty, (LPBYTE)vl, &vlen) != ERROR_SUCCESS) break; if (ty == REG_SZ) rPorts.push_back(vl); } RegCloseKey(hk); }
        std::sort(rPorts.begin(), rPorts.end(), [](const std::wstring& a, const std::wstring& b) { return (a.size() != b.size()) ? a.size() < b.size() : a < b; }); }
    int rPo = -1; for (size_t i = 0; i < rPorts.size(); i++) if (rPorts[i] == g_rigPort) rPo = (int)i; if (rPo < 0) { rPorts.push_back(g_rigPort); rPo = (int)rPorts.size() - 1; }
    double rBaud = g_rigBaud, rStop = g_rigStop, rTciP = g_tciPort, rHrdP = g_hrdPort, rHamP = g_hamPort, rOmni = g_omniNum; std::string rCiv = g_rigCiv, rTciH = g_tciHost, rHrdH = g_hrdHost, rHamH = g_hamHost, rCtl = g_rigctldPath;
    bool rRts = g_rigRts, rDtr = g_rigDtr, rAuto = g_rigAuto, rLaunch = g_hamLaunch; int rHrdTx = g_hrdTx;
    auto rModels = [&] { std::vector<std::wstring> v; for (auto* m : rigs::forBrand(brandsV[rBr])) v.push_back(widen(m->name)); return v; };
    auto rDefaults = [&] { auto fb = rigs::forBrand(brandsV[rBr]); if (rMo >= 0 && rMo < (int)fb.size()) { const rigs::RigModel* m = fb[rMo]; rBaud = m->baud; rStop = m->stopBits; if (m->proto == rigs::Protocol::Icom) { char b[8]; sprintf_s(b, "%02X", m->civ); rCiv = b; } } };
    auto rApply = [&] { g_rigIf = rIf; g_rigBrand = brandsV[rBr]; { auto fb = rigs::forBrand(g_rigBrand); if (rMo >= 0 && rMo < (int)fb.size()) g_rigModel = fb[rMo]->name; } if (rPo >= 0 && rPo < (int)rPorts.size()) g_rigPort = rPorts[rPo]; g_rigBaud = rBaud; g_rigStop = rStop; g_rigCiv = rCiv; g_rigRts = rRts; g_rigDtr = rDtr;
        g_tciHost = rTciH; g_tciPort = rTciP; g_hrdHost = rHrdH; g_hrdPort = rHrdP; g_hrdTx = rHrdTx; g_hamHost = rHamH; g_hamPort = rHamP; g_hamLaunch = rLaunch; g_rigctldPath = rCtl; g_omniNum = rOmni; };
    auto E = [&](std::function<bool()> fn) { F.back().enabled = fn; };   // grise le dernier champ ajoute quand fn() renvoie false
    auto isModel = [&] { return rIf == 1 || (rIf == 5 && rLaunch); };
    auto isCiv = [&] { auto fb = rigs::forBrand(brandsV[rBr]); return isModel() && rMo >= 0 && rMo < (int)fb.size() && fb[rMo]->proto == rigs::Protocol::Icom; };
    F.push_back(FormField::Tab(L"Poste"));
    F.push_back(FormField::Section(L"HamRadioLink (fréquence et mode du poste)"));
    F.push_back(FormField::Check(L"Se connecter à HamRadioLink pour suivre le poste", &hon)); E([&] { return rIf == 0; });
    F.push_back(FormField::Check(L"Piloter le poste (envoyer fréquence et mode)", &hctl)); E([&] { return rIf == 0 && hon; });
    F.push_back(FormField::Text(L"Adresse du serveur", &host)); E([&] { return rIf == 0 && hon; }); F.push_back(FormField::Num(L"Port", &port, 1, 65535)); E([&] { return rIf == 0 && hon; });
    F.push_back(FormField::Section(L"Autres moyens de piloter le poste (comme SDRLink)"));
    F.push_back(FormField::Label(L"HamRadioLink : réglages ci-dessus. Autre interface : « Connecter » remplace HamRadioLink."));
    F.push_back(FormField::Combo(L"Interface", &rIf, ifNamesW)); F.back().change = [] {};
    F.push_back(FormField::Combo(L"Marque", &rBr, brandsW)); F.back().change = [&] { rMo = 0; rDefaults(); }; E(isModel);
    F.push_back(FormField::ComboFn(L"Modèle", &rMo, rModels)); F.back().change = [&] { rDefaults(); }; E(isModel);
    F.push_back(FormField::Section(L"Port COM (CAT direct) ou rigctld lancé par le logiciel"));
    F.push_back(FormField::Combo(L"Port COM", &rPo, rPorts)); E(isModel); F.push_back(FormField::Num(L"Vitesse", &rBaud, 300, 1000000, L"bauds")); E(isModel); F.push_back(FormField::Num(L"Bits d'arrêt (1 ou 2)", &rStop, 1, 2)); E(isModel);
    F.push_back(FormField::Text(L"Adresse CI-V (Icom / Xiegu, hexadécimal)", &rCiv)); E(isCiv); F.push_back(FormField::Check(L"RTS actif (FTdx10, FT-2000 : nécessaire)", &rRts)); E(isModel); F.push_back(FormField::Check(L"DTR actif", &rDtr)); E(isModel);
    F.push_back(FormField::Section(L"OmniRig, TCI, Ham Radio Deluxe, Hamlib"));
    F.push_back(FormField::Num(L"OmniRig : numéro du poste (1 ou 2)", &rOmni, 1, 2)); E([&] { return rIf == 2; });
    F.push_back(FormField::Text(L"TCI : adresse", &rTciH)); E([&] { return rIf == 3; }); F.push_back(FormField::Num(L"TCI : port", &rTciP, 1, 65535)); E([&] { return rIf == 3; });
    F.push_back(FormField::Text(L"Ham Radio Deluxe : adresse", &rHrdH)); E([&] { return rIf == 4; }); F.push_back(FormField::Num(L"Ham Radio Deluxe : port", &rHrdP, 1, 65535)); E([&] { return rIf == 4; });
    F.push_back(FormField::Combo(L"Ham Radio Deluxe : détection de l'émission", &rHrdTx, { L"Boutons MOX/TX/PTT", L"Boutons MOX/VOX/TX/PTT" })); E([&] { return rIf == 4; });
    F.push_back(FormField::Text(L"Hamlib : adresse de rigctld", &rHamH)); E([&] { return rIf == 5 && !rLaunch; }); F.push_back(FormField::Num(L"Hamlib : port de rigctld", &rHamP, 1, 65535)); E([&] { return rIf == 5; });
    F.push_back(FormField::Check(L"Hamlib : lancer rigctld moi-même (poste, port COM et vitesse ci-dessus)", &rLaunch)); E([&] { return rIf == 5; }); F.push_back(FormField::Text(L"Hamlib : rigctld.exe (vide = auto)", &rCtl)); E([&] { return rIf == 5 && rLaunch; });
    F.push_back(FormField::Section(L"Connexion"));
    F.push_back(FormField::Live([&] { return trw(L"État : ") + rigGetStatus(); }));
    F.push_back(FormField::Button(L"Connecter", [&] { rApply(); if (g_rigIf == 0) { MessageBoxW(formTop(g_hwnd), L"Choisissez une interface autre que HamRadioLink (HamRadioLink se règle plus haut).", L"Poste", MB_OK | MB_ICONINFORMATION); return false; } rigConnect(); return false; })); F.back().fit = true; E([&] { return rIf > 0; });
    F.push_back(FormField::Button(L"Déconnecter", [&] { rigDisconnect(); return false; })); F.back().fit = true; E([&] { return rIf > 0; });
    F.push_back(FormField::Check(L"Connexion automatique au démarrage", &rAuto)); E([&] { return rIf > 0; });
    F.push_back(FormField::Tab(L"Clé"));
    F.push_back(FormField::Section(L"ColibriNANO"));
    F.push_back(FormField::Button(L"Source de réception : ColibriNANO, SDRplay, RX888 ou RTL-SDR (essai)…", [&] { openSource(); return false; }));
    F.push_back(FormField::Button(L"SDR-Device : cadence IQ, ATT / Preamp…", [&] { openDevice(); return false; }));
    F.push_back(FormField::Button(L"Calibration (FI, décalages, miroir, réalignement)… (ferme cette fenêtre)", [&] { calAfter = true; return true; }));
    F.push_back(FormField::Label(L"La calibration ne se modifie qu'à cet endroit (ou dans Options > Calibration)."));
    F.push_back(FormField::Tab(L"Gain par bande"));
    F.push_back(FormField::Section(L"Gain de réception par bande (spectre, S-mètre et son)"));
    F.push_back(FormField::Live([] { return W(L"Bande actuelle : %s — gain appliqué : %+.1f dB", BAND_GAIN_NAMES[bandGainIdx(g_rxHz)], g_bandGain[bandGainIdx(g_rxHz)]); }));
    for (int i = 0; i < 12; i++) F.push_back(FormField::Num(BAND_GAIN_NAMES[i], &bg[i], -30, 30, L"dB"));
    F.push_back(FormField::Section(L"Réglage automatique"));
    F.push_back(FormField::Num(L"Niveau de bruit visé", &gtg, -130, -40, L"dBFS"));
    F.push_back(FormField::Live([] { int i = bandGainIdx(g_rxHz); return W(L"Niveau de bruit mesuré ici : %.1f dBFS (gain actuel %+.1f dB)", noiseNow(), g_bandGain[i]); }));
    F.push_back(FormField::Button(L"Régler la bande actuelle (mesure de 6 s)", [&] { gainAutoStart(false); return false; })); F.back().fit = true;
    F.push_back(FormField::Button(L"Régler toutes les bandes (commande le poste)", [&] { gainAuto = 2; return true; }));
    F.push_back(FormField::Label(L"Toutes les bandes : le poste est accordé sur chaque bande, vous réglez la boîte de couplage,"));
    F.push_back(FormField::Label(L"puis vous confirmez ; le programme n'émet jamais. Même niveau de bruit visé sur chaque bande."));
    F.push_back(FormField::Label(L"Radiodiffusion voisine : gain de la bande amateur la plus proche."));
    F.push_back(FormField::Tab(L"Diagnostic"));
    F.push_back(FormField::Section(L"Journal de diagnostic"));
    F.push_back(FormField::Button(L"Exporter le journal de diagnostic…", [&] { exportDiag(); return false; }));
    F.push_back(FormField::Label(L"Crée un fichier texte : version, Windows, matériel USB, réglages, événements."));
    F.push_back(FormField::Label(L"Aucun périphérique n'est ouvert. Fichier dans Documents\\ColibrinanoLink."));
    F.push_back(FormField::Label(L"→ f5pbg29@gmail.com"));
    F.push_back(FormField::Section(L"Entrée audio I/Q (Xiegu G90, carte son)"));
    F.push_back(FormField::Combo(L"Entrée à essayer", &inSel, inNames));
    F.push_back(FormField::Button(L"Essai d'entrée I/Q (4 s, lecture seule)…", [&] { if (inDevs.empty()) { MessageBoxW(formTop(g_hwnd), L"Aucune entrée audio trouvée", L"Essai d'entrée I/Q", MB_OK | MB_ICONWARNING); } else runInputTest(inDevs[std::max(0, std::min((int)inDevs.size() - 1, inSel))].id, inDevs[std::max(0, std::min((int)inDevs.size() - 1, inSel))].name); return false; }));
    F.push_back(FormField::Label(L"Branchez la sortie I/Q du poste sur l'entrée ligne stéréo du PC (pas le micro mono)."));
    F.push_back(FormField::Label(L"Placez une porteuse au-dessus de la fréquence du poste pour vérifier l'ordre I/Q."));
    F.push_back(FormField::Label(L"Le résultat est aussi ajouté au journal de diagnostic."));
    F.push_back(FormField::Section(L"Récepteurs SDR"));
    F.push_back(FormField::Button(L"Matériel USB détecté sur ce PC…", [&] { showUsbList(); return false; }));
    F.push_back(FormField::Button(L"Récepteurs SDR connus et état de prise en charge…", [&] { openSdrCatalog(); return false; }));
    F.push_back(FormField::Tab(L"Mémoires"));
    F.push_back(FormField::Section(L"Fréquences et bandes"));
    F.push_back(FormField::Button(L"Mémoires de fréquences…", [&] { openMems(); return false; }));
    F.push_back(FormField::Button(L"Gestionnaire de bandes (FreqMgr)…", [&] { openFreqMgr(); return false; }));
    int colSel = 0;
    F.push_back(FormField::Tab(L"Couleurs"));
    F.push_back(FormField::Section(L"Couleurs de l'interface"));
    F.push_back(FormField::Label(L"Choisissez un élément, puis « Choisir la couleur… » : palette de 64 couleurs ou saisie Rouge / Vert / Bleu (0 à 255)."));
    F.push_back(FormField::Label(L"Une couleur change partout où elle est utilisée. Les couleurs de la cascade se règlent par les palettes (onglet Affichage)."));
    { std::vector<std::wstring> cn; for (int i = 0; i < UCOL_N; i++) cn.push_back(g_ucol[i].name); FormField cc = FormField::Combo(L"Élément", &colSel, cn); cc.change = [] {}; F.push_back(cc); }
    F.push_back(FormField::Live([&]() -> std::wstring { int i = std::max(0, std::min(UCOL_N - 1, colSel)); COLORREF c = g_ucol[i].cur, d = g_ucol[i].def; return W(trw(L"Couleur actuelle : R %d, V %d, B %d   (par défaut : R %d, V %d, B %d)").c_str(), (int)GetRValue(c), (int)GetGValue(c), (int)GetBValue(c), (int)GetRValue(d), (int)GetGValue(d), (int)GetBValue(d)); }));
    F.push_back(FormField::Button(L"Choisir la couleur…", [&] { int i = std::max(0, std::min(UCOL_N - 1, colSel)); COLORREF c = g_ucol[i].cur; if (pickColor(formTop(g_hwnd), c, g_ucol[i].def, g_ucol[i].name)) { g_ucol[i].cur = c; ucolUpdate(); saveSettings(); InvalidateRect(g_hwnd, nullptr, FALSE); } return false; }));
    F.push_back(FormField::Button(L"Remettre cette couleur par défaut", [&] { int i = std::max(0, std::min(UCOL_N - 1, colSel)); g_ucol[i].cur = g_ucol[i].def; ucolUpdate(); saveSettings(); InvalidateRect(g_hwnd, nullptr, FALSE); return false; })); F.back().fit = true;
    { FormField rb = FormField::Button(L"Remettre toutes les couleurs par défaut", [&] { for (auto& u : g_ucol) u.cur = u.def; ucolUpdate(); saveSettings(); InvalidateRect(g_hwnd, nullptr, FALSE); return false; }); rb.red = true; F.push_back(rb); }
    bool au = g_autoUpd;
    F.push_back(FormField::Tab(L"Mise à jour"));
    F.push_back(FormField::Section(L"Mise à jour du logiciel (GitHub)"));
    F.push_back(FormField::Label(trw(L"Version installée : ") + APP_VER));
    F.push_back(FormField::Button(L"Rechercher et installer la mise à jour…", [&] { return updManual(); }));
    F.push_back(FormField::Check(L"Mettre à jour automatiquement au démarrage", &au));
    F.push_back(FormField::Label(L"Une barre de progression s'affiche, puis le logiciel se relance tout seul."));
    F.push_back(FormField::Label(L"Réglages, mémoires et calibrations sont conservés ; la version précédente est gardée (ColibrinanoLink-prev.exe)."));
    F.push_back(FormField::Label(L"Aucune donnée personnelle n'est envoyée : seule la dernière version publiée est consultée."));
    formAtOptions();
    bool ok = runForm(g_hwnd, L"Réglages ColibrinanoLink", F);
    if (!ok) { g_fps = fps0; memcpy(g_agcT, bkT, sizeof bkT); memcpy(g_fpre, bkP, sizeof bkP); memcpy(g_lohi, bkL, sizeof bkL); g_palSel = oldPal; g_specStyle = oldSty; buildPal(); return; }
    storeMode(emPrev == em ? em : em);
    pushAgcTab(); cur = g_rx.mode.load(); g_rx.bwLo = g_lohi[cur][0]; g_rx.bwHi = g_lohi[cur][1];
    g_filterOrder = order; g_rx.filterOrder = (int)order; agcSetSel(agc); g_rx.agcThreshDb = (float)thr; g_rx.squelchDb = sq <= -139 ? -200.f : (float)sq; g_notchHz = nh; g_rx.notchHz = (float)nh;
    g_nbLevel = nbl; g_rx.nbLevel = (float)nbl; g_nrAmount = nra; g_rx.nrAmount = (float)nra;
    g_nrType = nrt; g_dnfType = dnt; g_nrLevel = (int)clampf(nrl, 1, 10); g_dnfLevel = (int)clampf(dnl, 1, 10); applyFx();
    if (sw != g_swap) { g_swap = sw; layoutAll(); }
    if (kp != g_keepProp) { g_keepProp = kp; RECT cr_; GetClientRect(g_hwnd, &cr_); SendMessageW(g_hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(cr_.right, cr_.bottom)); }
    if (wu != g_wfUp) { g_wfUp = wu; g_wfStamp.assign(g_wfStamp.size(), -1); std::fill(g_wf.begin(), g_wf.end(), 0u); std::fill(g_afwf.begin(), g_afwf.end(), 0u); }
    if (sf != g_specFixed) { g_specFixed = sf; if (!sf) { ifRecenter(); updateMirror(); } }
    g_peakHold = pk; g_utc = utc; g_sHold = sHold; g_sDecay = sDec; g_autoUpd = au;
    if (win != g_winType) { g_winType = win; applyFft(); applyAfFft(); }
    g_palSel = pal; g_specStyle = sty; for (int i = 0; i < 12; i++) if (bg[i] != bg0[i]) g_bandGain[i] = bg[i]; updateBandGain();
    bool restart = aex != g_audioExcl; std::wstring dev = devSel > 0 ? g_devs[devSel - 1].first : L""; if (dev != g_audioDev) restart = true;
    rApply(); g_rigAuto = rAuto; g_muteOnTx = mtx; g_hrlOn = hon; g_hrlCtl = hctl; g_hrlHost = host; g_hrlPort = port; g_audioExcl = aex; g_audioDev = dev;
    if (g_running && restart) startAll();
    saveSettings();
    g_gainTarget = gtg;
    if (calAfter) { formAtOptions(); openCalibration(); }
    if (gainAuto) gainAutoStart(gainAuto == 2);
    if (g_updPending) DestroyWindow(g_hwnd);   // mise a jour installee : le logiciel se ferme, le script le relance
}
static void openSettings() {   // le WFM est quitte pendant les reglages (largeurs de FM etroite editables), puis retabli
    bool w = g_wfm; openSettingsImpl(); g_inSet = false; if (w && g_wfm) { wfmSwap(); if (g_rx.mode.load() == M_FM) { g_rx.bwLo = g_lohi[M_FM][0]; g_rx.bwHi = g_lohi[M_FM][1]; } }
}
static void openCalibration() {   // SEUL endroit ou la calibration de la cle se modifie
    if (g_source == 4) { MessageBoxW(g_hwnd, trw(L"En mode distant, ce réglage se fait sur le PC de la station (serveur).").c_str(), L"ColibrinanoLink", MB_OK | MB_ICONINFORMATION); return; }   // 1.42
    bool ifm = g_ifMode, mir = g_mirror, mirh = g_mirrorHigh, offInv = g_offInvert; double ifHz = g_ifHz, ifG = g_ifGlobal, clk = g_clock, mirk = g_mirrorKHz, s9 = g_s9Db, off[OFF_COUNT]; for (int k = 0; k < OFF_COUNT; k++) off[k] = g_off[k];
    double sof = g_sOff, rs = 9, rov = 0;   // etalonnage du S-metre : offset, S du poste (0 a 9), dB au-dessus de S9
    std::vector<FormField> F = {
        FormField::Section(L"Calibration de la ColibriNANO"),
        FormField::Check(L"La clé est sur la sortie FI du poste (affichage = fréquence du poste)", &ifm),
        FormField::Num(L"Fréquence FI", &ifHz, 1000, 120e6, L"Hz"),
        FormField::Num(L"Décalage global", &ifG, -1e6, 1e6, L"Hz"),
        FormField::Label(L"Décalages par mode (Hz) :"),
        FormField::Num(L"AM / SAM", &off[OFF_AM]), FormField::Num(L"FM", &off[OFF_FM]), FormField::Num(L"LSB", &off[OFF_LSB]), FormField::Num(L"USB", &off[OFF_USB]),
        FormField::Num(L"CW (bande haute)", &off[OFF_CWU]), FormField::Num(L"CW (bande basse, CW-R)", &off[OFF_CWL]), FormField::Num(L"DIG (bande haute, PKT-U)", &off[OFF_DIGU]), FormField::Num(L"DIG (bande basse, PKT-L)", &off[OFF_DIGL]),
        FormField::Check(L"Inverser le signe des décalages de mode", &offInv),
        FormField::Check(L"Miroir du spectre RF en général (inversion de spectre)", &mir),
        FormField::Check(L"Miroir seulement à partir d'une fréquence :", &mirh),
        FormField::Num(L"… fréquence limite", &mirk, 0, 1e6, L"kHz"),
        FormField::Num(L"Horloge du convertisseur de la clé", &clk, 1e6, 500e6, L"Hz"),
        FormField::Num(L"Niveau correspondant à S9", &s9, -130, 0, L"dBFS"),
        FormField::Section(L"Étalonnage du S-mètre (par rapport au poste)"),
        FormField::Label(L"Signal stable : lisez le S-mètre du poste, entrez la valeur, cliquez Étalonner."),
        FormField::Num(L"S-mètre du poste : S (0 à 9)", &rs, 0, 9),
        FormField::Num(L"… plus dB au-dessus de S9", &rov, 0, 60, L"dB"),
        FormField::Button(L"Étalonner maintenant (mesure du signal reçu)", [&] {
            if (!g_running) { MessageBoxW(formTop(g_hwnd), L"Démarrez la réception (Start) avec un signal stable lu sur le S-mètre du poste.", L"Étalonnage du S-mètre", MB_OK | MB_ICONINFORMATION); return false; }
            sMeterSmoothed(); double mine = (double)g_sAvgDb - s9, radio = dbmOfS(rs, rov) + 73.0; sof = radio - mine; if (sof > 60) sof = 60; if (sof < -60) sof = -60;
            MessageBoxW(formTop(g_hwnd), W(L"Offset calculé : %+.1f dB. Il sera appliqué en permanence en validant la fenêtre.", sof).c_str(), L"Étalonnage du S-mètre", MB_OK | MB_ICONINFORMATION); return false; }),
        FormField::Live([&] { return W(L"Offset du S-mètre appliqué : %+.1f dB", sof); }),
        FormField::Button(L"Remettre l'offset à 0", [&] { sof = 0; return false; }),
        FormField::Section(L"Valeurs d'origine et alignement"),
        FormField::Button(L"Réinit : valeurs d'origine de cette clé", [&] {
            ifm = FACTORY.ifMode; ifHz = FACTORY.ifHz; ifG = FACTORY.ifGlobal; for (int k = 0; k < OFF_COUNT; k++) off[k] = FACTORY.off[k]; offInv = FACTORY.offInvert; mir = FACTORY.mirror; mirh = FACTORY.mirrorHigh; mirk = FACTORY.mirrorKHz; clk = FACTORY.clock; s9 = FACTORY.s9; sof = 0; return false; }),
        FormField::Button(L"Réalignement automatique (tous les modes, commande le poste)", [&] { g_alignWant = 2; return true; }),
        FormField::Button(L"Réalignement rapide (mode en cours seulement)", [&] { g_alignWant = 1; return true; }) };
    for (auto& f : F) if (f.type == FormField::BUTTON && (f.label == L"Remettre l'offset à 0" || f.label == L"Réinit : valeurs d'origine de cette clé")) f.fit = true;   // 1.61 : taille du texte, vert apres le clic
    if (!runForm(g_hwnd, L"Calibration", F)) { g_alignWant = 0; return; }
    bool restart = (ifm != g_ifMode) || offInv != g_offInvert || ifHz != g_ifHz || ifG != g_ifGlobal || clk != g_clock;
    g_offInvert = offInv; g_ifMode = ifm; g_ifHz = ifHz; g_ifGlobal = ifG; g_clock = clk; g_mirror = mir; g_mirrorHigh = mirh; g_mirrorKHz = mirk; g_s9Db = s9; g_sOff = sof; for (int k = 0; k < OFF_COUNT; k++) g_off[k] = off[k];
    saveCalibration(); ifRecenter(); updateMirror(); if (g_running) { if (restart) startAll(); else devSetFreq(hwLo()); }
    if (g_alignWant) { int w = g_alignWant; g_alignWant = 0; alignStart(w == 2); }
}
static void openFilters();
static void formAtOptions() { for (auto& b : g_btns) if (b.id == B_OPT) { POINT p = { b.r.right, b.r.top }; ctsC(g_hwnd, &p); g_formAtX = p.x; g_formAtY = p.y; g_formAtOn = true; } }   // la prochaine fenetre s ouvre ou s ouvre le menu Options
static void openFilters() {
    int md = g_rx.mode.load(); double lo = g_lohi[md][0], hi = g_lohi[md][1], shift = g_rx.ifShift.load(), order = g_filterOrder, thr = g_rx.agcThreshDb.load(), sq = g_rx.squelchDb.load() <= -199 ? -140 : g_rx.squelchDb.load(), nh = g_notchHz, pitch = (lo + hi) / 2, wid = hi - lo, widAm = hi * 2;
    int agc = g_agcSel; std::vector<FormField> F; F.push_back(FormField::Section(W(L"Bande passante — mode %s", MODE_W[md])));
    if (md == M_CW) { F.push_back(FormField::Num(L"Hauteur du son CW", &pitch, 200, 2000, L"Hz")); F.push_back(FormField::Num(L"Largeur du filtre", &wid, 50, 4000, L"Hz")); }
    else if (isSsb(md)) { F.push_back(FormField::Num(L"Bord bas (distance à la porteuse)", &lo, 0, 6000, L"Hz")); F.push_back(FormField::Num(L"Bord haut", &hi, 100, 12000, L"Hz")); }
    else F.push_back(FormField::Num(L"Largeur totale du filtre", &widAm, 200, g_wfm && md == M_FM ? 240000 : 30000, L"Hz"));
    F.push_back(FormField::Num(L"Ordre du filtre (4 à 16)", &order, 4, 16));
    F.push_back(FormField::Section(L"AGC, squelch, notch"));
    F.push_back(FormField::Combo(L"AGC", &agc, { L"Désactivé (gain fixe = seuil)", L"Rapide", L"Moyen", L"Lent" }));
    F.push_back(FormField::Num(L"Seuil / gain AGC", &thr, -130, -50, L"dBFS"));
    F.push_back(FormField::Num(L"Squelch (−140 = désactivé)", &sq, -140, -40, L"dBFS"));
    F.push_back(FormField::Num(L"Fréquence du notch manuel", &nh, 100, 6000, L"Hz"));
    if (!runForm(g_hwnd, L"Bande passante et AGC", F)) return;
    if (md == M_CW) { lo = pitch - wid / 2; hi = pitch + wid / 2; if (lo < 0) lo = 0; }
    else if (!isSsb(md)) { lo = 0; hi = widAm / 2; }
    if (hi <= lo + 20) hi = lo + 20;
    g_lohi[md][0] = (float)lo; g_lohi[md][1] = (float)hi; g_rx.bwLo = (float)lo; g_rx.bwHi = (float)hi;
    g_filterOrder = order; g_rx.filterOrder = (int)order; agcSetSel(agc); g_rx.agcThreshDb = (float)thr; g_rx.squelchDb = sq <= -139 ? -200.f : (float)sq; g_notchHz = nh; g_rx.notchHz = (float)nh;
    saveSettings();
}
static void auditMain() {   // essai (COLIBRI_FORMAUDIT) : boutons de la fenetre principale (texte plus large que le bouton, meme avec la petite police) + photo
    std::wstring log = g_formAuditDir + L"\\audit.txt"; FILE* lf = _wfopen(log.c_str(), L"ab, ccs=UTF-8"); HDC dc = GetDC(g_hwnd); HGDIOBJ o = SelectObject(dc, fTiny);
    for (auto& b : g_btns) { if (b.style == 10 || b.style == 12) continue; std::vector<std::wstring> ts{ b.t };   // les textes qui changent aussi : Start / Stop, vitesse de l AGC, filtres rapides
        if (b.id == B_START) ts = { L"Start", L"Stop" }; else if (b.id == B_AGCCYC) ts = { L"AGC arrêt", L"AGC rapide", L"AGC moy.", L"AGC lent" }; else if (b.id >= B_FPRE && b.id < B_FPRE + 5) ts = { fpLabel(b.id - B_FPRE) };
        for (auto& k : ts) { if (k.empty()) continue; std::wstring t = trw(k); const int av = b.r.right - b.r.left - 6; HFONT nar = narrowFont(dc, fTiny, t, av); SIZE sz = {}; SelectObject(dc, nar ? nar : fTiny); GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz); SelectObject(dc, fTiny); if (nar) DeleteObject(nar);
            if (lf && (nar || sz.cx > av)) fwprintf(lf, L"%s: [bouton principal] %d px pour %d px : %.60s\r\n", sz.cx > av ? L"COUPE" : L"SERRE", (int)sz.cx, av, t.c_str()); } }
    SelectObject(dc, fSmall); for (auto& s : g_slds) { if (s.style == 9 || s.style == 3 || s.style == 2 || s.label.empty()) continue; std::wstring t = trw(s.label); SIZE sz = {}; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz); int vw = s.style == 4 ? sldVw4() : 44, room = (s.r.right - vw - s.r.left) - 24; if (sz.cx + 6 > room && lf) fwprintf(lf, L"COUPE: [curseur] libelle %d px pour %d px : %.60s\r\n", (int)sz.cx + 6, room, t.c_str()); }
    SelectObject(dc, o); ReleaseDC(g_hwnd, dc); if (lf) fclose(lf); auditWindow(g_hwnd, L"Principale");
}
static void imdHelp(HWND h) {   // aide technique de la mesure IMD3
    bool fr = g_langCode.compare(0, 2, L"fr") == 0;   // « fr » ou « fr0 » (1.68 : français avec les mots anglais de HDSDR, aucun fichier de langue)
    helpWindow(h, fr ?
        L"MESURE DE L'IMD3 : PRINCIPE ET MÉTHODE\n\n"
        L"1. Définition. L'IMD3 est le rapport (dB) entre la puissance du signal et celle des produits d'intermodulation d'ordre 3. Deux tons f1 et f2 donnent des produits en 2f1-f2 et 2f2-f1. Un signal à bande (BLU, voix) de largeur L donne deux épaules de même largeur L, de part et d'autre : [fmin-L ; fmin] et [fmax ; fmax+L]. -35 dB = produits 35 dB sous le signal ; plus c'est bas, mieux c'est.\n\n"
        L"2. Données. À chaque image, le spectre instantané (FFT de N points, fenêtre de pondération) est lu SANS le lissage d'affichage ; les puissances sont additionnées en linéaire (jamais en dB). Résolution = fréquence d'échantillonnage / N. Deux tons : écart >= 20 cases ; bande : largeur >= 8 cases (sinon, augmentez la FFT).\n\n"
        L"3. Gain. Le gain Auto est coupé et l'ATT / préampli est réglé pour que la crête du convertisseur soit vers -12 dBFS (plage -18 à -9). Un convertisseur trop chargé crée sa propre IMD3 (+2 dB par dB de niveau) et fausserait la mesure ; trop d'atténuation ferait perdre de la dynamique. Gain et Auto sont rétablis à la fin, à l'arrêt ou à la fermeture. Si la crête dépasse -3 dBFS pendant la mesure, le gain est réduit automatiquement (et rétabli à la fin) et la mesure repart de zéro ; un avertissement apparaît si le gain est déjà au minimum.\n\n"
        L"4. Deux tons. Les puissances sont moyennées dans le temps. Les pics sont cherchés à +/- max(3 cases ; 100 Hz) de la fréquence théorique et intégrés sur +/- 4 cases. Le plancher est la médiane des cases situées de 12 à 60 cases du pic (x 9). Produit détecté s'il dépasse 4 x le plancher (6 dB) ; sinon résultat « mieux que » (borne). IMD3 = 10 log (puissance moyenne des tons / (produit - plancher)) ; on retient le pire des deux côtés. Un voisin hors tolérance est ignoré ; un voisin DANS la tolérance ne peut pas être séparé.\n\n"
        L"5. Signal à bande (voisins ignorés). Pour chaque image : Ps (signal), Pb et Ph (zones d'IM3 basse et haute). Un produit d'ordre 3 est proportionnel à Ps au cube ; bruit et stations voisines ne dépendent pas de Ps. Modèle : P_zone(t) = N + k . Ps(t)^3, ajusté par moindres carrés sur toutes les images (normalisées par la crête = centile 98 de Ps). N absorbe bruit et voisins ; IMD3 = -10 log k par rapport à la crête (PEP). « Brut » = rapport simple sur les images fortes (Ps >= 50 % de la crête) : voisins inclus, donc pessimiste.\n\n"
        L"6. Confiance (R2). Part des variations de la zone d'IM3 expliquée par le modèle en cube : >= 0,7 bonne ; 0,3 à 0,7 moyenne ; 0,03 à 0,3 faible ; < 0,03 nulle (le résultat devient « mieux que » = valeur brute). Signal trop constant (porteuse, CW) : ajustement impossible, voisins non séparés. « Élargissement plutôt linéaire » : la zone suit Ps à la puissance 1 (filtre, bruit de phase), pas de l'IMD3 pur.\n\n"
        L"7. Durée. Évaluation toutes les 2 s. Arrêt automatique quand les 3 dernières évaluations diffèrent de moins de 0,7 dB, après 8 s minimum (deux tons) ou 15 s (bande) ET, pour une bande, que la confiance atteint 0,3 ; sinon la mesure continue (5 min au plus). Le bouton Arrêter garde la meilleure mesure obtenue jusque-là (celle de plus haute confiance).\n\n"
        L"8. Limites. Fréquence, gain et taille de FFT ne doivent pas changer pendant le test (sinon il est annulé). Le signal doit dépasser le plancher d'au moins 15 dB ; le résultat est limité par cette dynamique et par la linéarité du récepteur. Mesure relative (dB), non calibrée en dBm. Un voisin corrélé au signal (même station, répétiteur) ne peut pas être éliminé.\n\n"
        L"9. Test Émission (1.41). Bouton « Test Émission » en haut de la fenêtre : ColibrinanoLink génère lui-même un signal deux tons (sortie audio vers l'entrée du poste, en USB), déclenche l'émission par PTT (HamRadioLink) ou laisse le VOX du poste le faire, attend 1 à 1,5 s la stabilisation puis lance la mesure. L'émission s'arrête à la fin de la mesure, au bouton Arrêter ou après la durée maximale. Option « Clé en bande de base » : la clé se place sur la fréquence de l'émetteur sans décalage de FI pendant le test, puis retrouve son réglage d'avant. Option « Résultat de l'IMD3 » : avec le deux tons généré, ou sur le signal reçu seulement. Charge fictive et puissance réduite recommandées."
        :
        L"IMD3 MEASUREMENT: PRINCIPLE AND METHOD\n\n"
        L"1. Definition. IMD3 is the ratio (dB) between the signal power and the power of the third-order intermodulation products. Two tones f1 and f2 give products at 2f1-f2 and 2f2-f1. A band signal (SSB, voice) of width L gives two shoulders of the same width L on either side: [fmin-L ; fmin] and [fmax ; fmax+L]. -35 dB = products 35 dB below the signal; lower is better.\n\n"
        L"2. Data. For every frame, the instantaneous spectrum (N-point FFT, window) is read WITHOUT the display smoothing; powers are added in linear units (never in dB). Resolution = sample rate / N. Two tones: spacing >= 20 bins; band: width >= 8 bins (otherwise increase the FFT size).\n\n"
        L"3. Gain. Gain Auto is turned off and the ATT / preamp is set so that the converter peak is around -12 dBFS (range -18 to -9). An overloaded converter creates its own IMD3 (+2 dB per dB of level) and would spoil the result; too much attenuation loses dynamic range. Gain and Auto are restored at the end, on stop or on close. If the peak exceeds -3 dBFS during the measurement, the gain is reduced automatically (and restored at the end) and the measurement restarts from zero; a warning is shown if the gain is already at its minimum.\n\n"
        L"4. Two tones. Powers are averaged over time. Peaks are searched within +/- max(3 bins ; 100 Hz) of the expected frequency and integrated over +/- 4 bins. The floor is the median of the bins 12 to 60 bins away from the peak (x 9). A product is detected if it exceeds 4 x the floor (6 dB); otherwise the result is « better than » (a bound). IMD3 = 10 log (mean tone power / (product - floor)); the worst of the two sides is kept. A neighbour outside the tolerance is ignored; a neighbour INSIDE the tolerance cannot be separated.\n\n"
        L"5. Band signal (neighbours ignored). For each frame: Ps (signal), Pl and Pu (low and high IM3 zones). A third-order product is proportional to Ps cubed; noise and neighbouring stations do not depend on Ps. Model: P_zone(t) = N + k . Ps(t)^3, fitted by least squares over all frames (normalised by the peak = 98th percentile of Ps). N absorbs noise and neighbours; IMD3 = -10 log k relative to the peak (PEP). « Raw » = plain ratio over the strong frames (Ps >= 50 % of the peak): neighbours included, hence pessimistic.\n\n"
        L"6. Confidence (R2). Share of the IM3 zone variations explained by the cubic model: >= 0.7 good; 0.3 to 0.7 fair; 0.03 to 0.3 low; < 0.03 none (the result becomes « better than » = raw value). Signal too steady (carrier, CW): no fit possible, neighbours not separated. « Mostly linear broadening »: the zone follows Ps to the power 1 (filter, phase noise), not pure IMD3.\n\n"
        L"7. Duration. Evaluation every 2 s. Automatic stop when the last 3 evaluations differ by less than 0.7 dB, after at least 8 s (two tones) or 15 s (band) AND, for a band, a confidence of at least 0.3; otherwise the measurement carries on (5 min at most). The Stop button keeps the best measurement obtained so far (the one with the highest confidence).\n\n"
        L"8. Limits. Frequency, gain and FFT size must not change during the test (otherwise it is cancelled). The signal must exceed the floor by at least 15 dB; the result is limited by this dynamic range and by the receiver linearity. Relative measurement (dB), not calibrated in dBm. A neighbour correlated with the signal (same station, repeater) cannot be removed.\n\n"
        L"9. Transmit test (1.41). « Transmit test » button at the top of the window: ColibrinanoLink generates the two-tone signal itself (audio output to the radio input, in USB), keys the transmitter by PTT (HamRadioLink) or lets the radio VOX do it, waits 1 to 1.5 s for it to settle, then starts the measurement. Transmission stops at the end of the measurement, on the Stop button or after the maximum duration. « Dongle in baseband » option: the dongle sits on the transmitter frequency with no IF offset during the test, then returns to its previous setting. « IMD3 result » option: with the generated two tones, or on the received signal only. Dummy load and reduced power recommended.",
        fr ? L"Aide : mesure IMD3" : L"Help: IMD3 measurement");
}

static void imdDefaults() {
    { int m = g_rx.mode.load(); double bf = std::max(3000.0, (double)std::max(fabsf(g_rx.bwLo.load()), fabsf(g_rx.bwHi.load()))); double lo = -bf, hi = bf; if (m == M_LSB) { lo = -bf; hi = 0; } else if (m == M_USB || m == M_DIG) { lo = 0; hi = bf; } else if (m == M_CW) { lo = -500; hi = 500; }   /* bf : 3 kHz, ou la largeur BF du filtre si elle est plus grande */ g_imdKhz1 = (g_rxHz + lo) / 1000.0; g_imdKhz2 = (g_rxHz + hi) / 1000.0; }   // valeurs par defaut selon le mode (modifiables) : LSB -3 kHz, USB +3 kHz, AM/FM +-3 kHz, CW +-0,5 kHz autour de la frequence affichee
}
// ---- 1.41 : Test Emission (deux tons generes par ColibrinanoLink, PTT ou VOX, cle en bande de base) ----
struct ImdTx { AudioOut out; AudioRing ring; std::thread th; std::atomic<bool> run{false}; std::atomic<float> gain{0.f}; int stage = 0; DWORD t0 = 0, tEm = 0; bool measure = false, emit = false, pttByUs = false; std::wstring status; };
static ImdTx g_tx;   // stage : 0 repos, 1 attente du PTT, 2 emission (attente de stabilisation), 3 emission stable
static std::vector<std::pair<std::wstring, std::wstring>> g_imdTxDevs;
static void bbApply() {   // cle sur la frequence de l emetteur, sans decalage de FI (retablie par bbRestore)
    if (g_bbOn || !g_ifMode || g_spActive) return; g_bbOn = true; g_ifMode = false; updateMirror(); setLo(g_dial); if (g_running) startAll();
}
static void bbRestore() { if (!g_bbOn) return; g_bbOn = false; g_ifMode = true; ifRecenter(); updateMirror(); if (g_running) startAll(); }
static void txToneStop() {
    if (!g_tx.run.load()) return; g_tx.gain = 0.f; Sleep(80); g_tx.run = false; if (g_tx.th.joinable()) g_tx.th.join(); g_tx.out.stop();
}
static bool txToneStart(std::wstring& err) {
    std::string e; g_tx.ring.clear(); g_tx.out.devId = g_imdTxDev; g_tx.gain = 0.f;
    if (!g_tx.out.start(&g_tx.ring, e, false)) { err = trw(L"Sortie audio vers le poste : ") + trMsg(widen(e)); return false; }
    const int rate = std::max(8000, g_tx.out.rate); const double TP = 6.283185307179586, w1 = TP * g_imdTxF1 / rate, w2 = TP * g_imdTxF2 / rate, amp = pow(10.0, g_imdTxLvl / 20.0);
    g_tx.run = true; g_tx.gain = 1.f; imdDock();
    g_tx.th = std::thread([w1, w2, amp, rate, TP] {
        double p1 = 0, p2 = 0, g = 0; const double stp = 1.0 / (0.03 * rate);   // montee et descente douces (30 ms) : pas de claquement
        while (g_tx.run.load()) {
            while (g_tx.run.load() && g_tx.ring.fill() < 2000) {
                double tg = g_tx.gain.load(); if (g < tg) g = std::min(tg, g + stp); else if (g > tg) g = std::max(tg, g - stp);
                g_tx.ring.push((float)(g * amp * (sin(p1) + sin(p2)))); p1 += w1; p2 += w2; if (p1 > TP) p1 -= TP; if (p2 > TP) p2 -= TP; }
            Sleep(3); } });
    return true;
}
static void imdTxEnd() {   // fin de l emission : son coupe en douceur, puis PTT relache, puis cle remise comme avant
    txToneStop();
    if (g_tx.pttByUs) { g_pttReq = 0; g_pttByBtn = false; g_tx.pttByUs = false; }
    g_tx.stage = 0; g_tx.measure = false; g_tx.emit = false; bbRestore();
}
static void imdTxAbort() {   // fermeture du programme : tout couper sans redemarrer la cle
    txToneStop(); if (g_tx.pttByUs) { g_pttReq = 0; g_tx.pttByUs = false; } if (g_bbOn) { g_bbOn = false; g_ifMode = true; }
}
static const double IMD_PAIRS[4][2] = { { 1300, 1900 }, { 1200, 1800 }, { 1500, 2100 }, { 1100, 1900 } };   // couples de tons autorises : tons et produits IM3 (2f1-f2, 2f2-f1) tous dans 300 a 2800 Hz, dans la bande de l emetteur
static bool imdTxPairOk(double f1, double f2) { return f1 >= 300 && f2 > f1 + 400 && 2 * f1 - f2 >= 300 && 2 * f2 - f1 <= 2800; }   // interdits : 700 + 1900 (IM3 negatif = replie), tons trop proches, produits hors bande
static void imdTxPairApply() { int i = g_imdTxPair; if (i < 0 || i > 3 || !imdTxPairOk(IMD_PAIRS[i][0], IMD_PAIRS[i][1])) i = 0; g_imdTxPair = i; g_imdTxF1 = IMD_PAIRS[i][0]; g_imdTxF2 = IMD_PAIRS[i][1]; }
static bool imdTxBegin(bool measure, bool emit) {
    g_tx.status.clear(); if (g_tx.stage) return false;
    if (!g_running) { g_tx.status = trw(L"Démarrez la réception (Start) avant le test."); return false; }
    if (emit) {
        g_imdTxDev = (g_imdTxDevSel > 0 && g_imdTxDevSel <= (int)g_imdTxDevs.size()) ? g_imdTxDevs[g_imdTxDevSel - 1].first : std::wstring();
        if (g_imdTxDev.empty()) { g_tx.status = trw(L"Choisissez la sortie audio reliée à l'entrée du poste (USB, ligne ou micro)."); return false; }
        imdTxPairApply(); if (!imdTxPairOk(g_imdTxF1, g_imdTxF2)) { g_tx.status = trw(L"Couple de tons interdit : les tons et leurs produits IM3 doivent tomber dans la bande de l'émetteur (300 à 2800 Hz)."); return false; }
        if (g_imdTxTrig == 0 && !(g_hrlConn && g_hrlCtl)) { g_tx.status = trw(L"PTT : HamRadioLink doit être connecté avec « Piloter le poste » actif. Sinon choisissez VOX."); return false; }
        if (g_txOn.load()) { g_tx.status = trw(L"Le poste émet déjà."); return false; }
        if (MessageBoxW(formTop(g_hwnd), L"ColibrinanoLink va ÉMETTRE un signal deux tons par le poste (PTT ou VOX).\n\nVérifiez : charge fictive (ou antenne adaptée à cette fréquence), puissance réduite, sortie audio reliée à l'entrée du poste, niveau prudent, mode USB ou LSB.\n\nÉmettre maintenant ?", L"Test Émission", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) { g_tx.status = trw(L"Émission annulée."); return false; }
    }
    if (g_imdTxBase) bbApply();
    g_tx.t0 = GetTickCount(); g_tx.measure = measure; g_tx.emit = emit;
    if (!emit) { g_tx.stage = 2; g_tx.tEm = g_tx.t0; return true; }
    if (g_imdTxTrig == 0) { g_pttReq = 1; g_pttByBtn = true; g_pttT0 = g_tx.t0; g_tx.pttByUs = true; g_tx.stage = 1; return true; }
    std::wstring e; if (!txToneStart(e)) { g_tx.status = e; imdTxEnd(); return false; }
    g_tx.stage = 2; g_tx.tEm = GetTickCount(); return true;
}
static bool imdTxTick() {   // appelee toutes les 300 ms par la fenetre : enchaine PTT, tons, stabilisation, mesure, arret
    DWORD now = GetTickCount(); bool ch = false;
    if (g_txEndReq) { g_txEndReq = false; if (g_tx.stage || g_bbOn || g_tx.run.load()) { imdTxEnd(); ch = true; } }
    if (g_tx.stage == 1) {
        if (g_txOn.load()) { std::wstring e; if (txToneStart(e)) { g_tx.stage = 2; g_tx.tEm = now; } else { g_tx.status = e; imdTxEnd(); } ch = true; }
        else if (now - g_tx.t0 > 4000) { g_tx.status = trw(L"Le poste ne passe pas en émission (vérifiez HamRadioLink et la liaison CAT)."); imdTxEnd(); ch = true; }
    } else if (g_tx.stage >= 2) {
        if (now - g_tx.t0 > (DWORD)(g_imdTxMax * 1000.0)) { g_tx.status = trw(L"Émission arrêtée : durée maximale atteinte."); if (g_imd.active) imdFinish(W(L"Mesure arrêtée (durée maximale d'émission)."), true); imdTxEnd(); ch = true; }
        else if (g_tx.emit && g_imdTxTrig == 0 && !g_txOn.load() && now - g_tx.tEm > 2500) { g_tx.status = trw(L"Le poste est repassé en réception : test arrêté."); if (g_imd.active) imdFinish(W(L"Mesure arrêtée (le poste a quitté l'émission)."), true); imdTxEnd(); ch = true; }
        else if (g_tx.stage == 2 && now - g_tx.tEm >= (g_tx.emit && g_imdTxTrig == 0 ? 1000u : 1500u)) { g_tx.stage = 3; if (g_tx.measure) { imdStart(); if (!g_imd.active) imdTxEnd(); } ch = true; }
    }
    return ch;
}
static std::wstring imdTxStatus() {
    std::wstring s; DWORD now = GetTickCount();
    if (g_tx.stage == 1) s = trw(L"PTT demandé, attente de l'émission du poste…");
    else if (g_tx.stage >= 2) { int rest = std::max(0, (int)(g_imdTxMax - (now - g_tx.t0) / 1000.0)); s = g_tx.emit ? W(trw(L"● ÉMISSION deux tons %.0f + %.0f Hz (%s), arrêt automatique dans %d s").c_str(), g_imdTxF1, g_imdTxF2, trw(g_imdTxTrig == 0 ? L"PTT" : L"VOX").c_str(), rest) : trw(L"Mesure du signal reçu, clé en bande de base."); }
    else s = g_tx.status.empty() ? trw(L"Pas d'émission.") : g_tx.status;
    if (g_bbOn) s += L"\r\n" + trw(L"Clé en bande de base (sans décalage de FI), rétablie à la fin du test.");
    int n = 0; for (wchar_t c : s) if (c == L'\n') n++; for (; n < 2; n++) s += L"\r\n "; return s;
}
static bool imdTxModeOk() {   // le test se fait toujours en USB : le poste (HamRadioLink) ou, a defaut, la reception doit etre en USB (DIG-U accepte)
    int m = g_rx.mode.load(); bool lower = false; std::string md; { std::lock_guard<std::mutex> l(g_hrlMu); md = g_radioMode; }
    if (g_hrlConn && !md.empty()) { int k = mapMode(md, lower); if (k >= 0) { m = k; if (m == M_DIG || m == M_CW) m = lower ? M_LSB : M_USB; } }
    return m == M_USB;
}
static bool imdTxAutoFreqs() {   // frequences mini / maxi des deux tons : calculees seules (mode, frequence du poste, couple de tons) ; vrai si elles ont change
    if (g_tx.stage || g_bbOn) return false; imdTxPairApply(); const int sgn = 1;
    double car = g_ifMode ? g_dial : g_rxHz, a = car + sgn * g_imdTxF1, b = car + sgn * g_imdTxF2, lo = std::min(a, b) / 1000.0, hi = std::max(a, b) / 1000.0;
    if (fabs(lo - g_imdKhz1) < 1e-6 && fabs(hi - g_imdKhz2) < 1e-6 && g_imdType == 1) return false; g_imdKhz1 = lo; g_imdKhz2 = hi; g_imdType = 1; return true;
}
static void imdMeasureTx() {   // « Lancer la mesure » de la fenetre Test Emission
    if (g_imd.active || g_tx.stage) return; g_imd.status.clear(); g_imd.result.clear();
    if (g_imdTxAnal == 0) {   // deux tons generes : tout est calcule automatiquement
        if (!imdTxModeOk()) { g_imd.status = trw(L"Le test se fait en USB : passez le poste en USB (et la réception en USB si le poste n'est pas piloté)."); return; }
        imdTxAutoFreqs(); if (!imdTxBegin(true, true)) g_imd.status = g_tx.status;
    } else if (g_imdTxBase && g_ifMode) { if (!imdTxBegin(true, false)) g_imd.status = g_tx.status; }   // signal recu seul, cle en bande de base : le test attend que la cle ait redemarre
    else imdStart();
}
static void imdTxToggle() {   // bouton « Generer le deux tons » : emission seule (reglage du niveau), sans mesure
    if (g_tx.stage || g_tx.run.load()) { if (g_imd.active) imdFinish(W(L"Mesure arrêtée (meilleur résultat conservé)."), true); imdTxEnd(); } else imdTxBegin(false, true);
}
static bool imdSwitchTo(int m) {   // boutons « Test Réception » / « Test Émission » : la fenetre est reconstruite dans l autre mode, au meme endroit
    if (g_imdTxMode == m) return false;
    if (g_imd.active) imdFinish(W(L"Mesure arrêtée."), true); imdTxEnd(); g_imdTxMode = m; g_imdSwitch = true;
    RECT r; HWND t = formTop(g_hwnd); if (t && GetWindowRect(t, &r)) { g_formAtX = r.left; g_formAtY = r.top; g_formAtOn = true; } return true;
}

// ---- 1.41 : pendant le test, la fenetre est translucide (on voit le spectre derriere) ; les boutons d arret sont dans une petite fenetre opaque posee par-dessus ----
static HWND g_stopWnd = nullptr, g_stopB1 = nullptr, g_stopB2 = nullptr, g_ghostForm = nullptr;
static LRESULT CALLBACK StopProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COMMAND && (LOWORD(w) == 1 || LOWORD(w) == 2)) { if (g_imd.active) imdFinish(W(L"Mesure arrêtée (meilleur résultat conservé)."), true); imdTxEnd(); return 0; }
    return DefWindowProcW(h, m, w, l);
}
static void imdGhostTick() {
    bool busy = g_imd.active || g_tx.stage || g_tx.run.load(); HWND t = formTop(g_hwnd);
    RECT r0 = {}; bool over = false;   // translucide seulement si la fenetre recouvre le spectre (la mesure)
    if (busy && t && t != g_hwnd && IsWindow(t) && GetWindowRect(t, &r0)) { POINT a = { std::min(R_scale.left, R_spec.left), std::min(R_scale.top, R_spec.top) }, b = { std::max(R_scale.right, R_spec.right), std::max(R_scale.bottom, R_spec.bottom) }; ctsC(g_hwnd, &a); ctsC(g_hwnd, &b); RECT sp = { a.x, a.y, b.x, b.y }, in; over = IntersectRect(&in, &r0, &sp) != 0; }
    if (over) {
        if (g_ghostForm != t) { SetWindowLongPtrW(t, GWL_EXSTYLE, GetWindowLongPtrW(t, GWL_EXSTYLE) | WS_EX_LAYERED); SetLayeredWindowAttributes(t, 0, 140, LWA_ALPHA); g_ghostForm = t; }
        if (!g_stopWnd) {
            WNDCLASSW wc = {}; wc.lpfnWndProc = StopProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"ColibrinanoStopBar"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc);
            g_stopWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"ColibrinanoStopBar", L"", WS_POPUP, 0, 0, 100, 36, nullptr, nullptr, wc.hInstance, nullptr);
            HFONT ft = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            g_stopB1 = CreateWindowExW(0, L"BUTTON", L"Arrêter la mesure", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, g_stopWnd, (HMENU)(INT_PTR)1, wc.hInstance, nullptr);
            g_stopB2 = CreateWindowExW(0, L"BUTTON", L"Arrêter l'émission", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, g_stopWnd, (HMENU)(INT_PTR)2, wc.hInstance, nullptr);
            SendMessageW(g_stopB1, WM_SETFONT, (WPARAM)ft, TRUE); SendMessageW(g_stopB2, WM_SETFONT, (WPARAM)ft, TRUE); }
        RECT r; GetWindowRect(t, &r); int w = std::max(200, (int)(r.right - r.left) - 200), x = r.left + 100, y = r.bottom - 74;
        bool a = g_imd.active, e = g_tx.stage != 0 || g_tx.run.load(); int n = (a ? 1 : 0) + (e ? 1 : 0), bw = n ? (w - (n - 1) * 10) / n : w, bx = 0;
        SetWindowPos(g_stopWnd, HWND_TOPMOST, x, y, w, 36, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        ShowWindow(g_stopB1, a ? SW_SHOW : SW_HIDE); ShowWindow(g_stopB2, e ? SW_SHOW : SW_HIDE);
        if (a) { MoveWindow(g_stopB1, bx, 0, bw, 36, TRUE); bx += bw + 10; } if (e) MoveWindow(g_stopB2, bx, 0, bw, 36, TRUE);
    } else {
        if (g_stopWnd) ShowWindow(g_stopWnd, SW_HIDE);
        if (g_ghostForm) { if (IsWindow(g_ghostForm)) { SetLayeredWindowAttributes(g_ghostForm, 0, 255, LWA_ALPHA); SetWindowLongPtrW(g_ghostForm, GWL_EXSTYLE, GetWindowLongPtrW(g_ghostForm, GWL_EXSTYLE) & ~WS_EX_LAYERED); } g_ghostForm = nullptr; }
    }
}
static double g_imdSig[4];
static void imdSigNow(double* o) { o[0] = g_rxHz; o[1] = g_rx.mode.load(); o[2] = g_rx.bwLo.load(); o[3] = g_rx.bwHi.load(); }
static void imdSigSet() { imdSigNow(g_imdSig); }
static bool imdTick() {   // frequence, mode ou largeur BF changes dans les spectres : valeurs par defaut recalculees (sauf pendant la mesure)
    imdGhostTick(); bool txc = imdTxTick(); if (g_imdTxMode == 1 && g_imdTxAnal == 0 && !g_tx.stage && !g_imd.active && imdTxAutoFreqs()) txc = true; double n[4]; imdSigNow(n); bool ch = false; for (int k = 0; k < 4; k++) if (fabs(n[k] - g_imdSig[k]) > 0.5) ch = true; if (!ch) return txc;
    imdSigSet(); if (g_imd.active || g_tx.stage || (g_imdTxMode == 1 && g_imdTxAnal == 0)) return txc; imdDefaults(); return true; }
static void openImd() {
    static bool opened = false; if (opened) return; opened = true;   // fenetre non bloquante : une seule a la fois
    imdDefaults(); imdSigSet();
    g_imdTxDevs = AudioOut::listDevices(); g_imdTxDevSel = 0; std::vector<std::wstring> devNames = { trw(L"(choisir la sortie vers le poste)") };
    for (size_t i = 0; i < g_imdTxDevs.size(); i++) { devNames.push_back(g_imdTxDevs[i].second); if (g_imdTxDevs[i].first == g_imdTxDev) g_imdTxDevSel = (int)i + 1; }
    for (;;) {
        g_imdSwitch = false; const bool tx = g_imdTxMode == 1; std::vector<FormField> f;
        { FormField b = FormField::Button(L"Test Réception", [] { return imdSwitchTo(0); }); b.green = !tx; f.push_back(b); }
        { FormField b = FormField::Button(L"Test Émission", [] { return imdSwitchTo(1); }); b.green = tx; f.push_back(b); }
        if (!tx) f.push_back(FormField::Label(L"Mesure de l'IMD3 sur le signal reçu (spectre affiché). Indiquez les fréquences mini et maxi du signal. Signal à bande : les bords de la bande. Deux tons : la fréquence de chaque ton. Pendant la mesure, ne changez ni la fréquence, ni la taille de la FFT. Le gain est réglé automatiquement (Auto du gain coupé) puis rétabli à la fin."));
        else {
            f.push_back(FormField::Label(L"Test Émission : ColibrinanoLink génère un signal deux tons envoyé au poste (PTT ou VOX) et mesure l'IMD3 de l'émetteur sur la clé. Charge fictive et puissance réduite recommandées. Le test se fait en USB : le poste doit être en USB. Pendant la mesure, ne changez ni la fréquence, ni la taille de la FFT."));
            f.push_back(FormField::Section(L"Émission"));
            if (g_imdTxAnal == 0) { g_imdType = 1; imdTxAutoFreqs(); }   // deux tons genere : type de signal « Deux tons » et frequences automatiques
            { FormField c = FormField::Combo(L"Résultat de l'IMD3", &g_imdTxAnal, { trw(L"Avec le deux tons généré"), trw(L"Sur le signal reçu seulement (sans émettre)") }); c.change = [] { if (g_imdTxAnal == 0) { g_imdType = 1; imdTxAutoFreqs(); } }; f.push_back(c); }
            f.push_back(FormField::Combo(L"Émission du deux tons", &g_imdTxTrig, { trw(L"PTT (HamRadioLink)"), trw(L"VOX (le poste décide)") }));
            f.push_back(FormField::Combo(L"Sortie audio vers le poste", &g_imdTxDevSel, devNames));
                        { FormField c = FormField::Combo(L"Couple de tons", &g_imdTxPair, { trw(L"1300 + 1900 Hz (recommandé)"), trw(L"1200 + 1800 Hz"), trw(L"1500 + 2100 Hz"), trw(L"1100 + 1900 Hz") }); c.change = [] { imdTxAutoFreqs(); }; f.push_back(c); }
            f.push_back(FormField::Num(L"Niveau de chaque ton", &g_imdTxLvl, -40, -6, L"dBFS")); f.push_back(FormField::Num(L"Durée maximale d'émission", &g_imdTxMax, 10, 180, L"s"));
            f.push_back(FormField::Check(L"Clé en bande de base : sur la fréquence de l'émetteur, sans décalage de FI (rétablie après le test)", &g_imdTxBase));
            f.push_back(FormField::Live([] { return imdTxStatus(); }));
            f.push_back(FormField::Section(L"Mesure"));
        }
        { FormField c = FormField::Combo(L"Type de signal", &g_imdType, { trw(L"Signal à bande (BLU, voix)"), trw(L"Deux tons") }); if (tx) c.enabled = [] { return g_imdTxAnal == 1; }; f.push_back(c); }
        { FormField a = FormField::Num(L"Fréquence mini (kHz)", &g_imdKhz1, 0, 1e7), b = FormField::Num(L"Fréquence maxi (kHz)", &g_imdKhz2, 0, 1e7); if (tx) { a.enabled = b.enabled = [] { return g_imdTxAnal == 1; }; } f.push_back(a); f.push_back(b); }
        f.push_back(FormField::Live([] { return imdBar(); }));
        f.push_back(FormField::Live([] { return g_imd.status + L"\r\n \r\n "; }));   // 3 lignes reservees : le statut peut passer a la ligne sans etre coupe
        f.push_back(FormField::Live([] { std::wstring r = g_imd.result; int n = 0; for (wchar_t c : r) if (c == L'\n') n++; for (; n < 9; n++) r += L"\r\n "; return r; }));
        g_formExtra = { { L"Lancer la mesure", [tx] { if (tx) imdMeasureTx(); else imdStart(); }, [] { return g_imd.active ? 1 : 0; }, [] { return std::wstring(g_imd.active ? L"Mesure en cours" : L"Lancer la mesure"); } }, { L"Arrêter la mesure", [tx] { if (g_imd.active) imdFinish(W(L"Mesure arrêtée (meilleur résultat conservé)."), true); if (tx) imdTxEnd(); }, [] { return g_imd.active ? 2 : 0; } } };
        if (tx) g_formExtra.push_back({ L"Générer le deux tons", [] { imdTxToggle(); }, [] { return (g_tx.stage || g_tx.run.load()) ? 2 : 0; }, [] { return std::wstring((g_tx.stage || g_tx.run.load()) ? L"Arrêter le deux tons" : L"Générer le deux tons"); } });
        g_formTick = imdTick; g_formSingleClose = true; g_formModeless = true; g_formHelp = imdHelp; runForm(formTop(g_hwnd), L"Mesure de l'IMD3", f);
        if (!g_imdSwitch) break;
    }
    if (g_imd.active) imdFinish(W(L"Mesure arrêtée."), true); else imdRestore(); imdTxEnd(); imdGhostTick(); opened = false;
}

static void openEq() {
    static const wchar_t* nm[10] = { L"31 Hz", L"62 Hz", L"125 Hz", L"250 Hz", L"500 Hz", L"1 kHz", L"2 kHz", L"4 kHz", L"8 kHz", L"12 kHz" };
    bool on = g_eqOn; double v[10], old[10]; bool oldOn = g_eqOn; for (int k = 0; k < 10; k++) old[k] = v[k] = g_eq[k];
    auto apply = [](bool o, const double* g) { g_eqOn = o; g_rx.eqOn = o; for (int k = 0; k < 10; k++) { g_eq[k] = g[k]; g_rx.eqDb[k] = (float)g[k]; } };
    if (!runEqDialog(formTop(g_hwnd), on, v, nm, apply)) { apply(oldOn, old); return; }
    apply(on, v); saveSettings();
}
static void openFreqMgr() {
    std::vector<std::wstring> mn(MODE_W, MODE_W + M_COUNT); mn[M_SAM] = L"SAM";
    runFreqMgr(formTop(g_hwnd), g_bands, mn, [](const MgrBand& bd) { setBand(bd); }, [] { MgrBand m; m.name = bandName(g_rxHz); m.tune = g_rxHz; m.start = g_rxHz; m.stop = g_rxHz; m.mode = g_rx.mode.load(); m.step = g_step; return m; });
    saveSettings();
}
static void openMems() {
    runMemDialog(formTop(g_hwnd), g_mems,
        [] { MemItem m; m.f = g_rxHz; m.mode = g_rx.mode.load(); m.wfm = g_wfm && m.mode == M_FM; return m; },
        [](const MemItem& m) { applyMode(m.mode); if (m.mode == M_FM) wfmSet(m.wfm); layoutAll(); userTune(m.f); radioSetMode(m.mode); },
        [](const MemItem& m) { return fmtFreq(m.f) + L"   " + (m.wfm ? std::wstring(L"WFM") : std::wstring(MODE_W[m.mode])) + L"   " + m.name; });
    saveSettings();
}
static void showHelp() {
    bool fr = g_langCode.compare(0, 2, L"fr") == 0;   // « fr » ou « fr0 » (1.68 : français avec les mots anglais de HDSDR, aucun fichier de langue)
    helpWindow(g_hwnd, fr ? L"ColibrinanoLink — réception ColibriNANO à faible latence\n\n• Cliquer dans la cascade ou le spectre : accorder ; clic maintenu + glisser : déplacer le spectre (après un zoom). Molette : accorder (Maj + molette = zoom ; en mode large bande de la RX888 : molette = zoom, Ctrl + molette = accorder).\n• Glisser les traits jaunes du spectre : bande passante. Clic droit + glisser : zoom. Clic milieu : annule le décalage.\n• Chiffres de la fréquence : clic en haut = +, clic en bas = −, ou molette.\n• Aucun raccourci clavier : tout se commande à la souris.\n• Récepteur : cadence IQ et ATT / Préampli (−31,5 à +6 dB, mode Auto). Options > Calibration : réglages de la clé (seul endroit).\n" L"• FI radio : la clé est sur la sortie FI du poste ; HamRadioLink suit la fréquence et le mode du poste (Piloter : les envoie aussi).\n• Spectre BF (CW) : simple clic = cale la fréquence (la fréquence affichée devient celle du signal cliqué ; en CW la porteuse tombe à la tonalité) ; clic maintenu et glissé = bande passante.\n• CW : clic droit sur le bouton CW = hauteur du son (tonalité, 800 Hz par défaut : le récepteur écoute 800 Hz sous la fréquence affichée et les filtres sont centrés sur la tonalité).\n• Réglages par défaut (1.20) : cascade, spectres RF/BF, RBW (FFT 32768 RF / 16384 BF) et fenêtre FFT n°8 ; vos réglages enregistrés ne changent pas.\n• Sync : clic droit = Ignorer l'émission (relais, split), Duplex (son gardé), ou fréquence seulement ; Sync coupé = la clé est libre et le PTT est indisponible (grisé). FM : second clic = FM large (WFM). Options > Réglages > Clé : sources RX888 / RTL-SDR et Oversampling ColibriNANO (essai, jusqu'à 500 MHz).\n• REC : enregistre l'audio en MP3 dans Documents\\ColibrinanoLink. La fermeture pendant un REC demande si on enregistre le QSO.\n" L"• Options > Réglages (onglets) : affichage (palettes, styles), réception par mode (filtres, AGC), audio, poste, clé, gain par bande (réglage automatique), diagnostic, mémoires.\n• Options > Langue : 23 langues (dossier lang à côté de l'exe).\n• Diagnostic : Options > Réglages > Diagnostic exporte un journal (et propose un essai d'entrée I/Q pour le Xiegu G90) à envoyer à f5pbg29@gmail.com avec un compte rendu d'essai.\n• Réglage auto Bruit (1.51) : clic droit sur le curseur gauche de « Spectre » ; le fond de bruit reste juste au-dessus du bas du spectre et sombre mais visible dans la cascade, sur toute la largeur affichée (affichage seulement, aucune latence ajoutée). Bouger ce curseur ou le curseur gauche de « Cascade » le coupe.\n• Réglage auto Max (1.51) : clic droit sur le curseur droit de « Spectre » ; le haut du spectre suit en douceur le plus fort signal affiché avec 6 dB de marge (il ne dépasse jamais le cadre ; montée en moins d'une seconde, descente lente en quelques secondes). Bouger ce curseur le coupe.\n• AGC Auto (1.52) : figée pendant l'émission et 1 s après ; le fond de bruit mesuré avant l'émission est gardé, pas de saut de bruit au retour en réception.\n• Réglages de l'AGC (1.53) : clic droit sur la touche AGC, sur le bouton Auto ou sur la ligne Seuil AGC : AGC manuelle ou Auto, seuil (manuelle), rapport signal/bruit (Auto), lissage du seuil de l'AGC Auto (0,2 à 15 s, 2 s par défaut : plus long = curseur plus calme, sans retard du son), case « Figer l'AGC pendant l'émission » (gain, seuil et fond de bruit gardés pendant l'émission et 1 s après) ; « Vitesses de l'AGC » : mode à régler (USB/LSB, CW, DIG, AM/SAM, FM) et une ligne par vitesse (attaque, décroissance, maintien) ; « Choix vitesse en fonction du mode » : une coche Rapide / Moyen / Lent par mode (par défaut USB/LSB, AM/SAM et FM lent, CW et DIG rapide). L'AGC prend cette vitesse à chaque changement de mode ; la touche AGC change la vitesse du mode en cours.\n• Fenêtres non bloquantes (1.54) : les fenêtres de réglages (AGC, Options > Réglages, mémoires, égaliseur…) laissent la fenêtre principale utilisable (accord, boutons, curseurs). Une fenêtre déjà ouverte revient au premier plan au lieu de s'ouvrir deux fois ; une fenêtre ouverte depuis une autre bloque seulement celle-ci. Le clic qui ferme le menu Options agit aussi sur la fenêtre principale.\n• Mise à jour automatique (1.62) : elle ne peut plus tourner en boucle. Si le remplacement du programme échoue (fichier verrouillé, dossier protégé…), l'ancienne version est gardée, la raison est notée dans le journal de diagnostic, et la même version n'est plus retentée automatiquement : un message propose la page de téléchargement. Plusieurs essais de copie si un fichier est verrouillé, droits administrateur demandés si le dossier est protégé (Program Files), vérification que le nouvel exe est bien en place.\n• Première installation (1.62) : au tout premier lancement, ColibrinanoLink part avec la configuration de l'auteur (volume auto et AGC Auto allumés, S/N 40 dB, affichage, couleurs, filtres, réglages de l'AGC…), sauf ce qui dépend de la station (poste, liaison, clé, gains par bande, fenêtres). Une installation existante garde ses réglages.\n• 11 m (1.62) : par défaut (nouvelle installation) la bande va de 27,415 à 27,995 MHz, avec un trait jaune vif au lieu du rouge ; un clic sur 11m affiche 27,410 à 28,000 MHz, puis le spectre suit comme sur les bandes radioamateurs. Les limites se changent dans Bandes (le trait jaune les suit) ; une installation existante garde ses limites.\n• Bandes larges (1.63) : un clic sur une bande affiche toute la bande avec 3 kHz de marge de chaque côté (11 m : 5 kHz, soit 27,410 à 28,000 MHz). Si la cadence IQ choisie est trop étroite pour cela (en mode FI, le spectre reste centré sur le poste), elle est relevée tant que la fréquence reste dans la bande, puis votre cadence revient dès qu'elle en sort ; la cadence enregistrée reste la vôtre.\n• Volume auto sur le bruit seul (1.63) : le bruit moyen est mesuré sur le spectre (±10 kHz autour de l'écoute, avant l'AGC). Sans signal dans la bande passante au moins 6 dB au-dessus (réglable de 3 à 30 dB), le volume auto reste figé : il ne remonte plus sur le bruit, même quand l'AGC remonte après un signal fort. Case, seuil et état en direct dans le clic droit sur la réglette Volume.\n• Gain auto sans à-coup (1.64) : quand le bouton Auto du Gain (à côté de EQ) change l'atténuation de la ColibriNANO, le pas est compensé aussitôt en numérique puis effacé en douceur en 3 s environ : plus de saut de volume.\n• Fenêtre retrouvée (1.64) : ColibrinanoLink se rouvre sur le même écran, à la même place, à la même taille et dans le même état (normale, agrandie, plein écran ou affichage essentiel). Si cet écran n'existe plus, elle s'ouvre dans le même état, centrée sur l'écran principal.\n• Cadence d'affichage (1.64) : Options > Réglages > Affichage, de 5 à 21 images/s (21 par défaut). Moins d'images = moins de processeur ; le son, le S-mètre et les mesures ne changent pas.\n• Moins de processeur (1.64) : rien n'est dessiné quand la fenêtre est réduite, et le dessin de l'image est plus économe (image identique).\n• Réglages traduits (1.65) : toute la fenêtre Options > Réglages est traduite dans les 22 langues (onglets Affichage, Réception, Poste, Couleurs et Mise à jour complétés, états de connexion du poste compris).\n• Titre traduit (1.66) : le titre de la fenêtre principale est traduit dans les 22 langues (poste et son interface, audio, latence, trous audio, rafale IQ, perdus, PTT distant).\n• Messages au premier plan (1.67) : tous les messages (mise à jour, gain par bande, export du diagnostic, erreurs…) s'affichent tout de suite et devant les autres fenêtres du logiciel. Avant, si l'image était longue à dessiner (PC lent, grand écran, FM large), ils restaient invisibles et bloquaient le logiciel.\n• FM large sans gel (1.67) : les spectres et la cascade ne se figent plus en WFM, et le dessin y demande environ trois fois moins de processeur. Sur un PC lent, la cadence d'affichage baisse toute seule au lieu de bloquer les spectres.\n• Aide lisible en entier (1.67) : le bouton « ? » ouvre une fenêtre qui se fait défiler, s'agrandit et laisse la fenêtre principale utilisable (Échap la ferme). Avant, la fin du texte et le bouton OK sortaient de l'écran.\n• Traductions complétées (1.68) : tous les textes des fenêtres, des menus, des aides courtes et des messages d'erreur sont traduits dans toutes les langues. Hors français et anglais, les fenêtres « Mesure de l'IMD3 » et « Charge du processeur RX888 » et une partie des messages n'étaient pas traduites.\n• Écran principal en français (1.68) : les boutons et les curseurs suivent la langue choisie, ils étaient toujours en anglais comme dans HDSDR : Récepteur (avant SDR-Device), Carte son (Soundcard), Démarrer / Arrêter (Start / Stop), Bandes (FreqMgr), Perso (USER), Muet (Mute), Seuil AGC (AGC Thresh.), Cascade (Waterfall), Spectre (Spectrum), Moy. (Avg), Vitesse (Speed). Pour garder les mots de HDSDR : Options > Langue > « Français (termes HDSDR) ».\n• Textes affichés en entier (1.68) : l'explication de « Charge du processeur RX888 » n'est plus coupée, le menu Options s'élargit quand une ligne est longue, un mot trop long pour son bouton s'écrit un peu plus petit au lieu d'être coupé, et l'aide de la mesure d'IMD3 a retrouvé ses accents.\n• Réduction de bruit IA 2 (1.69) : nouveau type dans le clic droit sur NR : le modèle récent de RNNoise, ajouté en même temps dans SDRLink, bien plus gros que celui du type « IA ». Il enlève nettement plus de souffle entre les mots, mais il ajoute 30 ms de délai au lieu de 20 et demande environ 5 % d'un cœur au lieu de 2. Comme ce modèle prend parfois une voix radio pour du bruit, surtout avec un filtre étroit, le type « IA » tourne à côté de lui et prend le relais dès qu'il coupe une voix. Niveau 1 à 10, comme les autres. Aussi dans Options > Réglages > Réception.\n• Menus NR et ANotch en une colonne (1.69) : les niveaux 1 à 10 sont dans la même colonne que les types ; le menu s'ouvre vers le haut, au-dessus de la touche.\n" L"• Volume auto (1.61) : bouton Auto de la ligne Volume : en l'allumant, le niveau d'écoute du moment devient la cible, puis il reste constant quand le signal change de force ; la réglette Volume montre le gain appliqué (la toucher repasse en manuel). Les pauses et le bruit seul ne font pas remonter le son. Clic droit sur la réglette ou sur Auto : niveau d'écoute cible, réactivité de 1 % (très lente, environ 1 min) à 100 % (environ 1 s), gain maximal, ou bouton pour prendre le niveau actuel comme cible. Aucun saut de volume : le gain glisse progressivement dans les deux sens. Si le gain maximal est atteint et que le son reste trop bas, le S/N de l'AGC Auto est abaissé de 1 dB, puis encore 1 dB après une pause, jusqu'au niveau voulu (jamais sous 3 dB) ; il remonte de même quand le gain a de la marge (case dans le clic droit, cochée par défaut).\n• Menu des bandes (1.60) : sur la bande en cours, il recale seulement le spectre (fréquence et mode inchangés) ; vers une autre bande, il reprend la dernière fréquence et le dernier mode utilisés sur cette bande, même après un arrêt du logiciel (sinon : 160 m 1,840, 80 m 3,650, 60 m 5,360, 40 m 7,103, 30 m 10,120, 20 m 14,200, 15 m 21,200, 12 m 24,920, 11 m 27,555 USB (26,565 à 28 MHz), 10 m 28,500, 6 m 50,100, 2 m 145,000 MHz).\n• RX888 au démarrage du PC (1.55 à 1.59) : si Windows ne voit pas la carte (ou la voit en « périphérique USB inconnu »), Démarrer propose de relancer la détection USB (autorisation administrateur) au lieu de débrancher la prise. Si la carte reste invisible, sa puce USB est bloquée et seule une coupure d'alimentation la remet en marche ; pour ne plus avoir le défaut, au choix : désactiver le « démarrage rapide » de Windows (Options d'alimentation), activer l'ErP dans le BIOS (USB coupé PC éteint), ou un hub USB 3.0 alimenté avec interrupteur. Arrêter le PC avec la touche Maj enfoncée fait un arrêt complet.\n• NR / ANotch : clic droit = type (IA, IA 2, Wiener, MMSE-LSA ; d'origine, adaptatif, spectral) avec le délai ajouté, et niveau 1 à 10 ; le type « actuel » garde la latence minimale.\n• HamRadioLink : si la liaison est activée mais injoignable, aucun message ne s'affiche : la connexion est retentée toutes les 10 s (serveur IP à activer dans HamRadioLink). Sans clé, le message « Clé / récepteur absent » s'affiche mais la télécommande du poste reste active.\n• La fenêtre peut être réduite très en dessous de la taille d'origine : toute l'interface (spectres, boutons, curseurs, textes, souris) est mise à l'échelle en gardant exactement la mise en page du plein écran, et la fenêtre garde les proportions de l'écran quand on tire sur un bord ou un coin (taille minimale environ 360x260).\n" L"• Quand la réception n'est pas démarrée (clé absente ou arrêtée), « SANS RÉCEPTION » s'affiche en rouge au centre du spectre.\n• Mise à jour : Options > Réglages > onglet « Mise à jour » (après « Mémoires »). Le bouton « Rechercher et installer la mise à jour » interroge GitHub, affiche une barre de progression puis relance le logiciel ; la coche « Mettre à jour automatiquement au démarrage » le fait toute seule au lancement. Réglages et mémoires sont conservés, la version précédente est gardée dans ColibrinanoLink-prev.exe.\n• Étalonnage du S-mètre (Options > Calibration) : avec un signal stable, entrez la valeur lue sur le S-mètre du poste (S de 0 à 9 + dB au-dessus de S9), cliquez « Étalonner maintenant » : l'offset est calculé puis appliqué en permanence en validant la fenêtre (affiché dans la fenêtre, remis à 0 par Réinit).\n• Poste : Options > Réglages > Poste, section « Autres moyens de piloter le poste » : choisissez Interface (Port COM CAT direct, OmniRig, TCI, Ham Radio Deluxe, Hamlib), Marque et Modèle (menus déroulants comme dans SDRLink : Yaesu, Icom, Kenwood, Elecraft, Xiegu), réglez port COM / vitesse / adresse CI-V ou adresse réseau, puis « Connecter ». La coche « Connexion automatique au démarrage » reconnecte seule. Cette liaison remplace HamRadioLink tant qu'elle est connectée (VFO A seulement).\n• S-mètre : échelle en dBm (S0 = −100, S9 = −73 dBm, puis S9 + n dB = −73 + n dBm). Un clic sur le rectangle RMS / PEP, en haut du cadran, bascule l'aiguille entre la valeur moyenne lissée (RMS) et les crêtes rapides sans moyenne (PEP).\n• Gain par bande : niveau de bruit visé −100 dBFS par défaut ; l'accord de l'émetteur-récepteur est demandé avant la mesure ; si le réglage de toutes les bandes s'arrête, il propose de reprendre à la bande où il s'est arrêté.\n" L"• Options > Réglages > Réception : bouton rouge de réinitialisation du mode (filtres, 4 filtres rapides, AGC). Onglet Poste : les champs inutiles pour l'interface choisie sont grisés.\n• S-mètre à condensateur : l'aiguille et la valeur numérique montent tout de suite au maximum, le gardent un temps réglable (retenue), puis retombent avec une constante de temps réglable. Réglage : Options > Réglages > Affichage (« temps de retenue du maximum » 0 à 5 s, « constante de temps de retombée » 0,05 à 10 s) ou clic sur le S-mètre (5 préréglages). Le mode PEP reste inchangé.\n• Fenêtre : Options > Réglages > Affichage > « Respect des proportions ». Coché (par défaut) : la fenêtre garde ses proportions et tout est mis à l'échelle. Décoché : la fenêtre se redimensionne librement mais l'affichage garde sa taille ; il est simplement masqué quand la fenêtre est trop petite (la cascade et le spectre disparaissent en premier, il peut ne rester que les commandes).\n• ATT / préampli de la clé : à droite du bouton EQ, un curseur de +6 à −31,5 dB (molette sur le curseur = pas fin de 0,5 dB) et un bouton « Auto » (l'atténuation suit le niveau du convertisseur ; toucher le curseur repasse en manuel).\n• Curseurs (1.38) : la molette sur un curseur avance toujours du plus petit pas (1/200 de la course, 0,5 dB pour le gain) ; le curseur Zoom est en échelle logarithmique (chaque cran multiplie le zoom par le même facteur, de x1 à x512).\n• KiwiSDR (1.45, 1.46) : récepteur KiwiSDR 1 ou 2 relié par câble Ethernet à la box (pas en USB), reçu par le réseau. Récepteur > Source de réception > KiwiSDR ; la loupe cherche votre KiwiSDR sur le réseau local, le bouton ouvre la liste publique kiwisdr.com ; modèle détecté tout seul. Bande d'environ 10 kHz (20 kHz en 3 canaux larges), retard d'environ 0,3 s, S-mètre calé sur celui du KiwiSDR. Sur votre KiwiSDR, autoriser les applications dans sa page d'administration ; un KiwiSDR public qui les refuse est signalé.\n• Muet partagé avec SDRLink (1.39) : avec SDRLink 1.73 et suivants, la touche Muet de ColibrinanoLink et le bouton « Mute ColibrinanoLink » de SDRLink restent synchronisés dans les deux sens (le son coupé d'un côté l'est aussi de l'autre).\n• Filtres SSB et REC (1.40) : les deux derniers filtres rapides SSB passent à 2,4 k et 2,1 k (les anciens réglages d'origine sont convertis, vos réglages personnalisés sont conservés). Pendant un enregistrement, le rond de la touche REC clignote rouge / orange à la place du texte « Recording », et les boutons du dessous sont descendus.\n• Icône et Test Émission (1.41) : nouvelle icône (colibri sur spectre et cascade). Mesure IMD3 > bouton « Test Émission » : ColibrinanoLink génère lui-même un deux tons en USB (couples autorisés 1300+1900, 1200+1800, 1500+2100, 1100+1900 Hz) vers la carte son reliée au poste, émission par PTT (HamRadioLink) ou VOX, option « Clé en bande de base » (sans décalage de FI, rétablie après le test), fréquences calculées seules et recalées dans ±3 kHz. Pendant le test la fenêtre devient translucide si elle recouvre le spectre, avec une barre d'arrêt nette. Le poste doit être en USB.\n• Couleurs : Options > Réglages > onglet « Couleurs » (après « Mémoires ») : choisissez un élément de l'interface, puis sa couleur dans une palette de 64 couleurs ou en saisissant Rouge, Vert, Bleu (0 à 255). « Remettre toutes les couleurs par défaut » restaure l'aspect d'origine.\n• Affichage allégé : le dessin utilise un tampon en mémoire, une réduction rapide et n'envoie à la fenêtre que les lignes modifiées (l'image est identique, le fil d'affichage passe d'environ 98 % à 30 % d'un cœur).\n" L"• AGC (1.53) : la touche AGC règle seulement la vitesse (arrêt, rapide, moyen, lent), en manuel comme en Auto ; le bouton Auto à côté de la ligne Seuil AGC est indépendant.\n• RX888 charge (1.31) : Options > « Charge du processeur RX888… » : pleine charge, économique (horloge 61,44 MHz) ou adaptative (charge visée en %, le logiciel s'allège tout seul) ; le cœur de réception est environ 35 % plus rapide ; lancer le programme avec /demo affiche les options RX888 sans la carte (tutoriels).\n" L"• RX888 (1.30) : Options > « Mode large bande RX888 » (visible si une RX888 est branchée) : spectre et cascade sur toute la bande de la carte (0-30 MHz, ou 0-61 MHz avec l'horloge 122,88 MHz) ; détail fin en zoomant dans la bande du récepteur ; cadence IQ 3,84 MHz.\n• Pas (1.29) : le menu de pas propose aussi 2,5, 5, 6,25, 8,33, 9, 12,5, 20, 25 et 50 kHz ; filtre de canal d'ordre 12 par défaut.\n• Molette (1.28) : Options > « Inverser le fonctionnement de la molette de la souris » inverse le sens de la molette.\n• Notch manuel (1.24) : la bande choisie est coupée entièrement (70 dB, bords raides, courbe dessinée sur le spectre ; un clic dans la bande supprime ce notch, ailleurs il en ajoute un). Clic droit sur le bouton Notch = supprimer les notchs manuels (la largeur est conservée) ou régler la largeur de rejection (10 à 1000 Hz, jusqu'à 20 notchs) avec une réglette dont l'effet s'entend et se voit en direct.\n• Source SDRplay (essai) : Options > Réglages > Clé > Source de réception > SDRplay. L'API SDRplay et son service ne sont pas fournis : installez le pilote officiel « SDRplay API » (3.14 ou 3.15, licence à accepter) ; si l'API manque, le logiciel vous guide, ouvre la page officielle sdrplay.com, retrouve l'installateur téléchargé et le lance après contrôle de sa signature.\n• Source RX888 (essai) : Options > Réglages > Clé > Source de réception. Carte RX888 mk2 / mk3 en USB 3 (pilote Cypress CYUSB3, installé par SDR Console / HDSDR). Le firmware SDDC_FX3.img est chargé en mémoire de la carte (téléchargé avec votre accord s'il manque). Réception directe 0 à 61,44 MHz (HF) ; mk2 : VHF/UHF jusqu'à 1750 MHz par le tuner R828D (essai : un rapport est enregistré automatiquement après 12 s, à envoyer à f5pbg29@gmail.com), sans mode FI ; l'accord suit la Sync.\n" L"• Source RTL-SDR (essai) : même menu. NooElec NESDR SMArt, RTL-SDR Blog et autres dongles RTL2832U : 24 à 1766 MHz, accord direct sans mode FI, curseur Gain = gain du tuner. Il faut rtlsdr.dll (32 bits) + libusb-1.0.dll à côté du programme (non fournis) et le pilote WinUSB du dongle (Zadig).\n• Écran déporté (1.42) : Options > Choix Serveur distant / Client (port 7830 par défaut, un autre port libre est proposé s'il est occupé ; mot de passe obligatoire) fait de ce PC un serveur. Sur un autre PC : même fenêtre, case « Activation Client » (adresse du serveur et mot de passe ; la loupe à droite de l'adresse cherche les appareils du réseau local, un clic sur l'un d'eux place son adresse ; ou Récepteur > Source de réception > « ColibrinanoLink distant ») (même logiciel, tout se commande comme en local, PTT compris : un clic = émission, un second = réception). Rien d'autre à installer : copier le même zip ColibrinanoLink sur l'autre PC ; aucune clé ColibriNANO n'y est nécessaire. Sur un smartphone Android : appli PhoneColibrinanoLink. La liaison est toujours chiffrée (AES-256). Par Internet : rediriger le port sur la box du PC de la station, mot de passe long, son « Économe » (≈ 100 kbit/s) ou « Très économe » (≈ 50 kbit/s). Options > « Affichage essentiel » réduit la fenêtre aux commandes (1.47 : pas de plein écran dans cet affichage, plus de plantage au retour à l'affichage standard). SDRplay (1.48) : les paquets IQ arrivent par rafales, la réserve audio s'agrandit seule tant qu'il y a des trous audio (titre : « rafale IQ max », « marge »). Avec le SDRplay, le curseur « Gain » règle le gain RF : LNA 0 (tout à droite) = gain maximal, puis LNA -1, -2… (molette = un cran) ; son bouton « Auto » baisse le gain RF d'un cran à chaque surcharge. Sans clé SDRplay, lancer avec /demo et choisir la source SDRplay pour voir ces réglages (1.49). Spectre zoomé : il ne se recadre que lorsque la bande passante (zone d'émission) sort du cadre, par exemple au bord d'une bande radioamateur ; une bande choisie s'affiche avec au moins 3 kHz de marge de chaque côté (1.50).\n\nTous les réglages se font à l'écran et sont mémorisés automatiquement." : L"ColibrinanoLink — low-latency ColibriNANO receiver\n\n• Click the waterfall or spectrum to tune; hold + drag to move the spectrum (after zooming). Wheel: tune (Shift + wheel = zoom; in RX888 wide-band mode: wheel = zoom, Ctrl + wheel = tune).\n• Drag the yellow lines of the spectrum: passband. Right-click + drag: zoom. Middle click: clear the offset.\n• Frequency digits: click top = +, click bottom = -, or wheel.\n• No keyboard shortcuts: everything is done with the mouse.\n• SDR-Device: IQ rate and ATT/Preamp (-31.5 to +6 dB, Auto mode). Options > Calibration: dongle settings (only place).\n" L"• Radio IF: the dongle is on the radio IF output; HamRadioLink follows the radio frequency and mode (Control: sends them too).\n• AF spectrum (CW): single click = tunes the frequency (the displayed frequency becomes that of the clicked signal; in CW the carrier lands on the pitch); click and hold, then drag = passband.\n• CW: right-click on the CW button = pitch (tone, 800 Hz by default: the receiver listens 800 Hz below the displayed frequency and the filters are centred on the pitch).\n• Default settings (1.20): waterfall, RF/AF spectra, RBW (FFT 32768 RF / 16384 AF) and FFT window no. 8; your saved settings are unchanged.\n• Sync: right-click = Ignore transmit (repeater, split), Duplex (sound kept), or frequency only; Sync off = the dongle is free and PTT is unavailable (greyed out). FM: second click = wide FM (WFM). Options > Settings > Dongle: RX888 / RTL-SDR sources and ColibriNANO oversampling (trial, up to 500 MHz).\n• REC: records audio to MP3 in Documents\\ColibrinanoLink. Closing during a REC asks whether to save the QSO.\n" L"• Options > Settings (tabs): display (palettes, styles), reception per mode (filters, AGC), audio, radio, dongle, gain per band (automatic setting), diagnostic, memories.\n• Options > Language: 23 languages (lang folder next to the exe).\n• Diagnostic: Options > Settings > Diagnostics exports a log (and offers an I/Q input test for the Xiegu G90) to send to f5pbg29@gmail.com with a test report.\n• Auto noise setting (1.51): right-click on the left slider of 'Spectrum'; the noise floor stays just above the bottom of the spectrum and dark but visible in the waterfall, over the whole displayed width (display only, no added latency). Moving this slider or the left slider of 'Waterfall' turns it off.\n• Auto max setting (1.51): right-click on the right slider of 'Spectrum'; the top of the spectrum smoothly follows the strongest displayed signal with 6 dB of margin (it never goes past the frame; rises in under a second, falls slowly over a few seconds). Moving this slider turns it off.\n• AGC Auto (1.52): frozen during transmission and for 1 s after; the noise floor measured before transmitting is kept, so there is no noise jump when back to receive.\n• AGC settings (1.53): right-click on the AGC button, the Auto button or the AGC Thresh. line: manual or Auto AGC, threshold (manual), Signal/Noise (Auto), AGC Auto threshold smoothing (0.2 to 15 s, 2 s by default: longer = calmer slider, no sound delay), 'Freeze the AGC while transmitting' box (gain, threshold and noise floor kept during transmission and 1 s after); 'AGC speeds': mode to adjust (USB/LSB, CW, DIG, AM/SAM, FM) and one line per speed (attack, decay, hold); 'Speed choice per mode': one Fast / Medium / Slow tick per mode (default USB/LSB, AM/SAM and FM slow, CW and DIG fast). The AGC takes this speed at each mode change; the AGC button changes the speed of the current mode.\n• Non-blocking windows (1.54): settings windows (AGC, Options > Settings, memories, equaliser...) leave the main window usable (tuning, buttons, sliders). A window already open comes back to the front instead of opening twice; a window opened from another one only blocks that one. The click that closes the Options menu also acts on the main window.\n• Automatic update (1.62): it can no longer loop. If replacing the program fails (locked file, protected folder…), the old version is kept, the reason is written to the diagnostic log, and the same version is not tried again automatically: a message offers the download page. Several copy attempts if a file is locked, administrator rights requested if the folder is protected (Program Files), check that the new exe is really in place.\n• First installation (1.62): on the very first start, ColibrinanoLink uses the author's configuration (auto volume and AGC Auto on, S/N 40 dB, display, colours, filters, AGC settings…), except what depends on the station (radio, link, device, per-band gains, windows). An existing installation keeps its settings.\n• 11 m (1.62): by default (new installation) the band runs from 27.415 to 27.995 MHz, with a bright yellow line instead of red; clicking 11m shows 27.410 to 28.000 MHz, then the spectrum follows as on amateur bands. The limits are changed in FreqMgr (the yellow line follows them); an existing installation keeps its limits.\n• Wide bands (1.63): clicking a band shows the whole band with a 3 kHz margin on each side (11 m: 5 kHz, i.e. 27.410 to 28.000 MHz). If the chosen IQ rate is too narrow for that (in IF mode the spectrum stays centred on the radio), it is raised while the frequency stays in the band, then your rate comes back as soon as it leaves; the saved rate stays yours.\n• Auto volume on noise only (1.63): the average noise is measured on the spectrum (±10 kHz around the listening frequency, before the AGC). With no signal in the passband at least 6 dB above it (adjustable 3 to 30 dB), the auto volume stays frozen: it no longer rises on noise, even when the AGC recovers after a strong signal. Box, threshold and live state in the right-click on the Volume slider.\n• Auto gain without jumps (1.64): when the Gain Auto button (next to EQ) changes the ColibriNANO attenuation, the step is compensated at once digitally, then faded out smoothly over about 3 s: no more volume jump.\n• Window restored (1.64): ColibrinanoLink reopens on the same screen, at the same place, with the same size and in the same state (normal, maximised, full screen or essential view). If that screen no longer exists, it opens in the same state, centred on the main screen.\n• Display rate (1.64): Options > Settings > Display, 5 to 21 frames/s (21 by default). Fewer frames = less CPU; sound, S-meter and measurements do not change.\n• Less CPU (1.64): nothing is drawn while the window is minimised, and drawing the picture is more economical (same picture).\n• Settings translated (1.65): the whole Options > Settings window is translated into the 22 languages (Display, Reception, Transceiver, Colours and Update tabs completed, including the transceiver connection states).\n• Title translated (1.66): the main window title is translated into the 22 languages (transceiver and its interface, audio, latency, audio gaps, IQ burst, lost, remote PTT).\n• Messages in front (1.67): every message (update, gain per band, diagnostic export, errors…) appears at once and in front of the program's other windows. Before, when the picture took long to draw (slow PC, large screen, wide FM), they stayed invisible and blocked the program.\n• Wide FM without freezing (1.67): the spectra and the waterfall no longer freeze in WFM, and drawing there needs about three times less processor. On a slow PC the display rate drops by itself instead of blocking the spectra.\n• Help readable in full (1.67): the ? button opens a window that scrolls, can be enlarged and leaves the main window usable (Esc closes it). Before, the end of the text and the OK button were off the screen.\n• Translations completed (1.68): every text in the windows, menus, hints and error messages is translated in all languages. Apart from French and English, the \"IMD3 measurement\" and \"RX888 CPU load\" windows and some of the messages were not translated.\n• Main screen in your language (1.68): the buttons and sliders follow the chosen language; they were always in English. Nothing changes if you use English.\n• Texts shown in full (1.68): the explanation in \"RX888 CPU load\" is no longer cut, the Options menu widens when a line is long, and a word too long for its button is written slightly smaller instead of being cut.\n• AI 2 noise reduction (1.69): new type in the right-click menu of NR: the recent RNNoise model, added to SDRLink at the same time, much larger than the one of the 'AI' type. It removes clearly more hiss between words, but it adds 30 ms of delay instead of 20 and needs about 5 % of one core instead of 2. As this model sometimes takes a radio voice for noise, mostly with a narrow filter, the 'AI' type runs beside it and takes over as soon as it cuts a voice. Level 1 to 10, like the others. Also in Options > Settings > Reception.\n• NR and ANotch menus in one column (1.69): levels 1 to 10 are in the same column as the types; the menu opens upwards, above the button.\n" L"• Auto volume (1.61): Auto button on the Volume line: when switched on, the current listening level becomes the target, then it stays constant when the signal strength changes; the Volume slider shows the gain applied (moving it returns to manual). Pauses and noise alone do not raise the sound. Right-click on the slider or on Auto: target listening level, response from 1 % (very slow, about 1 min) to 100 % (about 1 s), maximum gain, or a button to use the current level as the target. No volume jumps: the gain glides progressively both ways. If the maximum gain is reached and the sound is still too low, the AGC Auto S/N is lowered by 1 dB, then 1 dB more after a pause, until the wanted level is reached (never below 3 dB); it goes back up the same way when the gain has headroom (checkbox in the right-click window, ticked by default).\n• Band menu (1.60): on the current band it only re-frames the spectrum (frequency and mode unchanged); to another band it returns to the last frequency and mode used there, even after the program was closed (otherwise: 160 m 1.840, 80 m 3.650, 60 m 5.360, 40 m 7.103, 30 m 10.120, 20 m 14.200, 15 m 21.200, 12 m 24.920, 11 m 27.555 USB (26.565 to 28 MHz), 10 m 28.500, 6 m 50.100, 2 m 145.000 MHz).\n• RX888 when the PC starts (1.55 to 1.59): if Windows does not see the board (or sees an 'unknown USB device'), Start offers to restart USB detection (administrator permission) instead of unplugging the cable. If the board stays invisible, its USB chip is stuck and only a power cut revives it; to avoid the fault, either turn off Windows 'fast startup' (Power Options), enable ErP in the BIOS (USB off while the PC is off), or use a powered USB 3.0 hub with a switch. Shutting down with the Shift key held gives a full shutdown.\n• NR / ANotch: right-click = type (AI, AI 2, Wiener, MMSE-LSA; original, adaptive, spectral) with the added delay, and level 1 to 10; the 'current' type keeps the minimum latency.\n• HamRadioLink: if the link is enabled but unreachable, no message is shown: the connection is retried every 10 s (enable the IP server in HamRadioLink). With no dongle, a \"dongle / receiver missing\" message is shown but the radio remote control stays active.\n• The window can be shrunk far below its original size: the whole interface (spectra, buttons, sliders, text, mouse) is scaled keeping exactly the full-screen layout, and the window keeps the screen's aspect ratio when you drag an edge or a corner (minimum size about 360x260).\n" L"• When reception is not running (dongle absent or stopped), a red \"NO RECEPTION\" banner is shown in the middle of the spectrum.\n• Update: Options > Settings > \"Update\" tab (after \"Memories\"). The \"Check for and install the update…\" button queries GitHub, shows a progress bar, then restarts the software; the \"Update automatically at startup\" checkbox does it by itself at launch. Settings and memories are kept; the previous version is kept as ColibrinanoLink-prev.exe.\n• S-meter calibration (Options > Calibration): with a steady signal, enter the value read on the radio S-meter (S 0 to 9 + dB over S9), click Calibrate now: the offset is computed and applied permanently when you validate the window (shown in the window, reset to 0 by Reset).\n• Radio: Options > Settings > Transceiver tab, \"Other ways to control the transceiver\" section: choose Interface (COM port direct CAT, OmniRig, TCI, Ham Radio Deluxe, Hamlib), Brand and Model (drop-down menus as in SDRLink: Yaesu, Icom, Kenwood, Elecraft, Xiegu), set COM port / speed / CI-V address or network address, then Connect. The \"Connect automatically at startup\" checkbox reconnects by itself. This link replaces HamRadioLink while connected (VFO A only).\n• S-meter: dBm scale (S0 = -100, S9 = -73 dBm, then S9 + n dB = -73 + n dBm). Clicking the RMS / PEP box at the top of the dial switches the needle between the smoothed average (RMS) and fast peaks without averaging (PEP).\n• Gain per band: target noise level -100 dBFS by default; you are asked to tune the transceiver before each measurement; if the all-bands adjustment stops, it offers to resume at the band where it stopped.\n" L"• Options > Settings > Reception: red button to reset the mode (filters, 4 quick filters, AGC). Radio tab: fields not needed for the chosen interface are greyed out.\n• Capacitor-style S-meter: the needle and the numeric value jump to the maximum at once, hold it for an adjustable time (hold), then fall back with an adjustable time constant. Settings: Options > Settings > Display (\"peak hold time\" 0 to 5 s, \"decay time constant\" 0.05 to 10 s) or click the S-meter (5 presets). PEP mode is unchanged.\n• Window: Options > Settings > Display > \"Keep proportions\". Checked (default): the window keeps its proportions and everything is scaled. Unchecked: the window can be resized freely but the display keeps its size; it is simply hidden when the window is too small (the waterfall and the spectrum disappear first, only the controls may remain).\n• Dongle ATT / preamp: right of the EQ button, a slider from +6 to -31.5 dB (mouse wheel on the slider = fine 0.5 dB steps) and an \"Auto\" button (the attenuation follows the converter level; touching the slider returns to manual).\n• Sliders (1.38): the mouse wheel on a slider always moves by the smallest step (1/200 of the range, 0.5 dB for the gain); the Zoom slider is logarithmic (each notch multiplies the zoom by the same factor, x1 to x512).\n• KiwiSDR (1.45, 1.46): KiwiSDR 1 or 2 receiver connected by Ethernet cable to the router (not USB), received over the network. SDR-Device > Receive source > KiwiSDR; the magnifier finds your KiwiSDR on the local network, the button opens the public list kiwisdr.com; model detected automatically. Band of about 10 kHz (20 kHz in 3 wide channels), about 0.3 s delay, S-meter matched to the KiwiSDR's. On your KiwiSDR, allow applications in its admin page; a public KiwiSDR that refuses them is reported.\n• Mute shared with SDRLink (1.39): with SDRLink 1.73 and later, ColibrinanoLink's Mute button and SDRLink's 'Mute ColibrinanoLink' button stay in sync both ways (muting one side mutes the other).\n• SSB filters and REC (1.40): the last two SSB quick filters are now 2.4 k and 2.1 k (the old factory settings are converted, your own settings are kept). During a recording the REC dot blinks red / orange instead of the \"Recording\" text, and the buttons below were moved down.\n• Icon and Transmit test (1.41): new icon (hummingbird over spectrum and waterfall). IMD3 measurement > \"Transmit test\" button: ColibrinanoLink generates a USB two-tone signal itself (allowed pairs 1300+1900, 1200+1800, 1500+2100, 1100+1900 Hz) to the sound card connected to the radio, keyed by PTT (HamRadioLink) or VOX, « Dongle in baseband » option (no IF offset, restored after the test), frequencies computed automatically and re-aligned within ±3 kHz. During the test the window turns translucent if it covers the spectrum, with a crisp stop bar. The radio must be in USB.\n• Colors: Options > Settings > 'Colours' tab (after 'Memories'): choose an interface element, then its color from a 64-color palette or by entering Red, Green, Blue (0 to 255). 'Reset all colours to default' restores the original look.\n• Lighter display: drawing uses a memory buffer and a fast reduction and sends only the changed lines to the window (identical image; the display thread goes from about 98% to about 30% of a core).\n" L"• AGC (1.53): the AGC button only sets the speed (off, fast, medium, slow), in manual as in Auto; the Auto button next to the AGC Thresh. line is independent.\n• RX888 load (1.31): Options > RX888 CPU load…: full load, economy (61.44 MHz clock) or adaptive (target load in %, the program lightens itself); the receiving core is about 35 % faster; start the program with /demo to show the RX888 options without the board (tutorials).\n" L"• RX888 (1.30): Options > \"RX888 wide-band mode\" (shown when an RX888 is plugged in): spectrum and waterfall over the board's whole band (0-30 MHz, or 0-61 MHz with the 122.88 MHz clock); fine detail when zooming inside the receiver band; 3.84 MHz IQ rate.\n• Steps (1.29): the step menu also offers 2.5, 5, 6.25, 8.33, 9, 12.5, 20, 25 and 50 kHz; channel filter order 12 by default.\n• Mouse wheel (1.28): Options > \"Reverse mouse wheel direction\" reverses the wheel direction.\n• Manual notch (1.24): the chosen band is cut entirely (70 dB, steep edges, response drawn on the spectrum; a click inside the band deletes that notch, elsewhere it adds one). Right-click on the Notch button = delete the manual notches (the width is kept) or set the rejection width (10 to 1000 Hz, up to 20 notches) with a slider whose effect is heard and seen live.\n• SDRplay source (trial): Options > Settings > Dongle > Receive source > SDRplay. The SDRplay API and its service are not included: install the official \"SDRplay API\" driver (3.14 or 3.15, licence to be accepted); if the API is missing, the program guides you, opens the official page sdrplay.com, finds the downloaded installer and launches it after checking its signature.\n• RX888 source (trial): Options > Settings > Dongle > Receive source. RX888 mk2 / mk3 board on USB 3 (Cypress CYUSB3 driver, installed by SDR Console / HDSDR). The SDDC_FX3.img firmware is loaded into the board memory (downloaded with your consent if missing). Direct 0 to 61.44 MHz (HF) reception; mk2: VHF/UHF up to 1750 MHz through the R828D tuner (trial: a report is saved automatically after 12 s, to send to f5pbg29@gmail.com), no IF mode; tuning follows Sync.\n" L"• RTL-SDR source (trial): same menu. NooElec NESDR SMArt, RTL-SDR Blog and other RTL2832U dongles: 24 to 1766 MHz, direct tuning without IF mode, Gain slider = tuner gain. Needs rtlsdr.dll (32-bit) + libusb-1.0.dll next to the program (not supplied) and the dongle WinUSB driver (Zadig).\n• Remote screen (1.42): Options > Remote server / Client choice (port 7830 by default, a free port is offered if it is busy; password required) makes this PC a server. On another PC: same window, \"Client activation\" box (server address and password; the magnifier next to the address searches the local network devices, a click on one puts its address; or SDR-Device > Receive source > \"Remote ColibrinanoLink\") (same program, everything works as locally, PTT included: one click = transmit, a second = receive). Nothing else to install: copy the same ColibrinanoLink zip to the other PC; no ColibriNANO dongle is needed there. On an Android smartphone: the PhoneColibrinanoLink app. The link is always encrypted (AES-256). Over the Internet: forward the port on the station PC's router, use a long password, and the \"Economy\" (about 100 kbit/s) or \"High economy\" (about 50 kbit/s) sound setting. Options > \"Essential view\" shrinks the window to the controls (1.47: no full screen in this view, no more crash when going back to the standard view). SDRplay (1.48): IQ packets arrive in bursts, the audio reserve grows by itself while there are audio gaps (title bar: 'max IQ burst', 'margin'). With the SDRplay, the 'Gain' slider sets the RF gain: LNA 0 (far right) = maximum gain, then LNA -1, -2... (wheel = one step); its 'Auto' button lowers the RF gain by one step on each overload. Without an SDRplay, start with /demo and choose the SDRplay source to see these settings (1.49). Zoomed spectrum: it only re-centres when the passband (transmit area) leaves the frame, e.g. at the edge of an amateur band; a chosen band is shown with at least 3 kHz of margin on each side (1.50).\n\nAll settings are made on screen and saved automatically.", fr ? L"Aide" : L"Help");
}

static std::wstring attName(int i) {   // 0 = +6 dB (preampli), 1 = 0 dB, puis -0,5 ... -31,5 dB
    wchar_t b[64]; if (i <= 0) return L"+6 dB (préampli)"; double v = -(i - 1) * 0.5; if (i == 1) return L"0 dB";
    swprintf(b, 64, L"−%.1f dB", -v); for (wchar_t* p = b; *p; p++) if (*p == L'.') *p = L','; return b;
}
static int attIdx(double d) { if (d > 0.25) return 0; int i = (int)(-d * 2.0 + 0.5) + 1; return std::min(i, 64); }
static double attVal(int i) { return i <= 0 ? 6.0 : -(i - 1) * 0.5; }
static bool g_remPreCli = false; static void openRemoteServer();   // 1.44 : « ColibrinanoLink distant » choisi ici = ouvre Choix Serveur distant / Client, case client cochee
#include "kiwiui.inc"
static void openSource() {      // source de reception : ColibriNANO (defaut) ou RX888 (essai)
    std::string kAddr = g_kiwiAddr, kPass = g_kiwiPass; int kMod = g_kiwiModel; std::vector<std::wstring> kMods; for (int i = 0; i < KIWI_MODEL_COUNT; i++) kMods.push_back(KIWI_MODELS[i].name);
    int src = g_source == 5 ? 5 : g_source == 4 ? 4 : g_source == 3 ? 2 : g_source == 2 ? 1 : g_source == 1 ? 3 : 0; std::string rHost = g_cliHost, rPass = g_cliPass; double rPort = g_cliPort; auto mics = aiList(); std::vector<std::wstring> micNames = { L"Micro par défaut de Windows (communications)" }; int micSel = 0; for (size_t i = 0; i < mics.size(); i++) { micNames.push_back(mics[i].name); if (mics[i].id == g_cliMicDev) micSel = (int)i + 1; } bool agc = g_spAgc, swp = g_spSwap; double lna = g_spLna, gr = g_spGr; int hi = g_rx8Pref > 100e6 ? 1 : 0; bool ov = g_overs;
    std::vector<std::wstring> items = { L"ColibriNANO (par défaut)", L"RX888 mk2 / mk3 (essai, pilote Cypress CYUSB3)", L"RTL-SDR (essai, NooElec NESDR, RTL-SDR Blog : rtlsdr.dll 32 bits + WinUSB)", L"SDRplay RSP (essai, nécessite le pilote officiel « SDRplay API » 3.14 ou 3.15)", L"ColibrinanoLink distant (écran déporté : un autre PC fait le serveur)", L"KiwiSDR (essai : KiwiSDR 1 ou 2, le vôtre sur le réseau local ou un KiwiSDR public)" };
    int cAud = std::max(0, std::min(2, g_cliAudio)), cFps = g_cliFps == 15 ? 1 : g_cliFps == 8 ? 2 : 0;
    std::vector<std::wstring> audN = { L"Normal (non compressé, environ 400 kbit/s : réseau local)", L"Économe (compressé, environ 100 kbit/s : Internet)", L"Très économe (compressé, bande 5 kHz, environ 50 kbit/s : liaison lente, 4G)" };
    std::vector<std::wstring> fpsN = { L"Toutes (environ 30)", L"15", L"8 (liaison lente)" };
    std::vector<std::wstring> clks = { L"61,44 MHz (par défaut : 0 à 30 MHz, mêmes cadences IQ)", L"122,88 MHz (couvre aussi les 50 MHz, processeur plus chargé)" };
    std::vector<FormField> F = { FormField::Section(L"Source de réception"), FormField::Combo(L"Récepteur", &src, items), FormField::Check(L"SDRplay : gain par la CAG de l'API", &agc), FormField::Check(L"SDRplay : échanger USB et LSB (à cocher si l'USB s'entend en LSB)", &swp), FormField::Num(L"SDRplay : état du LNA (0 = gain maximal)", &lna, 0, 9), FormField::Num(L"SDRplay : réduction de gain FI (20 à 59 dB)", &gr, 20, 59, L"dB"), FormField::Label(L"SDRplay : l'API et son service ne sont PAS fournis avec ColibrinanoLink. Installez d'abord le pilote officiel « SDRplay API » (sdrplay.com > Downloads), qui vous fait accepter la licence de SDRplay ; si l'API manque, le logiciel vous indique la marche à suivre et ouvre la page officielle."), FormField::Combo(L"RX888 : horloge du convertisseur", &hi, clks),
        FormField::Label(L"RX888 : réception directe des ondes courtes (pas de mode FI) ; l'accord suit la Sync. Le firmware SDDC_FX3.img (projet ExtIO_sddc, MIT) est chargé en mémoire de la carte à chaque démarrage ; s'il manque, le logiciel propose de le télécharger."),
        FormField::Label(L"RTL-SDR : 24 à 1766 MHz (VHF, UHF), accord direct sans mode FI ; nécessite rtlsdr.dll 32 bits + libusb-1.0.dll à côté du programme (non fournis) et le pilote WinUSB du dongle (Zadig). Gain : curseur Gain du logiciel (36 dB + valeur)."), FormField::Check(L"Oversampling ColibriNANO (essai) : accorder la clé jusqu'à 500 MHz", &ov), FormField::Label(L"Oversampling : accord direct (mode FI coupé pendant la session), zones de Nyquist au-delà de 61,44 MHz : sensibilité réduite, repliements si l'antenne n'est pas filtrée (filtre passe-bande externe conseillé). Couper Sync pour écouter hors de la gamme du poste. Décoché = la clé fonctionne comme avant."), FormField::Label(L"Le changement de source redémarre la réception."),
        FormField::Label(L"ColibrinanoLink distant (écran déporté) : choisir cette source ouvre Options > Choix Serveur distant / Client (adresse du serveur, mot de passe, micro, son), où tout le client se règle."),
        FormField::Section(L"KiwiSDR"), FormField::Combo(L"Modèle", &kMod, kMods), FormField::Text(L"Adresse du KiwiSDR (IP sur votre réseau local ou nom ; port 8073 par défaut)", &kAddr), FormField::Password(L"Mot de passe (seulement si le KiwiSDR en demande un)", &kPass), FormField::Button(L"Liste publique des KiwiSDR (kiwisdr.com)…", [] { kiwiPublicList(); return false; }),
        FormField::Label(L"KiwiSDR : récepteur 10 kHz - 30 MHz relié par câble Ethernet à la box (pas en USB), reçu par le réseau. La loupe cherche le vôtre sur le réseau local ; le bouton ouvre la liste publique. Bande d'environ 10 kHz (20 kHz en 3 canaux larges), retard d'environ 0,3 s. Applications à autoriser dans la page d'administration du KiwiSDR. Liaison coupée : nouvel essai toutes les 15 s.") };
    { size_t ka = F.size() - 4; F[ka].side = [&kAddr] { std::string ip; if (!remScanLan(formTop(g_hwnd), 8073, ip, true)) return false; kAddr = ip; return true; }; F[ka].sideTip = L"Rechercher les KiwiSDR du réseau local"; }
    { int prev = src; F[1].change = [&src, prev] { if (src != 4 || g_source == 4) return; src = prev; HWND me = formTop(g_hwnd); g_remPreCli = true; openRemoteServer(); if (g_source == 4) PostMessageW(me, WM_CLOSE, 0, 0); }; }   // client choisi : sa fenetre s ouvre, celle-ci se ferme s il est active
    if (g_source == 4) { for (size_t k = 1; k < F.size(); k++) if (F[k].type != FormField::SECTION) F[k].enabled = [] { return false; };   // 1.44 : client actif = recepteur non commutable
        F.insert(F.begin() + 1, FormField::Label(L"Client activé : ce PC affiche le ColibrinanoLink distant, le récepteur ne se change pas ici. Pour revenir à un récepteur local, décocher « Activation Client » dans Options > Choix Serveur distant / Client.")); }
    if (!runForm(formTop(g_hwnd), L"Source de réception", F)) return;
    bool remCh = rHost != g_cliHost || rPass != g_cliPass || rPort != g_cliPort; g_cliHost = rHost; g_cliPass = rPass; g_cliPort = rPort; g_cliMicDev = micSel > 0 ? mics[micSel - 1].id : L"";
    { int nf = cFps == 1 ? 15 : cFps == 2 ? 8 : 0; if (cAud != g_cliAudio || nf != g_cliFps) { g_cliAudio = cAud; g_cliFps = nf; g_cliOptDirty = true; } }
    bool kiwiCh = kAddr != g_kiwiAddr || kPass != g_kiwiPass || kMod != g_kiwiModel; g_kiwiAddr = kAddr; g_kiwiPass = kPass; g_kiwiModel = kMod;
    if (g_source == 4 || src == 4) src = g_source == 4 ? 4 : 0;   /* le client ne s active que par sa fenetre */ int ns = src == 5 ? 5 : src == 4 ? 4 : src == 3 ? 1 : src == 2 ? 3 : src == 1 ? 2 : 0; double nc = hi ? 122880000.0 : 61440000.0; bool restart = ns != g_source || (ns == 2 && nc != g_rx8Pref) || (ov != g_overs && ns == 0) || (ns == 4 && remCh) || (ns == 5 && kiwiCh);
    if (ns == 1 && g_source != 1 && !g_demoRx8) { std::string e0; if (!SdrplayDevice::apiAvailable(e0)) spHelp(e0); }   /* guide immediat : API absente avant meme de demarrer */
    if (ns == 4 && g_source != 4) g_srcPrev = g_source; g_overs = ov; g_source = ns; if (g_source != 2 && g_rateCode > 7) g_rateCode = 7; g_rx8Pref = nc; g_rx8Eco = false; Rx888Device::adcClk = rx8Want(); g_spAgc = agc; g_spSwap = swp; g_spLna = (int)lna; g_spGr = (int)gr; updateMirror(); if (g_running && !restart && g_source == 1) g_sp.setGain(g_spAgc, g_spLna, g_spGr); saveSettings(); if ((g_running || ns == 4) && restart) startAll();
}
static void openDevice() {
    std::vector<std::wstring> rates; for (int i = 0; i < (g_source == 2 ? 8 : 7); i++) rates.push_back(RATE_NAMES[i]);
    std::vector<std::wstring> attNames; for (int i = 0; i <= 64; i++) attNames.push_back(attName(i));
    int rateSel = g_rateCode - 1; int attSel = attIdx(g_attDb); bool au = g_attAuto;
    FormField attCombo = FormField::Combo(L"ATT / Preamp", &attSel, attNames);
    attCombo.liveSel = [&]() -> int { return au ? attIdx(g_attDb) : -1; };
    std::vector<FormField> F = { FormField::Section(L"SDR-Device : clé ColibriNANO"),
        FormField::Combo(L"Cadence d'échantillonnage IQ", &rateSel, rates),
        attCombo,
        FormField::Check(L"Auto : l'atténuation suit le niveau du convertisseur (sature = plus d'atténuation)", &au),
        FormField::Live([&]() -> std::wstring { std::wstring t = trw(L"Valeur actuelle de la clé : ") + attName(attIdx(g_attDb)); if (au) t += L"   (Auto)"; return t; }),
        FormField::Label(L"Négatif = atténuateur (pas de 0,5 dB) ; +6 dB = préampli."),
        FormField::Button(L"Source de réception : ColibriNANO, SDRplay, RX888 ou RTL-SDR (essai)…", [&] { openSource(); return false; }),
        FormField::Button(L"Autres récepteurs SDR : liste et état de prise en charge…", [&] { openSdrCatalog(); return false; }),
        FormField::Button(L"Exporter le journal de diagnostic…", [&] { exportDiag(); return false; }) };
    if (!runForm(formTop(g_hwnd), L"SDR-Device", F)) return;
    bool restart = (rateSel + 1) != g_rateCode; if (restart) g_rateBand = 0; g_rateCode = rateSel + 1;
    g_attAuto = au; if (!au) g_attDb = attVal(attSel); devSetAtt(g_attDb);
    if (g_running && restart && g_source != 4) startAll(); saveSettings();   // 1.42 : client distant : la cadence part au serveur (difference « rate »)
}
static void openAudio() {
    g_devs = AudioOut::listDevices();
    std::vector<std::wstring> devNames = { L"Sortie par défaut de Windows" }; int devSel = 0;
    for (size_t i = 0; i < g_devs.size(); i++) { devNames.push_back(g_devs[i].second); if (g_devs[i].first == g_audioDev) devSel = (int)i + 1; }
    bool aex = g_audioExcl, mtx = g_muteOnTx;
    std::vector<FormField> F = { FormField::Section(L"Soundcard : sortie audio"), FormField::Combo(L"Sortie audio", &devSel, devNames),
        FormField::Check(L"Mode exclusif (latence minimale, bloque les autres sons)", &aex),
        FormField::Check(L"Couper le son pendant mon émission (lu via HamRadioLink)", &mtx) };
    if (!runForm(g_hwnd, L"Soundcard", F)) return;
    std::wstring dev = devSel > 0 ? g_devs[devSel - 1].first : L"";
    bool restart = aex != g_audioExcl || dev != g_audioDev; g_audioExcl = aex; g_audioDev = dev; g_muteOnTx = mtx;
    if (g_running && restart && g_source != 4) startAll(); saveSettings();   // 1.42 : client distant
}
static void toggleFull() {
    bool& full = g_fullOn; WINDOWPLACEMENT& wpl = g_fullWpl; static LONG sty = 0;
    if (!full) { trackNorm(g_hwnd); full = true; GetWindowPlacement(g_hwnd, &wpl); sty = GetWindowLong(g_hwnd, GWL_STYLE); MONITORINFO mi = { sizeof(mi) }; GetMonitorInfo(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLong(g_hwnd, GWL_STYLE, sty & ~WS_OVERLAPPEDWINDOW); SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED); }
    else { full = false; if (!sty) sty = WS_OVERLAPPEDWINDOW | WS_VISIBLE; SetWindowLong(g_hwnd, GWL_STYLE, sty); SetWindowPlacement(g_hwnd, &wpl); SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED); trackNorm(g_hwnd); }
}
static void doButton(int id);
static void openFilters();
static int g_wheelInv = 1, g_wheelMode = 0; static bool g_autostart = true, g_hiPrio = true;
// Menu Options : petite fenetre qui reste visible quand un choix ouvre une autre fenetre (elle se ferme au clic ailleurs)
static HWND g_optWnd = nullptr; static bool g_optBusy = false; static DWORD g_optClosed = 0;
static void openRx8Load() {   // Options > Charge du processeur RX888 : pleine / economique / adaptative
    if (g_source == 4) { MessageBoxW(g_hwnd, trw(L"En mode distant, ce réglage se fait sur le PC de la station (serveur).").c_str(), L"ColibrinanoLink", MB_OK | MB_ICONINFORMATION); return; }   // 1.42
    int md = g_rx8Load; double tg = g_rx8Target;
    std::vector<FormField> F = { FormField::Section(L"Charge du processeur (RX888)"),
        FormField::Combo(L"Mode", &md, { L"Pleine charge (horloge choisie dans Réglages > Clé)", L"Économique (horloge 61,44 MHz sous 28 MHz et en VHF/UHF)", L"Adaptative (selon la charge visée)" }),
        FormField::Num(L"Charge visée du cœur de réception (%)", &tg, 30, 95), FormField::Label(L"Adaptative : si la charge dépasse cette valeur, l'horloge passe à 61,44 MHz puis la cascade large bande est rafraîchie moins souvent ; 100 % = limite du temps réel"),
        FormField::Live([] { return W(L"Charge actuelle : %.0f %%   horloge du convertisseur : %.2f MHz   cascade large bande : 1 image sur %d", g_rx8LoadNow, Rx888Device::adcClk / 1e6, 1 + g_wideSkip); }) };
    if (!runForm(g_hwnd, L"Charge RX888", F)) return;
    g_rx8Load = md; g_rx8Target = clampf(tg, 30, 95); g_rx8Over = g_rx8Under = 0; if (md != 2) { g_rx8Eco = false; g_wideSkip = 0; }
    saveSettings(); if (g_running && g_source == 2 && rx8Want() != Rx888Device::adcClk) startAll();
}
static void menuOptions(int px, int py);
static bool g_optRx8 = false;   // une RX888 est branchee (detectee a l'ouverture du menu Options) : sinon la ligne du mode large bande n'est pas affichee
static bool optShown(int id) { return (id != 920 && id != 921) || g_optRx8; }
struct OptItem { int id; const wchar_t* t; bool grey; };
static const OptItem OPT_ITEMS[] = { { 20, L"Réglages…  (onglets)", false }, { 2, L"Calibration…", false }, { 21, L"Langue", false }, { 0, nullptr, false },
    { 915, L"Inverser la position spectre / cascade", false }, { 917, L"Inverser le fonctionnement de la molette de la souris", false }, { 916, L"Cascade : défilement vers le haut", false }, { 918, L"Spectre fixe (la fréquence se balade dessus)", false }, { 920, L"Mode large bande RX888 (spectre complet de la carte)", false }, { 921, L"Charge du processeur RX888…", false }, 
    { 957, L"Afficher l'heure en UTC", false }, { 950, L"Démarrage automatique", false }, { 0, nullptr, false },
    { 13, L"Mémoires de fréquences…", false }, { 8, L"Égaliseur…", false }, { 9, L"Niveau automatique du spectre", false }, { 0, nullptr, false },
    { 971, L"Serveur distant activé (écran déporté)", false }, { 970, L"Choix Serveur distant / Client…", false }, { 972, L"Affichage essentiel (fenêtre réduite aux commandes)", false } };
static void essSet(bool on, int ex = INT_MIN, int ey = INT_MIN) {   // 1.42 : affichage essentiel (Options) ; la taille normale est rendue en le decochant
    if (on == g_ess || !g_hwnd) return;
    bool& wasFull = g_essWasFull; bool& wasZoomed = g_essWasZoomed;   // 1.53 : plein ecran ou fenetre agrandie rendus en quittant l affichage essentiel
    if (on) { wasFull = g_fullOn; if (g_fullOn) toggleFull(); wasZoomed = IsZoomed(g_hwnd) != FALSE; if (wasZoomed) ShowWindow(g_hwnd, SW_RESTORE); GetWindowRect(g_hwnd, &g_essNorm); g_ess = true;
        RECT r = { 0, 0, 512, 372 }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE); int w = r.right - r.left, h = r.bottom - r.top;
        int x = ex != INT_MIN ? ex : g_essNorm.left, y = ey != INT_MIN ? ey : g_essNorm.top; fitOnScreen(x, y, w, h);
        SetWindowPos(g_hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE); }
    else { g_ess = false; if (g_essNorm.right - g_essNorm.left >= 360) SetWindowPos(g_hwnd, nullptr, g_essNorm.left, g_essNorm.top, g_essNorm.right - g_essNorm.left, g_essNorm.bottom - g_essNorm.top, SWP_NOZORDER | SWP_NOACTIVATE);
        else SetWindowPos(g_hwnd, nullptr, 0, 0, 1400, 900, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE); }
    { LONG_PTR st = GetWindowLongPtrW(g_hwnd, GWL_STYLE); SetWindowLongPtrW(g_hwnd, GWL_STYLE, g_ess ? (st & ~(LONG_PTR)WS_MAXIMIZEBOX) : (st | WS_MAXIMIZEBOX)); SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED); }   // 1.47 : carre d agrandissement grise en affichage essentiel
    if (!g_ess) { if (wasFull) toggleFull(); else if (wasZoomed) ShowWindow(g_hwnd, SW_MAXIMIZE); wasFull = wasZoomed = false; }
    RECT cr; GetClientRect(g_hwnd, &cr); SendMessageW(g_hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(cr.right, cr.bottom)); InvalidateRect(g_hwnd, nullptr, FALSE);
}
static bool optChecked(int id) { return id == 972 ? g_ess : id == 915 ? g_swap : id == 916 ? g_wfUp : id == 917 ? g_wheelRev : id == 918 ? g_specFixed : id == 920 ? g_rx8Wide : id == 950 ? g_autostart : id == 957 ? g_utc : id == 7 ? g_peakHold : id == 971 ? remSrvOn() : false; }
static bool optIsCheck(int id) { return id == 972 || id == 971 || id == 915 || id == 917 || id == 918 || id == 920 || id == 916 || id == 950 || id == 957 || id == 7; }
static void optRefresh() { if (!g_optWnd) return; for (auto& it : OPT_ITEMS) if (it.id && optIsCheck(it.id)) { HWND c = GetDlgItem(g_optWnd, it.id); if (c) SetWindowTextW(c, ((optChecked(it.id) ? L"✔  " : L"     ") + trw(it.t)).c_str()); } }
static LRESULT CALLBACK OptProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_COMMAND: {
        int c = LOWORD(wp); if (g_optBusy || c == 0) return 0;
        g_optBusy = true;
        if (c == 21) {      // choix de la langue de l'interface
            RECT wr; GetWindowRect(h, &wr); HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | MF_GRAYED, 0, L"Langue"); AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
            for (int i = 0; i < 24; i++) AppendMenuW(mn, MF_STRING | (g_langCode == LANGS[i].code ? MF_CHECKED : 0) | (i == 12 ? MF_MENUBARBREAK : 0), 5000 + i, LANGS[i].name);
            int ch = popupAt(mn, wr.right, wr.top);
            if (ch >= 5000 && ch < 5024) { setLanguage(LANGS[ch - 5000].code); g_status = W(L"Langue : %s", LANGS[ch - 5000].name); saveSettings(); g_optBusy = false; g_optClosed = GetTickCount(); DestroyWindow(h); layoutAll(); menuOptions(wr.left, wr.top); return 0; }
        }
        else if (c == 1 || c == 20) openSettings(); else if (c == 2) openCalibration();
        else if (c == 7) g_peakHold = !g_peakHold;
        else if (c == 8) openEq();
        else if (c == 9) doButton(B_AUTO);
        else if (c == 12) openFilters(); else if (c == 13) openMems(); else if (c == 921) openRx8Load();
        else if (c == 915) { g_swap = !g_swap; layoutAll(); }
        else if (c == 917) { g_wheelRev = !g_wheelRev; saveSettings(); }
        else if (c == 920) { g_rx8Wide = !g_rx8Wide;
            if (g_source == 2) { g_rx8.enableWide(g_rx8Wide); g_zoom = 1; g_specWideSrc = false; g_viewC = viewHome(); g_avgBoost = 4; std::fill(g_peak.begin(), g_peak.end(), -200.f); g_status = g_rx8Wide ? L"RX888 : mode large bande (spectre complet du convertisseur)" : L"RX888 : mode large bande coupé"; logEv(g_rx8Wide ? L"RX888 wide-band mode ON" : L"RX888 wide-band mode OFF"); }
            else g_status = L"Mode large bande : actif dès que la source de réception est la RX888 (Options > Réglages > Clé)"; }
        else if (c == 919) { HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | MF_GRAYED, 0, L"S-mètre : retenue du maximum et retombée (réglage fin dans Options > Réglages)"); AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
            for (int i = 0; i < 5; i++) AppendMenuW(mn, MF_STRING | (fabs(S_PRE[i][0] - g_sHold) < 0.001 && fabs(S_PRE[i][1] - g_sDecay) < 0.001 ? MF_CHECKED : 0), 3100 + i, S_PRE_NAMES[i]);
            RECT wr; GetWindowRect(h, &wr); int ch = popupAt(mn, wr.right, wr.top); if (ch >= 3100 && ch < 3105) { g_sHold = S_PRE[ch - 3100][0]; g_sDecay = S_PRE[ch - 3100][1]; g_status = std::wstring(L"S-mètre : ") + S_PRE_NAMES[ch - 3100]; } }
        else if (c == 917) { HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | MF_GRAYED, 0, L"Fenêtre du spectre (du moins précis au plus précis)"); AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
            for (int i = 0; i < 11; i++) AppendMenuW(mn, MF_STRING | (i == g_winType ? MF_CHECKED : 0), 3000 + i, WIN_NAMES[i]);
            RECT wr; GetWindowRect(h, &wr); int ch = popupAt(mn, wr.right, wr.top); if (ch >= 3000 && ch < 3011) { g_winType = ch - 3000; applyFft(); applyAfFft(); g_status = std::wstring(L"Fenêtre du spectre : ") + WIN_NAMES[g_winType]; } }
        else if (c == 918) { g_specFixed = !g_specFixed; if (!g_specFixed) { ifRecenter(); updateMirror(); } g_status = g_specFixed ? L"Spectre fixe : la fenêtre ne bouge pas, la fréquence (et le poste) s'y déplacent" : L"Fréquence fixe au centre : le spectre défile autour de la fréquence"; }
        else if (c == 916) { g_wfUp = !g_wfUp; g_wfStamp.assign(g_wfStamp.size(), -1); std::fill(g_wf.begin(), g_wf.end(), 0u); std::fill(g_afwf.begin(), g_afwf.end(), 0u); }
        else if (c == 950) g_autostart = !g_autostart;
        else if (c == 972) essSet(!g_ess); else if (c == 971) remSrvToggle(); else if (c == 970) openRemoteServer();
        else if (c == 957) g_utc = !g_utc;
        saveSettings(); g_optBusy = false; optRefresh();
        if (g_optWnd) SetForegroundWindow(g_optWnd);
        return 0; }
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE && !g_optBusy) { g_optClosed = GetTickCount(); DestroyWindow(h); } return 0;   // le clic qui ferme la fenetre est ignore par la fenetre principale
    case WM_TIMER: if (!g_optBusy && GetForegroundWindow() == h && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) DestroyWindow(h); return 0;   // Echap ferme la fenetre
    case WM_DESTROY: KillTimer(h, 1); g_optWnd = nullptr; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static void menuOptions(int px, int py) {
    if (g_optWnd) { DestroyWindow(g_optWnd); g_optWnd = nullptr; return; }
    static bool reg = false; static HFONT f = nullptr;
    if (!reg) { WNDCLASSW wc = {}; wc.lpfnWndProc = OptProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"CLOptions"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc); f = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); reg = true; }
    const int itemH = 26, sepH = 8; int W = 400;
    g_optRx8 = Rx888Device::present() || g_source == 2 || g_demoRx8;
    { HDC dc = GetDC(nullptr); HGDIOBJ o = SelectObject(dc, f); for (auto& it : OPT_ITEMS) if (it.id && optShown(it.id)) { const std::wstring t = L"\x2714  " + trw(it.t); SIZE z = {}; GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &z); W = std::max<int>(W, z.cx + 46); } SelectObject(dc, o); ReleaseDC(nullptr, dc); }   // 1.68 : ligne plus longue dans certaines langues, le menu s elargit
    int H = 6; for (auto& it : OPT_ITEMS) if (optShown(it.id)) H += it.id ? itemH : sepH; H += 4;
    MONITORINFO mi = { sizeof mi }; GetMonitorInfoW(MonitorFromPoint({ px, py }, MONITOR_DEFAULTTONEAREST), &mi); const RECT& wa = mi.rcWork;   // ecran ou se trouve le bouton Options
    int x = std::max((int)wa.left, std::min(px, (int)wa.right - W - 4)), y = std::max((int)wa.top, std::min(py, (int)wa.bottom - H - 4));
    g_optWnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"CLOptions", L"Options", WS_POPUP | WS_BORDER, x, y, W, H, g_hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    int yy = 4; for (auto& it : OPT_ITEMS) { if (!optShown(it.id)) continue; if (!it.id) { yy += sepH; continue; }
        HWND c = CreateWindowW(L"BUTTON", it.t, WS_CHILD | WS_VISIBLE | BS_LEFT | BS_PUSHBUTTON | (it.grey ? WS_DISABLED : 0), 4, yy, W - 10, itemH - 2, g_optWnd, (HMENU)(INT_PTR)it.id, nullptr, nullptr); SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE); yy += itemH; }
    optRefresh(); ShowWindow(g_optWnd, SW_SHOW); SetForegroundWindow(g_optWnd); SetTimer(g_optWnd, 1, 40, nullptr);
}

// ================= clavier de frequence + liste Mem (comme SDRLink) =================
static std::wstring memKHz(double hz) { wchar_t b[48]; swprintf(b, 48, L"%.3f", hz / 1000.0); std::wstring t = b; while (!t.empty() && t.back() == L'0') t.pop_back(); if (!t.empty() && t.back() == L'.') t.pop_back(); return t; }
static std::wstring memText(const KeypadMem& e) { return memKHz(e.hz) + L" kHz  " + MODE_W[std::max(0, std::min(M_COUNT - 1, e.mode))]; }
static void memStore() {   // la meme ligne en tete ne fait que prendre l'heure ; un doublon plus bas est retire ; 20 lignes au plus
    KeypadMem e; e.hz = std::floor(g_rxHz + 0.5); e.mode = g_rx.mode.load(); e.t = (long long)time(nullptr);
    if (!g_memHist.empty() && g_memHist[0].hz == e.hz && g_memHist[0].mode == e.mode) g_memHist[0].t = e.t;
    else { for (size_t i = 0; i < g_memHist.size(); i++) if (g_memHist[i].hz == e.hz && g_memHist[i].mode == e.mode) { g_memHist.erase(g_memHist.begin() + i); break; } g_memHist.insert(g_memHist.begin(), e); if (g_memHist.size() > 20) g_memHist.resize(20); }
    saveSettings(); g_status = trw(L"Mem : ") + memText(e) + trw(L" mémorisée");
}
static void memAutoTick() {   // enregistrement automatique quand la frequence reste N minutes sans changer
    if (g_autoMin <= 0) return; ULONGLONG now = GetTickCount64();
    if (fabs(g_rxHz - g_memLastF) > 0.5) { g_memLastF = g_rxHz; g_memSince = now; g_memAutoDone = false; }
    else if (!g_memAutoDone && now - g_memSince >= (ULONGLONG)g_autoMin * 60000ULL) { memStore(); g_memAutoDone = true; }
}
static void openKeypad() {
    KeypadHost host; host.mem = &g_memHist; host.autoMin = &g_autoMin; host.text = memText; host.storeNow = [] { memStore(); };
    host.toMemories = [](const KeypadMem& e) { MemItem m; m.f = e.hz; m.mode = e.mode; m.name = memText(e); g_mems.push_back(m); saveSettings(); };
    host.changed = [] { saveSettings(); };
    double out = 0; KeypadMem rc; int r = runFreqKeypad(g_hwnd, g_rxHz, host, out, rc);
    if (r == 1) userTune(out); else if (r == 2) { applyMode(rc.mode); layoutAll(); radioSetMode(rc.mode); userTune(rc.hz); }
}

// ================= actions =================
static void dspSelUpdate(int which, bool on) { if (on) { if (which == 4 && !g_dnfType) return; g_dspSel = which; return; } if (g_dspSel == which) { g_dspSel = g_rx.nrOn.load() ? 1 : g_rx.nbRfOn.load() ? 2 : g_rx.nbIfOn.load() ? 3 : (g_rx.anotchOn.load() && g_dnfType) ? 4 : 0; } }
static std::wstring pttDelayText(double sec) { if (sec <= 0) return trw(L"Désactivé"); if (sec < 60) return W(L"%.0f s", sec); return W(L"%.0f min", sec / 60); }
static void srvPttOff(const char* why);
static void pttToggle() {   // meme principe que le bouton PTT de SDRLink : un clic = emission, un second clic = reception
    if (!g_sync && !g_txOn.load() && !g_pttByBtn) { g_status = L"PTT indisponible : Sync coupé (activer Sync pour émettre)"; return; }   // 1.44 : pas de PTT sans Sync
    if (remPtt()) return;   // 1.42 : client distant
    if (!g_hrlConn || !g_hrlCtl) { g_status = L"PTT : HamRadioLink non connecté ou « Piloter le poste » désactivé"; return; }
    if (g_txOn.load()) { g_pttReq = 0; g_pttByBtn = false; g_status = L"PTT : retour en réception"; }
    else { g_pttReq = 1; g_pttByBtn = true; g_pttT0 = GetTickCount(); g_status = L"PTT : émission"; }
}
static void pttTick() {   // delai de securite : retour en reception a l expiration (emission lancee par ce bouton seulement)
    if (!g_pttByBtn) return; DWORD el = GetTickCount() - g_pttT0;
    if (!g_hrlConn || (!g_txOn.load() && el > 4000)) { g_pttByBtn = false; return; }
    if (g_pttTimeout > 0 && el >= (DWORD)(g_pttTimeout * 1000)) { g_pttReq = 0; g_pttByBtn = false; g_status = trw(L"Émission arrêtée automatiquement après ") + pttDelayText(g_pttTimeout) + trw(L" (délai de sécurité, clic droit sur PTT pour le changer)"); }
}
static void pttMenu(int px, int py) {
    static const double V[] = { 0, 30, 60, 120, 180, 300, 600, 900, 1200, 1500, 1800, 2100, 2400, 2700, 3000, 3300 };
    HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | MF_GRAYED, 0, L"Délai de sécurité TX (bouton PTT)"); AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
    for (int i = 0; i < 16; i++) AppendMenuW(mn, MF_STRING | (fabs(g_pttTimeout - V[i]) < 0.5 ? MF_CHECKED : 0), 2000 + i, pttDelayText(V[i]).c_str());
    int c = popupAt(mn, px, py); if (c >= 2000) { g_pttTimeout = V[c - 2000]; saveSettings(); g_status = trw(L"Délai de sécurité TX : ") + pttDelayText(g_pttTimeout); }
}
static void syncMenu(int px, int py) {      // clic droit sur Sync : ce que la reception suit
    HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | MF_GRAYED, 0, trw(L"Sync : que suit la réception ?").c_str()); AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(mn, MF_STRING | (!g_syncNoTx && !g_syncNoMode ? MF_CHECKED : 0), 2301, trw(L"Normal : fréquence et mode du poste, en tout temps").c_str());
    AppendMenuW(mn, MF_STRING | (g_syncNoTx ? MF_CHECKED : 0), 2302, trw(L"Ignorer l'émission : garder la fréquence de réception (relais, split)").c_str());
    AppendMenuW(mn, MF_STRING, 2303, trw(L"Duplex (relais, satellite) : ignorer l'émission ET garder le son").c_str());
    AppendMenuW(mn, MF_STRING | (g_syncNoMode ? MF_CHECKED : 0), 2304, trw(L"Suivre la fréquence seulement (pas le mode du poste)").c_str());
    int c = popupAt(mn, px, py); if (c < 2301 || c > 2304) return;
    if (c == 2301) { g_syncNoTx = false; g_syncNoMode = false; } else if (c == 2302) g_syncNoTx = !g_syncNoTx; else if (c == 2303) { g_syncNoTx = true; g_muteOnTx = false; } else g_syncNoMode = !g_syncNoMode;
    saveSettings(); g_status = trw(L"Sync") + L" : " + (g_syncNoTx ? trw(g_muteOnTx ? L"émission ignorée (le son est coupé pendant l'émission)" : L"émission ignorée, son du récepteur gardé") : trw(L"fréquence du poste suivie en tout temps")) + (g_syncNoMode ? L" ; " + trw(L"mode du poste non suivi") : L"");
}
static void doButton(int id) {
    if (remButton(id)) return;   // 1.42 : client distant : boutons envoyes au serveur
    if (id == B_PTT) { pttToggle(); return; } if (id == B_IMD3) { openImd(); return; }
    if (id >= B_FPRE && id < B_FPRE + 5) {
        int i = id - B_FPRE, m = g_rx.mode.load(); bool userOn = btnOn(B_FPRE + 4);
        if (i >= 4) {      // USER : retrouve la derniere largeur personnalisee (memorisee quand on choisit un filtre rapide)
            if (userOn) { g_status = L"Largeur personnalisée : glisser les traits jaunes du spectre, ou Options > Réglages > Réception"; return; }
            if (!g_wfm && g_userBw[m][1] > g_userBw[m][0] + 10) { g_lohi[m][0] = g_userBw[m][0]; g_lohi[m][1] = g_userBw[m][1]; g_rx.bwLo = g_lohi[m][0]; g_rx.bwHi = g_lohi[m][1]; g_status = L"Largeur personnalisée retrouvée"; saveSettings(); }
            else {      // rien de memorise : on cree la largeur personnalisee a partir de la largeur actuelle (un peu plus large), a ajuster en glissant les traits jaunes
                float lo = g_rx.bwLo.load(), hi0 = g_rx.bwHi.load(), mx = bwMax(); float nh = (float)(floor(hi0 * 1.1f / 10.0f + 0.5f) * 10.0f); if (nh > mx) nh = (float)(floor(hi0 * 0.9f / 10.0f + 0.5f) * 10.0f); if (nh < lo + 50) nh = lo + 50;
                for (int j = 0; j < 4; j++) if (fabsf(lo - g_fpre[m][j][0]) < 0.5f && fabsf(nh - g_fpre[m][j][1]) < 0.5f) { nh += 30; break; }
                g_lohi[m][0] = lo; g_lohi[m][1] = nh; g_rx.bwLo = lo; g_rx.bwHi = nh; g_status = L"Largeur personnalisée créée : ajustez-la en glissant les traits jaunes du spectre"; saveSettings(); }
            return; }
        if (userOn && !g_wfm) { g_userBw[m][0] = g_rx.bwLo.load(); g_userBw[m][1] = g_rx.bwHi.load(); saveSettings(); }      // on quitte la largeur personnalisee : on la garde
        g_lohi[m][0] = g_fpre[m][i][0]; g_lohi[m][1] = g_fpre[m][i][1]; g_rx.bwLo = g_lohi[m][0]; g_rx.bwHi = g_lohi[m][1]; g_status = trw(L"Filtre ") + fpLabel(i) + L" Hz"; return; }
    if (id == B_LATMIN) { g_audioExcl = !g_audioExcl; saveSettings(); if (g_running) { if (g_source != 0 && !g_audReleased) audioOnlyRestart(); else startAll(); } g_status = g_audioExcl ? L"Latence mini : mode exclusif activé (bloque les autres sons)" : L"Latence mini désactivée : mode partagé"; return; }
    if (id == B_SPL || id == B_SPR) { int n = g_fftN; if (id == B_SPR) n = std::min(262144, n * 2); else n = std::max(256, n / 2); if (n != g_fftN) { g_fftN = n; applyFft(); } return; }   // comme HDSDR : > = RBW plus fin, < = plus large
    if (id == B_AFSPL || id == B_AFSPR) { int n = g_afN; if (id == B_AFSPR) n = std::min(32768, n * 2); else n = std::max(256, n / 2); if (n != g_afN) { g_afN = n; applyAfFft(); } return; }
    if (id == B_SDRDEV) { formAtOptions(); openDevice(); return; } if (id == B_SOUND) { formAtOptions(); openAudio(); return; } if (id == B_FULL) { toggleFull(); return; }
    if (id == B_MINI) { ShowWindow(g_hwnd, SW_MINIMIZE); return; } if (id == B_EXIT) { DestroyWindow(g_hwnd); return; }
    if (id == B_AGCCYC) { agcSetSel(g_agcSel + 1); return; }   // comme HDSDR : Slow > Off > Fast > Med > Slow
    if (id == B_START) { if (g_running) stopAll(); else startAll(); }
    else if (id >= B_MODE && id < B_MODE + M_COUNT) { { int nm = id - B_MODE, v = g_vfoB ? 1 : 0; bool same = g_rx.mode.load() == nm; bool canAlt = nm == M_CW || nm == M_DIG || nm == M_FM || nm == M_AM || nm == M_SAM;
          if (nm == M_FM && same) { wfmSet(!g_wfm); g_modeAlt[v] = false; layoutAll(); g_status = g_wfm ? L"FM large (WFM) : bande 180 kHz, audio 15 kHz, désaccentuation 50 µs (réception à 192 kHz ou plus conseillée) ; un clic sur FM revient à la FM étroite" : L"FM étroite"; }   // second clic sur FM : FM large (rien n'est envoye au poste)
          else {
          if (same && canAlt) g_modeAlt[v] = !g_modeAlt[v]; else g_modeAlt[v] = false;      // second clic sur le meme mode : variante (CW <-> CW-R...)
          applyMode(nm); layoutAll(); radioSetMode(nm, g_modeAlt[v]); } } }
    else if (id >= B_AGC && id < B_AGC + 4) { agcSetSel(id - B_AGC); }
    else if (id == B_NOTCH) g_rx.notchOn = !g_rx.notchOn.load();
    else if (id == B_NB) { g_rx.nbRfOn = !g_rx.nbRfOn.load(); dspSelUpdate(2, g_rx.nbRfOn.load()); } else if (id == B_NBIF) { g_rx.nbIfOn = !g_rx.nbIfOn.load(); dspSelUpdate(3, g_rx.nbIfOn.load()); }
    else if (id == B_NR) { g_rx.nrOn = !g_rx.nrOn.load(); dspSelUpdate(1, g_rx.nrOn.load()); } else if (id == B_ANOTCH) { g_rx.anotchOn = !g_rx.anotchOn.load(); dspSelUpdate(4, g_rx.anotchOn.load()); } else if (id == B_AFC) g_rx.afcOn = !g_rx.afcOn.load();
    else if (id == B_MUTE) { g_rx.mute = !g_rx.mute.load(); audioSyncMute(); }
    else if (id == B_LOCK) g_loLock = !g_loLock;
    else if (id == B_LOEQ) setLo(g_rxHz);
    else if (id == B_ZOOMP) { if (g_zoom < 512) { g_zoom *= 2; g_viewC = g_rxHz; } }
    else if (id == B_ZOOMM) { if (g_zoom > 1) { g_zoom = std::max(1.0, g_zoom / 2); if (g_zoom == 1) g_viewC = viewHome(); } }
    else if (id == B_PEAK) g_peakHold = !g_peakHold;
    else if (id == B_AUTO) { float mx = -200; double s = 0; int c = 0; for (float v : g_line) { mx = std::max(mx, v); s += v; c++; } float mn = c ? (float)(s / c) : -120; g_refDb = std::min(0.f, mx + 10); g_rangeDb = std::max(40.f, g_refDb - (mn - 8)); }
    else if (id == B_HRL) { g_hrlOn = !g_hrlOn; if (!g_hrlOn) g_hrlConn = false; }
    else if (id == B_CTL) g_hrlCtl = !g_hrlCtl;
    else if (id == B_VOLAUTO) { if (g_rx.volAuto.load()) { g_rx.volume = (float)volShown(); g_rx.volAuto = false; } else volAutoOn(); saveSettings(); g_status = g_rx.volAuto.load() ? L"Volume auto : le niveau d'écoute reste constant (clic droit : niveau cible et réactivité)" : L"Volume manuel"; }
    else if (id == B_AGCAUTO) { g_rx.agcAuto = !g_rx.agcAuto.load(); saveSettings(); g_status = g_rx.agcAuto.load() ? L"CAG automatique : seuil = fond de bruit + rapport S/N" : L"CAG manuel (curseur AGC Thresh.)"; }
    else if (id == B_ATTAUTO) { g_attAuto = !g_attAuto; saveSettings(); g_status = g_source == 1 ? (g_attAuto ? L"Gain RF SDRplay automatique : il baisse d'un cran en cas de surcharge" : L"Gain RF SDRplay manuel (curseur ou molette, un cran du LNA)") : g_attAuto ? L"ATT automatique : l'atténuation suit le niveau du convertisseur" : L"ATT manuel (curseur ou molette, pas de 0,5 dB)"; }
    else if (id == B_SET) openSettings(); else if (id == B_EQ) openEq(); else if (id == B_MEM) openFreqMgr(); else if (id == B_HELP) showHelp();
    else if (id == B_RECAF) { if (!g_recAfOn) toggleRecAf(); } else if (id == B_RECIQ) toggleRecIq();
    else if (id == B_VFO) {   // VFO A <-> VFO B : la frequence affichee est celle du VFO choisi
        g_vfoB = !g_vfoB; g_lastRadioMode.clear(); long long fa = g_radioHz, fb = g_radioHzB; if (fb < 10000) fb = fa; double want = g_vfoB ? (double)fb : (double)fa;
        if (fa > 0) { if (g_ifMode) { double fs0 = ColibriDevice::rateHz(g_rateCode); g_tuneOff = clampf(want - g_dial, -0.36 * fs0, 0.36 * fs0); ifRecenter(); updateMirror(); } else { setLo(want); setRx(want); } }
        g_status = g_vfoB ? L"VFO B : accord = VFO B du poste" : L"VFO A : accord = VFO A du poste"; }
    else if (id == B_SYNC) { g_sync = !g_sync; if (!g_sync && g_txOn.load()) { if (g_source == 4) remPtt(); else { srvPttOff("Sync coupé : PTT relâché"); if (g_pttByBtn) { g_pttReq = 0; g_pttByBtn = false; } } }   /* 1.44 : Sync coupe = PTT indisponible */ if (g_sync) { g_lastRadio = 0; g_lastRadioMode.clear(); g_tuneOff = 0; applyRadioState(); } g_status = g_sync ? L"Sync : la réception reprend la fréquence et le mode de l'émetteur" : L"Sync coupé : accord libre, rien n'est envoyé à l'émetteur"; }
    else if (id == B_MUTEPTT) { g_muteOnTx = !g_muteOnTx; }
    else if (id == B_STOPREC) { if (g_recAfOn) toggleRecAf(); if (g_recIqOn) toggleRecIq(); }
    else if (id == B_PAUSE) { if (g_recAfOn) g_recAf.paused = !g_recAf.paused.load(); }
    else if (id == B_RECDIR) { CreateDirectoryW(g_recDir.c_str(), nullptr); ShellExecuteW(nullptr, L"open", g_recDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
    else if (id == B_STEPM || id == B_STEPP) { const int n = (int)(sizeof(STEPS) / sizeof(STEPS[0])); int i = 0; while (i < n - 1 && STEPS[i] < g_step) i++; if (id == B_STEPM) { if (i > 0) g_step = STEPS[i - 1]; } else if (STEPS[i] <= g_step) { if (i < n - 1) g_step = STEPS[i + 1]; } else g_step = STEPS[i]; }
    else if (id >= B_RATE && id < B_RATE + 7) { g_rateBand = 0; g_rateCode = RATE_CODES[id - B_RATE]; if (g_running) startAll(); std::fill(g_wf.begin(), g_wf.end(), 0); }
    else if (id >= B_BAND && id < B_BAND + (int)g_bands.size()) setBandIdx(id - B_BAND);
}
#include "remote.inc"
static void sliderSetFromX(int i, int x, int y = 0) { Sld& s = g_slds[i];
    if (s.style == 9) { double t = clampf((double)(x - (s.r.left + 49)) / (s.r.right - s.r.left - 54), 0, 1); s.set(s.mn + t * (s.mx - s.mn)); return; } int lw = (s.style == 2 || s.style == 3) ? 4 : (s.style == 4 ? 36 : 92), vw = (s.style == 2 || s.style == 3) ? 4 : (s.style == 4 ? sldVw4() : 44); int tx1 = s.r.left + lw, tx2 = s.r.right - vw; double t = clampf((double)(x - tx1) / (tx2 - tx1), 0, 1); s.set(s.mn + t * (s.mx - s.mn)); }
static void digitStepRow(const RECT& row, bool tune, int x, int y, int dir) {
    int xs[12]; wchar_t dg[12]; int fi, nd; double base = tune ? g_rxHz : g_lo; freqDigits(base, row, xs, dg, &fi, &nd);
    int pos = -1; for (int i = fi; i < nd; i++) if (x >= xs[i] && x < xs[i] + digW(nd)) { pos = i; break; }
    if (pos < 0) return; (void)y;
    double st = pow(10.0, nd - 1 - pos);
    if (tune) userTune((floor(g_rxHz / st + 1e-9) + dir) * st);      // le chiffre change, ceux de poids plus faible passent a zero
    else if (!g_ifMode) setLo(g_lo + dir * st);
}
// bords du filtre dans l'affichage audio (glisser avec le bouton gauche)
static int afEdgeAt(int x) {
    int md = g_rx.mode.load(); int W_ = R_afSpec.right - R_afSpec.left; double lo = isSsb(md) ? g_rx.bwLo.load() : 0, hi = g_rx.bwHi.load();
    int xl = R_afSpec.left + (int)(lo / afSpan() * W_), xh = R_afSpec.left + (int)(hi / afSpan() * W_);
    if (isSsb(md) && abs(x - xl) < 7) return 6; if (abs(x - xh) < 7) return 7; return 0;
}

#include "keys.inc"
// 1.35 : bande passante envoyee par SDRLink (WM_COPYDATA, dwData 'SDBW', texte "cle largeurHz", cle = ssb cw digi am fm).
// Seuls les bords du filtre changent (memes atomiques que les traits jaunes tires a la souris) : aucun calcul ni tampon
// ajoute sur le chemin du son, l'ordre du filtre ne change pas. Applique au(x) mode(s) du groupe, meme s'il n'est pas
// le mode en cours (le changement de mode du poste peut arriver apres). Retour 1 = applique.
static DWORD g_bwSaveAt = 0;   // 1.39 : enregistrement des reglages demande par extBandwidth (0 = rien)
static unsigned g_bwSaveMask = 0;   // 1.39 : modes dont la largeur est a ecrire (bit = mode)
static LRESULT extBandwidth(const COPYDATASTRUCT* cd) {
    if (!cd || cd->dwData != 0x53444257 || !cd->lpData || cd->cbData < 4 || cd->cbData > 64 || g_inSet) return 0;
    std::string s((const char*)cd->lpData, cd->cbData); size_t sp = s.find(' '); if (sp == std::string::npos) return 0;
    std::string k = s.substr(0, sp); double hz = atof(s.c_str() + sp + 1); if (hz < 50 || hz > 15000) return 0;
    int ms[2] = { -1, -1 };
    if (k == "ssb") { ms[0] = M_LSB; ms[1] = M_USB; } else if (k == "cw") ms[0] = M_CW; else if (k == "digi") ms[0] = M_DIG;
    else if (k == "am") { ms[0] = M_AM; ms[1] = M_SAM; } else if (k == "fm") { if (g_wfm) return 0; ms[0] = M_FM; } else return 0;
    int cur = g_rx.mode.load(); bool hit = false, changed = false;
    for (int md : ms) {
        if (md < 0) continue; double lo = g_lohi[md][0], hi = g_lohi[md][1];
        if (md == M_CW) { double p = (lo + hi) / 2; lo = std::max(0.0, p - hz / 2); hi = p + hz / 2; }
        else if (isSsb(md)) { hi = lo + hz; }
        else { lo = 0; hi = hz / 2; }
        if (g_lohi[md][0] != (float)lo || g_lohi[md][1] != (float)hi) changed = true;
        if (g_lohi[md][0] != (float)lo || g_lohi[md][1] != (float)hi) g_bwSaveMask |= 1u << md;
        g_lohi[md][0] = (float)lo; g_lohi[md][1] = (float)hi; if (md == cur) { g_rx.bwLo = (float)lo; g_rx.bwHi = (float)hi; } hit = true;
    }
    if (changed) g_bwSaveAt = GetTickCount() + 2000;   // 1.39 : enregistrement differe et seulement si la largeur change (saveSettings peut prendre ~2 s : SDRLink attendait et renvoyait en boucle)
    return hit ? 1 : 0;
}
// 1.39 : Mute partage avec SDRLink (WM_COPYDATA, dwData 'SDMU', texte "1" couper, "0" retablir, "?" demander).
// Meme effet que la touche Mute (mode exclusif : carte son rendue). Retour 1 = son actif, 2 = coupe (0 = version anterieure).
static LRESULT extMute(const COPYDATASTRUCT* cd) {
    if (!cd || cd->dwData != 0x53444D55 || !cd->lpData || cd->cbData < 1 || cd->cbData > 8) return 0;
    char c = ((const char*)cd->lpData)[0];
    if ((c == '1' || c == '0') && g_rx.mute.load() != (c == '1')) { g_rx.mute = c == '1'; audioSyncMute(); logEv(c == '1' ? L"Mute : coupe par SDRLink" : L"Mute : retabli par SDRLink"); }
    return g_rx.mute.load() ? 2 : 1;
}
static void agcAutoForm() {   // 1.53 : reglages de l AGC (clic droit sur la touche AGC, sur Auto ou la ligne AGC Thresh.) : vitesses par groupe de modes et choix de la vitesse par mode
    static const int GM[5] = { M_USB, M_CW, M_DIG, M_AM, M_FM }; static const wchar_t* GN[5] = { L"USB/LSB", L"CW", L"DIG", L"AM/SAM", L"FM" };   // USB = LSB, AM = SAM
    auto grpOf = [](int m) { return m <= M_USB ? 0 : m == M_CW ? 1 : m == M_DIG ? 2 : m <= M_SAM ? 3 : 4; };
    int md = GM[grpOf(g_rx.mode.load())], mSel = grpOf(md); int use = g_rx.agcAuto.load() ? 1 : 0; double thr = g_rx.agcThreshDb.load(), snr = g_rx.agcSnrDb.load(), smo = g_rx.agcAutoSmooth.load(), t[3][3], all[M_COUNT][3][3]; bool fz = g_agcTxFreeze;
    for (int m = 0; m < M_COUNT; m++) for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) all[m][l][k] = g_agcT[m][l][k];
    for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) t[l][k] = all[md][l][k];
    bool sel[5][3] = {}; for (int g = 0; g < 5; g++) { int v = g_agcModeSpd[GM[g]]; sel[g][(v >= 1 && v <= 3 ? v : 2) - 1] = true; }
    std::vector<std::wstring> modes(GN, GN + 5);
    std::vector<FormField> F = { FormField::Combo(L"AGC utilisée", &use, { L"Manuelle (bouton Auto éteint)", L"Auto (bouton Auto allumé : le seuil suit le bruit de fond)" }),
        FormField::Num(L"Seuil de l'AGC manuelle", &thr, -130, -20, L"dBFS"), FormField::Num(L"Signal/Noise de l'AGC Auto", &snr, 6, 60, L"dB"), FormField::Num(L"Lissage du seuil de l'AGC Auto", &smo, 0.2, 15, L"s"),
        FormField::Check(L"Figer l'AGC pendant l'émission (pas de saut de bruit au retour en réception)", &fz),
        FormField::Section(L"Vitesses de l'AGC"), FormField::Combo(L"Mode à régler", &mSel, modes) };
    F.back().change = [&] { for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) { all[md][l][k] = t[l][k]; t[l][k] = all[GM[mSel]][l][k]; } md = GM[mSel]; };   // changement de mode : on garde les valeurs saisies et on affiche celles du mode choisi
    static const wchar_t* LV[3] = { L"Rapide", L"Moyen", L"Lent" };
    for (int l = 0; l < 3; l++) {
        FormField a = FormField::Num(W(trw(L"%s : attaque").c_str(), trw(LV[l]).c_str()), &t[l][0], 0.1, 500, L"ms"); a.px = 0; a.lw = 140; a.cw = 56; F.push_back(a);
        FormField d = FormField::Num(L"décroissance", &t[l][1], 1, 10000, L"ms"); d.sameRow = true; d.px = 236; d.lw = 98; d.cw = 64; F.push_back(d);
        FormField m = FormField::Num(L"maintien", &t[l][2], 0, 5000, L"ms"); m.sameRow = true; m.px = 440; m.lw = 102; m.cw = 56; F.push_back(m);
    }
    F.push_back(FormField::Section(L"Choix vitesse en fonction du mode"));
    for (int g = 0; g < 5; g++) {
        FormField n = FormField::Label(GN[g]); n.px = 0; n.lw = 150; F.push_back(n);
        for (int l = 0; l < 3; l++) { FormField c = FormField::Check(LV[l], &sel[g][l]); c.sameRow = true; c.px = 180 + l * 140; c.cw = 120;
            c.change = [&sel, g, l] { for (int o = 0; o < 3; o++) sel[g][o] = o == l; }; F.push_back(c); }   // une seule coche par mode (decocher la coche active la garde)
    }
    if (!runForm(g_hwnd, L"AGC", F)) return;
    for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) all[md][l][k] = t[l][k];
    for (int m = 0; m < M_COUNT; m++) for (int l = 0; l < 3; l++) for (int k = 0; k < 3; k++) g_agcT[m][l][k] = (float)all[m][l][k];
    for (int g = 0; g < 5; g++) memcpy(g_agcT[agcPartner(GM[g])], g_agcT[GM[g]], sizeof g_agcT[0]);   // LSB = USB, SAM = AM
    for (int g = 0; g < 5; g++) for (int l = 0; l < 3; l++) if (sel[g][l]) { g_agcModeSpd[GM[g]] = l + 1; g_agcModeSpd[agcPartner(GM[g])] = l + 1; }
    if (g_agcSel != 0) { int cm = g_rx.mode.load(); if (cm >= 0 && cm < M_COUNT) { g_agcSel = g_agcModeSpd[cm]; g_rx.agcMode = g_agcSel; } }   // la touche AGC prend la vitesse choisie pour le mode en cours
    g_rx.agcAuto = use == 1; g_rx.agcThreshDb = (float)thr; g_rx.agcSnrDb = (float)snr; g_rx.agcAutoSmooth = (float)smo; g_agcTxFreeze = fz; pushAgcTab(); saveSettings();
}
static void volAutoForm() {   // 1.61 : reglages du volume auto (clic droit sur la reglette Volume ou sur son bouton Auto)
    int use = g_rx.volAuto.load() ? 1 : 0; double tgt = g_rx.volAutoTgt.load(), tgt0 = tgt, rc = g_rx.volAutoReact.load(), mx = g_rx.volAutoMax.load(), gdb = g_rx.volGateDb.load(); bool snrOn = g_rx.volAutoSnr.load(), gate = g_rx.volGate.load();
    auto outNow = [] { return volOutNowDb(); };
    std::vector<FormField> F = { FormField::Combo(L"Volume utilisé", &use, { L"Manuel (bouton Auto éteint)", L"Auto (bouton Auto allumé : niveau d'écoute constant)" }),
        FormField::Num(L"Niveau d'écoute cible", &tgt, -40, -3, L"dBFS"), FormField::Num(L"Réactivité (1 % très lente, 100 % rapide)", &rc, 1, 100, L"%"), FormField::Num(L"Gain maximal du volume auto", &mx, 0, 40, L"dB") };
    F.push_back(FormField::Live([outNow] { double o = outNow(); return o < -900.0 ? trw(L"Niveau d'écoute actuel : pas encore mesuré (aucun signal au-dessus du bruit)") : W(L"Niveau d'écoute actuel : %.1f dBFS", o); }));   // mis a jour toutes les 300 ms
    F.push_back(FormField::Button(L"Prendre le niveau d'écoute actuel comme cible", [&tgt, outNow] { double o = outNow(); if (o > -900.0) tgt = clampf(std::floor(o * 10.0 + 0.5) / 10.0, -40, -3); return false; }));
    F.back().fit = true;   // bouton a la taille du texte, vert un instant apres le clic   // 1.61 : bouton (la case Niveau d ecoute cible est reecrite)
    F.push_back(FormField::Check(L"Bruit seul (aucun signal) : ne pas remonter le volume", &gate));
    F.push_back(FormField::Num(L"Signal reconnu au-dessus du bruit moyen de", &gdb, 3, 30, L"dB"));
    F.push_back(FormField::Live([] { double n = g_rx.chanNfDb.load(); if (n < -150.0) return trw(L"Bruit moyen : pas encore mesuré"); return W(L"Bande passante : %+.1f dB par rapport au bruit moyen, signal %s", (double)g_rx.sigExcDb.load(), trw(g_rx.sigNow.load() ? L"présent" : L"absent (volume figé)").c_str()); }));
    F.push_back(FormField::Check(L"Gain maximal atteint : abaisser le S/N de l'AGC Auto de 1 dB en 1 dB", &snrOn));
    F.push_back(FormField::Live([] { double a = g_rx.agcSnrAdj.load(); return a > -0.5 ? trw(L"S/N de l'AGC Auto : non abaissé") : W(L"S/N de l'AGC Auto : %.0f dB (abaissé de %.0f dB)", (double)g_rx.agcSnrDb.load() + a, -a); }));
    if (!runForm(g_hwnd, L"Volume auto", F)) return;
    g_rx.volAutoSnr = snrOn; g_rx.volGate = gate; g_rx.volGateDb = (float)clampf(gdb, 3, 30);
    if (use == 1 && !g_rx.volAuto.load()) { if (tgt == tgt0) { volAutoOn(); tgt = g_rx.volAutoTgt.load(); } else g_rx.volAuto = true; }   // cible non retouchee : niveau du moment
    else if (use == 0 && g_rx.volAuto.load()) { g_rx.volume = (float)volShown(); g_rx.volAuto = false; }
    g_rx.volAutoTgt = (float)clampf(tgt, -40, -3); g_rx.volAutoReact = (float)clampf(rc, 1, 100); g_rx.volAutoMax = (float)clampf(mx, 0, 40); saveSettings();
}
static bool g_dlgAgc = false, g_dlgVol = false, g_dlgHelp = false;   // lancement avec /dlg=agc : ouvre ce reglage (captures d ecran)
// 1.64 : cadence d affichage reglable : ce fil demande une image a la fenetre au rythme choisi (minuterie haute resolution, moyenne exacte) ; calculs et son inchanges
// 1.67 : l image suivante n est demandee qu apres un temps libre (au moins 8 ms, 1/4 du temps de dessin) depuis la fin du dernier dessin ou calcul. Sans cela, si le dessin durait plus que l intervalle
// (PC lent, grand ecran, WFM), WM_PAINT passait toujours avant WM_TIMER (spectres figes) et les messages Windows n apparaissaient pas (ils attendent une file vide) alors que la fenetre etait bloquee
static std::atomic<bool> g_paintPosted{false}; static DWORD g_lastPaintT = 0; static std::atomic<double> g_busyEnd{0}, g_idleMs{8};
static DWORD WINAPI paintPacer(LPVOID) {
    HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS); if (!t) t = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    double next = perfNow(), tPost = 0;
    for (;;) { int f = std::max(1, std::min(60, g_fps.load())); next += 1000.0 / f; double now = perfNow(); if (next < now - 250.0) next = now; double w = next - now;
        if (w > 0.5) { LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(w * 10000.0); if (t && SetWaitableTimer(t, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(t, INFINITE); else Sleep((DWORD)w); }
        for (;;) { double rest = g_busyEnd.load() + g_idleMs.load() - perfNow(); if (rest <= 0.5) break; Sleep((DWORD)std::min(50.0, rest + 0.5)); }
        if (g_hwnd && (!g_paintPosted.exchange(true) || perfNow() - tPost > 1000.0)) { tPost = perfNow(); PostMessageW(g_hwnd, WM_APP + 90, 0, 0); } }   // au bout d 1 s sans dessin (fenetre cachee) : nouvelle demande
}
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if ((m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN || m == WM_MBUTTONDOWN || m == WM_LBUTTONDBLCLK) && g_optClosed && GetTickCount() - g_optClosed < 400) { g_optClosed = 0; POINT q = { (LONG)(GET_X_LPARAM(lp) / (g_ui > 0 ? g_ui : 1.0)), (LONG)(GET_Y_LPARAM(lp) / (g_ui > 0 ? g_ui : 1.0)) }; for (auto& b : g_btns) if (b.id == B_OPT && PtInRect(&b.r, q)) return 0; }   // 1.54 : le clic qui ferme la fenetre Options agit sur la fenetre principale (sauf sur le bouton Options lui-meme, qui la rouvrirait)
    if (m == WM_CLOSE) { static int tries = 0; if (!formAnyOpen()) tries = 0; else if (++tries < 40) { formCancelAll(); PostMessageW(h, WM_CLOSE, 0, 0); return 0; } }   // 1.54 : fenetres de reglages ouvertes (non bloquantes) : on les ferme d abord, puis la fenetre principale
    if (g_ui < 1.0 && (m == WM_MOUSEMOVE || m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_LBUTTONDBLCLK || m == WM_RBUTTONDOWN || m == WM_RBUTTONUP || m == WM_MBUTTONDOWN || m == WM_MBUTTONUP))
        lp = (LPARAM)(((WORD)(short)(int)floor(GET_X_LPARAM(lp) / g_ui)) | (((DWORD)(WORD)(short)(int)floor(GET_Y_LPARAM(lp) / g_ui)) << 16));   // souris : coordonnees ramenees a la taille de base
    if (g_fps.load() < 21 && ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_KEYDOWN) && GetTickCount() - g_lastPaintT >= 47 && !IsIconic(h)) InvalidateRect(h, nullptr, FALSE);   // cadence basse : la souris et le clavier gardent une reponse rapide
    switch (m) {
    case WM_CREATE: SetTimer(h, 1, 33, nullptr); { HANDLE pt = CreateThread(nullptr, 0, paintPacer, nullptr, 0, nullptr); if (pt) { SetThreadPriority(pt, THREAD_PRIORITY_ABOVE_NORMAL); CloseHandle(pt); } } return 0;
    case WM_APP + 90: if (!IsIconic(h)) InvalidateRect(h, nullptr, FALSE); else { g_busyEnd = perfNow(); g_paintPosted = false; } return 0;   // sinon libere a la fin du dessin (WM_PAINT)
    case WM_MOVE: trackNorm(h); g_blitFull = true; break;
    case WM_SHOWWINDOW: case WM_DISPLAYCHANGE: case 0x031E: case WM_SETTINGCHANGE: g_blitFull = true; break;   // WM_DWMCOMPOSITIONCHANGED = 0x031E
    case WM_SIZE: { g_blitFull = true; trackNorm(h); int W_ = LOWORD(lp), H_ = HIWORD(lp); if (W_ > 0 && H_ > 0) { MONITORINFO mi_ = { sizeof(mi_) }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi_); double bw = std::max(1100L, mi_.rcMonitor.right - mi_.rcMonitor.left), bh = std::max(690L, mi_.rcMonitor.bottom - mi_.rcMonitor.top); if (g_ess) { bw = 512; bh = 372; } double sc = (g_keepProp || g_ess) ? std::min(1.0, std::min(W_ / bw, H_ / bh)) : 1.0; g_ui = sc; layout((int)ceil(W_ / sc), (int)ceil(H_ / sc)); } return 0; }
    case WM_APP + 42: { std::string* t = (std::string*)lp; if (t) { std::wstring tg = widen(*t); delete t; wchar_t wn[64] = {}; GetPrivateProfileStringW(L"General", L"updWarn", L"", wn, 64, g_ini.c_str());   // 1.62 : echec du remplacement automatique : prevenir une fois par version
          logEv(L"Mise à jour automatique vers " + tg + L" déjà essayée sans succès : pas de nouvel essai");
          if (tg != wn) { WritePrivateProfileStringW(L"General", L"updWarn", tg.c_str(), g_ini.c_str()); std::wstring why; size_t a = g_updRes.find(L'\t'); if (a != std::wstring::npos) { size_t b = g_updRes.find(L'\t', a + 1); if (b != std::wstring::npos) why = g_updRes.substr(b + 1); }
            std::wstring msg = trw(L"La mise à jour automatique vers la version %s n'a pas pu remplacer le programme ; elle ne sera plus retentée automatiquement.") + L"\n\n";
            { wchar_t bb[600]; swprintf(bb, 600, msg.c_str(), tg.c_str()); msg = bb; }
            if (!why.empty()) msg += trw(L"Raison :") + L" " + why + L"\n\n";
            msg += trw(L"Fermez ColibrinanoLink, téléchargez le zip et remplacez les fichiers du dossier du logiciel (vos réglages sont conservés). Le détail est dans le journal de diagnostic.") + L"\n\n" + trw(L"Ouvrir la page de téléchargement ?");
            if (MessageBoxTr(h, msg.c_str(), L"Mise à jour", MB_YESNO | MB_ICONWARNING) == IDYES) ShellExecuteW(h, L"open", (std::wstring(L"https://github.com/") + UPD_REPO + L"/releases/latest").c_str(), nullptr, nullptr, SW_SHOWNORMAL); } }
        return 0; }
    case WM_APP + 41: { std::string* t = (std::string*)lp; if (t) { if (IsWindowEnabled(h) && !g_txOn.load() && !g_recAfOn && !g_updPending) { std::string tg = *t; WritePrivateProfileStringW(L"General", L"updTry", widen(tg).c_str(), g_ini.c_str()); if (updInstall(tg, h)) { g_updPending = true; DestroyWindow(h); } } delete t; } return 0; }
    case WM_APP + 7: { std::wstring* m = (std::wstring*)lp; if (m) { g_status = *m; delete m; } return 0; }
    case WM_COPYDATA: { const COPYDATASTRUCT* cd = (const COPYDATASTRUCT*)lp; return cd && cd->dwData == 0x53444D55 ? extMute(cd) : extBandwidth(cd); }
    case WM_TIMER: {
        const double pT0 = perfNow();
        bandTrack();
        if (g_rateBand && (g_rxHz < g_rateBandLo || g_rxHz > g_rateBandHi)) { g_rateCode = g_rateBand; g_rateBand = 0; if (g_running) { double rx0 = g_rxHz, lo0 = g_lo; startAll(); if (!g_ifMode && g_rxHz != rx0) { if (!g_loLock) setLo(lo0); setRx(rx0); } } std::fill(g_wf.begin(), g_wf.end(), 0); logEv(W(L"Hors bande : cadence %d kHz", ColibriDevice::rateHz(g_rateCode) / 1000)); }   // 1.63 : retour a la cadence de l utilisateur
        { static int bg = 0; static DWORD bt = 0; if (!bg) { bg = -1; bt = GetTickCount(); } if (bg == -1 && GetTickCount() - bt > 5000) { bg = 1; wchar_t e[32] = {}; if (GetEnvironmentVariableW(L"COLIBRI_BANDGO", e, 32)) for (int i = 0; i < (int)g_bands.size(); i++) if (g_bands[i].name == e) { setBandIdx(i); break; } } }   // essai : COLIBRI_BANDGO=11m choisit la bande 5 s apres le lancement
        { static int adj = 0; static DWORD at = 0; DWORD nw = GetTickCount();   // 1.61 : volume auto au gain maximal et voulant plus -> S/N de l AGC Auto abaisse de 1 dB, pause, encore 1 dB... (remonte de meme quand le gain a de la marge)
          if (g_rx.volAuto.load() && g_rx.agcAuto.load() && g_rx.volAutoSnr.load()) {
              double in = g_rx.volInDb.load(), mx = g_rx.volAutoMax.load(), pause = 1000.0 * (0.5 + 4.5 * (100.0 - g_rx.volAutoReact.load()) / 99.0);   // 100 % : 0,5 s entre 2 pas ; 30 % : 3,7 s ; 1 % : 5 s
              int mn = std::min(0, (int)std::ceil(3.0 - g_rx.agcSnrDb.load()));   // S/N jamais sous 3 dB
              if (!g_rx.agcHold.load() && !g_txOn.load() && in > -150.0 && nw - at >= (DWORD)pause && (!g_rx.volGate.load() || g_rx.sigNow.load())) {   /* 1.63 : pas de pas sur le bruit seul */ double want = g_rx.volAutoTgt.load() - in;
                  if (want > mx + 1.0 && g_rx.volAutoDb.load() > mx - 1.0 && adj > mn) { adj--; at = nw; }
                  else if (want < mx - 3.0 && adj < 0) { adj++; at = nw; } }
              if (adj < mn) adj = mn; }
          else adj = 0;
          g_rx.agcSnrAdj = (float)adj; }
        { static int st = 0; static DWORD t0 = 0, tl = 0; if (!st) { wchar_t e[4] = {}; st = GetEnvironmentVariableW(L"COLIBRI_SNRTEST", e, 4) ? 1 : -1; t0 = GetTickCount(); }   // essai : journal snrtest.txt (S/N abaisse) a cote des reglages
          if (st == 1 && GetTickCount() - tl >= 1000 && GetTickCount() - t0 < 40000) { tl = GetTickCount(); std::wstring p = g_ini.substr(0, g_ini.find_last_of(L"\\/") + 1) + L"snrtest.txt"; FILE* f = _wfopen(p.c_str(), L"ab"); if (f) { fprintf(f, "t=%5.1f s  S/N=%.0f adj=%.0f  seuil=%.1f  niveau=%.1f  gain=%.1f / max %.0f  cible %.1f\r\n", (GetTickCount() - t0) / 1000.0, g_rx.agcSnrDb.load(), g_rx.agcSnrAdj.load(), g_rx.agcAutoDb.load(), g_rx.volInDb.load(), g_rx.volAutoDb.load(), g_rx.volAutoMax.load(), g_rx.volAutoTgt.load()); fclose(f); } } }
        { static int vtSt = 0; static DWORD vtT = 0; static double vtBefore = 0; if (!vtSt) { wchar_t e[4] = {}; vtSt = GetEnvironmentVariableW(L"COLIBRI_VOLAUTOTEST", e, 4) ? 1 : -1; vtT = GetTickCount(); }   // essai : passage en volume auto (journal volautotest.txt a cote des reglages)
          if (vtSt == 1 && GetTickCount() - vtT > 6000) { vtSt = 2; vtBefore = volOutNowDb(); doButton(B_VOLAUTO); vtT = GetTickCount(); }
          if (vtSt == 2 && GetTickCount() - vtT > 3000) { vtSt = 3; std::string u = "avant (manuel) : " + std::to_string(vtBefore) + " dBFS\r\ncible prise : " + std::to_string(g_rx.volAutoTgt.load()) + " dBFS\r\n3 s apres (auto) : " + std::to_string(volOutNowDb()) + " dBFS, gain " + std::to_string(g_rx.volAutoDb.load()) + " dB, auto " + std::to_string((int)g_rx.volAuto.load()) + "\r\n";
            std::wstring fn = g_ini.substr(0, g_ini.find_last_of(L"\\/") + 1) + L"volautotest.txt"; FILE* fp = _wfopen(fn.c_str(), L"wb"); if (fp) { fwrite(u.data(), 1, u.size(), fp); fclose(fp); } } }
        { static DWORD dvT = GetTickCount(); if (g_dlgVol && GetTickCount() - dvT > 8000) { g_dlgVol = false; PostMessageW(h, WM_APP + 78, 0, 0); } }   // /dlg=vol : reglages du volume auto apres 8 s (niveau mesure visible)
        { static int btSt = 0; static DWORD btT = 0; if (!btSt) { wchar_t e[4] = {}; btSt = GetEnvironmentVariableW(L"COLIBRI_BANDTEST", e, 4) ? 1 : -1; btT = GetTickCount(); }   // essai : menu des bandes (journal bandtest.txt a cote des reglages)
          if (btSt == 1 && GetTickCount() - btT > 4000) { btSt = 2; std::wstring o; auto st = [&](const wchar_t* k) { o += W(L"%s : %.0f Hz %s\r\n", k, g_rxHz, MODE_W[g_rx.mode.load()]); };
            int i40 = bandIdxOf(7.1e6), i20 = bandIdxOf(14.2e6); st(L"depart"); setBandIdx(i40); st(L"40m (1er)"); userTune(7150000); applyMode(M_CW); st(L"accord 7,150 CW");
            setBandIdx(i20); st(L"20m"); setBandIdx(i40); st(L"40m (retour)"); userTune(7160000); setBandIdx(i40); st(L"40m deja dessus");
            std::wstring fn = g_ini.substr(0, g_ini.find_last_of(L"\\/") + 1) + L"bandtest.txt"; FILE* fp = _wfopen(fn.c_str(), L"wb"); if (fp) { std::string u = narrow(o); fwrite(u.data(), 1, u.size(), fp); fclose(fp); } } }
        if (g_running && !g_baseSet && GetTickCount() - g_runStart > 2500) { g_lostBase = devOverruns(); g_baseSet = true; }
        { static bool gqInit = false, gqDone = false; static DWORD gqT = 0; static wchar_t gq[8] = {}; if (!gqInit) { gqInit = true; GetEnvironmentVariableW(L"COLIBRI_GAINQ", gq, 8); gqT = GetTickCount(); } if (gq[0] && !gqDone && g_running && GetTickCount() - gqT > 10000) { gqDone = true; gainAutoStart(false); } }   // essai : mesure automatique du gain de la bande en cours
        { static bool dgInit = false, dgDone = false; static DWORD dgT = 0; static wchar_t dg[8] = {}; if (!dgInit) { dgInit = true; GetEnvironmentVariableW(L"COLIBRI_DIAG", dg, 8); dgT = GetTickCount(); } if (dg[0] && !dgDone && GetTickCount() - dgT > 6000) { dgDone = true; g_slowOn = true; wchar_t ai[4] = {}; if (GetEnvironmentVariableW(L"COLIBRI_AITEST", ai, 4)) { auto dv = aiList(); if (!dv.empty()) { InTest tt; aiRun(dv[0].id, 2.0, tt); aiLog(tt, dv[0].name); std::wstring rp = aiReport(tt, dv[0].name); logEv(L"report ok"); } } exportDiag(); } }   // essai : exporte le diagnostic
        { static bool ndDone = false; static DWORD ndT = 0; static bool ndOn = false; if (!ndT) { ndT = GetTickCount(); wchar_t e[4] = {}; ndOn = GetEnvironmentVariableW(L"COLIBRI_NOTCHDLG", e, 4) > 0; } if (ndOn && !ndDone && GetTickCount() - ndT > 5000) { ndDone = true; notchWidthDlg(); } }   // essai : ouvre la fenetre de largeur du notch (capture d ecran)
        { static bool ntInit = false; if (!ntInit) { ntInit = true; wchar_t nt[400] = {}; if (GetEnvironmentVariableW(L"COLIBRI_NOTCHTEST", nt, 400)) { g_rx.notchOn = true; { wchar_t nb[16] = {}; if (GetEnvironmentVariableW(L"COLIBRI_NOTCHBW", nb, 16)) g_rx.notchBw = (float)clampf(_wtof(nb), 10, 1000); } for (wchar_t* c = nt; *c;) { wchar_t* e; double v = wcstod(c, &e); if (e == c) break; if (g_notches.size() < 20) g_notches.push_back(v); c = e; while (*c == L',') c++; } pushNotches(); } } }   // essai : notchs pre-places (ex. 1000,1300)
        { static bool fxInit = false; if (!fxInit) { fxInit = true; wchar_t fx[8] = {}; if (GetEnvironmentVariableW(L"COLIBRI_FXON", fx, 8)) { g_rx.nrOn = true; g_rx.anotchOn = true; } } }   // essai : active NR et ANotch au demarrage
        // 1.44 : HamRadioLink injoignable : plus aucun message, la liaison est retentee en silence toutes les 1,5 s
        { static bool vDone = false; static DWORD vT = 0, fT = 0;   // RX888 mk2 en VHF/UHF (essai) : rapport automatique, sans rien demander d'autre a l'utilisateur
          bool vNow = g_source == 2 && g_running && g_rx8.inVhf(), vFail = g_source == 2 && g_running && g_rx8.vhfLog.find("refuse") != std::string::npos;
          if (!vNow) vT = 0; else if (!vT) vT = GetTickCount(); if (!vFail) fT = 0; else if (!fT) fT = GetTickCount();
          if (!vDone && ((vNow && GetTickCount() - vT > 12000) || (vFail && GetTickCount() - fT > 3000))) { vDone = true;
            logEv(W(L"RX888 VHF auto-report: in VHF %d  RX %.1f Hz  LO %.1f Hz  tuner gain idx RF %d VGA %d  ATT %.1f dB  ADC peak %.1f dBFS  noise %.1f dBFS  invert %d", g_rx8.inVhf() ? 1 : 0, g_rxHz, g_lo, g_rx8.vhfRfIdx(), g_rx8.vhfVgaIdx(), g_attDb, 20.0 * log10((double)g_adcPk.load() + 1e-9), noiseNow(), g_rx.invert ? 1 : 0));
            std::wstring fn = exportDiag(true);
            if (!fn.empty() && MessageBoxW(g_hwnd, trw(L"Essai VHF/UHF de la RX888 : le rapport a été enregistré automatiquement.\n\nOui = ouvrir un mail déjà adressé (il suffit de joindre le fichier, déjà sélectionné dans l'explorateur, puis d'envoyer)\nNon = rien d'autre").c_str(), L"RX888 VHF", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
                ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + fn + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
                ShellExecuteW(nullptr, L"open", (L"mailto:f5pbg29@gmail.com?subject=ColibrinanoLink%20RX888%20VHF%20test&body=" + std::wstring(L"Rapport%20joint%20(essai%20VHF%20RX888).%20Ce%20que%20j'ai%20entendu%20%3A%20")).c_str(), nullptr, nullptr, SW_SHOWNORMAL); } } }
        if (g_source != 4) { applyRadioState(); gainAutoTick(); updateBandGain(); } evTick(); memAutoTick(); { double pt = perfNow(); updateSpectrum(); g_perfMs[0] += perfNow() - pt; } volGateTick(); remTick(); g_rx.sShownDb = sMeterShown(); if (g_source != 4) { alignTick(); attAutoTick(); } pttTick(); { static DWORD tAud = 0; DWORD tn = GetTickCount(); if (tn - tAud > 3000) { tAud = tn; g_aud.keepAudible(); } }
        { static bool fa = false, faDone = false; static DWORD faT = 0; if (!fa) { fa = true; wchar_t d[MAX_PATH] = {}; if (GetEnvironmentVariableW(L"COLIBRI_FORMAUDIT", d, MAX_PATH)) { g_formAuditDir = d; CreateDirectoryW(d, nullptr); } faT = GetTickCount(); }   // essai : photographie et controle de toutes les fenetres de reglages, puis fermeture
          if (!g_formAuditDir.empty() && !faDone && GetTickCount() - faT > 6000) { faDone = true; openSettings(); openCalibration(); openFilters(); openSource(); openDevice(); openAudio(); openRx8Load(); agcAutoForm(); volAutoForm(); openSdrCatalog(); openImd(); g_imdTxMode = 1; openImd(); g_imdTxMode = 0; openEq(); openRemoteServer(); openFreqMgr(); { MemItem mi; mi.f = 7074000; mi.mode = g_rx.mode.load(); mi.name = L"Test"; g_mems.push_back(mi); } openMems(); openKeypad(); auditKeypadList(); notchWidthDlg(); { std::string ip; remScanLan(g_hwnd, 7830, ip); remScanLan(g_hwnd, 8073, ip, true); } { COLORREF col = RGB(10, 120, 200); pickColor(g_hwnd, col, RGB(0, 0, 0), L"Couleur"); } menuOptions(200, 100); if (g_optWnd) { auditWindow(g_optWnd, L"MenuOptions"); DestroyWindow(g_optWnd); g_optWnd = nullptr; } auditMain(); PostMessageW(g_hwnd, WM_CLOSE, 0, 0); } }
        { static bool mtInit = false; static DWORD mtT = 0; static wchar_t mt[4] = {}; if (!mtInit) { mtInit = true; GetEnvironmentVariableW(L"COLIBRI_MSGTEST", mt, 4); mtT = GetTickCount(); } if (mt[0] && GetTickCount() - mtT > 13000) { mt[0] = 0; MessageBoxW(g_hwnd, L"Essai de message", L"Essai", MB_OK | MB_ICONINFORMATION); } }   // essai : message de la fenetre principale apres 13 s (avec COLIBRI_OPENSETTINGS=1 : il doit s ouvrir devant les reglages)
        { static bool osInit = false, osOn = false; static DWORD osT = 0; static wchar_t os[8] = {}; if (!osInit) { osInit = true; GetEnvironmentVariableW(L"COLIBRI_OPENSETTINGS", os, 8); { wchar_t ot[8] = {}; if (GetEnvironmentVariableW(L"COLIBRI_OPENTAB", ot, 8)) g_formStartTab = _wtoi(ot); } osT = GetTickCount(); }   // essai : ouvre la fenetre de reglages puis la ferme
          if (os[0] && !osOn && GetTickCount() - osT > 9000) { osOn = true; wchar_t w0 = os[0]; os[0] = 0; osT = GetTickCount(); if (w0 == L'2') openCalibration(); else if (w0 == L'3') { formAtOptions(); openDevice(); } else if (w0 == L'4') openSdrCatalog(); else if (w0 == L'5') openRemoteServer(); else if (w0 == L'7') { std::string ip; remScanLan(g_hwnd, 7830, ip); } else if (w0 == L'8') { std::string ip; remScanLan(g_hwnd, 8073, ip, true); } else if (w0 == L'6') openSource(); else openSettings(); }
          if (osOn && GetTickCount() - osT > 9000) { HWND fw = FindWindowW(L"CLForm", nullptr); if (fw) PostMessageW(fw, WM_CLOSE, 0, 0); osOn = false; } }
        { static wchar_t pk[MAX_PATH] = {}; static bool pkInit = false; static DWORD pkT0 = 0; if (!pkInit) { pkInit = true; GetEnvironmentVariableW(L"COLIBRI_PEAKS", pk, MAX_PATH); pkT0 = GetTickCount(); }
          if (pk[0] && g_running && GetTickCount() - pkT0 > 14000) { dumpPeaks(pk); pk[0] = 0; PostMessageW(h, WM_CLOSE, 0, 0); } }
        { static DWORD lt = 0; DWORD nw = GetTickCount(); if (nw - lt > 700) { lt = nw; std::wstring tt = buildTitle(); static std::wstring last; if (tt != last) { last = tt; SetWindowTextW(h, tt.c_str()); } } }
        { static DWORD t8 = 0; DWORD n8 = GetTickCount(); if (n8 - t8 >= 1000) { t8 = n8; rx8Tick(); } }
        if (g_bwSaveAt && (long)(GetTickCount() - g_bwSaveAt) >= 0 && !g_inSet) {   // 1.39 : seules les cles lo/hi des modes changes (quelques ms) ; saveSettings complet = ~2 s de spectre fige
            g_bwSaveAt = 0; unsigned mk = g_bwSaveMask; g_bwSaveMask = 0;
            for (int m = 0; m < M_COUNT; m++) if ((mk >> m) & 1) { if (m == M_FM && g_wfm) continue;
                WritePrivateProfileStringW(L"General", W(L"lo%d", m).c_str(), W(L"%.4f", (double)g_lohi[m][0]).c_str(), g_ini.c_str());
                WritePrivateProfileStringW(L"General", W(L"hi%d", m).c_str(), W(L"%.4f", (double)g_lohi[m][1]).c_str(), g_ini.c_str()); }
        }
        if (g_running && !devRunning()) { if (g_source == 5) kiwiTick(); else g_status = L"Flux interrompu"; }
        g_perfMs[1] += perfNow() - pT0;
        { static int po = -1; static double pt0 = 0; static FILETIME k0 = {}, u0 = {}; if (po < 0) { wchar_t e[4] = {}; po = GetEnvironmentVariableW(L"COLIBRI_PERF", e, 4) ? 1 : 0; pt0 = perfNow(); }
          if (po == 1 && perfNow() - pt0 >= 5000.0) { double el = perfNow() - pt0; FILETIME a, b, k, u; GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u); auto ft = [](FILETIME f) { return (double)(((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime) / 10000.0; }; double cpu = (k0.dwLowDateTime || u0.dwLowDateTime) ? (ft(k) + ft(u) - ft(k0) - ft(u0)) / el * 100.0 : 0; k0 = k; u0 = u;
            double dsp = g_perfDspUs.exchange(0) / 1000.0; auto pc = [&](double ms) { return ms / el * 100.0; };
            std::string ln = "process " + std::to_string((int)lround(cpu)) + " %  |  minuterie " + std::to_string(pc(g_perfMs[1] - g_perfMs[0])).substr(0, 5) + "  spectre+cascade " + std::to_string(pc(g_perfMs[0])).substr(0, 5) + "  dessin " + std::to_string(pc(g_perfMs[2] - g_perfMs[3] - g_perfMs[4])).substr(0, 5) + "  reduction " + std::to_string(pc(g_perfMs[3])).substr(0, 5) + "  envoi " + std::to_string(pc(g_perfMs[4])).substr(0, 5) + "  dsp " + std::to_string(pc(dsp)).substr(0, 5) + "  (% d un coeur)  images/s " + std::to_string(g_perfMs[5] * 1000.0 / el).substr(0, 4) + "  fenetre " + std::to_string(g_ui).substr(0, 4) + "  [reduction : horiz " + std::to_string(pc(g_perfMs[6])).substr(0, 5) + " vert " + std::to_string(pc(g_perfMs[7])).substr(0, 5) + " ; lignes/image " + std::to_string(g_perfRows[0] / std::max(1.0, g_perfMs[5])).substr(0, 5) + " dont reprises " + std::to_string(g_perfRows[1] / std::max(1.0, g_perfMs[5])).substr(0, 5) + " ; lignes ecran " + std::to_string(g_perfRows[2] / std::max(1.0, g_perfMs[5])).substr(0, 5) + "]\r\n"; for (auto& v : g_perfRows) v = 0; { static const char* NM[10] = { "cascade", "echelle", "spectre", "bas", "cadran", "S-metre", "frequence", "textes", "boutons", "listes+curseurs+AF" }; std::string q = "    dessin :"; for (int i = 0; i < 10; i++) { q += std::string(" ") + NM[i] + " " + std::to_string(pc(g_perfP[i])).substr(0, 4); g_perfP[i] = 0; } ln += q + "  boutons " + std::to_string(g_btns.size()) + "\r\n"; }
            std::wstring fn = g_ini.substr(0, g_ini.find_last_of(L"\\/") + 1) + L"perf.txt"; FILE* fp = _wfopen(fn.c_str(), L"ab"); if (fp) { fwrite(ln.data(), 1, ln.size(), fp); fclose(fp); }
            for (double& v : g_perfMs) v = 0; pt0 = perfNow(); } }
        { const double te = perfNow(); g_busyEnd = te; if (te - pT0 > 20.0) SetTimer(h, 1, 33, nullptr); }   // 1.67 : calcul long : la minuterie repart d ici, il reste toujours un moment libre
        return 0; }
    case WM_SIZING: {   // garde les proportions du plein ecran quand on redimensionne
        if (!g_keepProp) return FALSE;
        RECT* wr = (RECT*)lp; RECT cr, or_; GetClientRect(h, &cr); GetWindowRect(h, &or_);
        int fw = (or_.right - or_.left) - cr.right, fh = (or_.bottom - or_.top) - cr.bottom;
        MONITORINFO mi_ = { sizeof(mi_) }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi_);
        double mw = (double)(mi_.rcMonitor.right - mi_.rcMonitor.left), mh = (double)(mi_.rcMonitor.bottom - mi_.rcMonitor.top); double ar = std::max(mw, mh) / std::max(1.0, std::min(mw, mh));   // toujours en paysage, meme sur un ecran vertical (v1.49)
        int cw = (wr->right - wr->left) - fw, ch = (wr->bottom - wr->top) - fh;
        if (wp == WMSZ_TOP || wp == WMSZ_BOTTOM) { cw = (int)(ch * ar + 0.5); wr->right = wr->left + cw + fw; }
        else { ch = (int)(cw / ar + 0.5); if (wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) wr->top = wr->bottom - ch - fh; else wr->bottom = wr->top + ch + fh; }
        return TRUE; }
    case WM_GETMINMAXINFO: { MINMAXINFO* mi = (MINMAXINFO*)lp; mi->ptMinTrackSize.x = 360; mi->ptMinTrackSize.y = 260; return 0; }
    case WM_SYSCOMMAND: if (g_ess && (wp & 0xFFF0) == SC_MAXIMIZE) return 0; return DefWindowProcW(h, m, wp, lp);   // 1.47 : pas de plein ecran en affichage essentiel (inutile)
    case WM_MOUSELEAVE: g_mx = g_my = -1; return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc); if (ps.rcPaint.left > 0 || ps.rcPaint.top > 0 || ps.rcPaint.right < rc.right || ps.rcPaint.bottom < rc.bottom) g_blitFull = true; if (rc.right > 0 && rc.bottom > 0 && !IsIconic(h)) { double pt = perfNow(); paint(dc, rc.right, rc.bottom); g_perfMs[2] += perfNow() - pt; g_perfMs[5] += 1; g_lastPaintT = GetTickCount(); const double te = perfNow(); g_idleMs = std::max(8.0, std::min(60.0, (te - pt) * 0.25)); g_busyEnd = te; } g_paintPosted = false; EndPaint(h, &ps); return 0; }
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp); POINT pt = { x, y };
        g_mx = x; g_my = y; { static bool tr = false; if (!tr) { TRACKMOUSEEVENT te = { sizeof(te), TME_LEAVE, h, 0 }; TrackMouseEvent(&te); tr = true; } }
        int hb = -1; for (size_t i = 0; i < g_btns.size(); i++) if (PtInRect(&g_btns[i].r, pt)) hb = (int)i; g_hoverBtn = hb;
        if (g_drag == 1) {      // glisser avec le bouton gauche : DEPLACE LE SPECTRE (la vue), sans accorder le poste ; un simple clic (sans glisser) accorde
            if (g_panMoved || abs(x - g_panX0) >= 4) {
            double fs0 = viewFs(), span = fs0 / g_zoom; int Wp = std::max(1, (int)(R_spec.right - R_spec.left));
            if (!g_panMoved) { g_panMoved = true; if (!g_specFixed) { g_specFixed = true; g_status = L"Spectre fixe : la fenêtre ne bouge pas, la fréquence (et le poste) s'y déplacent"; } if (span >= fs0 - 1) g_status = L"Zoom : clic droit + glisser, ou molette + Maj, pour pouvoir déplacer le spectre"; }
            double lim = std::max(0.0, 0.5 * (fs0 - span)); g_viewC = clampf(g_panC0 - (double)(x - g_panX0) / Wp * span, viewHome() - lim, viewHome() + lim);
            }
        }
        else if (g_drag == 2 || g_drag == 3) {
            int md = g_rx.mode.load(); double f = xToFreq(x) - g_rxHz - g_rx.ifShift.load() + cwShift(); double d = (md == M_LSB) ? -f : f;
            if (isSsb(md)) { float lo = g_rx.bwLo.load(), hi = g_rx.bwHi.load(); if (g_drag == 2) lo = (float)clampf(d, 0, hi - 50); else hi = (float)clampf(d, lo + 50, bwMax()); g_lohi[md][0] = lo; g_lohi[md][1] = hi; g_rx.bwLo = lo; g_rx.bwHi = hi; }
            else { g_lohi[md][1] = (float)clampf(fabs(f), 50, bwMax()); g_rx.bwHi = g_lohi[md][1]; }
        }
        else if (g_drag == 5 && g_dragSld >= 0) sliderSetFromX(g_dragSld, x, y);
        else if (g_drag == 8) setSquelchFromDial(x, y);
        else if (g_drag == 11) { double z = clampf(g_zoom0 * pow(2.0, (g_dragY - y) / 90.0), 1.0, 512.0); if (z < 1.001) z = 1.0; if (fabs(z - g_zoom) > 1e-6) { g_zoom = z; g_viewC = (z <= 1.0) ? viewHome() : g_rxHz; } }
        else if (g_drag == 9) { int rfH = R_bot.top - 22; double r = g_swap ? (double)(rfH - y + 10) / rfH : (double)(y - 10) / rfH; g_rfSplit = clampf(r, 0.1, 0.9); layoutAll(); }
        else if (g_drag == 10) { int top = std::min<int>(R_afWf.top, R_afSpec.top), bot = std::max<int>(R_afWf.bottom, R_afSpec.bottom); int avail = bot - top; double r = g_swap ? (double)(bot - y - 9) / avail : (double)(y - top - 9) / avail; g_afSplit = clampf(r, 0.1, 0.9); layoutAll(); }
        else if (g_drag == 13) { if (abs(x - g_rfDownX) > 3) { g_drag = g_rfEdge; if (!isSsb(g_rx.mode.load()) && (g_drag == 2 || g_drag == 3)) g_drag = 3; } }
        else if (g_drag == 12) { if (abs(x - g_afDownX) > 4) { int md1 = g_rx.mode.load(); int W3 = R_afSpec.right - R_afSpec.left; double hz = clampf((double)(g_afDownX - R_afSpec.left) / W3 * afSpan(), 0, 12000); double lo1 = isSsb(md1) ? g_rx.bwLo.load() : 0, hi1 = g_rx.bwHi.load(); g_drag = (isSsb(md1) && fabs(hz - lo1) < fabs(hz - hi1)) ? 6 : 7; } }
        else if (g_drag == 6 || g_drag == 7) { int md = g_rx.mode.load(); int W_ = R_afSpec.right - R_afSpec.left; double hz = clampf((double)(x - R_afSpec.left) / W_ * afSpan(), 0, 12000);
            float lo = g_rx.bwLo.load(), hi = g_rx.bwHi.load(); if (g_drag == 6) lo = (float)clampf(hz, 0, hi - 50); else hi = (float)clampf(hz, isSsb(md) ? lo + 50 : 100, 12000);
            if (!isSsb(md)) lo = 0; g_lohi[md][0] = lo; g_lohi[md][1] = hi; g_rx.bwLo = lo; g_rx.bwHi = hi; }
        return 0; }
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp); POINT pt = { x, y }; SetFocus(h);
        for (auto& d : g_drops) if (PtInRect(&d.r, pt)) { POINT p = { d.r.left, d.r.bottom }; ctsC(h, &p); d.open(p.x, p.y); return 0; }
        for (auto& b : g_btns) if (PtInRect(&b.r, pt)) { if (b.id == B_OPT) { POINT p = { b.r.right, b.r.top }; ctsC(h, &p); menuOptions(p.x, p.y); } else doButton(b.id); return 0; }
        for (size_t i = 0; i < g_slds.size(); i++) { RECT r = g_slds[i].r; if (g_slds[i].vis && !g_slds[i].vis()) continue; if (g_slds[i].style == 0) r.left += 88; if (g_slds[i].style == 4) r.left += 34; if (g_slds[i].style == 9) { r.left += 40; } if (PtInRect(&r, pt)) { g_drag = 5; g_dragSld = (int)i; sliderSetFromX((int)i, x, y); SetCapture(h); return 0; } }
        if (PtInRect(&R_freq, pt)) { digitStepRow(R_freq, true, x, y, (y > (R_freq.top + R_freq.bottom) / 2) ? -1 : +1); return 0; }
        if (PtInRect(&R_loRow, pt)) { digitStepRow(R_loRow, false, x, y, +1); return 0; }
        if (PtInRect(&R_meter, pt)) { g_meterDb = !g_meterDb; return 0; }
        { RECT pb = pepBox(); if (PtInRect(&pb, pt)) { g_sPep = !g_sPep; return 0; } }
        { RECT sb = sqBox(); if (PtInRect(&sb, pt)) { if (g_rx.squelchDb.load() > -199) { g_sqSaved = g_rx.squelchDb.load(); g_rx.squelchDb = -200.f; } else g_rx.squelchDb = g_sqSaved; saveSettings(); return 0; } }
        if (PtInRect(&R_dial, pt)) { g_drag = 8; setSquelchFromDial(x, y); SetCapture(h); return 0; }
        { RECT a = R_scale; InflateRect(&a, 0, 3); if (PtInRect(&a, pt) && (y <= R_scale.top + 4 || y >= R_scale.bottom - 4 || true)) { g_drag = 9; SetCapture(h); return 0; } }
        { RECT a = R_afScale; InflateRect(&a, 0, 3); if (PtInRect(&a, pt)) { g_drag = 10; SetCapture(h); return 0; } }
        if (PtInRect(&R_afSpec, pt) || PtInRect(&R_afWf, pt)) {
            { int mdT = g_rx.mode.load(); if (!g_rx.notchOn.load() && PtInRect(&R_afSpec, pt) && mdT == M_CW) { g_drag = 12; g_afDownX = x; SetCapture(h); return 0; } }   // accord par simple clic partout, meme sur un bord du filtre ou a 10 Hz
            int e = PtInRect(&R_afSpec, pt) ? afEdgeAt(x) : 0; if (e) { g_drag = e; SetCapture(h); return 0; }
            if (!g_rx.notchOn.load() && PtInRect(&R_afSpec, pt) && g_rx.mode.load() == M_CW) { g_drag = 12; g_afDownX = x; SetCapture(h); return 0; }   // CW : simple clic = caler la frequence, clic maintenu (glisse) = bande passante
            if (!g_rx.notchOn.load() && PtInRect(&R_afSpec, pt)) { int md1 = g_rx.mode.load(); int W3 = R_afSpec.right - R_afSpec.left; double hz = clampf((double)(x - R_afSpec.left) / W3 * afSpan(), 0, 12000); double lo1 = isSsb(md1) ? g_rx.bwLo.load() : 0, hi1 = g_rx.bwHi.load();
                bool useLo = isSsb(md1) && fabs(hz - lo1) < fabs(hz - hi1); if (useLo) g_lohi[md1][0] = (float)clampf(hz, 0, hi1 - 50); else g_lohi[md1][1] = (float)clampf(hz, lo1 + 50, 12000);
                g_rx.bwLo = g_lohi[md1][0]; g_rx.bwHi = g_lohi[md1][1]; g_drag = useLo ? 6 : 7; SetCapture(h); return 0; }
            if (g_rx.notchOn.load()) {   // Notch actif : un clic ajoute un notch, un clic sur un notch existant le supprime
                int W2 = R_afSpec.right - R_afSpec.left; double hz = (double)(x - R_afSpec.left) / W2 * afSpan(); double tol = std::max((double)g_rx.notchBw.load() / 2, 1.5 * afSpan() / W2);   /* clic dans la bande coupee = supprime ce notch, ailleurs = en ajoute un */
                int hit = -1; for (size_t k = 0; k < g_notches.size(); k++) if (fabs(g_notches[k] - hz) <= tol && (hit < 0 || fabs(g_notches[k] - hz) < fabs(g_notches[hit] - hz))) hit = (int)k;
                if (hit >= 0) g_notches.erase(g_notches.begin() + hit); else if (g_notches.size() < 20) g_notches.push_back(hz); pushNotches();
            } return 0; }
        if (PtInRect(&R_spec, pt) || PtInRect(&R_wf, pt) || PtInRect(&R_scale, pt)) {
            int md = g_rx.mode.load(); double f1, f2; passband(f1, f2); int x1 = freqToX(f1), x2 = freqToX(f2);
            if (PtInRect(&R_spec, pt) && abs(x - x1) < 6) g_drag = (md == M_LSB) ? 3 : 2;
            else if (PtInRect(&R_spec, pt) && abs(x - x2) < 6) g_drag = (md == M_LSB) ? 2 : 3;
            else g_drag = 1;
            if ((g_drag == 2 || g_drag == 3) && md == M_CW) { g_rfEdge = g_drag; g_rfDownX = x; g_drag = 13; SetCapture(h); return 0; }   // pres d'un bord : simple clic = accord, glisse = bord de la bande passante
            if (!isSsb(md) && (g_drag == 2 || g_drag == 3)) g_drag = 3;
            SetCapture(h); if (g_drag == 1) { g_panX0 = x; g_panC0 = g_viewC; g_panMoved = false; }
        }
        return 0; }
    case WM_APP + 77: agcAutoForm(); return 0;
    case WM_APP + 78: volAutoForm(); return 0;
    case WM_APP + 79: showHelp(); return 0;   // /dlg=help : ouvre l aide (capture d ecran)
    case WM_RBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp); POINT pt = { x, y };
        bool agcHit = false; for (auto& sd : g_slds) if (sd.label == L"AGC Thresh." && PtInRect(&sd.r, pt)) agcHit = true;
        for (auto& b : g_btns) if ((b.id == B_AGCAUTO || b.id == B_AGCCYC) && PtInRect(&b.r, pt)) agcHit = true;   // 1.53 : aussi clic droit sur la touche AGC
        if (agcHit) { agcAutoForm(); return 0; }
        { bool volHit = false; for (auto& sd : g_slds) if (sd.label == L"Volume" && PtInRect(&sd.r, pt)) volHit = true; for (auto& b : g_btns) if (b.id == B_VOLAUTO && PtInRect(&b.r, pt)) volHit = true;
          if (volHit) { volAutoForm(); return 0; } }   // 1.61 : clic droit sur la reglette Volume ou sur son bouton Auto : reglages du volume auto   // clic droit sur la ligne AGC ou sur son bouton Auto : reglages de l AGC Auto (1.53)
        if (g_sldSpecLo >= 0 && g_sldSpecLo < (int)g_slds.size() && PtInRect(&g_slds[g_sldSpecLo].r, pt)) {   // 1.51 : clic droit sur le curseur gauche de Spectrum : reglage auto du bruit
            HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | (g_noiseAuto ? MF_CHECKED : 0), 2401, trw(L"Réglage auto Bruit").c_str());
            POINT p = { g_slds[g_sldSpecLo].r.left, g_slds[g_sldSpecLo].r.bottom }; ctsC(h, &p);
            if (popupAt(mn, p.x, p.y) == 2401) { g_noiseAuto = !g_noiseAuto; saveSettings(); g_status = trw(g_noiseAuto ? L"Réglage auto Bruit : fond de bruit en bas du spectre et de la cascade" : L"Réglage auto Bruit coupé"); }
            return 0; }
        if (g_sldSpecLo >= 0 && g_sldSpecLo + 1 < (int)g_slds.size() && PtInRect(&g_slds[g_sldSpecLo + 1].r, pt)) {   // 1.51 : clic droit sur le curseur droit de Spectrum : reglage auto Max
            HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | (g_maxAuto ? MF_CHECKED : 0), 2402, trw(L"Réglage auto Max").c_str());
            POINT p = { g_slds[g_sldSpecLo + 1].r.left, g_slds[g_sldSpecLo + 1].r.bottom }; ctsC(h, &p);
            if (popupAt(mn, p.x, p.y) == 2402) { g_maxAuto = !g_maxAuto; saveSettings(); g_status = trw(g_maxAuto ? L"Réglage auto Max : le plus fort signal reste dans le spectre avec une marge" : L"Réglage auto Max coupé"); }
            return 0; }
        for (auto& b : g_btns) if (b.id == B_PTT && PtInRect(&b.r, pt)) { POINT p = { b.r.left, b.r.bottom }; ctsC(h, &p); pttMenu(p.x, p.y); return 0; }
        for (auto& b : g_btns) if (b.id == B_SYNC && PtInRect(&b.r, pt)) { POINT p = { b.r.left, b.r.bottom }; ctsC(h, &p); syncMenu(p.x, p.y); return 0; }
        for (auto& b : g_btns) if (b.id == B_MODE + M_CW && PtInRect(&b.r, pt)) {   // clic droit sur CW : hauteur du son CW (centre du filtre), 800 Hz par defaut
            double pit = (g_lohi[M_CW][0] + g_lohi[M_CW][1]) / 2, wid = g_lohi[M_CW][1] - g_lohi[M_CW][0];
            pit = g_cwPitch; (void)wid;
            if (promptNum(L"CW", L"Hauteur du son CW (tonalité)", pit, L"Hz")) { pit = clampf(pit, 200, 2000); g_cwPitch = pit; auto cen = [&](float* b) { double w = b[1] - b[0], lo = pit - w / 2; if (lo < 0) lo = 0; b[0] = (float)lo; b[1] = (float)(lo + w); }; cen(g_lohi[M_CW]); for (int i = 0; i < 4; i++) cen(g_fpre[M_CW][i]); if (g_userBw[M_CW][1] > 0) cen(g_userBw[M_CW]); if (g_rx.mode.load() == M_CW) { g_rx.bwLo = g_lohi[M_CW][0]; g_rx.bwHi = g_lohi[M_CW][1]; g_rx.offsetHz = g_rxHz - g_lo - cwShift(); } saveSettings(); g_status = W(L"Hauteur du son CW : %.0f Hz", pit); }
            return 0; }
        for (auto& b : g_btns) if (b.id == B_RECDIR && PtInRect(&b.r, pt)) {
            BROWSEINFOW bi = {}; bi.hwndOwner = h; const std::wstring bt = trw(L"Dossier des enregistrements"); bi.lpszTitle = bt.c_str(); bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE; PIDLIST_ABSOLUTE pid = SHBrowseForFolderW(&bi);
            if (pid) { wchar_t pth[MAX_PATH] = {}; if (SHGetPathFromIDListW(pid, pth)) { g_recDir = pth; saveSettings(); g_status = trw(L"Dossier des enregistrements : ") + g_recDir; } CoTaskMemFree(pid); } return 0; }
        for (auto& b : g_btns) if ((b.id == B_NR || b.id == B_ANOTCH) && PtInRect(&b.r, pt)) {      // clic droit : type (avec le delai ajoute) et niveau, comme SDRLink
            bool nr = b.id == B_NR; int& ty = nr ? g_nrType : g_dnfType; int& lv = nr ? g_nrLevel : g_dnfLevel; const wchar_t* const* names = nr ? NR_TYPE_NAMES : DNF_TYPE_NAMES;
            HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | MF_GRAYED, 0, nr ? L"Réduction de bruit (NR) : type et délai ajouté" : L"Notch automatique (ANotch) : type et délai ajouté"); AppendMenuW(mn, MF_SEPARATOR, 0, nullptr);
            const int nT = nr ? NR_TYPES : DNF_TYPES; for (int i = 0; i < nT; i++) AppendMenuW(mn, MF_STRING | (i == ty ? MF_CHECKED : 0), 2100 + i, names[i]);
            AppendMenuW(mn, MF_SEPARATOR, 0, nullptr); AppendMenuW(mn, MF_STRING | MF_GRAYED, 0, nr ? L"Niveau (types 1 à 4)" : L"Niveau (types 1 à 3)");
            for (int i = 1; i <= 10; i++) AppendMenuW(mn, MF_STRING | (i == lv ? MF_CHECKED : 0), 2200 + i, W(L"Niveau %d", i).c_str());   // 1.69 : niveaux 1 a 10 dans la meme colonne
            int c = popupUp(mn, h, b.r);
            if (c >= 2100 && c < 2100 + nT) { ty = c - 2100; applyFx(); g_status = std::wstring(nr ? L"NR : " : L"ANotch : ") + trw(names[ty]); if (nr && g_rx.nrOn.load()) dspSelUpdate(1, true); if (!nr && g_rx.anotchOn.load()) dspSelUpdate(4, ty != 0); saveSettings(); }
            else if (c > 2200 && c <= 2210) { lv = c - 2200; applyFx(); saveSettings(); }
            return 0; }
        for (auto& b : g_btns) if (b.id == B_NOTCH && PtInRect(&b.r, pt)) {      // clic droit sur Notch : supprimer les notchs manuels / largeur de rejection (la suppression garde la largeur)
            HMENU mn = CreatePopupMenu(); AppendMenuW(mn, MF_STRING | (g_notches.empty() ? MF_GRAYED : 0), 2301, trw(L"Supprimer les notchs manuels").c_str()); AppendMenuW(mn, MF_STRING, 2302, W(L"Largeur de rejection (%.0f Hz)…", (double)g_rx.notchBw.load()).c_str());
            POINT p = { b.r.left, b.r.bottom }; ctsC(h, &p); int c = popupAt(mn, p.x, p.y);
            if (c == 2301) { g_notches.clear(); pushNotches(); g_status = trw(L"Notchs manuels effacés"); }
            else if (c == 2302) { if (!g_rx.notchOn.load()) g_rx.notchOn = true; notchWidthDlg(); g_status = W(L"Largeur des notchs : %.0f Hz", (double)g_rx.notchBw.load()); }
            return 0; }
        if (PtInRect(&R_afSpec, pt) && g_rx.notchOn.load()) { double bw = g_rx.notchBw.load(); if (promptNum(L"Notch", L"Largeur des notchs", bw, L"Hz")) g_rx.notchBw = (float)clampf(bw, 10, 1000); return 0; }
        if (PtInRect(&R_freq, pt)) { openKeypad(); return 0; }      // clic droit sur la frequence : clavier
        if (PtInRect(&R_spec, pt) || PtInRect(&R_wf, pt) || PtInRect(&R_scale, pt)) { g_drag = 11; g_dragY = y; g_zoom0 = g_zoom; SetCapture(h); }   // clic droit maintenu : zoom (haut = agrandir, bas = reduire)
        return 0; }
    case WM_MBUTTONDOWN: { int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp); POINT pt = { x, y };
        if (PtInRect(&R_freq, pt)) { digitStepRow(R_freq, true, x, y, -1); return 0; } if (PtInRect(&R_loRow, pt)) { digitStepRow(R_loRow, false, x, y, -1); return 0; }
        return 0; }   // clic milieu ailleurs : rien (le decalage de FI n'existe plus)
    case WM_LBUTTONUP: case WM_RBUTTONUP: if (g_drag) { bool tuneDrag = g_drag == 1; int xr = GET_X_LPARAM(lp); if (g_drag == 13 && m == WM_LBUTTONUP) userTune(clickFreq(xToFreq(xr))); if (g_drag == 12 && m == WM_LBUTTONUP) { int W3 = R_afSpec.right - R_afSpec.left; double a = (double)(g_afDownX - R_afSpec.left) / W3 * afSpan(), d = a - cwShift() /* la frequence affichee devient celle du signal clique ; en CW la porteuse tombe a la tonalite */; userTune(g_rx.mode.load() == M_LSB ? g_rxHz - d : g_rxHz + d); } g_drag = 0; g_dragSld = -1; ReleaseCapture(); if (tuneDrag && !g_panMoved && m == WM_LBUTTONUP) userTune(clickFreq(xToFreq(xr))); g_panMoved = false; } return 0;
    case WM_MOUSEWHEEL: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ScreenToClient(h, &pt); pt.x = (LONG)(pt.x / g_ui); pt.y = (LONG)(pt.y / g_ui); int d = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1;
        if (PtInRect(&R_freq, pt)) { digitStepRow(R_freq, true, pt.x, pt.y, d); return 0; }
        if (PtInRect(&R_loRow, pt)) { digitStepRow(R_loRow, false, pt.x, pt.y, d); return 0; }
        if (PtInRect(&R_afSpec, pt) && g_rx.notchOn.load()) { double bw = g_rx.notchBw.load(); bw = clampf(d > 0 ? bw * 1.25 : bw / 1.25, 10, 1000); g_rx.notchBw = (float)bw; g_status = W(L"Largeur des notchs : %.0f Hz", bw); return 0; }
        if (PtInRect(&R_meter, pt) || PtInRect(&R_dial, pt)) return 0;   // le niveau S9 ne se regle que dans Calibration
        for (size_t i = 0; i < g_slds.size(); i++) if ((!g_slds[i].vis || g_slds[i].vis()) && PtInRect(&g_slds[i].r, pt)) { Sld& s = g_slds[i]; s.set(clampf(s.get() + d * (s.style == 4 ? (g_source == 1 ? 37.5 / spLnaMax() : 0.5) : (s.mx - s.mn) / 200.0), s.mn, s.mx)); return 0; }
        if (!(PtInRect(&R_wf, pt) || PtInRect(&R_scale, pt) || PtInRect(&R_spec, pt))) return 0;
        if (GetKeyState(VK_SHIFT) & 0x8000) { if (d > 0 && g_zoom < 512) { g_zoom *= 2; g_viewC = g_rxHz; } else if (d < 0 && g_zoom > 1) { g_zoom = std::max(1.0, g_zoom / 2); g_viewC = (g_zoom == 1) ? viewHome() : g_rxHz; } return 0; }
        if (wideOn() && !(GetKeyState(VK_CONTROL) & 0x8000)) {   // mode large bande : la molette sur le spectre zoome autour du pointeur (Ctrl + molette = accord)
            int Wp = std::max(1, (int)(R_spec.right - R_spec.left)); double fp = xToFreq(pt.x), fs0 = viewFs(); double nz = d > 0 ? std::min(512.0, g_zoom * 2) : std::max(1.0, g_zoom / 2); double span = fs0 / nz, lim = std::max(0.0, 0.5 * (fs0 - span)); double rel = (double)(pt.x - R_spec.left) / Wp; g_zoom = nz; g_viewC = nz <= 1.0 ? viewHome() : clampf(fp - (rel - 0.5) * span, viewHome() - lim, viewHome() + lim); return 0;
        }
        if (g_wheelInv != (g_wheelRev ? 1 : 0)) d = -d;
        if (g_wheelMode == 1 && !g_ifMode) setLo(g_lo + d * stepHz()); else if (g_wheelMode == 2) { if (d > 0 && g_zoom < 512) { g_zoom *= 2; g_viewC = g_rxHz; } else if (d < 0 && g_zoom > 1) { g_zoom = std::max(1.0, g_zoom / 2); g_viewC = (g_zoom == 1) ? viewHome() : g_rxHz; } } else userTune(stepFreq(g_rxHz, d));
        return 0; }
    case WM_KEYDOWN: return 0;   // aucun raccourci clavier
    case WM_SYSKEYDOWN: break;
    case WM_CLOSE:
        if (g_recAfOn) {
            int r = MessageBoxW(h, L"Un enregistrement est en cours.\nEnregistrer le QSO avant de fermer ?\n\nOui = enregistrer (MP3), Non = abandonner l'enregistrement, Annuler = rester.", L"ColibrinanoLink", MB_YESNOCANCEL | MB_ICONQUESTION);
            if (r == IDCANCEL) return 0;
            g_rx.recAf = nullptr; Sleep(30); std::wstring wav = g_recAf.path(); g_recAf.close(); g_recAfOn = false;
            if (r == IDYES) { std::wstring mp3 = wav.substr(0, wav.size() - 3) + L"mp3"; if (wavToMp3(wav, mp3, 48000, 1)) DeleteFileW(wav.c_str()); }
            else DeleteFileW(wav.c_str());
        }
        DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); imdTxAbort(); if (!g_noSave) saveSettings(); if (g_pttByBtn && g_txOn.load()) { g_pttReq = 0; for (int i = 0; i < 20 && g_pttReq.load() >= 0; i++) Sleep(50); Sleep(150); }   // par securite : retour en reception si on emettait avec ce bouton
    remShutdown(); g_hrlRun = false; rigs::rigctldStop(); stopAll(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR cmdLine, int nShow) {
    g_demoRx8 = cmdLine && (wcsstr(cmdLine, L"/demo") || wcsstr(cmdLine, L"--demo")); g_dlgAgc = cmdLine && wcsstr(cmdLine, L"/dlg=agc"); g_dlgVol = cmdLine && wcsstr(cmdLine, L"/dlg=vol"); g_dlgHelp = cmdLine && wcsstr(cmdLine, L"/dlg=help");
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring p = exe; p = p.substr(0, p.find_last_of(L"\\/") + 1); SetCurrentDirectoryW(p.c_str());
    ULONG_PTR gdiTok = 0; gp::GdiplusStartupInput gsi; gp::GdiplusStartup(&gdiTok, &gsi, nullptr);
    g_status = L"Arrêtée"; ensureDirs(); loadCalibration(); initTables(); buildPalette(); loadSettings(); applyFft(); applyAfFft();
    auto mk = [&](int h_, int w, const wchar_t* f) { LOGFONTW l = {}; l.lfHeight = -h_; l.lfWeight = w; wcscpy_s(l.lfFaceName, f); l.lfQuality = CLEARTYPE_QUALITY; return CreateFontIndirectW(&l); };
    fSmall = mk(13, FW_SEMIBOLD, L"Segoe UI"); fTiny = mk(12, FW_NORMAL, L"Segoe UI"); fMed = mk(17, FW_SEMIBOLD, L"Segoe UI"); fFreq = mk(36, FW_BOLD, L"Segoe UI"); fFreq9 = mk(32, FW_BOLD, L"Segoe UI"); fFreq10 = mk(29, FW_BOLD, L"Segoe UI"); fFreq11 = mk(26, FW_BOLD, L"Segoe UI"); fBig = mk(31, FW_SEMIBOLD, L"Segoe UI"); fStamp = mk(12, FW_NORMAL, L"Consolas"); fDial = mk(10, FW_SEMIBOLD, L"Segoe UI");
    WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.lpszClassName = L"ColibrinanoLinkWnd"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.hIcon = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0); if (!wc.hIcon) wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    RegisterClassW(&wc);
    auto gi = [&](const wchar_t* k, int d) { return (int)GetPrivateProfileIntW(L"General", k, d, g_ini.c_str()); };
    int wx = gi(L"winX", CW_USEDEFAULT), wy = gi(L"winY", CW_USEDEFAULT), ww = gi(L"winW", 1400), wh = gi(L"winH", 900); if (ww < 360) ww = 1400; if (wh < 260) wh = 900;
    if (wx != CW_USEDEFAULT) fitOnScreen(wx, wy, ww, wh);   // 1.64 : meme ecran qu a la fermeture ; ecran disparu : ecran principal, fenetre centree
    g_hwnd = CreateWindowW(wc.lpszClassName, APP_TITLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE, wx, wy, ww, wh, nullptr, nullptr, hi, nullptr);
    { const bool ess0 = gi(L"ess", 0) != 0, zm0 = gi(L"zoomed", 0) != 0, fu0 = gi(L"fullScr", 0) != 0; trackNorm(g_hwnd);   // 1.64 : rouverte de la meme facon (normale, agrandie, plein ecran ou essentielle)
      if (ess0) { ShowWindow(g_hwnd, nShow); essSet(true, gi(L"essX", INT_MIN), gi(L"essY", INT_MIN)); g_essWasZoomed = zm0; g_essWasFull = fu0; }   // 1.42 : affichage essentiel retrouve au lancement
      else { ShowWindow(g_hwnd, zm0 ? SW_SHOWMAXIMIZED : nShow); if (fu0) toggleFull(); } }
    if (g_dlgHelp) PostMessageW(g_hwnd, WM_APP + 79, 0, 0);
    if (g_dlgAgc) PostMessageW(g_hwnd, WM_APP + 77, 0, 0);   // 1.42 : affichage essentiel retrouve au lancement
    ChangeWindowMessageFilterEx(g_hwnd, WM_COPYDATA, MSGFLT_ALLOW, nullptr);   // 1.35 : bande passante de SDRLink, meme si l'un des deux tourne en administrateur
    g_hrlThr = CreateThread(nullptr, 0, hrlProc, nullptr, 0, nullptr);
    CreateThread(nullptr, 0, rigProc, nullptr, 0, nullptr); if (g_rigAuto && g_rigIf > 0 && g_source != 4) rigConnect();   // connexion automatique au demarrage (autre interface que HamRadioLink)
    remInit();   // 1.42 : fil du serveur distant (il n ecoute que si le serveur est active)
    updReadResult(); if (g_autoUpd) CreateThread(nullptr, 0, updAutoProc, nullptr, 0, nullptr);   // 1.62 : avant startAll (une fenetre d erreur de la source ne bloque plus la verification)
    startAll();
    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    gp::GdiplusShutdown(gdiTok);
    return 0;
}




