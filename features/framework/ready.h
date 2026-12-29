#pragma once
// Which features take part. A feature is on the list in ready.cpp once it was compared with Paper Cut's and does the same.
// The others are built, but don't run: they get no frame, no drawing, no keys, no events and no script, stand in no menu, and
// each of their options has the value that leaves the game as it is, whatever settings.txt says.
// PCE_ALL_FEATURES=1 lets all of them take part, to work on them.

#include <string>

namespace pce {
namespace features {

bool IsReady(const std::string& folder);
/** The same for the feature a source file belongs to (__builtin_FILE()); files outside of features/ always take part. */
bool IsReadyFile(const char* file);

}  // namespace features
}  // namespace pce
