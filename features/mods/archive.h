#pragma once
// The archives that mods come in, read on every system in the same way: .zip and .ttydmod, .7z, and .rar where the system or
// the build can. A stranger has made them, so nothing leaves the folder it is unpacked into, links are left out, and one that
// says it holds more than a mod can is refused.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace pce {
namespace mods {

/** Whether a file is an archive, by its name. */
bool IsArchiveName(const std::string& name);

/** The files in an archive with their sizes; those whose names lead out of a folder are not in the list. False, with why: it can't be read. */
bool ListArchive(const std::filesystem::path& archive, std::vector<std::pair<std::string, uint64_t>>* files, std::string* why);

/** One file of it, of at most `limit` bytes. */
bool ReadFromArchive(const std::filesystem::path& archive, const std::string& name, size_t limit, std::vector<uint8_t>* bytes);

/** Unpacks all of it into a folder that exists. `step` gets the bytes so far. False, with why: it couldn't, and a part may lie there. */
bool UnpackArchive(const std::filesystem::path& archive, const std::filesystem::path& folder, const std::function<void(uint64_t)>& step,
                   std::string* why);

}  // namespace mods
}  // namespace pce
