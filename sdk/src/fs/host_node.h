#pragma once
// A file of this machine as an open file of a mount (host_mount.cpp).

#include <filesystem>
#include <memory>
#include <vector>

#include "mount.h"

namespace pce {
namespace fs {

Error OpenNode(const std::filesystem::path& path, bool write, std::unique_ptr<Node>* node);
/** By name. */
Error ListHost(const std::filesystem::path& path, std::vector<Entry>* entries);

}  // namespace fs
}  // namespace pce
