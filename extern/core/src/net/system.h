#pragma once
// What each system does its own way, for the other files of this folder. All of it is in system.cpp.

#include <filesystem>
#include <string>

#include "pcc/http.h"

namespace pcc {

/** The system's own client (http::Transport). */
bool SystemTransport(const http::Request& request, http::Receiver* receiver, std::string* error);

/** Windows: names in any case are the same file, and an unpacked file has no mode and is no symbolic link. */
bool IsWindows();
/** Windows: whether the folder is a junction or another link to a folder elsewhere, which the standard library takes for
 *  a folder. Also true when the system doesn't say. */
bool IsJunction(const std::filesystem::path& folder);
/** The running program's path; empty: unknown, or an app that can't be changed from inside (a phone, a browser). */
std::string GetProgramPath();

}  // namespace pcc
