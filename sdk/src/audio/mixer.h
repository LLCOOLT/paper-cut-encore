// The mixer: brings waves and streams to 48 kHz, applies filters and volumes, adds them up on the buses of the sub mixes,
// runs the buses' effects and adds the buses to the final mix. Everything here runs on the sound thread, under the
// sound lock; nothing allocates, waits or reads files. Samples are floats, 1.0 for full scale.
#pragma once

#include <stdint.h>

#include "pce/audio.h"
#include "sound_format.h"

namespace nn {
namespace atk {
class OutputMixer;
class SubMix;
}  // namespace atk
namespace audio {
struct CompressorType;
}  // namespace audio
}  // namespace nn

namespace pce {
namespace snd {

const int BLOCK = audio::BLOCK_FRAMES;
const int BUS_COUNT = 12;
const int CHANNELS = audio::CHANNEL_COUNT;
const float PITCH_MAX = 16.0f;

// A value that moves to its target over a number of 5 ms frames.
struct Fader {
    float value = 1.0f, target = 1.0f;
    int frames = 0;

    void Set(float to, int over);
    // One frame on; returns the new value.
    float Step();
};

// Reads a wave's samples one after the other, through its loop.
struct WaveReader {
    WaveData wave;
    int64_t position = 0;
    struct History {
        int header, last, before;
    };
    History history[WAVE_CHANNELS_MAX];

    void Start(const WaveData& data);
    // Decodes up to `count` frames; fewer at the end of a wave without a loop.
    int Read(float* const* out, int count);
    // Moves on without output.
    void Skip(int64_t count);

private:
    int ReadRun(float* const* out, int count);
};

// Changes the rate of a sound by a factor that may change from block to block.
struct Resampler {
    static const int TAPS = 8;
    float history[WAVE_CHANNELS_MAX][TAPS];
    double fraction;

    void Reset();
    // How many new input frames the next block needs.
    int Needed(double ratio) const;
    // `in` holds TAPS frames of room for the history before the new frames. Makes one block.
    void Run(float* const* in, float (*out)[BLOCK], int channels, double ratio);
};

// Two filters of the first and second order for one channel.
struct ChannelFilter {
    float low;
    float x1, x2, y1, y2;
};

struct BiquadCoefficients {
    float b0, b1, b2, a1, a2;
};

// How a sound is heard, worked out once a block.
struct VoiceSettings {
    double ratio = 1.0;
    // From each of the sound's channels to each channel of each bus.
    float gain[WAVE_CHANNELS_MAX][BUS_COUNT][CHANNELS] = {};
    float lowPass = 1.0f;  // 1: off
    int filterType = 0;
    float filterValue = 0.0f;
};

// A sound in the mixer.
struct Voice {
    Resampler resampler;
    ChannelFilter filter[WAVE_CHANNELS_MAX];
    float gain[WAVE_CHANNELS_MAX][BUS_COUNT][CHANNELS];
    bool started;
    int tail;  // frames of silence fed after the end

    void Reset();
};

// Gives `count` frames to a voice. Returns how many there were; *ended says that no more will come.
typedef int (*VoiceSource)(void* context, float* const* out, int count, bool* ended);

// Adds one block of a voice to the buses of a sub mix. Returns false once the sound has ended. *consumed is the number
// of frames taken from the source. A source that is late gives silence.
bool MixVoice(Voice* voice, const VoiceSettings& settings, int channels, VoiceSource source, void* context,
              const nn::atk::SubMix* mix, int* consumed);

// ---- the mixes ----

struct Bus {
    float volume;
    float send[BUS_COUNT];  // to the receiver's buses
};

// What a sub mix has beyond the game's object.
struct SubMixState {
    const nn::atk::SubMix* owner;
    const nn::atk::OutputMixer* destination;
    int busCount, channelCount;
    Bus bus[BUS_COUNT];
    float samples[BUS_COUNT][CHANNELS][BLOCK];
    bool used[BUS_COUNT];  // something was mixed into it in this block
};
// The state of a mix, made at the first call for it. Null when there are more mixes than the game ever makes.
SubMixState* GetSubMixState(const nn::atk::SubMix* mix, bool make);
// The first mix the game made, for sounds started without one.
const nn::atk::SubMix* GetFirstSubMix();
void ReleaseSubMixState(const nn::atk::SubMix* mix);

// Runs the effects on a bus of a mixer (atk_effects.cpp). `bus` FINAL_BUS: those of the finished mix.
const int FINAL_BUS = -1;
void RunEffects(const nn::atk::OutputMixer* mixer, int bus, float (*samples)[BLOCK], int channels);

// The game's own compressor on a bus (nn_audio.cpp).
void RunCompressor(const nn::audio::CompressorType* compressor, float (*samples)[BLOCK]);

// Adds what the game's audio outputs play (nn_audio.cpp).
void MixAudioOutputs(float* interleaved);

// Clears the buses for a new block; then the voices are added; then the block is finished.
void BeginBlock();
void EndBlock(float volume, bool mono, float* interleaved);

}  // namespace snd
}  // namespace pce
