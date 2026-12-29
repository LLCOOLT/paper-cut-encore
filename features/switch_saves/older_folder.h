#pragma once

#include <filesystem>

namespace pce {
namespace switch_saves {

/**
 * The files of the folder, a save folder or a backup of one, take the places of those here as the program starts the next
 * time, before anything is read; those here are backed up first. False: that can't be noted.
 */
bool TakeAtNextStart(const std::filesystem::path& folder);

}  // namespace switch_saves
}  // namespace pce
