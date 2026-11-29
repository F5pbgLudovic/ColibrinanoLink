// Fausse rtlsdr.dll pour l'essai hors ligne de la source RTL-SDR (aucun dongle) : un signal I/Q synthetique (raie a +100 kHz et une autre a -250 kHz du centre).
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <atomic>
typedef void (*read_cb_t)(unsigned char*, uint32_t, void*);
static std::atomic<bool> g_cancel{ false }; static uint32_t g_rate = 0, g_freq = 0; static int g_gain = 0;
#define X extern "C" __declspec(dllexport)
X uint32_t rtlsdr_get_device_count() { return 1; }
X const char* rtlsdr_get_device_name(uint32_t) { return "Fake NESDR SMArt"; }
X int rtlsdr_open(void** d, uint32_t) { *d = (void*)1; return 0; }
X int rtlsdr_close(void*) { return 0; }
X int rtlsdr_set_center_freq(void*, uint32_t f) { g_freq = f; return 0; }
X int rtlsdr_set_sample_rate(void*, uint32_t r) { g_rate = r; return 0; }
X int rtlsdr_set_tuner_gain_mode(void*, int) { return 0; }
X int rtlsdr_set_tuner_gain(void*, int g) { g_gain = g; return 0; }
X int rtlsdr_get_tuner_gains(void*, int* g) { static const int t[] = { 0, 9, 14, 27, 37, 77, 87, 125, 144, 157, 166, 197, 207, 229, 254, 280, 297, 328, 338, 364, 372, 386, 402, 421, 434, 439, 445, 480, 496 }; if (g) for (int i = 0; i < 29; i++) g[i] = t[i]; return 29; }
X int rtlsdr_get_tuner_type(void*) { return 5; }
X int rtlsdr_set_agc_mode(void*, int) { return 0; }
X int rtlsdr_reset_buffer(void*) { return 0; }
X int rtlsdr_cancel_async(void*) { g_cancel = true; return 0; }
X int rtlsdr_read_async(void*, read_cb_t cb, void* ctx, uint32_t, uint32_t len) {
    g_cancel = false; static unsigned char b[1 << 16]; if (len > sizeof b) len = sizeof b; double p1 = 0, p2 = 0; DWORD t0 = GetTickCount(); uint64_t sent = 0;
    while (!g_cancel) {
        int n = len / 2; for (int i = 0; i < n; i++) { double a1 = 2 * 3.14159265358979 * 100e3 / g_rate, a2 = 2 * 3.14159265358979 * -250e3 / g_rate; p1 += a1; p2 += a2;
            double I = 40 * cos(p1) + 20 * cos(p2), Q = 40 * sin(p1) + 20 * sin(p2); b[2 * i] = (unsigned char)floor(127.5 + I + 0.5); b[2 * i + 1] = (unsigned char)floor(127.5 + Q + 0.5); }
        cb(b, len, ctx); sent += n; while (!g_cancel && (double)sent / g_rate > (GetTickCount() - t0) / 1000.0 + 0.01) Sleep(1);
    }
    return 0;
}
