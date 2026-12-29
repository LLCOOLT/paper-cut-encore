#pragma once
// What each system does its own way, for the other files of this folder. All of it is in system.cpp.

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include <string>

namespace pcc {
namespace saves {

/** Bytes from the system's random generator; false: there is none. */
bool GetRandom(uint8_t* bytes, size_t size);
/** Whether the path itself is a symbolic link or, on Windows, a junction. */
bool IsLink(const std::string& path);
/** Whether no file can take the place of the one at `path` because it is marked read-only: so on Windows alone. */
bool IsLockedByMark(const std::string& path);
/** When the file was last written, in seconds since 1970 (UTC). */
bool GetModifiedTime(const std::string& path, int64_t* seconds);
tm ToLocalTime(int64_t seconds);
/** Whether a file of a backup or a move file can be put under the data folder. Those hold whatever the folder did, so
 *  any name that this system can have ("a: b.mp3" and "aux.mp3" outside Windows), but nothing that leaves the folder,
 *  and no line end or tab, which the lists here are written with. */
bool CanPut(const std::string& path);
/** Whether programs are folders called NAME.app here (macOS). */
bool HasAppFolders();

}  // namespace saves
}  // namespace pcc
