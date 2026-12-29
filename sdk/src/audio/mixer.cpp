#include "mixer.h"

#include <math.h>
#include <stdint.h>
#include <string.h>
#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

#include "nn/atk/atk_SoundArchivePlayer.h"
#include "snd/target/audio_system.h"

namespace pce {
namespace snd {

namespace {

const int PHASES = 256;
const int SUB_MIX_COUNT = 4;
const float PI = 3.14159265f;

// The windowed sinc for each place between two input samples. At phase 0 it is a single 1, so a sound at its own rate
// passes unchanged.
struct SincTable {
    float weight[PHASES + 1][Resampler::TAPS];

    SincTable() {
        for (int phase = 0; phase <= PHASES; phase++) {
            double sum = 0;
            double row[Resampler::TAPS];
            for (int tap = 0; tap < Resampler::TAPS; tap++) {
                double x = tap - (Resampler::TAPS / 2 - 1) - static_cast<double>(phase) / PHASES;
                double sinc = fabs(x) < 1e-9 ? 1.0 : sin(M_PI * x) / (M_PI * x);
                // A Blackman window over the eight samples.
                double t = x / (Resampler::TAPS / 2);
                double window = fabs(t) >= 1 ? 0 : 0.42 + 0.5 * cos(M_PI * t) + 0.08 * cos(2 * M_PI * t);
                row[tap] = sinc * window;
                sum += row[tap];
            }
            for (int tap = 0; tap < Resampler::TAPS; tap++) {
                weight[phase][tap] = static_cast<float>(row[tap] / sum);
            }
        }
    }
};
const SincTable s_Sinc;

SubMixState s_SubMixes[SUB_MIX_COUNT];
float s_Final[CHANNELS][BLOCK];

// What a voice needs for one block at the highest pitch.
const int INPUT_MAX = Resampler::TAPS + static_cast<int>(BLOCK * PITCH_MAX) + 8;
float s_Input[WAVE_CHANNELS_MAX][INPUT_MAX];

inline int Clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

// The cutoff of the filters' 0 to 1 scale. The toolkit's own scale is not known: this one falls evenly to the ear
// from 16 kHz to 80 Hz.
float Cutoff(float open) { return 80.0f * powf(200.0f, open < 0 ? 0 : open > 1 ? 1 : open); }

BiquadCoefficients Normalize(float b0, float b1, float b2, float a0, float a1, float a2) {
    return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
}

// The voices' filters: 1 low pass, 2 high pass, 3 to 5 band passes at 512, 1024 and 2048 Hz. The stronger the value, the
// more is taken away.
bool MakeBiquad(int type, float value, BiquadCoefficients* out) {
    if (type < 1 || type > 5 || !(value > 0.0f)) {
        return false;
    }
    value = value > 1.0f ? 1.0f : value;
    float frequency = type == 1 ? Cutoff(1.0f - value) : type == 2 ? Cutoff(value) : 512.0f * (1 << (type - 3));
    float w = 2 * PI * frequency / audio::SAMPLE_RATE;
    float c = cosf(w);
    if (type <= 2) {
        float alpha = sinf(w) * 0.70710678f;
        float b = type == 1 ? (1 - c) / 2 : (1 + c) / 2;
        *out = Normalize(b, type == 1 ? 2 * b : -2 * b, b, 1 + alpha, -2 * c, 1 - alpha);
    } else {
        // Narrower as the value grows, from four octaves to one half.
        float octaves = 4.0f - 3.5f * value;
        float alpha = sinf(w) * sinhf(0.34657359f * octaves * w / sinf(w));
        *out = Normalize(alpha, 0, -alpha, 1 + alpha, -2 * c, 1 - alpha);
    }
    return true;
}

void Filter(ChannelFilter* f, float lowPass, const BiquadCoefficients* biquad, float* samples) {
    if (lowPass < 1.0f) {
        float a = 1.0f - expf(-2 * PI * Cutoff(lowPass) / audio::SAMPLE_RATE);
        float low = f->low;
        for (int i = 0; i < BLOCK; i++) {
            low += a * (samples[i] - low);
            samples[i] = low;
        }
        f->low = low;
    } else {
        f->low = samples[BLOCK - 1];
    }
    if (biquad != nullptr) {
        float x1 = f->x1, x2 = f->x2, y1 = f->y1, y2 = f->y2;
        for (int i = 0; i < BLOCK; i++) {
            float x = samples[i];
            float y = biquad->b0 * x + biquad->b1 * x1 + biquad->b2 * x2 - biquad->a1 * y1 - biquad->a2 * y2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            samples[i] = y;
        }
        // Too small to hear, and slow to compute with.
        f->y1 = fabsf(y1) < 1e-15f ? 0 : y1;
        f->y2 = fabsf(y2) < 1e-15f ? 0 : y2;
        f->x1 = x1;
        f->x2 = x2;
    } else {
        f->x1 = f->y1 = samples[BLOCK - 1];
        f->x2 = f->y2 = samples[BLOCK - 2];
    }
}

// Adds `in` with a volume that moves evenly from `from` to `to`.
void AddRamp(float* out, const float* in, float from, float to) {
    if (from == to) {
        for (int i = 0; i < BLOCK; i++) {
            out[i] += in[i] * to;
        }
        return;
    }
    float step = (to - from) / BLOCK;
    for (int i = 0; i < BLOCK; i++) {
        from += step;
        out[i] += in[i] * from;
    }
}

}  // namespace

void Fader::Set(float to, int over) {
    target = to;
    frames = over > 0 ? over : 0;
    if (frames == 0) {
        value = to;
    }
}

float Fader::Step() {
    if (frames > 0) {
        value += (target - value) / frames;
        if (--frames == 0) {
            value = target;
        }
    }
    return value;
}

// ---- WaveReader ----

void WaveReader::Start(const WaveData& data) {
    wave = data;
    position = 0;
    for (int c = 0; c < wave.channels; c++) {
        const WaveData::Adpcm& a = wave.channel[c].adpcm;
        history[c] = {a.header, a.history[0], a.history[1]};
    }
}

// Decodes frames up to the next end or loop.
int WaveReader::ReadRun(float* const* out, int count) {
    if (count > wave.info.frames - position) {
        count = static_cast<int>(wave.info.frames - position);
    }
    for (int c = 0; c < wave.channels; c++) {
        const uint8_t* samples = wave.channel[c].samples;
        float* to = out != nullptr ? out[c] : nullptr;
        if (wave.codec == Codec_Adpcm) {
            const int16_t* coefficients = wave.channel[c].adpcm.coefficients;
            int header = history[c].header, last = history[c].last, before = history[c].before;
            const uint8_t* frame = samples + position / 14 * 8;
            int index = static_cast<int>(position % 14);
            for (int i = 0; i < count; i++) {
                if (index == 0) {
                    header = frame[0];
                }
                int byte = frame[1 + index / 2];
                int nibble = (index & 1) == 0 ? byte >> 4 : byte & 15;
                nibble = nibble >= 8 ? nibble - 16 : nibble;
                const int16_t* pair = coefficients + (header >> 4 & 7) * 2;
                int value = Clamp16((nibble * (2048 << (header & 15)) + 1024 + pair[0] * last + pair[1] * before) >> 11);
                before = last;
                last = value;
                if (to != nullptr) {
                    to[i] = value * (1.0f / 32768);
                }
                if (++index == 14) {
                    index = 0;
                    frame += 8;
                }
            }
            history[c] = {header, last, before};
        } else if (to != nullptr) {
            for (int i = 0; i < count; i++) {
                if (wave.codec == Codec_Pcm8) {
                    to[i] = static_cast<int8_t>(samples[position + i]) * (1.0f / 128);
                } else {
                    int16_t value;
                    memcpy(&value, samples + (position + i) * 2, 2);
                    to[i] = value * (1.0f / 32768);
                }
            }
        }
    }
    position += count;
    return count;
}

int WaveReader::Read(float* const* out, int count) {
    int done = 0;
    while (done < count) {
        if (position >= wave.info.frames) {
            if (!wave.info.loop) {
                break;
            }
            position = wave.info.loopStart;
            for (int c = 0; c < wave.channels; c++) {
                const WaveData::Adpcm& a = wave.channel[c].adpcm;
                history[c] = {a.loopHeader, a.loopHistory[0], a.loopHistory[1]};
            }
        }
        float* to[WAVE_CHANNELS_MAX] = {};
        for (int c = 0; out != nullptr && c < wave.channels; c++) {
            to[c] = out[c] + done;
        }
        done += ReadRun(out != nullptr ? to : nullptr, count - done);
    }
    return done;
}

void WaveReader::Skip(int64_t count) {
    if (wave.info.loop && count > wave.info.frames) {
        count = wave.info.loopStart + (count - wave.info.loopStart) % (wave.info.frames - wave.info.loopStart);
    }
    while (count > 0) {
        int step = Read(nullptr, count < 0x10000 ? static_cast<int>(count) : 0x10000);
        if (step == 0) {
            break;
        }
        count -= step;
    }
}

// ---- Resampler ----

void Resampler::Reset() {
    memset(history, 0, sizeof(history));
    fraction = 0;
}

int Resampler::Needed(double ratio) const { return static_cast<int>(fraction + BLOCK * ratio); }

void Resampler::Run(float* const* in, float (*out)[BLOCK], int channels, double ratio) {
    int needed = Needed(ratio);
    bool plain = ratio == 1.0 && fraction == 0.0;
    for (int c = 0; c < channels; c++) {
        memcpy(in[c], history[c], sizeof(history[c]));
        if (plain) {
            memcpy(out[c], in[c] + TAPS / 2 - 1, BLOCK * sizeof(float));
        } else {
            for (int i = 0; i < BLOCK; i++) {
                double at = fraction + i * ratio;
                int index = static_cast<int>(at);
                float phase = static_cast<float>(at - index) * PHASES;
                // Right before the next sample the phase may round up to a whole one.
                int row = phase < PHASES ? static_cast<int>(phase) : PHASES - 1;
                float part = phase - row;
                const float* a = s_Sinc.weight[row];
                const float* b = s_Sinc.weight[row + 1];
                const float* from = in[c] + index;
                float sum = 0;
                for (int tap = 0; tap < TAPS; tap++) {
                    sum += from[tap] * (a[tap] + (b[tap] - a[tap]) * part);
                }
                out[c][i] = sum;
            }
        }
        memcpy(history[c], in[c] + needed, sizeof(history[c]));
    }
    fraction += BLOCK * ratio - needed;
    // Rounding must not carry a sound at its own rate away from the plain case.
    if (fraction < 1e-9) {
        fraction = 0;
    }
}

// ---- voices ----

void Voice::Reset() {
    resampler.Reset();
    memset(filter, 0, sizeof(filter));
    memset(gain, 0, sizeof(gain));
    started = false;
    tail = 0;
}

bool MixVoice(Voice* voice, const VoiceSettings& settings, int channels, VoiceSource source, void* context,
              const nn::atk::SubMix* mix, int* consumed) {
    double ratio = settings.ratio;
    ratio = ratio > PITCH_MAX ? PITCH_MAX : ratio > 0.001 ? ratio : 0.001;
    float* in[WAVE_CHANNELS_MAX] = {s_Input[0], s_Input[1]};
    float* fresh[WAVE_CHANNELS_MAX] = {in[0] + Resampler::TAPS, in[1] + Resampler::TAPS};
    int needed = voice->resampler.Needed(ratio);
    bool ended = false;
    int got = source(context, fresh, needed, &ended);
    *consumed = got;
    for (int c = 0; c < channels; c++) {
        memset(fresh[c] + got, 0, (needed - got) * sizeof(float));
    }
    if (ended) {
        // The last samples still have to come through the resampler.
        voice->tail += needed - got;
    }
    float out[WAVE_CHANNELS_MAX][BLOCK];
    voice->resampler.Run(in, out, channels, ratio);

    BiquadCoefficients biquad;
    bool filtered = MakeBiquad(settings.filterType, settings.filterValue, &biquad);
    SubMixState* state = GetSubMixState(mix, false);
    for (int c = 0; c < channels; c++) {
        Filter(&voice->filter[c], settings.lowPass, filtered ? &biquad : nullptr, out[c]);
        if (state == nullptr) {
            continue;
        }
        for (int b = 0; b < state->busCount; b++) {
            for (int o = 0; o < state->channelCount; o++) {
                float to = settings.gain[c][b][o];
                float from = voice->started ? voice->gain[c][b][o] : to;
                if (from != 0.0f || to != 0.0f) {
                    AddRamp(state->samples[b][o], out[c], from, to);
                    state->used[b] = true;
                }
            }
        }
    }
    memcpy(voice->gain, settings.gain, sizeof(voice->gain));
    voice->started = true;
    return !(ended && voice->tail >= Resampler::TAPS);
}

// ---- the mixes ----

SubMixState* GetSubMixState(const nn::atk::SubMix* mix, bool make) {
    SubMixState* room = nullptr;
    for (SubMixState& state : s_SubMixes) {
        if (state.owner == mix && mix != nullptr) {
            return &state;
        }
        if (state.owner == nullptr && room == nullptr) {
            room = &state;
        }
    }
    if (!make || room == nullptr || mix == nullptr) {
        return nullptr;
    }
    memset(static_cast<void*>(room), 0, sizeof(*room));
    room->owner = mix;
    return room;
}

const nn::atk::SubMix* GetFirstSubMix() {
    for (const SubMixState& state : s_SubMixes) {
        if (state.owner != nullptr) {
            return state.owner;
        }
    }
    return nullptr;
}

void ReleaseSubMixState(const nn::atk::SubMix* mix) {
    if (SubMixState* state = GetSubMixState(mix, false)) {
        state->owner = nullptr;
    }
}

void BeginBlock() {
    // Numbers too small to hear count as 0: a dying echo would slow the processor down.
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#elif defined(__aarch64__)
    uint64_t fpcr = 0;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    fpcr |= (UINT64_C(1) << 24);  // FZ: flush denormals to zero
    asm volatile("msr fpcr, %0" : : "r"(fpcr));
#endif
    for (SubMixState& state : s_SubMixes) {
        if (state.owner != nullptr) {
            memset(state.samples, 0, sizeof(state.samples));
            memset(state.used, 0, sizeof(state.used));
        }
    }
    memset(s_Final, 0, sizeof(s_Final));
}

void EndBlock(float volume, bool mono, float* interleaved) {
    static float s_Volume = 1.0f;
    for (SubMixState& state : s_SubMixes) {
        if (state.owner == nullptr) {
            continue;
        }
        for (int b = 0; b < state.busCount; b++) {
            // Effects run on silence too: a reverb rings on.
            RunEffects(state.owner, b, state.samples[b], state.channelCount);
            // The only receiver is the final mix, which has one bus.
            float gain = state.destination != nullptr ? state.bus[b].volume * state.bus[b].send[0] : 0.0f;
            if (gain == 0.0f) {
                continue;
            }
            for (int c = 0; c < state.channelCount; c++) {
                AddRamp(s_Final[c], state.samples[b][c], gain, gain);
            }
        }
    }
    RunEffects(&::snd::target::AudioSystem::GetInstance()->m_FinalMix, FINAL_BUS, s_Final, CHANNELS);
    float step = (volume - s_Volume) / BLOCK;
    for (int i = 0; i < BLOCK; i++) {
        s_Volume += step;
        float* frame = interleaved + i * CHANNELS;
        for (int c = 0; c < CHANNELS; c++) {
            float x = s_Final[c][i] * s_Volume;
            // A NaN from a damaged file or a setting must not reach the device.
            frame[c] = x == x && fabsf(x) < 1000.0f ? x : 0.0f;
        }
        if (mono) {
            float sum = (frame[0] + frame[1] + frame[2] + frame[3]) * 0.5f + frame[4] * 0.70710678f;
            memset(frame, 0, CHANNELS * sizeof(float));
            frame[0] = frame[1] = sum;
        }
    }
    s_Volume = volume;
    // They have their own way to the device on the console: neither the master volume nor the effects touch them.
    MixAudioOutputs(interleaved);
}

}  // namespace snd
}  // namespace pce
