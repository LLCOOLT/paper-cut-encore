#pragma once
// A copy of the game whose files were not written to the end (a full disk, a broken off copy) starts as well as a whole one
// and stops hours later at the first file that was cut. Most of the game's files say themselves how long they are.

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>

namespace pce {
namespace host {

/**
 * The first file in `game` that ends before its own end, by its place in the folder; empty when all are whole. It reads the
 * heads of the files and their parts, not what is in them, and tells its `progress` from 0 to 1. Stops with "" once
 * `isCancelled`.
 */
std::string FindCutFile(const std::filesystem::path& game, const std::function<void(double)>& progress, const std::atomic<bool>& isCancelled);

}  // namespace host
}  // namespace pce
