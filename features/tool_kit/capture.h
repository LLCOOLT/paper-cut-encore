#pragma once
// The game's picture and sound in the form a video takes them.

#include <stdint.h>

#include "pce/gfx.h"

namespace pce {
namespace tools {

/**
 * Brings `picture` to `width` x `height` (even numbers), with black bars where its shape is another, as NV12 in the colours
 * of HD video. `nv12` has room for width * height * 3 / 2 bytes. Any thread.
 */
void ConvertPicture(const gfx::Picture& picture, int width, int height, uint8_t* nv12);

/** Gets the mixed sound in pairs, left and right, at VideoWriter::SOUND_RATE. It is called on the sound's own thread: be quick. */
typedef void (*SoundListener)(const int16_t* samples, int frames);
/** Several can listen at once. Only for the main thread. */
void AddSoundListener(SoundListener listener);
/** The listener may still be called once more, by a block that was under way. */
void RemoveSoundListener(SoundListener listener);

}  // namespace tools
}  // namespace pce
