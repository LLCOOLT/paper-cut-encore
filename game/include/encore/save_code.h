#pragma once
// The code of the save files ("data00_0.bin"), which are the same on the console: a text in JSON, encrypted, with a tag
// that shows any damage. Both functions work on bytes only and may be called on any thread.

#include <string>
#include <vector>

#include "types.h"

namespace save {

/** The text in a save file's bytes; empty when they are damaged or no save file. */
std::string DecodeFile(const std::vector<u8>& file);
/** The bytes of a save file with this text; none when it can't be made. */
std::vector<u8> EncodeFile(const std::string& text);

}  // namespace save
