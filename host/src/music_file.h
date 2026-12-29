// The player's own music files, read by Media Foundation, the part of Windows that plays them. Its functions are looked up
// when the first file is opened: some editions of Windows come without it.
#pragma once
#include <windows.h>

#include <initguid.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <string.h>

#include <memory>
#include <string>
#include <vector>

#include "pce/audio.h"
#include "pce/music.h"

namespace pce {
namespace audio {
namespace {

const GUID TIME_IN_TICKS = {};  // GUID_NULL, which is in a library of its own

struct MediaFoundation {
    typedef HRESULT(WINAPI* Startup)(ULONG, DWORD);
    typedef HRESULT(WINAPI* CreateMediaType)(IMFMediaType**);
    typedef HRESULT(WINAPI* CreateReader)(LPCWSTR, IMFAttributes*, IMFSourceReader**);

    CreateMediaType createMediaType = nullptr;
    CreateReader createReader = nullptr;
    bool isThere = false;

    MediaFoundation() {
        const HMODULE platform = LoadLibraryW(L"mfplat.dll"), readers = LoadLibraryW(L"mfreadwrite.dll");
        if (platform == nullptr || readers == nullptr) {
            return;
        }
        const auto startup = reinterpret_cast<Startup>(reinterpret_cast<void*>(GetProcAddress(platform, "MFStartup")));
        createMediaType = reinterpret_cast<CreateMediaType>(reinterpret_cast<void*>(GetProcAddress(platform, "MFCreateMediaType")));
        createReader = reinterpret_cast<CreateReader>(reinterpret_cast<void*>(GetProcAddress(readers, "MFCreateSourceReaderFromURL")));
        isThere = startup != nullptr && createMediaType != nullptr && createReader != nullptr &&
                  SUCCEEDED(startup(MF_VERSION, 1 /* MFSTARTUP_LITE */));
    }
};

class WindowsMusicFile : public MusicFile {
public:
    ~WindowsMusicFile() override {
        if (m_Reader != nullptr) {
            m_Reader->Release();
        }
    }

    bool Open(const std::string& path) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);  // for the thread that reads; a second time does no harm
        static const MediaFoundation s_Media;
        if (!s_Media.isThere) {
            return false;
        }
        std::wstring wide(MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wide[0], static_cast<int>(wide.size()));
        if (FAILED(s_Media.createReader(wide.c_str(), nullptr, &m_Reader))) {
            m_Reader = nullptr;
            return false;
        }
        m_Reader->SetStreamSelection(ALL, FALSE);
        m_Reader->SetStreamSelection(FIRST_AUDIO, TRUE);
        // Windows changes the rate and the channels itself, except old versions: then it is done here.
        if (!Ask(s_Media, true) && !Ask(s_Media, false)) {
            return false;
        }
        IMFMediaType* type = nullptr;
        if (FAILED(m_Reader->GetCurrentMediaType(FIRST_AUDIO, &type))) {
            return false;
        }
        type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &m_Channels);
        type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &m_Rate);
        type->Release();
        PROPVARIANT duration = {};
        if (SUCCEEDED(m_Reader->GetPresentationAttribute(MEDIA_SOURCE, MF_PD_DURATION, &duration)) && duration.vt == VT_UI8) {
            m_Length = static_cast<int64_t>(static_cast<double>(duration.uhVal.QuadPart) * SAMPLE_RATE / TICKS);
        }
        return m_Channels >= 1 && m_Channels <= 8 && m_Rate >= 8000 && m_Rate <= 384000;
    }

    int Read(float (*out)[2], int count) override {
        int got = 0;
        const double step = static_cast<double>(m_Rate) / SAMPLE_RATE;
        while (got < count) {
            // With the file's own rate a frame lies between two of the file's.
            const size_t at = static_cast<size_t>(m_At);
            const size_t have = m_Samples.size() / 2;
            if (at + (step == 1.0 ? 0 : 1) >= have) {
                if (!ReadMore(at < have ? at : have)) {
                    break;
                }
                continue;
            }
            const float part = static_cast<float>(m_At - static_cast<double>(at));
            for (int c = 0; c < 2; c++) {
                const float a = m_Samples[at * 2 + c];
                out[got][c] = step == 1.0 ? a : a + (m_Samples[(at + 1) * 2 + c] - a) * part;
            }
            m_At += step;
            got++;
        }
        return got;
    }

    bool Seek(int64_t frame) override {
        if (frame < 0 || (m_Length > 0 && frame >= m_Length)) {
            return false;
        }
        PROPVARIANT position = {};
        position.vt = VT_I8;
        position.hVal.QuadPart = static_cast<LONGLONG>(static_cast<double>(frame) * TICKS / SAMPLE_RATE);
        if (FAILED(m_Reader->SetCurrentPosition(TIME_IN_TICKS, position))) {
            return false;
        }
        m_Samples.clear();
        m_At = 0.0;
        // Windows goes to a packet near it. The time of what comes tells how much of it is too early.
        m_Wanted = position.hVal.QuadPart;
        m_IsSeeking = true;
        return true;
    }

    int64_t GetLength() const override { return m_Length; }

private:
    static constexpr double TICKS = 10000000.0;  // of Media Foundation's time in a second
    static const DWORD ALL = 0xfffffffe, FIRST_AUDIO = 0xfffffffd, MEDIA_SOURCE = 0xffffffff;

    bool Ask(const MediaFoundation& media, bool converted) {
        IMFMediaType* type = nullptr;
        if (FAILED(media.createMediaType(&type))) {
            return false;
        }
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
        if (converted) {
            type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, SAMPLE_RATE);
            type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
            type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 8);
            type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, SAMPLE_RATE * 8);
        }
        const HRESULT result = m_Reader->SetCurrentMediaType(FIRST_AUDIO, nullptr, type);
        type->Release();
        return SUCCEEDED(result);
    }

    /** Decodes on, after dropping the first `used` frames. False: the file is over. */
    bool ReadMore(size_t used) {
        m_Samples.erase(m_Samples.begin(), m_Samples.begin() + static_cast<ptrdiff_t>(used * 2));
        m_At -= static_cast<double>(used);
        for (;;) {
            DWORD flags = 0;
            LONGLONG time = 0;
            IMFSample* sample = nullptr;
            if (FAILED(m_Reader->ReadSample(FIRST_AUDIO, 0, nullptr, &flags, &time, &sample)) ||
                (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) != 0) {
                if (sample != nullptr) {
                    sample->Release();
                }
                return false;
            }
            if (sample == nullptr) {
                continue;  // a gap
            }
            const size_t before = m_Samples.size();
            Append(sample);
            sample->Release();
            if (m_IsSeeking) {
                const double early = static_cast<double>(m_Wanted - time) * m_Rate / TICKS;
                const size_t frames = m_Samples.size() / 2;
                if (early >= static_cast<double>(frames)) {
                    m_Samples.clear();
                    continue;
                }
                m_At = early > 0.0 ? static_cast<double>(static_cast<size_t>(early + 0.5)) : 0.0;
                m_IsSeeking = false;
            }
            if (m_Samples.size() > before) {
                return true;
            }
        }
    }

    void Append(IMFSample* sample) {
        IMFMediaBuffer* buffer = nullptr;
        BYTE* data = nullptr;
        DWORD size = 0;
        if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) {
            return;
        }
        if (SUCCEEDED(buffer->Lock(&data, nullptr, &size))) {
            const size_t frames = size / (sizeof(float) * m_Channels);
            for (size_t i = 0; i < frames; i++) {
                float both[2];
                memcpy(&both[0], data + i * m_Channels * sizeof(float), sizeof(float));
                memcpy(&both[1], data + (i * m_Channels + (m_Channels > 1 ? 1 : 0)) * sizeof(float), sizeof(float));
                m_Samples.insert(m_Samples.end(), both, both + 2);
            }
            buffer->Unlock();
        }
        buffer->Release();
    }

    IMFSourceReader* m_Reader = nullptr;
    UINT32 m_Channels = 0, m_Rate = 0;
    int64_t m_Length = 0;
    std::vector<float> m_Samples;  // decoded and not yet given away, stereo
    double m_At = 0.0;             // the next frame in it
    LONGLONG m_Wanted = 0;
    bool m_IsSeeking = false;
};

}  // namespace

std::unique_ptr<MusicFile> OpenHostMusicFile(const std::string& path) {
    std::unique_ptr<WindowsMusicFile> file(new WindowsMusicFile);
    if (!file->Open(path)) {
        return nullptr;
    }
    return file;
}

}  // namespace audio
}  // namespace pce
