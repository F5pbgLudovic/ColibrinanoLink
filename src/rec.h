// ColibrinanoLink - enregistrement WAV (audio 16 bits ou IQ flottant) par fil d'ecriture dedie
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <atomic>
#include <memory>
#include "dsp.h"

class Recorder {
public:
    ~Recorder() { close(); }
    // channels : 1 (audio) ou 2 (IQ) ; floatFmt : IQ en flottant 32 bits, sinon PCM 16 bits
    bool open(const std::wstring& path, int channels, int rate, bool floatFmt) {
        close();
        f_ = _wfopen(path.c_str(), L"wb"); if (!f_) return false;
        ch_ = channels; rate_ = rate; float_ = floatFmt; frames_ = 0; path_ = path; paused = false;
        writeHeader(0);
        ring_.reset(new IqRing(floatFmt ? 23 : 20)); run_ = true;
        thr_ = CreateThread(nullptr, 0, proc, this, 0, nullptr);
        return true;
    }
    std::atomic<bool> paused{false};
    void push(const float* p, int n) { if (run_ && !paused.load() && ring_) ring_->push(p, n); }       // n = nombre de flottants (echantillons * canaux)
    bool active() const { return run_; }
    uint64_t frames() const { return frames_; }
    const std::wstring& path() const { return path_; }
    void close() {
        if (!run_ && !f_) return;
        run_ = false; if (thr_) { WaitForSingleObject(thr_, 5000); CloseHandle(thr_); thr_ = nullptr; }
        if (f_) { writeHeader(frames_); fclose(f_); f_ = nullptr; }
    }
private:
    static DWORD WINAPI proc(LPVOID p) { ((Recorder*)p)->loop(); return 0; }
    void loop() {
        std::vector<float> tmp(16384); std::vector<short> s16(16384);
        while (run_ || ring_->avail() > 0) {
            int a = ring_->avail() / ch_ * ch_;
            if (a == 0) { Sleep(20); continue; }
            int n = std::min(a, (int)tmp.size()); ring_->pop(tmp.data(), n);
            if (float_) fwrite(tmp.data(), 4, n, f_);
            else { for (int i = 0; i < n; i++) { float v = tmp[i] * 32767.f; if (v > 32767.f) v = 32767.f; if (v < -32768.f) v = -32768.f; s16[i] = (short)v; } fwrite(s16.data(), 2, n, f_); }
            frames_ += n / ch_;
        }
    }
    void writeHeader(uint64_t frames) {
        if (!f_) return; fseek(f_, 0, SEEK_SET);
        int bits = float_ ? 32 : 16; uint32_t dataBytes = (uint32_t)(frames * ch_ * bits / 8), riff = 36 + dataBytes;
        uint16_t fmt = float_ ? 3 : 1, nch = (uint16_t)ch_, ba = (uint16_t)(ch_ * bits / 8), bps = (uint16_t)bits; uint32_t sr = rate_, br = sr * ba, fl = 16;
        fwrite("RIFF", 1, 4, f_); fwrite(&riff, 4, 1, f_); fwrite("WAVEfmt ", 1, 8, f_); fwrite(&fl, 4, 1, f_); fwrite(&fmt, 2, 1, f_); fwrite(&nch, 2, 1, f_);
        fwrite(&sr, 4, 1, f_); fwrite(&br, 4, 1, f_); fwrite(&ba, 2, 1, f_); fwrite(&bps, 2, 1, f_); fwrite("data", 1, 4, f_); fwrite(&dataBytes, 4, 1, f_);
        fseek(f_, 0, SEEK_END);
    }
    FILE* f_ = nullptr; int ch_ = 1, rate_ = 48000; bool float_ = false; std::atomic<uint64_t> frames_{0}; std::atomic<bool> run_{false};
    HANDLE thr_ = nullptr; std::unique_ptr<IqRing> ring_; std::wstring path_;
};
