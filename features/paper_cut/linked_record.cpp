// A test of what is heard: with $PCE_SOUND_FILE set, everything the mixer makes is written to that file (16 bits, stereo, 48000 a
// second, no header) while a file of the same name with ".on" is there. Each sound a linked game begins is printed with its place in
// the recording, so that it can be compared with the sound in the other game. Nothing without it.
#include <stdio.h>
#include <stdlib.h>

#include <atomic>
#include <string>

#include "framework/kit.h"
#include "linked_record.h"
#include "pce/audio.h"

namespace linked {
namespace {

std::atomic<bool> s_IsOn{false};
std::atomic<int64_t> s_Frames{0};
FILE* s_File = nullptr;

/** On the sound's own thread. */
void Write(const float* samples) {
    if (!s_IsOn || s_File == nullptr) {
        return;
    }
    int16_t out[pce::audio::BLOCK_FRAMES * 2];
    for (int i = 0; i < pce::audio::BLOCK_FRAMES; i++) {
        const float* const all = samples + i * pce::audio::CHANNEL_COUNT;
        for (int side = 0; side < 2; side++) {
            const float value = (all[side] + 0.707f * (all[2 + side] + all[4])) * 32767.0f;
            out[i * 2 + side] = static_cast<int16_t>(value > 32767.0f ? 32767.0f : value < -32768.0f ? -32768.0f : value);
        }
    }
    fwrite(out, sizeof(out), 1, s_File);
    s_Frames += pce::audio::BLOCK_FRAMES;
}

pce::features::EachFrame s_Frame([] {
    static const char* const s_Path = getenv("PCE_SOUND_FILE");
    if (s_Path == nullptr) {
        return;
    }
    if (s_File == nullptr) {
        s_File = fopen(s_Path, "wb");
        pce::audio::SetRecorder(Write);
    }
    FILE* const flag = fopen((std::string(s_Path) + ".on").c_str(), "rb");
    if (flag != nullptr) {
        fclose(flag);
    } else if (s_IsOn && s_File != nullptr) {
        fflush(s_File);
    }
    s_IsOn = flag != nullptr;
});

}  // namespace

void NoteRecorded(const char* what) {
    if (s_IsOn) {
        printf("[record] %lld %s\n", static_cast<long long>(s_Frames.load()), what);
        fflush(stdout);
    }
}

}  // namespace linked
