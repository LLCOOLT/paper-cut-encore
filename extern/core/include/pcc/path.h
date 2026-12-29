#pragma once
// Paths. The checks are for names from other people's files and from the network (an archive, a pack's list, a server's
// answer): whether one stays inside the folder it is put under or read from, by the rules of every system, not only the
// one this runs on (a pack is the same file everywhere). Every path in core is UTF-8, on Windows too.

#include <string>

namespace pcc {

/** The path, read under a folder, stays in it: relative, with / or \ between its parts, no part that is ".." or that
 *  Windows reads as it (dots and spaces alone), no drive or stream (:), no device name, no control characters. */
bool IsPathInside(const std::string& path);
/** The path can be written under a folder on any system: inside it (above), '/' between its parts, and every part a
 *  plain name that no system changes (none empty, "." or ending in a dot or a space, none of * ? " < > |). */
bool IsPathPlain(const std::string& path);

/** Whether `c` is / or \. */
bool IsSeparator(char c);
/** `folder` and `name` joined by exactly one separator, whatever either has at the seam. */
std::string JoinPath(const std::string& folder, const std::string& name);

}  // namespace pcc
