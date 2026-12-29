#pragma once

namespace pce {
namespace file_settings {

/** The value of `key` that the save in `slot` (0 to 3) was played with last; `otherwise` if it is not known. */
int GetOfFile(int slot, const char* key, int otherwise);

}  // namespace file_settings
}  // namespace pce
