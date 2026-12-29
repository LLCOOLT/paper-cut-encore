#pragma once
// The game's texts call the character picked in Mario's place by his name (features/play_as/names.cpp).

#include <string>

/**
 * `text` is a text of the game's (16-bit characters and tags, a 0 at the end). It, or a copy with the other name. `getLabel(file, index)`
 * gives the text's label, by which a few phrases are known; it is asked for once for each text.
 */
const void* pce_SwapNames(const void* text, std::string (*getLabel)(const void* file, int index), const void* file, int index);
