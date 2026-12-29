// The speaker in a DualSense. On a cable the controller is also a sound device with four channels: the first two are its
// speaker (once playstation.cpp has told it so), the others move its motors. The sounds are made here, nothing of the
// game's.
//
// Not tried with a controller yet.
#pragma once
#include "input.h"

#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>

#include <math.h>
#include <stdio.h>

#include <algorithm>
#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "pce/controls.h"

namespace pce {
namespace host {
namespace speaker {

using namespace pce::input;

// The headers only declare these.
const GUID CLASS_ENUMERATOR = {0xbcde0395, 0xe52f, 0x467c, {0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e}};
const GUID ID_ENUMERATOR = {0xa95664d2, 0x9614, 0x4f35, {0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6}};
const GUID ID_CLIENT = {0x1cb9ad4c, 0xdbfa, 0x4c32, {0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2}};
const GUID ID_RENDER_CLIENT = {0xf294acfc, 0x3146, 0x4483, {0xa7, 0xbf, 0xad, 0xdc, 0xa7, 0xc2, 0x60, 0xe2}};
const PROPERTYKEY NAME_KEY = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};

std::atomic<bool> s_IsWanted{false};

/** Adds a tone that dies away. */
void AddTone(std::vector<float>* sound, int rate, float start, float length, float frequency, float volume, float decay) {
    const size_t from = static_cast<size_t>(start * rate), count = static_cast<size_t>(length * rate);
    sound->resize(std::max(sound->size(), from + count), 0.0f);
    for (size_t i = 0; i < count; i++) {
        const float t = static_cast<float>(i) / rate;
        (*sound)[from + i] += sinf(6.2831853f * frequency * t) * volume * std::min(1.0f, t / 0.003f) * expf(-t * decay);
    }
}

std::vector<float> MakeSound(Cue cue, int rate) {
    std::vector<float> sound;
    switch (cue) {
    case Cue_Blip:
        AddTone(&sound, rate, 0.0f, 0.06f, 1320.0f, 0.5f, 60.0f);
        break;
    case Cue_Rating:
        AddTone(&sound, rate, 0.0f, 0.07f, 880.0f, 0.45f, 30.0f);
        AddTone(&sound, rate, 0.06f, 0.14f, 1320.0f, 0.5f, 22.0f);
        break;
    case Cue_Coin:
        AddTone(&sound, rate, 0.0f, 0.07f, 987.8f, 0.4f, 8.0f);
        AddTone(&sound, rate, 0.065f, 0.3f, 1318.5f, 0.4f, 9.0f);
        break;
    case Cue_Clink:
        AddTone(&sound, rate, 0.0f, 0.35f, 2093.0f, 0.35f, 14.0f);
        AddTone(&sound, rate, 0.0f, 0.3f, 3349.0f, 0.25f, 18.0f);
        AddTone(&sound, rate, 0.0f, 0.25f, 5233.0f, 0.18f, 25.0f);
        AddTone(&sound, rate, 0.0f, 0.2f, 7100.0f, 0.1f, 35.0f);
        break;
    default:
        break;
    }
    return sound;
}

template <typename T>
void Release(T** object) {
    if (*object != nullptr) {
        (*object)->Release();
        *object = nullptr;
    }
}

bool IsControllerName(const wchar_t* name) {
    return wcsstr(name, L"DualSense") != nullptr || wcsstr(name, L"Wireless Controller") != nullptr;
}

/** The sound device whose name is a DualSense's, or null. */
IMMDevice* FindDevice() {
    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDeviceCollection* devices = nullptr;
    IMMDevice* found = nullptr;
    UINT count = 0;
    if (SUCCEEDED(CoCreateInstance(CLASS_ENUMERATOR, nullptr, CLSCTX_ALL, ID_ENUMERATOR, reinterpret_cast<void**>(&enumerator))) &&
        SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices)) && SUCCEEDED(devices->GetCount(&count))) {
        for (UINT i = 0; i < count && found == nullptr; i++) {
            IMMDevice* device = nullptr;
            IPropertyStore* properties = nullptr;
            PROPVARIANT name = {};
            if (SUCCEEDED(devices->Item(i, &device)) && SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)) &&
                SUCCEEDED(properties->GetValue(NAME_KEY, &name)) && name.vt == VT_LPWSTR && IsControllerName(name.pwszVal)) {
                found = device;
                device = nullptr;
            }
            PropVariantClear(&name);
            Release(&properties);
            Release(&device);
        }
    }
    Release(&devices);
    Release(&enumerator);
    return found;
}

/** Plays cues on the device until it is gone or no longer wanted. */
void Play(IMMDevice* device) {
    IAudioClient* client = nullptr;
    IAudioRenderClient* render = nullptr;
    WAVEFORMATEX* format = nullptr;
    UINT32 room = 0;
    if (SUCCEEDED(device->Activate(ID_CLIENT, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client))) &&
        SUCCEEDED(client->GetMixFormat(&format)) && format->wBitsPerSample == 32 &&  // Windows mixes in 32-bit floats
        SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 400000, 0, format, nullptr)) &&
        SUCCEEDED(client->GetBufferSize(&room)) &&
        SUCCEEDED(client->GetService(ID_RENDER_CLIENT, reinterpret_cast<void**>(&render))) && SUCCEEDED(client->Start())) {
        fprintf(stderr, "[sound] the controller's speaker, %d channels\n", format->nChannels);
        std::vector<float> sounds[CUE_COUNT];
        for (int i = 0; i < CUE_COUNT; i++) {
            sounds[i] = MakeSound(static_cast<Cue>(i), static_cast<int>(format->nSamplesPerSec));
        }
        TakeCue();  // an old one
        const std::vector<float>* sound = &sounds[Cue_None];
        size_t position = 0;
        while (s_IsWanted) {
            const Cue cue = TakeCue();
            if (cue != Cue_None) {
                sound = &sounds[cue];  // the newest cuts off the one before
                position = 0;
            }
            UINT32 waiting = 0;
            BYTE* data = nullptr;
            if (FAILED(client->GetCurrentPadding(&waiting)) || FAILED(render->GetBuffer(room - waiting, &data))) {
                break;
            }
            float* out = reinterpret_cast<float*>(data);
            for (UINT32 i = 0; i < room - waiting; i++) {
                const float value = position < sound->size() ? (*sound)[position++] : 0.0f;
                for (int channel = 0; channel < format->nChannels; channel++) {
                    *out++ = channel < 2 ? value : 0.0f;
                }
            }
            render->ReleaseBuffer(room - waiting, 0);
            Sleep(8);
        }
        client->Stop();
    }
    CoTaskMemFree(format);
    Release(&render);
    Release(&client);
}

void Run() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;) {
        IMMDevice* device = s_IsWanted ? FindDevice() : nullptr;
        if (device != nullptr) {
            Play(device);
            Release(&device);
        }
        Sleep(s_IsWanted ? 3000 : 300);
    }
}

inline void Want(bool isWanted) {
    static bool s_IsStarted = false;
    s_IsWanted = isWanted;
    if (isWanted && !s_IsStarted) {
        s_IsStarted = true;
        std::thread(Run).detach();
    }
}

}  // namespace speaker
}  // namespace host
}  // namespace pce
