// The effects: reverb, delay, limiter, compressor. nn::atk's (on the buses, atk_effects.cpp) and nn::audio's (which the
// game's own effects call, nn_audio.cpp) are the same ones. They live in memory the game gives. Samples are floats, 1.0
// for full scale; `samples` holds one block of each channel.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "nn/audio/audio_Effect.h"
#include "pce/audio.h"

namespace pce {
namespace snd {

const int EFFECT_CHANNELS = 6;

struct ReverbSettings {
    float dry = 0, early = 0, late = 0;  // volumes; the last two are of the whole echo's power
    float inputCut = 0;  // of the low-pass at the input, 0 for none
    float decaySeconds = 1;
    float highDecayRatio = 1;  // high tones die away in this share of the time
    float highHertz = 5000;
    int earlyDelay = 0, lateDelay = 0;  // in frames
    float diffusion = 0.6f;
    float size = 1;  // of the room, up to 1
};
ReverbSettings MakeSettings(const nn::audio::ReverbParameterSet& parameters);
ReverbSettings MakeSettings(const nn::audio::I3dl2ReverbParameterSet& parameters);

class Reverb {
public:
    void Start(int channels, const ReverbSettings& settings);
    void Set(const ReverbSettings& settings);
    void Run(float (*samples)[audio::BLOCK_FRAMES]);

private:
    static const int LINES = 8;
    static const int LINE_FRAMES = 4096;
    static const int INPUT_FRAMES = 8192;
    static const int DIFFUSER_FRAMES = 1024;
    static const int TAPS = 5;

    int m_Channels;
    uint32_t m_Position;
    ReverbSettings m_Settings;
    int m_Length[LINES];
    float m_Decay[LINES], m_Damp[LINES];
    float m_LateScale;
    float m_Dry, m_Early, m_Late;  // as they are now; they move to the settings within a block
    float m_Low[EFFECT_CHANNELS];
    float m_LineLow[LINES];
    float m_Input[EFFECT_CHANNELS][INPUT_FRAMES];
    float m_Diffuser[EFFECT_CHANNELS][2][DIFFUSER_FRAMES];
    float m_Line[LINES][LINE_FRAMES];
};

class Delay {
public:
    static size_t Size(nn::TimeSpan longest, int channels);
    void Start(size_t size, int channels, const nn::audio::DelayParameterSet& parameters);
    void Set(const nn::audio::DelayParameterSet& parameters);
    void Run(float (*samples)[audio::BLOCK_FRAMES]);

private:
    int m_Channels, m_Room, m_Delay, m_Position;
    nn::audio::DelayParameterSet m_Settings;
    float m_Low[EFFECT_CHANNELS];
    float m_Line[1];  // m_Room frames for each channel
};

struct LimiterSettings {
    float threshold = 1, inGain = 1, outGain = 1;
    nn::TimeSpan attack = {}, release = {}, lookAhead = {};
};

// Turns the sound down before a peak comes; to know of it, it holds the sound back.
class Limiter {
public:
    static size_t Size(nn::TimeSpan longest, int channels);
    void Start(size_t size, int channels, const LimiterSettings& settings);
    void Set(const LimiterSettings& settings);
    void Run(float (*samples)[audio::BLOCK_FRAMES]);

private:
    int m_Channels, m_Room, m_Delay, m_Position, m_HoldLeft;
    LimiterSettings m_Settings;
    float m_Attack, m_Release, m_Hold, m_Level;
    float m_Line[1];
};

struct Compressor {
    bool used, enabled;
    int channels;
    float threshold, ratio, outGain;  // decibels, but for the ratio
    float attack, release;            // the share of the way done per frame
    float level;                      // the power it hears

    void Run(float (*samples)[audio::BLOCK_FRAMES]);
};

// How much of the way to a new value is done per frame if it is to take this long.
float SpeedOf(nn::TimeSpan time);

}  // namespace snd
}  // namespace pce
