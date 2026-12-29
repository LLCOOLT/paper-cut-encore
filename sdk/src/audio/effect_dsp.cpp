#include "effect_dsp.h"

#include <math.h>
#include <string.h>

namespace pce {
namespace snd {

namespace {

const int BLOCK = audio::BLOCK_FRAMES;
const float RATE = audio::SAMPLE_RATE;

float Clamp(float v, float lo, float hi) { return v > hi ? hi : v > lo ? v : lo; }  // lo for a NaN
int Frames(nn::TimeSpan time) {
    int64_t ns = time.GetNanoSeconds();
    return ns <= 0 ? 0 : static_cast<int>((ns < 10000000000LL ? ns : 10000000000LL) * 48 / 1000000);
}
float FromMillibels(float gain) { return powf(10.0f, Clamp(gain, -10000.0f, 2000.0f) / 2000.0f); }

// The factor of the filter y += (1 - a) * (x - y) that leaves the share `gain` of a tone.
float LowPassFor(float gain, float hertz) {
    if (gain >= 0.9999f) {
        return 0.0f;
    }
    double r = gain * gain, k = 1.0 - r;
    double b = 1.0 - r * cos(6.283185307 * Clamp(hertz, 20.0f, 20000.0f) / RATE);
    return Clamp(static_cast<float>((b - sqrt(b * b - k * k)) / k), 0.0f, 0.9999f);
}

// Rows of a Hadamard matrix: every row goes to all lines with the same power and is unlike the others.
float Sign(int row, int line) { return __builtin_parity(row & line) != 0 ? -1.0f : 1.0f; }

const float EIGHTH_ROOT = 0.35355339f;
const int LINE_LENGTH[8] = {1423, 1777, 2137, 2557, 2909, 3301, 3671, 4019};
const int DIFFUSER_LENGTH[6][2] = {{241, 733}, {263, 691}, {283, 769}, {307, 653}, {223, 809}, {331, 617}};
// Early echoes in frames after the first one, and their volumes (their powers add up to 1).
const int TAP_TIME[5] = {0, 331, 619, 877, 1129};
const float TAP_GAIN[5] = {0.66f, -0.47f, 0.39f, 0.33f, -0.29f};

}  // namespace

float SpeedOf(nn::TimeSpan time) {
    int frames = Frames(time);
    return frames < 1 ? 1.0f : 1.0f - expf(-1.0f / frames);
}

// ---- reverb ----

// What the modes stand for is not known; they are taken for rooms of growing size.
ReverbSettings MakeSettings(const nn::audio::ReverbParameterSet& p) {
    ReverbSettings s;
    s.dry = Clamp(p.dryGain, 0.0f, 1.0f);
    float wet = Clamp(p.outGain, 0.0f, 1.0f) * Clamp(p.reverbGain, 0.0f, 1.0f);
    s.early = wet * Clamp(p.earlyGain, 0.0f, 1.0f);
    s.late = wet * Clamp(p.lateGain, 0.0f, 1.0f);
    s.decaySeconds = Clamp(p.decayTimeSeconds, 0.05f, 30.0f);
    s.highDecayRatio = Clamp(p.highFreqDecayRatio, 0.05f, 1.0f);
    s.earlyDelay = s.lateDelay = static_cast<int>(Clamp(p.predelayTimeMilliSeconds, 0.0f, 300.0f) * RATE / 1000);
    s.diffusion = 0.3f + 0.4f * Clamp(p.coloration, 0.0f, 1.0f);
    s.size = 0.6f + 0.1f * Clamp(static_cast<float>(p.lateMode), 0.0f, 4.0f);
    return s;
}

// By the public I3DL2 guidelines: gains in hundredths of a decibel, times in seconds, shares in percent.
ReverbSettings MakeSettings(const nn::audio::I3dl2ReverbParameterSet& p) {
    ReverbSettings s;
    float room = FromMillibels(p.roomGain);
    s.dry = Clamp(p.dryGain, 0.0f, 1.0f);
    s.early = room * FromMillibels(p.reflectionsGain);
    s.late = room * FromMillibels(p.reverbGain);
    s.highHertz = Clamp(p.hfReference, 20.0f, 20000.0f);
    s.inputCut = LowPassFor(FromMillibels(p.roomHfGain), s.highHertz);
    s.decaySeconds = Clamp(p.lateReverbDecayTime, 0.05f, 30.0f);
    s.highDecayRatio = Clamp(p.lateReverbHfDecayRatio, 0.05f, 1.0f);
    s.earlyDelay = static_cast<int>(Clamp(p.reflectionsDelayTime, 0.0f, 0.3f) * RATE);
    s.lateDelay = s.earlyDelay + static_cast<int>(Clamp(p.reverbDelayTime, 0.0f, 0.1f) * RATE);
    s.diffusion = 0.65f * Clamp(p.diffusion, 0.0f, 100.0f) / 100.0f;
    s.size = 0.5f + 0.5f * Clamp(p.density, 0.0f, 100.0f) / 100.0f;
    return s;
}

void Reverb::Start(int channels, const ReverbSettings& settings) {
    memset(static_cast<void*>(this), 0, sizeof(*this));
    m_Channels = channels < 1 ? 1 : channels > EFFECT_CHANNELS ? EFFECT_CHANNELS : channels;
    Set(settings);
    m_Dry = m_Settings.dry;
    m_Early = m_Settings.early;
    m_Late = m_Settings.late;
}

void Reverb::Set(const ReverbSettings& settings) {
    m_Settings = settings;
    const int longest = INPUT_FRAMES - 1 - TAP_TIME[TAPS - 1];
    m_Settings.earlyDelay = settings.earlyDelay < longest ? settings.earlyDelay : longest;
    m_Settings.lateDelay = settings.lateDelay < longest ? settings.lateDelay : longest;
    float power = 0;
    for (int i = 0; i < LINES; i++) {
        m_Length[i] = static_cast<int>(LINE_LENGTH[i] * settings.size);
        float exponent = -3.0f * m_Length[i] / (settings.decaySeconds * RATE);
        m_Decay[i] = powf(10.0f, exponent);
        float high = powf(10.0f, exponent / settings.highDecayRatio);
        m_Damp[i] = LowPassFor(high / m_Decay[i], settings.highHertz);
        power += m_Decay[i] * m_Decay[i] / LINES;
    }
    // So that the power of the whole echo, over all channels, is that of the sound, however long it lasts.
    m_LateScale = sqrtf((1.0f - power) / power * LINES / m_Channels) * EIGHTH_ROOT;
}

void Reverb::Run(float (*samples)[audio::BLOCK_FRAMES]) {
    const ReverbSettings& s = m_Settings;
    const uint32_t inputMask = INPUT_FRAMES - 1, lineMask = LINE_FRAMES - 1, diffuserMask = DIFFUSER_FRAMES - 1;
    float dryStep = (s.dry - m_Dry) / BLOCK, earlyStep = (s.early - m_Early) / BLOCK, lateStep = (s.late - m_Late) / BLOCK;
    float sign[EFFECT_CHANNELS][LINES];
    for (int c = 0; c < m_Channels; c++) {
        for (int l = 0; l < LINES; l++) {
            sign[c][l] = Sign(c + 1, l) * EIGHTH_ROOT;
        }
    }
    for (int i = 0; i < BLOCK; i++) {
        uint32_t at = m_Position++;
        m_Dry += dryStep;
        m_Early += earlyStep;
        m_Late += lateStep;
        float line[LINES], sum = 0, into[LINES] = {};
        for (int l = 0; l < LINES; l++) {
            float x = m_Line[l][(at - m_Length[l]) & lineMask] * m_Decay[l];
            m_LineLow[l] += (1.0f - m_Damp[l]) * (x - m_LineLow[l]);
            line[l] = m_LineLow[l];
            sum += line[l];
        }
        for (int c = 0; c < m_Channels; c++) {
            float x = samples[c][i];
            x = fabsf(x) < 100.0f ? x : 0.0f;  // a NaN would never leave again
            m_Low[c] += (1.0f - s.inputCut) * (x - m_Low[c]);
            m_Input[c][at & inputMask] = m_Low[c];
            float in = m_Input[c][(at - s.lateDelay) & inputMask];
            for (int d = 0; d < 2; d++) {
                float old = m_Diffuser[c][d][(at - DIFFUSER_LENGTH[c][d]) & diffuserMask];
                float now = in + s.diffusion * old;
                m_Diffuser[c][d][at & diffuserMask] = now;
                in = old - s.diffusion * now;
            }
            for (int l = 0; l < LINES; l++) {
                into[l] += in * sign[c][l];
            }
        }
        for (int c = 0; c < m_Channels; c++) {
            float early = 0, late = 0;
            for (int t = 0; t < TAPS; t++) {
                // Every second echo comes from the other side.
                int from = (t & 1) != 0 && (c ^ 1) < m_Channels ? c ^ 1 : c;
                early += TAP_GAIN[t] * m_Input[from][(at - s.earlyDelay - TAP_TIME[t]) & inputMask];
            }
            for (int l = 0; l < LINES; l++) {
                late += line[l] * Sign(c, l);
            }
            samples[c][i] = samples[c][i] * m_Dry + early * m_Early + late * m_Late * m_LateScale;
        }
        // Every line goes back into every other; the power stays the same.
        for (int l = 0; l < LINES; l++) {
            m_Line[l][at & lineMask] = into[l] + line[l] - sum * (2.0f / LINES);
        }
    }
}

// ---- delay ----

size_t Delay::Size(nn::TimeSpan longest, int channels) {
    return sizeof(Delay) + (Frames(longest) + 1) * sizeof(float) * (channels > 0 ? channels : 1);
}

void Delay::Start(size_t size, int channels, const nn::audio::DelayParameterSet& parameters) {
    memset(static_cast<void*>(this), 0, size);
    m_Channels = channels < 1 ? 1 : channels > EFFECT_CHANNELS ? EFFECT_CHANNELS : channels;
    m_Room = static_cast<int>((size - offsetof(Delay, m_Line)) / sizeof(float) / m_Channels);
    Set(parameters);
}

void Delay::Set(const nn::audio::DelayParameterSet& parameters) {
    m_Settings = parameters;
    m_Settings.feedbackGain = Clamp(parameters.feedbackGain, 0.0f, 0.99f);
    m_Settings.channelSpread = Clamp(parameters.channelSpread, 0.0f, 1.0f);
    m_Settings.lowPassAmount = Clamp(parameters.lowPassAmount, 0.0f, 0.99f);
    m_Settings.inGain = Clamp(parameters.inGain, 0.0f, 1.0f);
    m_Settings.dryGain = Clamp(parameters.dryGain, 0.0f, 1.0f);
    m_Delay = Frames(parameters.delayTime);
    m_Delay = m_Delay < 1 ? 1 : m_Delay > m_Room ? m_Room : m_Delay;
}

void Delay::Run(float (*samples)[audio::BLOCK_FRAMES]) {
    const nn::audio::DelayParameterSet& s = m_Settings;
    for (int i = 0; i < BLOCK; i++) {
        int from = m_Position - m_Delay;
        from += from < 0 ? m_Room : 0;
        float echo[EFFECT_CHANNELS];
        for (int c = 0; c < m_Channels; c++) {
            echo[c] = m_Line[c * m_Room + from];
        }
        for (int c = 0; c < m_Channels; c++) {
            // The spread sends the echo over to the other side.
            int other = (c ^ 1) < m_Channels ? c ^ 1 : c;
            float back = echo[c] + s.channelSpread * (echo[other] - echo[c]);
            float x = samples[c][i];
            x = (fabsf(x) < 100.0f ? x : 0.0f) * s.inGain + back * s.feedbackGain;
            m_Low[c] += (1.0f - s.lowPassAmount) * (x - m_Low[c]);
            m_Line[c * m_Room + m_Position] = m_Low[c];
            samples[c][i] = samples[c][i] * s.dryGain + echo[c];
        }
        m_Position = m_Position + 1 < m_Room ? m_Position + 1 : 0;
    }
}

// ---- limiter ----

size_t Limiter::Size(nn::TimeSpan longest, int channels) {
    return sizeof(Limiter) + (Frames(longest) + 1) * sizeof(float) * (channels > 0 ? channels : 1);
}

void Limiter::Start(size_t size, int channels, const LimiterSettings& settings) {
    memset(static_cast<void*>(this), 0, size);
    m_Channels = channels < 1 ? 1 : channels > EFFECT_CHANNELS ? EFFECT_CHANNELS : channels;
    m_Room = static_cast<int>((size - offsetof(Limiter, m_Line)) / sizeof(float) / m_Channels);
    Set(settings);
}

void Limiter::Set(const LimiterSettings& settings) {
    m_Settings = settings;
    m_Settings.threshold = Clamp(settings.threshold, 0.0001f, 1.0f);
    m_Delay = Frames(settings.lookAhead);
    m_Delay = m_Delay < 1 ? 1 : m_Delay > m_Room ? m_Room : m_Delay;
    // It has to be down by the time the peak is there.
    int attack = Frames(settings.attack);
    attack = attack < m_Delay ? attack : m_Delay;
    m_Attack = attack < 1 ? 1.0f : 1.0f - expf(-5.0f / attack);
    m_Release = SpeedOf(settings.release);
}

void Limiter::Run(float (*samples)[audio::BLOCK_FRAMES]) {
    const float threshold = m_Settings.threshold;
    for (int i = 0; i < BLOCK; i++) {
        int from = m_Position - m_Delay;
        from += from < 0 ? m_Room : 0;
        float peak = 0, out[EFFECT_CHANNELS];
        for (int c = 0; c < m_Channels; c++) {
            out[c] = m_Line[c * m_Room + from];
            float x = samples[c][i] * m_Settings.inGain;
            x = fabsf(x) < 1000.0f ? x : 0.0f;
            m_Line[c * m_Room + m_Position] = x;
            peak = fabsf(x) > peak ? fabsf(x) : peak;
        }
        m_Position = m_Position + 1 < m_Room ? m_Position + 1 : 0;
        if (peak >= m_Hold || --m_HoldLeft <= 0) {
            m_Hold = peak;
            m_HoldLeft = m_Delay;
        }
        m_Level += (m_Hold - m_Level) * (m_Hold > m_Level ? m_Attack : m_Release);
        float gain = m_Level > threshold ? threshold / m_Level : 1.0f;
        for (int c = 0; c < m_Channels; c++) {
            samples[c][i] = Clamp(out[c] * gain, -threshold, threshold) * m_Settings.outGain;
        }
    }
}

// ---- compressor ----

void Compressor::Run(float (*samples)[audio::BLOCK_FRAMES]) {
    for (int i = 0; i < BLOCK; i++) {
        float power = 0;
        for (int c = 0; c < channels; c++) {
            float x = samples[c][i];
            power = x * x > power ? x * x : power;
        }
        power = power < 1e6f ? power : 0.0f;
        level += (power - level) * (power > level ? attack : release);
        float over = 10.0f * log10f(level + 1e-12f) - threshold;
        float decibels = outGain - (over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f);
        float gain = powf(10.0f, decibels / 20.0f);
        for (int c = 0; c < channels; c++) {
            samples[c][i] *= gain;
        }
    }
}

}  // namespace snd
}  // namespace pce
