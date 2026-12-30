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
/**
 * The matrices at `address` are a part of `figure` (any number but 0), whose parts all move together or not at all.
 * An odd number: only where they are drawn without depth, as the paper characters are.
 */
void TellFigure(uint64_t address, uint64_t figure);
/** The bytes at `address` are about `thing` now (any number but 0): in the frame before they may have been about another. */
void TellThing(uint64_t address, uint64_t thing);
/**
 * The bytes at `address` are a list with only what is seen in it, so that one thing has another place in each frame: which things its
 * first `count` elements of `stride` bytes are. The list may be there several times, each `room` elements after the one before.
 */
void TellOrder(uint64_t address, uint32_t stride, uint32_t room, const uint32_t* things, size_t count);
/** Several lists of the same things in one buffer, by their offsets: each with room for `room` elements. BYTES_CUES: not moved. */
struct ListPart {
    uint32_t offset, stride, room;
    BytesKind kind;
};
void TellLists(uint64_t address, const ListPart* parts, size_t partCount, const uint32_t* things, size_t count);
/** A texture's handle, as the game writes it into its buffers: it looks like a number, and there is nothing between two of them. */
void TellHandle(uint32_t handle);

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
