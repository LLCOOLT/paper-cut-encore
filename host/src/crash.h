#pragma once
// The dump that is written when the game crashes.

#include <string>

namespace pce {
namespace host {

/** Where it goes (UTF-8); "crash.dmp" where the program was started if nobody says. */
void SetDumpPath(const std::string& path);

}  // namespace host
}  // namespace pce
