// ColibrinanoLink - journal d'evenements, detection USB (sans ouvrir aucun peripherique), export de diagnostic, liste des recepteurs SDR connus.
// Inclus par main.cpp. Rien ici ne touche au chemin de reception de la ColibriNANO : aucun peripherique n'est ouvert (SetupAPI ne fait que lire la liste).
#include <setupapi.h>
#include "aincap.h"
#pragma comment(lib, "setupapi.lib")

static std::mutex g_evMu; static std::vector<std::wstring> g_ev;
static void logEv(const std::wstring& m) {
    SYSTEMTIME st; GetLocalTime(&st); std::wstring t = W(L"%02d:%02d:%02d  ", st.wHour, st.wMinute, st.wSecond) + m;
    std::lock_guard<std::mutex> l(g_evMu); g_ev.push_back(t); if (g_ev.size() > 500) g_ev.erase(g_ev.begin(), g_ev.begin() + 100);
}
static void evTick() { static std::wstring last; if (g_status != last) { last = g_status; if (!last.empty()) logEv(last); } }   // chaque message d'etat est garde dans le journal

struct UsbDev { std::wstring id, desc, mfg, svc; unsigned vid = 0, pid = 0; };
static std::wstring devProp(HDEVINFO h, SP_DEVINFO_DATA& d, DWORD prop) { wchar_t b[300] = {}; DWORD ty = 0, n = 0; if (SetupDiGetDeviceRegistryPropertyW(h, &d, prop, &ty, (PBYTE)b, sizeof b - 2, &n)) return b; return L""; }
static std::vector<UsbDev> usbEnum() {      // liste des peripheriques USB presents (lecture seule : aucun n'est ouvert)
    std::vector<UsbDev> v; HDEVINFO h = SetupDiGetClassDevsW(nullptr, L"USB", nullptr, DIGCF_PRESENT | DIGCF_ALLCLASSES); if (h == INVALID_HANDLE_VALUE) return v;
    for (DWORD i = 0;; i++) {
        SP_DEVINFO_DATA d = {}; d.cbSize = sizeof d; if (!SetupDiEnumDeviceInfo(h, i, &d)) break;
        wchar_t id[400] = {}; if (!SetupDiGetDeviceInstanceIdW(h, &d, id, 400, nullptr)) continue;
        UsbDev u; u.id = id; u.desc = devProp(h, d, SPDRP_FRIENDLYNAME); if (u.desc.empty()) u.desc = devProp(h, d, SPDRP_DEVICEDESC); u.mfg = devProp(h, d, SPDRP_MFG); u.svc = devProp(h, d, SPDRP_SERVICE);
        std::wstring up = u.id; for (auto& c : up) c = towupper(c); size_t a = up.find(L"VID_"), b = up.find(L"PID_"); if (a != std::wstring::npos) u.vid = (unsigned)wcstoul(up.c_str() + a + 4, nullptr, 16); if (b != std::wstring::npos) u.pid = (unsigned)wcstoul(up.c_str() + b + 4, nullptr, 16);
        v.push_back(u);
    }
    SetupDiDestroyDeviceInfoList(h); return v;
}
static bool vpMatch(unsigned p0, unsigned p1, unsigned vid, unsigned pid) { return p0 && p0 == vid && (p1 == pid || (p1 == 0xFFFF && pid != 0x2500)); }   // 0xFFFF = tout produit de ce fabricant (SDRplay : toute la famille officielle, hors MSi2500 1DF7:2500)
static bool usbHas(const std::vector<UsbDev>& v, unsigned vid, unsigned pid) { for (auto& u : v) if (vpMatch(vid, pid, u.vid, u.pid)) return true; return false; }
static std::wstring readTextFile(const std::wstring& p, size_t maxBytes = 70000) {
    FILE* f = _wfopen(p.c_str(), L"rb"); if (!f) return L""; std::string b; char buf[4096]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0 && b.size() < maxBytes) b.append(buf, n); fclose(f);
    if (b.size() >= 2 && (unsigned char)b[0] == 0xFF && (unsigned char)b[1] == 0xFE) return std::wstring((const wchar_t*)(b.data() + 2), (b.size() - 2) / 2);
    int k = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, b.data(), (int)b.size(), nullptr, 0); UINT cp = k > 0 ? CP_UTF8 : CP_ACP; k = MultiByteToWideChar(cp, 0, b.data(), (int)b.size(), nullptr, 0);
    std::wstring w(k > 0 ? k : 0, 0); if (k > 0) MultiByteToWideChar(cp, 0, b.data(), (int)b.size(), &w[0], k); return w;
}

// ---- recepteurs SDR connus (documentation consultee le 26/11/2026) ----
struct SdrRef { const wchar_t* name; const wchar_t* state; const wchar_t* l[4]; unsigned vp[3][2]; };
static const SdrRef SDR_REFS[] = {
    { L"ColibriNANO (Sunsdr)", L"actif", { L"USB 2 FTDI FT232H (0403:6014), nom USB « ColibriNANO ».", L"Cadence IQ 96 k à 2,56 M, ATT / préampli, spectre et audio à faible latence.", L"Réglé et testé : c'est le récepteur de ce logiciel.", L"" }, { { 0x0403, 0x6014 }, { 0, 0 }, { 0, 0 } } },
    { L"RX888 mk2 / mk3 (carte SDDC)", L"disponible en essai (Options > SDR-Device > Source de réception)", { L"USB 3 Cypress FX3 : 04B4:00F3 au démarrage, puis 04B4:00F1 après chargement du firmware.", L"ADC LTC2208 16 bits, flux 16 bits jusqu'à 135 MS/s ; horloge et gain par commandes USB.", L"Commandes documentées (MIT) : AA marche, AB arrêt, B2 horloge ADC, B6 atténuateur / VGA.", L"Firmware SDDC_FX3.img (MIT) à placer à côté du programme, ou téléchargé avec votre accord. Testée avec une RX888 mk2 ; à valider avec une antenne." }, { { 0x04B4, 0x00F3 }, { 0x04B4, 0x00F1 }, { 0, 0 } } },
    { L"SDR 12 bits « MSI.SDR » (clone RSP1, AliExpress)", L"en préparation", { L"Puces Mirics MSi001 + MSi2500, USB 1DF7:2500, 12 bits, bande de 10 MHz.", L"10 kHz à 2 GHz annoncés ; plusieurs entrées d'antenne selon le vendeur (4 ou 5).", L"Pilote libre libmirisdr (GPL) ou API SDRplay : à choisir avant tout développement.", L"Un acheteur signale une annonce « 4 ports » non reconnue en USB : à vérifier d'abord." }, { { 0x1DF7, 0x2500 }, { 0, 0 }, { 0, 0 } } },
    { L"Xiegu G90 (sortie I/Q par carte son)", L"en préparation (essai d'entrée disponible)", { L"Prise « I/Q » jack 3,5 mm stéréo à l'arrière (manuel) : à relier à l'entrée ligne stéréo du PC.", L"Débit annoncé 48 kHz, bande attendue ±24 kHz ; niveau et ordre I/Q non documentés.", L"Utiliser l'essai d'entrée I/Q (Réglages > Diagnostic) puis envoyer le journal.", L"" }, { { 0, 0 }, { 0, 0 }, { 0, 0 } } },
    { L"SDRplay RSP1A / RSPdx (officiels)", L"possible, non prévu", { L"12 à 14 bits, 1 kHz à 2 GHz, bande jusqu'à 10 MHz.", L"Nécessite l'API propriétaire SDRplay (DLL et licence du fabricant).", L"", L"" }, { { 0x1DF7, 0xFFFF }, { 0, 0 }, { 0, 0 } } },
    { L"Airspy R2 / Mini", L"possible, non prévu", { L"12 bits, 24 à 1800 MHz, bande de 10 MHz (R2) ou 6 MHz (Mini), USB 1D50:60A1.", L"Bibliothèque libairspy sous licence libre (BSD).", L"", L"" }, { { 0x1D50, 0x60A1 }, { 0, 0 }, { 0, 0 } } },
    { L"HackRF One", L"possible, non prévu", { L"8 bits, 1 MHz à 6 GHz, bande jusqu'à 20 MHz, USB 1D50:6089.", L"Bibliothèque libhackrf sous licence libre (BSD).", L"", L"" }, { { 0x1D50, 0x6089 }, { 0, 0 }, { 0, 0 } } },
    { L"RTL-SDR (RTL2832U)", L"disponible en essai (Options > SDR-Device > Source de réception)", { L"8 bits, 2,4 MS/s, USB 0BDA:2832 ou 0BDA:2838 (NooElec NESDR SMArt, RTL-SDR Blog...).", L"24 à 1766 MHz (R820T). Utilise rtlsdr.dll 32 bits + libusb-1.0.dll (osmocom) chargées à l'exécution, non fournies (GPL).", L"Pilote WinUSB du dongle (Zadig) requis, comme pour SDR#.", L"Testé hors ligne avec une fausse DLL ; à valider avec un vrai dongle." }, { { 0x0BDA, 0x2832 }, { 0x0BDA, 0x2838 }, { 0, 0 } } } };

static void openSdrCatalog() {
    std::vector<UsbDev> usb = usbEnum(); std::vector<FormField> F;
    F.push_back(FormField::Section(L"Récepteurs SDR connus"));
    F.push_back(FormField::Label(L"Seule la ColibriNANO est active. Les autres sont documentées pour des essais."));
    F.push_back(FormField::Label(L"La réception de la ColibriNANO n'est pas modifiée par ces entrées."));
    for (auto& r : SDR_REFS) {
        bool det = false; for (auto& p : r.vp) if (p[0] && usbHas(usb, p[0], p[1])) det = true;
        F.push_back(FormField::Section(trw(r.name))); F.push_back(FormField::Label(trw(r.state)));
        for (auto* ln : r.l) if (ln[0]) F.push_back(FormField::Label(ln));
        F.push_back(FormField::Label(det ? L"✔ Détecté sur ce PC" : L"Non détecté sur ce PC"));
    }
    runForm(formTop(g_hwnd), L"Récepteurs SDR", F);
}
static void showUsbList() {
    std::vector<UsbDev> usb = usbEnum(); std::wstring t = L"Matériel USB détecté (lecture seule, rien n'est ouvert) :\n\n"; int n = 0;
    for (auto& u : usb) { if (u.id.find(L"&MI_") != std::wstring::npos) continue; if (++n > 36) { t += L"…\n"; break; } t += W(L"%04X:%04X  ", u.vid, u.pid) + u.desc + (u.svc.empty() ? L"" : L"  [" + u.svc + L"]") + L"\n"; }
    MessageBoxW(formTop(g_hwnd), t.c_str(), L"Matériel USB", MB_OK | MB_ICONINFORMATION);
}

// ---- essai d'entree audio I/Q (lecture seule) : compte rendu dans la langue de l'interface, ligne anglaise dans le journal
static std::wstring aiReport(const InTest& t, const std::wstring& name) {
    std::wstring o = W(L"Entrée : %s", name.c_str()) + L"\n";
    if (!t.ok) { o += W(L"Impossible d'ouvrir l'entrée : %s", trMsg(t.err).c_str()); if (t.denied) o += L"\n" + trw(L"Accès refusé : Windows bloque peut-être le microphone (Paramètres > Confidentialité > Microphone)."); return o; }
    o += W(L"Format : %d voies, %d Hz", t.channels, t.rate) + L"\n";
    if (t.mono) o += trw(L"Une seule voie : l'entrée est mono, il faut une entrée stéréo.") + L"\n";
    o += W(L"Voie gauche (I) : niveau %.1f dBFS, crête %.1f dBFS, continu %.1f dBFS", t.rmsDb[0], t.peakDb[0], t.dcDb[0]) + L"\n";
    o += W(L"Voie droite (Q) : niveau %.1f dBFS, crête %.1f dBFS, continu %.1f dBFS", t.rmsDb[1], t.peakDb[1], t.dcDb[1]) + L"\n";
    if (t.clipped) o += trw(L"Signal saturé : baissez le niveau d'entrée de Windows.") + L"\n";
    if (t.tone) {
        o += W(L"Raie dominante : %+.0f Hz à %.1f dBFS ; image à %+.0f Hz : réjection %.0f dB", t.peakHz, t.peakDbfs, t.imageHz, t.rejectDb) + L"\n";
        o += trw(t.peakHz > 0 ? L"Côté de la raie : fréquences hautes (ordre I/Q normal si le signal est au-dessus du poste)." : L"Côté de la raie : fréquences basses (essayez « échanger I/Q » si le signal est au-dessus du poste).") + L"\n";
    } else o += trw(L"Aucun signal net : niveau trop faible ou entrée non branchée.") + L"\n";
    return o;
}
static void aiLog(const InTest& t, const std::wstring& name) {
    if (!t.ok) { logEv(L"Input test [" + name + L"] failed: " + t.err); return; }
    logEv(W(L"Input test [%ls]: %d ch, %d Hz, %.1f s; L rms %.1f pk %.1f dc %.1f dBFS; R rms %.1f pk %.1f dc %.1f dBFS; balance %.1f dB", name.c_str(), t.channels, t.rate, t.seconds, t.rmsDb[0], t.peakDb[0], t.dcDb[0], t.rmsDb[1], t.peakDb[1], t.dcDb[1], t.balanceDb));
    logEv(W(L"Input test spectrum (I+jQ): tone %d at %+.0f Hz %.1f dBFS, noise median %.1f dBFS, image %+.0f Hz %.1f dBFS, rejection %.0f dB, clipped %d", t.tone ? 1 : 0, t.peakHz, t.peakDbfs, t.noiseDb, t.imageHz, t.imageDbfs, t.rejectDb, t.clipped ? 1 : 0));
}
static void runInputTest(const std::wstring& id, const std::wstring& name) {
    // etat partage et fil detachable : si le peripherique audio (cable virtuel, USB) ne repond pas, on abandonne apres 15 s au lieu de bloquer la fenetre de reglages
    auto t = std::make_shared<InTest>(); auto done = std::make_shared<std::atomic<bool>>(false); g_status = L"Essai d'entrée I/Q en cours…";
    std::thread th([t, done, id] { aiRun(id, 4.0, *t); *done = true; });
    DWORD t0 = GetTickCount(); MSG m; while (!*done && GetTickCount() - t0 < 15000) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(15); }
    if (!*done) { th.detach(); g_status = L"Essai d'entrée I/Q abandonné : pas de réponse du périphérique";
        MessageBoxW(formTop(g_hwnd), W(L"L'entrée audio « %s » n'a pas répondu en 15 secondes (périphérique ou câble audio virtuel bloqué). L'essai est abandonné.", name.c_str()).c_str(), L"Essai d'entrée I/Q", MB_OK | MB_ICONWARNING); return; }
    th.join(); aiLog(*t, name); g_status = L"Essai d'entrée I/Q terminé";
    MessageBoxW(formTop(g_hwnd), aiReport(*t, name).c_str(), L"Essai d'entrée I/Q", MB_OK | MB_ICONINFORMATION);
}
static std::wstring winVersion() {
    typedef LONG(WINAPI* RtlGV)(OSVERSIONINFOW*); OSVERSIONINFOW v = {}; v.dwOSVersionInfoSize = sizeof v; HMODULE nt = GetModuleHandleW(L"ntdll.dll"); RtlGV f = nt ? (RtlGV)GetProcAddress(nt, "RtlGetVersion") : nullptr;
    if (f) f(&v); return W(L"Windows %lu.%lu build %lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
}
static std::wstring rx888WideDiag() {      // etat complet du mode large bande RX888 (tout ce qu'il faut pour corriger un defaut sans la carte sous la main)
    std::wstring o, NL = L"\r\n"; bool here = Rx888Device::present(); double clk = Rx888Device::adcClk, N = (double)g_fftN;
    o += NL + L"--- RX888 wide-band mode ---" + NL;
    o += W(L"RX888 detected on USB: %d   receiver source selected: %d   option on: %d   active now: %d   spectrum source in use: %ls", here ? 1 : 0, g_source == 2 ? 1 : 0, g_rx8Wide ? 1 : 0, wideOn() ? 1 : 0, g_specWideSrc ? L"raw ADC (wide FFT)" : L"DDC IQ (detail view)") + NL;
    o += W(L"ADC clock %.0f Hz   wide view 0 - %.0f Hz   zoom %.2f   view centre %.1f Hz   DDC centre (LO) %.1f Hz   RX %.1f Hz   IQ rate %d Hz (code %d)", clk, clk / 2.0, g_zoom, g_viewC, g_lo, g_rxHz, ColibriDevice::rateHz(g_rateCode), g_rateCode) + NL;
    o += W(L"FFT %d bins   bin width %.1f Hz   window %d   ENBW %.2f bins   RBW %.1f Hz", g_fftN, clk / 2.0 / N, g_winType, g_wEnbw, clk / 2.0 / N * g_wEnbw) + NL;
    if (g_source == 2) {
        o += W(L"ADC stream: measured %.2f Msps (expected %.2f)   USB blocks %llu   samples %llu   resyncs/overruns %llu   reader errors %d   last USB error %lu   removed %d", g_rx8.measuredMsps(), clk / 1e6, (unsigned long long)g_rx8.blocks(), (unsigned long long)g_rx8.totalSamples(), (unsigned long long)g_rx8.overruns(), g_rx8.readerErrors(), (unsigned long)g_rx8.lastUsbError(), g_rx8.removed.load() ? 1 : 0) + NL;
        o += W(L"DDC load %.1f %% of real time (100 = limit)   worst block %.2f ms (one USB block lasts %.2f ms)   ring enabled %d   snapshots ok %llu failed %llu", g_rx8.ddcLoadPct(), g_rx8.ddcMaxBlockMs(), 65536.0 / clk * 1000.0, g_rx8.wideEnabled() ? 1 : 0, (unsigned long long)g_rx8.snapOk(), (unsigned long long)g_rx8.snapFail()) + NL;
        o += W(L"CPU load mode %d (0 full, 1 economy 61.44 MHz, 2 adaptive)   target %.0f %%   chosen ADC clock %.0f Hz   in use %.0f Hz   eco active %d   recent load %.1f %%   wide frame skip %d   demo %d", g_rx8Load, g_rx8Target, g_rx8Pref, Rx888Device::adcClk, g_rx8Eco ? 1 : 0, g_rx8LoadNow, g_wideSkip, g_demoRx8 ? 1 : 0) + NL;
    }
    o += W(L"Wide frames %llu   failed %llu   compute last %.2f ms   mean %.2f ms   worst %.2f ms   last frame %lu ms ago", (unsigned long long)g_wst.frames, (unsigned long long)g_wst.fails, g_wst.lastMs, g_wst.frames ? g_wst.sumMs / g_wst.frames : 0.0, g_wst.maxMs, g_wst.lastOk ? (unsigned long)(GetTickCount() - g_wst.lastOk) : 0UL) + NL;
    o += W(L"Last ADC block: min %d  max %d  mean %.1f  samples beyond +-32000 (clipping) %d   noise floor (median) %.1f dBFS   strongest bin %.1f dBFS at %.1f Hz", g_wst.adcMin, g_wst.adcMax, g_wst.adcMean, g_wst.clip, g_wst.medDb, g_wst.peakDb, g_wst.peakHz) + NL;
    o += L"Coarse spectrum, strongest dBFS in each 1/64 of the wide view (row = 8 segments, first segment starts at 0 Hz):" + NL;
    for (int r = 0; r < 8; r++) { o += W(L"  %6.2f MHz:", clk / 2.0 / 1e6 * r * 8 / 64.0); for (int c = 0; c < 8; c++) o += W(L" %6.1f", g_wst.coarse[r * 8 + c]); o += NL; }
    o += L"Hints: measured Msps should equal the ADC clock; DDC load should stay below 70 %; failed snapshots should stay near 0; mean ADC near 0 and clipping 0; if the spectrum looks mirrored, compare the strongest bin frequency with a known station." + NL;
    return o;
}
static std::wstring exportDiag(bool quiet = false) {      // ecrit un fichier texte a envoyer avec un compte rendu d'essai (en anglais : lisible par tout developpeur)
    std::wstring o; SYSTEMTIME st; GetLocalTime(&st); SYSTEMTIME su; GetSystemTime(&su);
    o += std::wstring(L"=== ") + APP_TITLE + L" - diagnostic report ===\r\n";
    o += W(L"Local time %04d-%02d-%02d %02d:%02d:%02d   UTC %02d:%02d\r\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, su.wHour, su.wMinute);
    SYSTEM_INFO si; GetNativeSystemInfo(&si); MEMORYSTATUSEX ms = { sizeof ms }; GlobalMemoryStatusEx(&ms);
    o += winVersion() + W(L"   CPUs %lu   RAM %.1f GB   UI language %ls\r\n", si.dwNumberOfProcessors, ms.ullTotalPhys / 1073741824.0, g_langCode.c_str());
    o += std::wstring(L"\r\n--- Receiver (active: ") + (g_source == 3 ? L"RTL-SDR, experimental" : g_source == 1 ? L"SDRplay, experimental" : g_source == 2 ? L"RX888, experimental" : L"ColibriNANO") + L") ---\r\n"; if (g_source == 2) { o += L"RX888: " + widen(g_rx8.info) + L"\r\n"; o += W(L"RX888 VHF/UHF (tuner R828D): capable %d, in VHF mode now %d, tuner gain index RF %d VGA %d, IF 4570000 Hz\r\n", g_rx8.vhfCapable() ? 1 : 0, g_rx8.inVhf() ? 1 : 0, g_rx8.vhfRfIdx(), g_rx8.vhfVgaIdx()); if (!g_rx8.vhfLog.empty()) { std::string v = g_rx8.vhfLog; for (size_t p = 0; (p = v.find('\n', p)) != std::string::npos; p += 2) v.insert(p, "\r"); o += widen(v); } } if (g_source == 3) o += L"RTL-SDR: " + widen(g_rtl.info) + L"\r\n"; if (g_source == 1) o += L"SDRplay: " + widen(g_sp.lastInfo) + W(L" | AGC %d, LNA state %d, IF gain reduction %d dB, swap USB/LSB %d, stream resets %llu\r\n", g_spAgc ? 1 : 0, g_spLna, g_spGr, g_spSwap ? 1 : 0, (unsigned long long)g_sp.resets());
    o += rx888WideDiag();
    o += W(L"Running %d   IF mode %d   IQ rate code %d (%.0f Hz)   LO %.1f Hz   RX %.1f Hz\r\n", g_running ? 1 : 0, g_ifMode ? 1 : 0, g_rateCode, (double)ColibriDevice::rateHz(g_rateCode), g_lo, g_rxHz);
    if (g_source == 1) o += W(L"SDRplay RF gain: LNA %d (max %d here, 0 = max gain)   IF reduction %d dB   API AGC %d   overload events %d   auto %d\r\n", g_spLna, spLnaMax(), g_spGr, g_spAgc ? 1 : 0, g_sp.overloads.load(), g_attAuto ? 1 : 0);
    o += W(L"ATT %.1f dB (auto %d)   exclusive audio %d   overruns %d   lost base %d\r\n", g_attDb, g_attAuto ? 1 : 0, g_audioExcl ? 1 : 0, (int)devOverruns(), (int)g_lostBase);
    o += W(L"Audio: rate %d Hz   period %.1f ms   underrun frames %llu   adaptive margin +%d   fill target %d   IQ measured %.0f Hz (expected %d)   longest IQ gap (8 s) %.0f ms   SDRplay margin %.0f %% (auto)\r\n", g_aud.rate, g_aud.periodMs, (unsigned long long)g_aud.underruns, g_rx.audio.extra.load(), g_rx.audioFillTarget.load(), g_iqMeas, ColibriDevice::rateHz(g_rateCode), (double)g_spGapShown, g_spMargin);   // 1.48
    o += W(L"HamRadioLink: enabled %d connected %d control %d   host %hs port %.0f\r\n", g_hrlOn ? 1 : 0, g_hrlConn.load() ? 1 : 0, g_hrlCtl ? 1 : 0, g_hrlHost.c_str(), g_hrlPort);
    o += std::wstring(L"Status: ") + g_status + L"\r\nWindow title: " + [] { wchar_t b[400] = {}; GetWindowTextW(g_hwnd, b, 400); return std::wstring(b); }() + L"\r\n";
    o += L"\r\n--- USB devices present (read only, none opened) ---\r\n";
    std::vector<UsbDev> usb = usbEnum();
    for (auto& u : usb) { if (u.id.find(L"&MI_") != std::wstring::npos) continue; std::wstring known; for (auto& r : SDR_REFS) for (auto& p : r.vp) if (vpMatch(p[0], p[1], u.vid, u.pid)) known = std::wstring(L"   <== ") + r.name; o += W(L"%04X:%04X  ", u.vid, u.pid) + u.desc + L"  | " + u.mfg + L"  | service " + u.svc + L"  | " + u.id + known + L"\r\n"; }
    o += L"\r\n--- Audio inputs (capture endpoints, mix format) ---\r\n"; for (auto& di : aiList()) o += di.name + W(L"  |  %d ch  |  %d Hz\r\n", di.channels, di.rate);
    o += L"\r\n--- Audio outputs ---\r\n"; for (auto& d : AudioOut::listDevices()) o += d.second + L"\r\n";
    o += L"\r\n--- Settings (reglages.ini) ---\r\n" + readTextFile(g_ini) + L"\r\n";
    o += L"\r\n--- Events (latest) ---\r\n"; { std::lock_guard<std::mutex> l(g_evMu); for (auto& e : g_ev) o += e + L"\r\n"; }
    std::wstring name = g_docDir + W(L"\\diagnostic-%04d%02d%02d-%02d%02d%02d.txt", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    FILE* f = _wfopen(name.c_str(), L"wb");
    if (!f) { if (!quiet) MessageBoxW(formTop(g_hwnd), L"Impossible d'écrire le fichier de diagnostic.", L"Diagnostic", MB_OK | MB_ICONWARNING); return L""; }
    const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF }; fwrite(bom, 1, 3, f); int n = WideCharToMultiByte(CP_UTF8, 0, o.c_str(), (int)o.size(), nullptr, 0, nullptr, nullptr); std::string u8(n, 0); WideCharToMultiByte(CP_UTF8, 0, o.c_str(), (int)o.size(), &u8[0], n, nullptr, nullptr); fwrite(u8.data(), 1, u8.size(), f); fclose(f);
    logEv(L"Diagnostic exporté : " + name);
    if (quiet) return name;
    MessageBoxW(formTop(g_hwnd), (trw(L"Journal de diagnostic enregistré :\n\n") + name + trw(L"\n\nEnvoyez ce fichier avec votre compte rendu d'essai.") + L"\n\nf5pbg29@gmail.com").c_str(), L"Diagnostic", MB_OK | MB_ICONINFORMATION);
    wchar_t tst[4] = {}; if (!GetEnvironmentVariableW(L"COLIBRI_DIAG", tst, 4)) ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + name + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
    return name;
}
