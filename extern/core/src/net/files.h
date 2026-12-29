#pragma once
// Folders and moves, for putting an update in place. Paths are UTF-8, as everywhere in core.

#include <filesystem>
#include <string>
#include <vector>

namespace pcc {

/** The path for the standard library; it throws when `path` isn't UTF-8. */
std::filesystem::path ToPath(const std::string& path);
/** The folder it is in; ".": it names none. */
std::string GetParent(const std::string& path);
/** Whether something has this name: a link too, wherever it leads. */
bool Exists(const std::string& path);
/** The names in a folder, sorted; without those that UTF-8 can't hold. */
std::vector<std::string> ListFolder(const std::string& path);
/** Removes a file, or a folder with all that is in it. A link is removed, never what it leads to. What can't be removed
 *  (a program that still runs) stays, and the rest goes. */
void RemoveTree(const std::string& path);
/** Moves a file or a folder on the same disk. */
bool Move(const std::string& from, const std::string& to, std::string* why);
/** The path without a separator at its end. */
std::string TrimEnd(std::string path);
/** Whether two paths, both absolute, are written as the same place. */
bool IsSamePath(const std::string& a, const std::string& b);

}  // namespace pcc
