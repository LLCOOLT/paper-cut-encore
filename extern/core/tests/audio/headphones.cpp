#include <math.h>
#include <stdlib.h>

#include <vector>

#include "check.h"
#include "pcc/audio.h"

using namespace pcc::audio;

namespace {

/** A click from one speaker: when each ear hears the most of it (samples), and how much. */
struct Click {
    int at[2] = {};
    float size[2] = {};
};

Click PlayClick(int rate, int speaker) {
    Headphones headphones(rate);
    Click click;
    for (int i = 0; i < 200; i++) {
        float speakers[4] = {}, ears[2];
        speakers[speaker] = i == 0 ? 1.0f : 0.0f;
        headphones.Mix(speakers, ears);
        for (int e = 0; e < 2; e++) {
            if (fabsf(ears[e]) > click.size[e]) {
                click.size[e] = fabsf(ears[e]);
                click.at[e] = i;
            }
        }
    }
    return click;
}

void TestSides() {
    for (const int rate : {32000, 48000, 192000}) {
        const Click left = PlayClick(rate, 0), right = PlayClick(rate, 1);
        const Click rearLeft = PlayClick(rate, 2), rearRight = PlayClick(rate, 3);
        // the near ear first and louder; about 0.25 ms apart in front
        CHECK(left.at[0] < left.at[1] && left.size[0] > 1.5f * left.size[1]);
        CHECK(fabs((left.at[1] - left.at[0]) * 1000.0 / rate - 0.26) < 0.05);
        CHECK(rearLeft.at[0] < rearLeft.at[1] && rearLeft.size[0] > rearLeft.size[1]);
        // the same from the other side
        for (int e = 0; e < 2; e++) {
            CHECK(left.at[e] == right.at[1 - e] && fabsf(left.size[e] - right.size[1 - e]) < 1e-3f);
            CHECK(rearLeft.at[e] == rearRight.at[1 - e] && fabsf(rearLeft.size[e] - rearRight.size[1 - e]) < 1e-3f);
        }
    }
}

void TestBlock() {
    // a steady sound reaches both ears at 0.6 of its level, from wherever it comes
    const size_t frames = 2000;
    std::vector<int16_t> stereo(frames * 2);
    for (size_t i = 0; i < frames; i++) {
        stereo[i * 2] = 1000;
        stereo[i * 2 + 1] = 2000;
    }
    std::vector<int16_t> front = stereo;
    Headphones(32000).Mix(front.data(), nullptr, nullptr, nullptr, frames);
    CHECK(abs(front[frames * 2 - 2] - 1800) <= 1 && abs(front[frames * 2 - 1] - 1800) <= 1);
    const std::vector<int32_t> surround(frames, 500), rear(frames, 1000);
    std::vector<int16_t> all = stereo;
    Headphones(32000).Mix(all.data(), surround.data(), rear.data(), rear.data(), frames);
    CHECK(abs(all[frames * 2 - 2] - 3600) <= 1 && abs(all[frames * 2 - 1] - 3600) <= 1);

    // in pieces the same as in one
    std::vector<int16_t> pieces = stereo;
    Headphones headphones(32000);
    for (size_t at = 0; at < frames; at += 160) {
        const size_t count = frames - at < 160 ? frames - at : 160;
        headphones.Mix(&pieces[at * 2], &surround[at], &rear[at], &rear[at], count);
    }
    CHECK(pieces == all);

    // too loud: held at the largest number
    const std::vector<int32_t> loud(frames, 1 << 30), low(frames, -(1 << 30));
    std::vector<int16_t> high = stereo, deep = stereo;
    Headphones(32000).Mix(high.data(), loud.data(), nullptr, nullptr, frames);
    Headphones(32000).Mix(deep.data(), low.data(), nullptr, nullptr, frames);
    CHECK(high.back() == 32767 && deep.back() == -32768);

    // a rate out of range is brought into it
    CHECK(PlayClick(1 << 30, 0).size[0] > 0.0f && PlayClick(0, 0).size[0] > 0.0f);
}

}  // namespace

int main() {
    TestSides();
    TestBlock();
    return Finish();
}
