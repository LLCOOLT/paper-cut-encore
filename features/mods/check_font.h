#pragma once
#include <stddef.h>
#include <stdint.h>

#include <string>

namespace pce {
namespace mods {

/**
 * Whether an outline font (.ttf, .otf, or the game's own scrambled kind) can be given to the font library, which believes every
 * number in it: tables, character maps, kerning and outlines have to lie in the file, and an outline may not be made of itself.
 * False, with why in a few English words.
 */
bool IsFontSound(const uint8_t* data, size_t size, std::string* why);

}  // namespace mods
}  // namespace pce
