#include "capture.h"

#include <string.h>

#include <algorithm>
#include <atomic>

#include "pce/audio.h"

namespace pce {
namespace tools {
namespace {

const size_t LISTENERS_MAX = 4;
std::atomic<SoundListener> s_Listeners[LISTENERS_MAX];

/** The mixer's block, six channels made two: the middle and the rear ones at 0.7. */
void Hear(const float* samples) {
    int16_t pairs[audio::BLOCK_FRAMES * 2];
    for (int i = 0; i < audio::BLOCK_FRAMES; i++, samples += audio::CHANNEL_COUNT) {
        const float sides[2] = {samples[0] + 0.7f * (samples[2] + samples[4]), samples[1] + 0.7f * (samples[3] + samples[4])};
        for (int side = 0; side < 2; side++) {
            pairs[i * 2 + side] = static_cast<int16_t>(std::min(std::max(sides[side], -1.0f), 1.0f) * 32767.0f);
        }
    }
    for (const std::atomic<SoundListener>& slot : s_Listeners) {
        if (const SoundListener listener = slot) {
            listener(pairs, audio::BLOCK_FRAMES);
        }
    }
}

}  // namespace

void AddSoundListener(SoundListener listener) {
    RemoveSoundListener(listener);
    for (std::atomic<SoundListener>& slot : s_Listeners) {
        if (slot == nullptr) {
            slot = listener;
            audio::SetListener(Hear);
            return;
        }
    }
}

void RemoveSoundListener(SoundListener listener) {
    bool isAny = false;
    for (std::atomic<SoundListener>& slot : s_Listeners) {
        if (slot == listener) {
            slot = nullptr;
        }
        isAny = isAny || slot != nullptr;
    }
    if (!isAny) {
        audio::SetListener(nullptr);
    }
}

void ConvertPicture(const gfx::Picture& picture, int fullWidth, int fullHeight, uint8_t* nv12) {
    const size_t size = static_cast<size_t>(fullWidth) * static_cast<size_t>(fullHeight);
    memset(nv12, 16, size);
    memset(nv12 + size, 128, size / 2);
    int width = fullWidth, height = picture.height * fullWidth / picture.width;
    if (height > fullHeight) {
        height = fullHeight;
        width = picture.width * fullHeight / picture.height;
    }
    width &= ~1;
    height &= ~1;
    const int left = (fullWidth - width) / 2 & ~1, top = (fullHeight - height) / 2 & ~1;
    // The middle of each quarter of what a small pixel covers.
    const auto take = [&](int x, int y, int rgb[3]) {
        rgb[0] = rgb[1] = rgb[2] = 0;
        for (int i = 0; i < 4; i++) {
            const int fromX = (4 * x + 1 + (i & 1) * 2) * picture.width / (4 * width);
            const int fromY = (4 * y + 1 + (i >> 1) * 2) * picture.height / (4 * height);
            const uint8_t* pixel = picture.pixels.data() + (static_cast<size_t>(fromY) * picture.width + fromX) * 4;
            for (int c = 0; c < 3; c++) {
                rgb[c] += pixel[c];
            }
        }
    };
    for (int y = 0; y < height; y += 2) {
        for (int x = 0; x < width; x += 2) {
            int sum[3] = {0, 0, 0};
            for (int i = 0; i < 4; i++) {
                int rgb[3];
                take(x + (i & 1), y + (i >> 1), rgb);
                // rgb is 4 times the colour; the factors are in 65536ths.
                nv12[(top + y + (i >> 1)) * fullWidth + left + x + (i & 1)] =
                    static_cast<uint8_t>(16 + ((11966 * rgb[0] + 40254 * rgb[1] + 4064 * rgb[2]) >> 18));
                for (int c = 0; c < 3; c++) {
                    sum[c] += rgb[c];
                }
            }
            uint8_t* color = nv12 + size + (top + y) / 2 * fullWidth + left + x;
            color[0] = static_cast<uint8_t>(128 + ((-6596 * sum[0] - 22189 * sum[1] + 28784 * sum[2]) >> 20));
            color[1] = static_cast<uint8_t>(128 + ((28784 * sum[0] - 26145 * sum[1] - 2639 * sum[2]) >> 20));
        }
    }
}

}  // namespace tools
}  // namespace pce
