// What Paper Cut's sound code (port/audio_mix.h, port/platform.h) asks of the mixer. Its own sounds are made in stereo at
// 32000 a second, as the GameCube mixes; here they are brought to this game's 48000 and added to each block.
#include "device_mixer.h"
#include "field_scenes.h"

#include <math.h>
#include <string.h>

#include <algorithm>
#include <atomic>
#include <chrono>

#include "pce/audio.h"
#include "port/audio_mix.h"
#include "port/pm64_sfx.h"
#include "port/settings.h"
#include "port/sound_pack.h"
#include "port/spm_sound.h"

extern "C" {
#include "port/platform.h"

void portAudioMixUpdate(void);
float salPcOutputGain(void);
void salPcSetMuted(int isMuted);
extern void (*salPcBalanceHook)(const char* bus, const short* before, const short* after, unsigned frames, int channels, int rate);
void (*salPcBalanceHook)(const char* bus, const short* before, const short* after, unsigned frames, int channels, int rate) = nullptr;
}

namespace pce {
namespace paper_cut {
namespace {

std::atomic<f32> s_Gains[CATEGORY_COUNT] = {{1.0f}, {1.0f}, {1.0f}};
std::atomic<bool> s_IsSilent{false};  // by salPcSetMuted: whatever the player's own switch says

// Three samples come out where two go in. Each of the three places between them has its own weights.
const int PHASES = 3, STEP = 2;
const int TAPS = 24;
const int FRAMES_IN = audio::BLOCK_FRAMES * STEP / PHASES;

struct Weights {
    f32 of[PHASES][TAPS];
    Weights() {
        const double PI = 3.14159265358979323846;
        for (int phase = 0; phase < PHASES; phase++) {
            double sum = 0.0;
            double values[TAPS];
            for (int i = 0; i < TAPS; i++) {
                const double x = i - (TAPS / 2 - 1) - static_cast<double>(phase) / PHASES;
                const double window = 0.42 + 0.5 * cos(2.0 * PI * x / TAPS) + 0.08 * cos(4.0 * PI * x / TAPS);
                values[i] = (fabs(x) < 1e-9 ? 1.0 : sin(PI * x) / (PI * x)) * window;
                sum += values[i];
            }
            for (int i = 0; i < TAPS; i++) {
                of[phase][i] = static_cast<f32>(values[i] / sum);
            }
        }
    }
};

/** On the sound's own thread. */
void AddOwnSounds(f32* samples, int frames) {
    static const Weights s_Weights;
    static f32 s_Past[TAPS + FRAMES_IN][2] = {};
    static int s_Quiet = 0;  // blocks since something was heard
    if (frames != audio::BLOCK_FRAMES) {
        return;
    }
    short made[FRAMES_IN * 2] = {};
    portSoundPackMix(made, FRAMES_IN);
    portSpmSfxMix(made, FRAMES_IN);
    portPm64SfxMix(made, FRAMES_IN);
    const bool isHeard = std::any_of(std::begin(made), std::end(made), [](short sample) { return sample != 0; });
    s_Quiet = isHeard ? 0 : std::min(s_Quiet + 1, 2);
    if (s_Quiet == 2) {
        return;  // (the filter has run empty: nothing to add)
    }
    memmove(s_Past, s_Past + FRAMES_IN, sizeof(s_Past[0]) * TAPS);
    for (int i = 0; i < FRAMES_IN; i++) {
        s_Past[TAPS + i][0] = made[i * 2] / 32768.0f;
        s_Past[TAPS + i][1] = made[i * 2 + 1] / 32768.0f;
    }
    for (int i = 0; i < frames; i++) {
        const int at = 1 + i * STEP / PHASES;
        const f32* const weights = s_Weights.of[i * STEP % PHASES];
        f32 left = 0.0f, right = 0.0f;
        for (int k = 0; k < TAPS; k++) {
            left += s_Past[at + k][0] * weights[k];
            right += s_Past[at + k][1] * weights[k];
        }
        samples[i * audio::CHANNEL_COUNT] += left;
        samples[i * audio::CHANNEL_COUNT + 1] += right;
    }
}

/** What the player has chosen for all of it: half the slider sounds about half as loud. */
f32 GetMasterGain() {
    static const int* const s_Mute = portSettingsDeclare("mute", 0, 0, 1);
    return *s_Mute != 0 ? 0.0f : portVolumeGain(portSettings()->volume);
}

}  // namespace

f32 GetCategoryGain(Category category) { return s_Gains[category].load(std::memory_order_relaxed); }

void UpdateMixer() {
    static const int* const s_Speakers = portSettingsDeclare("speakers", 0, 0, 3);
    // The dips are counted in the mixer's 5 ms. After a pause in the program only a few are made up for.
    static auto s_Last = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    int steps = 0;
    for (; now - s_Last >= std::chrono::milliseconds(5); s_Last += std::chrono::milliseconds(5)) {
        if (++steps > 40) {
            s_Last = now;
            break;
        }
        portAudioMixUpdate();
    }
    audio::SetLoudness(GetMasterGain());
    audio::SetMuted(s_IsSilent || field::IsSkippingScene());  // (each frame: nobody else may set it)
    audio::SetMutedInBackground(portSettings()->muteUnfocused != 0);
    // The game mixes six channels. With 7.1 the rear pair sounds from the sides, too; a device with fewer speakers gets what it can play.
    audio::SetSpeakers(*s_Speakers == 0 ? audio::Speakers_Stereo : *s_Speakers == 3 ? audio::Speakers_Headphones : *s_Speakers == 2 ? audio::Speakers_Sides : audio::Speakers_Device);
    static const bool s_IsAdded = (audio::AddExtraSound(AddOwnSounds), true);
    (void)s_IsAdded;
}

}  // namespace paper_cut
}  // namespace pce

using namespace pce;

extern "C" {

void salPcSetCategoryGain(int category, float gain) {
    if (category >= 0 && category < paper_cut::CATEGORY_COUNT) {
        paper_cut::s_Gains[category].store(gain, std::memory_order_relaxed);
    }
}

float salPcOutputGain(void) { return paper_cut::s_IsSilent ? 0.0f : paper_cut::GetMasterGain(); }

/** Nothing is heard, but the mix is still made: a video of a replay is written faster than it would play. */
void salPcSetMuted(int isMuted) {
    paper_cut::s_IsSilent = isMuted != 0;
    audio::SetMuted(isMuted != 0);
}

void salPcSetPaused(BOOL isPaused) { audio::SetPaused(isPaused != 0); }

/** The GameCube's own Sound option; this game has none. */
int salPcMono(void) { return 0; }

}  // extern "C"
