// Each speaker reaches each ear through a small head model, with no measured data: C. P. Brown and R. O. Duda's
// structural model ("A structural model for binaural sound synthesis", IEEE Trans. Speech and Audio Processing 6(5),
// 1998), a sphere's head shadow as a one-pole, one-zero filter whose high frequencies rise for the ear facing the sound
// and fall for the far one, and the sphere's delay between the ears; plus a gentle high-frequency roll-off for the
// sounds behind (the outer ear's shadow), so front and back differ.

#include <math.h>

#include "pcc/audio.h"

namespace pcc {
namespace audio {

namespace {

const float PI = 3.14159265f;

int16_t ToSample(float value) {
    return value > 32767.0f ? 32767 : value < -32768.0f ? -32768 : int16_t(value);
}

}  // namespace

/** One ear's filter and delay for a sound at `angle` (radians, 0 ahead, positive to the right); `side`: -1 the left
 *  ear, 1 the right. */
Headphones::Ear Headphones::MakeEar(float angle, int side, float rate) {
    const float headRadius = 0.0875f, soundSpeed = 343.0f;  // m, m/s
    const float beta = 2.0f * soundSpeed / headRadius;      // the shadow's corner (rad/s)
    const float alphaMin = 0.1f, thetaMin = 150.0f * PI / 180.0f;
    const float k = 2.0f * rate;                         // the bilinear transform's
    float theta = fabsf(angle - float(side) * PI / 2.0f);  // from the ear's axis
    if (theta > PI) {
        theta = 2.0f * PI - theta;
    }
    const float alpha = 1.0f + alphaMin / 2.0f + (1.0f - alphaMin / 2.0f) * cosf(theta / thetaMin * PI);
    Ear ear;
    // H(s) = (alpha s + beta) / (s + beta)
    ear.b0 = (alpha * k + beta) / (k + beta);
    ear.b1 = (beta - alpha * k) / (k + beta);
    ear.a1 = (beta - k) / (k + beta);
    // the delay to this ear: shorter facing the sound, longer around the head
    const float way = theta < PI / 2.0f ? -cosf(theta) : theta - PI / 2.0f;
    ear.delay = (headRadius / soundSpeed) * (1.0f + way) * rate;
    return ear;
}

Headphones::Headphones(int rate) {
    const float angles[SPEAKERS] = {-30.0f, 30.0f, -110.0f, 110.0f};
    const float hz = float(rate < 8000 ? 8000 : rate > 192000 ? 192000 : rate);
    for (int i = 0; i < SPEAKERS; i++) {
        const float angle = angles[i] * (PI / 180.0f);
        m_Speakers[i].ears[0] = MakeEar(angle, -1, hz);
        m_Speakers[i].ears[1] = MakeEar(angle, 1, hz);
        m_Speakers[i].rear = i >= 2 ? 0.45f : 0.0f;
    }
    // about 5 kHz: 0.62 at 32 kHz
    m_RearLowPass = 1.0f - powf(1.0f - 0.62f, 32000.0f / hz);
}

float Headphones::GetDelayed(const Speaker& speaker, float delay) {
    const int whole = int(delay);
    const float part = delay - float(whole);
    const float a = speaker.line[(speaker.at - whole + DELAY_MAX * 2) % DELAY_MAX];
    const float b = speaker.line[(speaker.at - whole - 1 + DELAY_MAX * 2) % DELAY_MAX];
    return a + (b - a) * part;
}

float Headphones::Filter(Ear* ear, float in) {
    const float out = ear->b0 * in + ear->b1 * ear->lastIn - ear->a1 * ear->lastOut;
    ear->lastIn = in;
    ear->lastOut = out;
    return out;
}

void Headphones::Mix(const float speakers[4], float ears[2]) {
    float left = 0.0f, right = 0.0f;
    for (int i = 0; i < SPEAKERS; i++) {
        Speaker& speaker = m_Speakers[i];
        float in = speakers[i];
        if (speaker.rear > 0.0f) {
            speaker.lowPass += m_RearLowPass * (in - speaker.lowPass);
            in += speaker.rear * (speaker.lowPass - in);
        }
        speaker.at = (speaker.at + 1) % DELAY_MAX;
        speaker.line[speaker.at] = in;
        left += Filter(&speaker.ears[0], GetDelayed(speaker, speaker.ears[0].delay));
        right += Filter(&speaker.ears[1], GetDelayed(speaker, speaker.ears[1].delay));
    }
    // both ears hear every speaker's lows: about the stereo mix's level
    ears[0] = left * 0.6f;
    ears[1] = right * 0.6f;
}

void Headphones::Mix(int16_t* stereo, const int32_t* surround, const int32_t* rearLeft, const int32_t* rearRight,
                     size_t frames) {
    for (size_t i = 0; i < frames; i++) {
        const float both = surround != nullptr ? float(surround[i]) : 0.0f;
        const float speakers[SPEAKERS] = {float(stereo[2 * i]), float(stereo[2 * i + 1]),
                                          both + (rearLeft != nullptr ? float(rearLeft[i]) : 0.0f),
                                          both + (rearRight != nullptr ? float(rearRight[i]) : 0.0f)};
        float ears[2];
        Mix(speakers, ears);
        stereo[2 * i] = ToSample(ears[0]);
        stereo[2 * i + 1] = ToSample(ears[1]);
    }
}

}  // namespace audio
}  // namespace pcc
