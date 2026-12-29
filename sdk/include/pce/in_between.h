#pragma once
// What the pictures between the game's (host/src/vulkan/replay.h) need to know of the game's data: which bytes of one frame are the
// same thing as which bytes of the frame before, and what they mean. Any thread may call these. They change nothing in the game.

#include <stddef.h>
#include <stdint.h>

namespace pce {
namespace gfx {

enum BytesKind : uint8_t {
    BYTES_NUMBERS,   // floats, and whatever is no float stays as it is
    BYTES_MATRICES,  // three rows of four floats, again and again
    BYTES_SHAPE,     // one of those, then numbers
    BYTES_CAMERA,    // gfx::Camera::Uniform
    BYTES_VERTICES,  // in the layout they are drawn with
    BYTES_CUES,      // what a press is timed by: never between two frames
};

/**
 * The game keeps `size` bytes twice, at `a` and at `b`, and writes them in turn. `scrolls`: where in them the shaders' 2D transforms are
 * (eight floats, the fifth and sixth move the texture), whose moves go round.
 */
void AddTwinBytes(uint64_t a, uint64_t b, size_t size, BytesKind kind, const uint16_t* scrolls = nullptr, size_t scrollCount = 0);
void RemoveTwinBytes(uint64_t a);

/** Bytes that have a new place each frame, and which of them are the same: those with the same `name`. For the next submission. */
struct BytesName {
    uint64_t name = 0;
    BytesKind kind = BYTES_NUMBERS;
    // Of a list: the bytes of an element, and where in it the ones are that tell it from the others. 0 bytes: by its number.
    uint32_t stride = 0, idOffset = 0, idBytes = 0;
};
void NameBytes(const void* address, size_t size, const BytesName& name);
/** Whether anybody wants the names now. */
bool WantsNames();

}  // namespace gfx
}  // namespace pce
