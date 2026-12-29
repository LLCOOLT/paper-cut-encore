#pragma once
// What each system does its own way, for the other files of this folder. All of it is in system.cpp.

#include <memory>
#include <vector>

#include "pcc/archipelago_socket.h"

namespace pcc {
namespace archipelago {

/** The system's own WebSocket; nullptr where it has none we use. */
std::unique_ptr<WebSocket> CreateSystemSocket(const SocketOptions& options);

/** Whether a connection can have a thread of its own here. */
bool HasThreads();

struct RootPath {
    const char* path;
    bool isFolder;
};
/** Where the system may keep its root certificates as files, the first that is there to be used. */
std::vector<RootPath> GetRootPaths();

}  // namespace archipelago
}  // namespace pcc
