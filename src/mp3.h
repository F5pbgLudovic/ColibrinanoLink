// ColibrinanoLink - conversion WAV (PCM 16 bits mono) -> MP3 par Media Foundation (codeur MP3 de Windows)
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <stdio.h>
#include <string>
#include <vector>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

template <class T> static void mp3Rel(T*& p) { if (p) { p->Release(); p = nullptr; } }

// Renvoie true si le MP3 est ecrit. channels : 1 ; rate : 48000.
static bool wavToMp3(const std::wstring& wav, const std::wstring& mp3, int rate, int channels) {
    FILE* f = _wfopen(wav.c_str(), L"rb"); if (!f) return false;
    fseek(f, 44, SEEK_SET);
    bool ok = false; bool mfOn = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
    IMFAttributes* at = nullptr; IMFSinkWriter* w = nullptr; IMFMediaType *mo = nullptr, *mi = nullptr;
    do {
        if (!mfOn) break;
        if (FAILED(MFCreateAttributes(&at, 1))) break;
        at->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MP3);
        if (FAILED(MFCreateSinkWriterFromURL(mp3.c_str(), nullptr, at, &w))) break;
        if (FAILED(MFCreateMediaType(&mo))) break;
        mo->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); mo->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_MP3);
        mo->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels); mo->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
        mo->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 16000); mo->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 1);
        DWORD si = 0; if (FAILED(w->AddStream(mo, &si))) break;
        if (FAILED(MFCreateMediaType(&mi))) break;
        mi->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); mi->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        mi->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels); mi->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
        mi->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16); mi->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 2 * channels);
        mi->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * 2 * channels); mi->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, 1);
        if (FAILED(w->SetInputMediaType(si, mi, nullptr))) break;
        if (FAILED(w->BeginWriting())) break;
        const int frames = 4800; std::vector<BYTE> buf(frames * 2 * channels); LONGLONG done = 0; bool bad = false;
        for (;;) {
            size_t n = fread(buf.data(), 2 * channels, frames, f); if (n == 0) break;
            IMFMediaBuffer* mb = nullptr; IMFSample* sm = nullptr;
            if (FAILED(MFCreateMemoryBuffer((DWORD)(n * 2 * channels), &mb))) { bad = true; break; }
            BYTE* p = nullptr; mb->Lock(&p, nullptr, nullptr); memcpy(p, buf.data(), n * 2 * channels); mb->Unlock(); mb->SetCurrentLength((DWORD)(n * 2 * channels));
            if (FAILED(MFCreateSample(&sm))) { mp3Rel(mb); bad = true; break; }
            sm->AddBuffer(mb); sm->SetSampleTime(done * 10000000LL / rate); sm->SetSampleDuration((LONGLONG)n * 10000000LL / rate);
            HRESULT hr = w->WriteSample(si, sm); mp3Rel(sm); mp3Rel(mb); if (FAILED(hr)) { bad = true; break; }
            done += (LONGLONG)n;
        }
        if (bad) break;
        ok = SUCCEEDED(w->Finalize());
    } while (0);
    mp3Rel(w); mp3Rel(mi); mp3Rel(mo); mp3Rel(at); if (mfOn) MFShutdown();
    fclose(f);
    if (!ok) DeleteFileW(mp3.c_str());
    return ok;
}
