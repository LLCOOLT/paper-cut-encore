#pragma once
// A file of the game that can't be read any more while it runs: the card was pulled out, a USB drive or a network folder is gone.

#include <string>

namespace pce {
namespace files {

/**
 * Called on the thread that wants the file (UTF-8), which waits; other threads that want one wait behind it. True: try
 * again. Without such a function the game gets the error.
 */
void SetLostFileQuestion(bool (*ask)(const std::string& file));

}  // namespace files
}  // namespace pce
