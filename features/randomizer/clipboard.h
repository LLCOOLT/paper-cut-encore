#pragma once
// The text of the system's clipboard. Works on Windows only for now; elsewhere both functions fail.

#include <string>

namespace pce {
namespace randomizer {

bool ReadClipboard(std::string* text);
bool WriteClipboard(const std::string& text);

}  // namespace randomizer
}  // namespace pce
